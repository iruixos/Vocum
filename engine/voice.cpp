#include "voice.hpp"

#include <algorithm>
#include <cmath>

namespace vocum {
namespace {
constexpr float holdProbability = .80f;
float automaticThreshold(float background) { return std::clamp(background + 8.f, -68.f, -38.f); }
float openingLevel(float threshold, int hold) { return threshold - (hold ? 5.f : 0.f); }
float decibels(float power) { return 10.f * std::log10(std::max(1.e-10f, power)); }
float amplitude(float db) { return std::pow(10.f, db / 20.f); }
}

void VoiceProcessor::highPass(float* output, bool enabled) {
    if (!enabled && !previous.lowCut) return;
    // 70 Hz, second-order Butterworth at 48 kHz. Crossfade a live change
    // over one hop. Use double precision for the poles close to DC.
    for (int i = 0; i < hop; ++i) {
        const double x = output[i];
        const double a = .9935417402819354 * x;
        const double y = a + z1;
        z1 = z2 - 2 * a + 1.9870417710103634 * y;
        z2 = a - .9871251901173788 * y;
        const double mix = previous.lowCut == enabled ? 1.
                           : enabled                  ? double(i + 1) / hop
                                                      : double(hop - 1 - i) / hop;
        output[i] = float(x + mix * (y - x));
    }
    if (!enabled || (std::abs(z1) + std::abs(z2) < 1.e-20)) z1 = z2 = 0;
}

bool VoiceProcessor::shouldOpen(const VoiceSettings& options, float level, float probability, float threshold,
                                float echo, bool onset) {
    if (options.sensitivity != previous.sensitivity) hold = confidence = 0;
    if (options.sensitivity == Sensitivity::Open) return true;
    bool active = level >= openingLevel(threshold, hold);
    if (options.sensitivity == Sensitivity::Automatic) {
        // A confident onset can open immediately. Require confirmation for
        // ambiguous sounds and use a lower threshold for trailing consonants.
        const bool likely = probability >= (hold ? holdProbability : .91f) && echo < .95f;
        confidence = likely ? std::min(2, confidence + 1) : 0;
        if (active && !hold && (onset || (likely && probability > .95f))) {
            // One short opening precedes the full hold. A lone impact
            // misclassified for one hop cannot hold the gate for 180 ms.
            hold = 4;
            return true;
        }
        active = active && likely && (hold || confidence >= 2);
    }
    if (active)
        hold = 18;
    else if (hold)
        --hold;
    return hold > 0;
}

float VoiceProcessor::gainTarget(float power, float level, bool speaking, int target) {
    // Estimate the RMS of speech, excluding keyboard hits, pauses and
    // playback-dominated blocks. Never chase the level of a quiet room.
    const bool paused = quietFor > pauseHops;
    if (speaking) {
        speakingFor = std::min(10, speakingFor + 1);
        if (speakingFor >= 3) {
            quietFor = 0;
            if (speechPower == 0)
                speechPower = power;
            else if (paused)
                speechPower = std::max(speechPower, power);
            else
                speechPower += (power - speechPower) * (power > speechPower ? .065f : .024f);
        }
    } else
        speakingFor = 0;
    quietFor = std::min(500, quietFor + 1);
    if (quietFor >= 300) speechPower = 0;
    const float ceiling = std::clamp(-44.f - background, 0.f, 15.f);
    float wanted = speechPower > 0 ? std::clamp(target - decibels(speechPower), -18.f, ceiling) : 0.f;
    // Keep the correction we have earned between phrases. Do not build
    // more boost in a gap or reuse it for a suddenly louder return.
    if (quietFor > memoryHops) {
        // Positive gain is already suppressed. Forget it at the deadline,
        // even when speech resumes on the very next block.
        gainDb = std::min(gainDb, 0.f);
        wanted = std::min(wanted, 0.f);
    } else if (quietFor > pauseHops)
        wanted = std::min(wanted, std::max(gainDb, 0.f));
    else if (paused)
        // Leave 6 dB of the full boost for the normal, slower attack.
        gainDb = std::min(gainDb, std::clamp(wanted, 0.f, 9.f));
    // Back off quickly on a loud syllable, but raise a quiet voice gradually.
    if (speaking && level > target + 9.f) wanted = std::min(wanted, std::max(-18.f, target + 7.f - level));
    return gainDb + std::clamp((wanted - gainDb) * .14f, -1.2f, .22f);
}

void VoiceProcessor::limit(float* output) {
    // Back-propagate peak headroom over at most 2 ms *within* the existing
    // block. This adds no buffer. A peak at sample zero is still bounded.
    std::array<float, hop> ceiling;
    float next = 1;
    for (int i = hop - 1; i >= 0; --i) {
        next = std::min({1.f, next + 1.f / 96, .88f / std::max(.88f, std::abs(output[i]))});
        ceiling[i] = next;
    }
    for (int i = 0; i < hop; ++i) {
        headroom = std::min(ceiling[i], headroom + 1.f / 4800);
        output[i] *= headroom;
    }
}

VoiceLevels VoiceProcessor::process(VoiceFrame frame, float* output, VoiceSettings options,
                                    float echoDominance, int strength) {
    const float echo = previousEcho; // The previous hop is the one being emitted.
    previousEcho = echoDominance;
    const bool nearby = options.nearby && options.sensitivity == Sensitivity::Automatic && strength > 0;
    if (!nearby || (localFrames && ++localAge >= 600)) localFrames = localAge = 0;
    if (!options.enabled() && !previous.enabled()) {
        headroom = 1.f;
        return {};
    }
    const bool silent =
        std::all_of(frame.samples.begin(), frame.samples.begin() + hop, [](float x) { return x == 0; });
    if (silent) z1 = z2 = 0;
    for (int i = 0; i < hop; ++i)
        if (silent || !std::isfinite(output[i])) output[i] = 0;
    highPass(output, options.lowCut);
    float power = 0;
    for (int i = 0; i < hop; ++i)
        power += output[i] * output[i];
    power /= hop;
    VoiceLevels result;
    result.level = decibels(power);
    const bool detect = options.autoGain || options.sensitivity == Sensitivity::Automatic;
    bool onset = false, rejected = false, impact = false, speechInWind = false;
    if (detect) {
        const auto evidence = activity.analyze(frame);
        const auto& input = evidence.features;
        // The classifier sees the signal before the 70 Hz high pass.
        // Only veto a gust strong enough to open or renew a hold. Leave
        // quiet syllable tails below that level on the normal gain path.
        const bool guard = options.lowCut && options.sensitivity == Sensitivity::Automatic;
        const bool rumble = guard && evidence.rumbleOnly;
        const float probability = silent ? 0.f : Activity::probability(input);
        const bool gust = rumble && probability >= holdProbability &&
                          result.level >= openingLevel(automaticThreshold(background), hold);
        // Only screen isolated breaths. A sustained s or f within a word
        // must still be able to renew the normal speech hold.
        const bool hiss = guard && !hold && evidence.diffuseHiss;
        result.probability = gust || hiss ? 0.f : probability;
        // If the gust could have held the gate, keep the detector ready
        // for a word starting in the next 240 ms. Require a fresh speech
        // estimate above -60 dBFS outside the rumble bands for a fast start.
        if (!guard || silent || echo >= .5f) gustRecovery = 0;
        const bool returning = gustRecovery && !rumble && result.probability >= .75f &&
                               evidence.upperSpeechPower > 1.e-6f;
        if (gust && echo < .5f)
            gustRecovery = pauseHops;
        else if (gustRecovery)
            --gustRecovery;
        // Keep speech detection and AGC decisions independent of the dry mix.
        // Non-impulsive onsets with strong mask support get a short lead-in.
        const float retained = input[24];
        const bool supported = result.probability > .81f && retained > .92f;
        // Largest one-millisecond share of energy or edge energy in this 20 ms window.
        impact = input[32] >= .25f || input[33] >= .40f;
        // Low voices can score poorly over a fan. Strong, concentrated
        // speech energy can qualify for the short onset. A full hold still
        // requires confirmation from the classifier.
        const float required = evidence.focusedSpeech ? .50f : .75f;
        speechInWind = guard && evidence.speechInWind && !rumble && probability >= required && echo < .5f && !impact;
        onset = speechInWind || (echo < .5f && input[32] < .25f && (supported || returning));
        rejected = echo > .45f || result.probability < .35f || retained < .12f;
        // Quieter wind still belongs in the room estimate. Ignoring it
        // can leave the threshold too low for the next, louder gust.
        // A brief hiss alone should not raise the next opening threshold.
        if ((rumble || probability < .50f) && !silent && echo < .5f) {
            // Asymmetric noise floor follower. Short loud transients should
            // have very little effect on the next quiet opening threshold.
            const float room = std::clamp(result.level, -86.f, -40.f);
            background += std::clamp(.08f * (room - background), -1.f, .16f);
        }
    } else {
        activity = {};
        gustRecovery = 0;
        background = -72;
    }
    result.threshold = options.sensitivity == Sensitivity::Automatic
                           ? automaticThreshold(background)
                           : float(options.threshold);
    // Strong airflow can lift the noise floor above a quiet word. Only
    // relax this hop's threshold when the upper bands support speech.
    if (speechInWind) result.threshold = std::min(result.threshold, -56.f);
    // A sustained foreground phrase can inform the next opening. Don't
    // interrupt syllables or tighten the threshold within a short pause.
    // Ease back to the room estimate if the speaker moves away.
    if (nearby && !hold && localFrames >= 30 && localAge >= 40) {
        const float decay = std::max(0, localAge - 300) * .12f;
        result.threshold = std::max(result.threshold, localLevel - 18.f - decay);
    }
    result.open = shouldOpen(options, result.level, result.probability, result.threshold, echo, onset);
    if (nearby && result.open && !impact && !rejected && echo < .25f && result.probability >= .93f &&
        result.level > background + 10.f) {
        // Pre-gain levels keep the estimate independent of volume and AGC.
        localFrames = std::min(localFrames + 1, 60);
        localLevel += (result.level - localLevel) / localFrames;
        localAge = 0;
    }

    float nextGain = 0;
    bool fadeBoost = false;
    if (options.autoGain) {
        const bool speaking = result.open && !rejected && result.probability >= .90f && echo < .38f &&
                              result.level > std::max(-62.f, background + 5.f);
        gainDb = gainTarget(power, result.level, speaking, options.target);
        // A brief loss of mask confidence can be part of a syllable. Let
        // existing boost decay across the hop, never raising it on a rejected
        // block. Even +15 dB is gone after six consecutive weak hops.
        fadeBoost = rejected && result.open && !silent && !impact && echo <= .45f &&
                    quietFor <= pauseHops && appliedDb > 0.f && result.level + appliedDb <= options.target + 9.f;
        if (fadeBoost)
            nextGain = std::min(gainDb, std::max(0.f, appliedDb - 2.5f));
        else if (rejected || quietFor > pauseHops)
            nextGain = std::min(0.f, gainDb);
        else
            nextGain = std::min(appliedDb + 4.f, gainDb);
    } else {
        speakingFor = quietFor = 0;
        speechPower = gainDb = 0;
    }
    if (previous.sensitivity == Sensitivity::Open && options.sensitivity == Sensitivity::Open) envelope = 1;
    const int ramp = rejected && !fadeBoost ? 96 : hop;
    float gain = amplitude(appliedDb);
    const float step = (amplitude(nextGain) - gain) / ramp;
    // Post-gain trim leaves the gate and speech target independent of the
    // user's preferred loudness. Smooth even large changes over this hop.
    const float from = previous.volumeDb ? amplitude(previous.volumeDb) : 1.f;
    const float to = options.volumeDb ? amplitude(options.volumeDb) : 1.f;
    const float volumeStep = (to - from) / hop;
    // At lower suppression, let the user hear the room between words too.
    // At the normal 85% and above Automatic still closes fully. Never
    // weaken a manually set threshold or add dry audio around echo removal.
    const float floor = options.sensitivity == Sensitivity::Automatic
        ? std::clamp(1.f - float(strength) / VoiceSettings::fullGateStrength, 0.f, 1.f) : 0.f;
    const float floorStep = (floor - previousFloor) / hop;
    for (int i = 0; i < hop; ++i) {
        if (i < ramp) gain += step;
        envelope = result.open ? std::min(1.f, envelope + 1.f / 72) : std::max(0.f, envelope - 1.f / 2880);
        const float gated = gain * envelope * envelope * (3.f - 2.f * envelope);
        const float minimum = previousFloor + (i + 1) * floorStep;
        output[i] *= gated + minimum * (gain - gated);
        output[i] *= from + (i + 1) * volumeStep;
    }
    previousFloor = floor;
    result.gain = appliedDb = nextGain;
    if (options.autoGain || options.volumeDb > 0 || previous.volumeDb > 0 || previous.autoGain) {
        limit(output);
        result.limiting = headroom < .999f;
    } else
        headroom = 1.f;
    previous = options;
    return result;
}

}
