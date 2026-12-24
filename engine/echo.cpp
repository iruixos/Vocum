#include "echo.hpp"
#include "sample.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace vocum {

namespace {
constexpr float step = .7f; // The background filter may diverge; the foreground keeps the last good copy.
constexpr float regularization = windowSize * 25 * 1e-6f;
constexpr float silentPlayback = hop * 1e-8f;

float compressReference(float x, float curve) { return x / std::sqrt(1.f + .75f * (curve * x * x)); }

// Evaluate adjacent lags together so the compiler can use packed arithmetic
// without reassociating the dot products. Each lane visits samples in order.
template<int Count, std::size_t Width, std::size_t Size>
void searchLags(const std::array<float, Width>& mic, const std::array<float, Size>& far,
                int first, float energy, float floor, float& best, int& match) {
    constexpr int lanes = 4;
    static_assert(Count % lanes == 0 && Size >= Width + Count);
    const float* newest = far.data() + Size - Width - first;
    // A silent section of the reference cannot beat a positive threshold.
    if (std::all_of(newest - (Count - 1), newest + Width, [](float x) { return x == 0; })) return;
    for (int lag = 0; lag < Count; lag += lanes) {
        const float* ref = newest - (lag + lanes - 1);
        std::array<float, lanes> dot{}, power;
        power.fill(floor);
        for (std::size_t i = 0; i < Width; ++i) {
            for (int j = 0; j < lanes; ++j) {
                const float sample = ref[i + j];
                dot[j] += mic[i] * sample;
                power[j] += sample * sample;
            }
        }
        // Preserve the earliest match when multiple lags tie.
        for (int j = lanes - 1; j >= 0; --j) {
            const float score = dot[j] * dot[j] / (power[j] * energy);
            if (score > best) {
                best = score;
                match = first + lag + lanes - 1 - j;
            }
        }
    }
}
}

// Estimate the bulk delay separately from the 250 ms room response. Only
// old playback moves. The live mic never waits for a future sample.
// Compare 100 ms of pre-emphasized audio at 4 kHz. Spread the search over
// ten worker hops so a slow device doesn't pay for a one-second scan at once.
struct EchoCanceller::Reference {
    static constexpr int depth = 100, period = 10, stride = hop / 12;
    static constexpr int width = period * stride, range = depth * stride;
    static_assert(range % period == 0);
    using Block = std::array<float, hop>;
    std::array<Block, depth> ring{};
    struct Region {
        std::array<float, width + range> far{};
        std::array<float, width> mic{};
    } live, scan;
    // Squared normalized correlation. The floor rejects unrelated speech.
    static constexpr float minimum = .16f;
    float lastNear = 0, lastFar = 0, energy = 0, best = minimum;
    int position = 0, phase = 0, offset = 0;
    int peak = -1, candidate = -1, votes = 0, age = 0;

    // Work only on the frozen previous region. Write the new input while
    // advancing the search through a different tenth of the available lags.
    void search() {
        if (energy <= .001f) return;
        constexpr int count = range / period;
        searchLags<count>(scan.mic, scan.far, phase * count, energy, .0001f, best, peak);
    }

    bool push(const float* mic, const float* playback) {
        position = (position + 1) % depth;
        std::copy_n(playback, hop, ring[position].begin());
        std::move(live.far.begin() + stride, live.far.end(), live.far.begin());
        for (int k = 0; k < stride; ++k) {
            float a = 0, b = 0;
            for (int i = k * 12; i < k * 12 + 12; ++i) {
                a += sanitize(mic[i]);
                b += sanitize(playback[i]);
            }
            live.mic[phase * stride + k] = a - .95f * lastNear;
            live.far[live.far.size() - stride + k] = b - .95f * lastFar;
            lastNear = a;
            lastFar = b;
        }

        search();
        if (++phase < period) return false;
        phase = 0;
        scan = live;
        energy = 0;
        for (float a : scan.mic)
            energy += a * a;
        const int match = peak;
        peak = -1;
        best = minimum;
        if (age < 6) ++age;
        if (match < 0) return false;
        // Require three independent windows to agree to within two ms.
        // Leave about 40 ms of delay for the fine adaptive path.
        votes = age < 6 && candidate >= 0 && std::abs(match - candidate) <= 8 ? std::min(votes + 1, 3) : 1;
        candidate = match;
        age = 0;
        if (votes < 3) return false;

        const int blocks = match / stride;
        // Already covered by the filter. Avoid moving the reference for
        // small timing fluctuations or reflections within the same room.
        if (blocks >= offset + 1 && blocks < offset + 21) return false;
        const int next = blocks < 20 ? 0 : blocks - 4;
        if (next == offset) return false;
        offset = next;
        return true;
    }

    const float* aligned() const { return ring[(position + depth - offset) % depth].data(); }
};

EchoCanceller::EchoCanceller()
    : reference(std::make_unique<Reference>()), history(partitions), background(partitions), foreground(partitions) {
    for (int i = 0; i < windowSize; ++i)
        window[i] = std::sin(std::numbers::pi_v<float> * (i + .5f) / windowSize);
    suppression.fill(1.f);
    focus.fill(1.f);
    forward = gst_fft_f32_new(windowSize, false);
    inverse = gst_fft_f32_new(windowSize, true);
    if (!forward || !inverse) {
        if (forward) gst_fft_f32_free(forward);
        if (inverse) gst_fft_f32_free(inverse);
        throw std::runtime_error("Could not initialize the echo canceller transforms.");
    }
}
EchoCanceller::~EchoCanceller() {
    gst_fft_f32_free(forward);
    gst_fft_f32_free(inverse);
}

void EchoCanceller::transform(const float* input, Bins& spectrum) {
    gst_fft_f32_fft(forward, input, scratch.data());
    for (int k = 0; k < bins; ++k)
        spectrum[k] = {scratch[k].r, scratch[k].i};
}

void EchoCanceller::synthesize(const Bins& spectrum, float* output) {
    for (int k = 0; k < bins; ++k)
        scratch[k] = {spectrum[k].real(), spectrum[k].imag()};
    gst_fft_f32_inverse_fft(inverse, scratch.data(), output);
    for (int i = 0; i < windowSize; ++i)
        output[i] /= windowSize;
}

void EchoCanceller::clearFilters() {
    lastPlayback.fill(0);
    focus.fill(1.f);
    far.fill(0);
    near.fill(0);
    playbackLevel.fill(0);
    delay = candidate = -1;
    oldNear = oldFar = 0;
    scans = playbackTail = historyTail = constrained = 0;
    for (auto* filter : {&history, &background, &foreground})
        for (auto& partition : *filter)
            partition.fill({});
    backgroundError = foregroundError = 0;
    covariance = variance = coherence = lastCoherence = pendingScale = 0;
    direct = residualScale = trust = dominanceScore = 0;
    compression = nearSpeech = 0;
    curveEvidence.fill(0);
    echoGuard = 1;
    guard = {};
    evidence = {};
    reliable = false;
    normalizer.fill(0.f);
    errorFrame.fill(0.f);
    echoTail.fill(0.f);
    meanError.fill(0.f);
    meanEcho.fill(0.f);
    echoFrame.fill(0.f);
}

// Search the last 250 ms of playback for a direct path every 40 ms.
// A pre-emphasized, decimated reference keeps the search off the FFT path.
// Trust only repeated matches. This changes adaptation weights, never audio
// timing, and leaves every partition available for reflections.
void EchoCanceller::track(const float* mic, const float* playback) {
    std::move(playbackLevel.begin() + stride, playbackLevel.end(), playbackLevel.begin());
    std::move(near.begin() + stride, near.end(), near.begin());
    std::move(far.begin() + stride, far.end(), far.begin());
    for (int k = 0; k < stride; ++k) {
        float a = 0, b = 0;
        for (int i = 6 * k; i < 6 * k + 6; ++i) {
            a += sanitize(mic[i]);
            b += sanitize(playback[i]);
        }
        near[span - stride + k] = a - .94f * oldNear;
        far[far.size() - stride + k] = b - .94f * oldFar;
        playbackLevel[playbackLevel.size() - stride + k] = b / 6;
        oldNear = a;
        oldFar = b;
    }
    if (++scans < 4) return;
    scans = 0;
    direct = 0;
    reliable = false;
    float power = 0;
    for (float x : near)
        power += x * x;
    if (power < 1.e-5f) return;
    float best = .23f;
    int match = -1;
    searchLags<partitions * stride>(near, far, 0, power, 1.e-5f, best, match);
    if (match < 0) return;
    direct = best;
    if (candidate >= 0 && std::abs(match - candidate) < 8 && (delay < 0 || std::abs(match - delay) > 8)) {
        delay = match;
        for (int p = 0; p < partitions; ++p) {
            const int offset = p - delay / stride;
            focus[p] = offset == 0    ? 1.f
                       : offset == -1 ? .35f
                       : offset > 0   ? std::max(.03f, std::pow(.55f, float(offset)))
                                      : .03f;
        }
        normalizer.fill(0);
    }
    reliable = delay >= 0 && std::abs(delay - match) < 8;
    candidate = match;
    if (reliable && direct >= .32f) trackDistortion(match, power);
}

// The monitor captures audio before it reaches a loudspeaker. When peaks
// saturate in the speaker, a linear room model cannot explain its harmonics.
// Test a set of soft knees at the measured delay and change only the internal
// reference. A clean path keeps the original samples and filter behaviour.
void EchoCanceller::trackDistortion(int match, float microphonePower) {
    // The lag search stops one sample short of the history size, leaving
    // the preceding sample for the same pre-emphasis used in track().
    const float* x = playbackLevel.data() + partitions * stride - match;
    float peak = 0;
    for (int i = 0; i < span; ++i)
        peak = std::max(peak, std::abs(x[i]));
    if (peak < .14f) return;

    float target = 0;
    float best = compression > 0 ? .004f : .019f;
    for (size_t i = 0; i < curveEvidence.size(); ++i) {
        const float curve = float(2u << i);
        float last = compressReference(x[-1], curve);
        float dot = 0, power = 1.e-7f;
        for (int k = 0; k < span; ++k) {
            const float filtered = compressReference(x[k], curve);
            const float delta = filtered - .94f * last;
            dot += delta * near[k];
            power += delta * delta;
            last = filtered;
        }
        const float improvement = std::clamp(dot * dot / (power * microphonePower) - direct, -.18f, .18f);
        // Forget an obsolete curve faster when the linear path clearly wins.
        const float rate = improvement < -.01f && direct > .58f ? .48f : .16f;
        curveEvidence[i] += rate * (improvement - curveEvidence[i]);
        if (curveEvidence[i] > best) {
            best = curveEvidence[i];
            target = curve;
        }
    }
    if (target == 0 || compression == 0)
        compression = target;
    else
        compression += .05f * (target - compression);
}

// Overlap-save: the second half of each circular product is a linear convolution.
void EchoCanceller::estimate(const std::vector<Bins>& filter, float* echo) {
    Bins sum{};
    for (int p = 0; p < partitions; ++p) {
        const auto& playback = history[(newest + partitions - p) % partitions];
        for (int k = 0; k < bins; ++k)
            sum[k] += filter[p][k] * playback[k];
    }
    synthesize(sum, signal.data());
    std::copy_n(signal.begin() + hop, hop, echo);
}

void EchoCanceller::adapt(const float* error, float rate) {
    std::fill_n(signal.begin(), hop, 0.f);
    std::copy_n(error, hop, signal.begin() + hop);
    Bins gradient;
    transform(signal.data(), gradient);
    // Normalize each bin by the playback power across the whole modelled path.
    Gains power{};
    for (int p = 0; p < partitions; ++p) {
        const auto& playback = history[(newest + partitions - p) % partitions];
        for (int k = 0; k < bins; ++k)
            power[k] += focus[p] * std::norm(playback[k]);
    }
    for (int k = 0; k < bins; ++k) {
        normalizer[k] = .7f * normalizer[k] + .3f * power[k];
        gradient[k] *= rate * step / (std::max(.7f * power[k], normalizer[k]) + regularization);
    }
    for (int p = 0; p < partitions; ++p) {
        const auto& playback = history[(newest + partitions - p) % partitions];
        for (int k = 0; k < bins; ++k)
            background[p][k] += focus[p] * std::conj(playback[k]) * gradient[k];
    }
    // Trim one partition per hop back to a causal, hop-length response.
    synthesize(background[constrained], signal.data());
    std::fill(signal.begin() + hop, signal.end(), 0.f);
    transform(signal.data(), background[constrained]);
    constrained = (constrained + 1) % partitions;
}

void EchoCanceller::process(const float* microphone, const float* playback, float* output) {
    // A change in bulk delay invalidates both paths and their spectra.
    if (reference->push(microphone, playback)) clearFilters();
    playback = reference->aligned();
    newest = (newest + 1) % partitions;
    std::copy(lastPlayback.begin(), lastPlayback.end(), signal.begin());
    float playbackEnergy = 0, microphoneEnergy = 0;
    for (int i = 0; i < hop; ++i) {
        const float sample = sanitize(playback[i]);
        lastPlayback[i] = signal[hop + i] = compression > 0 ? compressReference(sample, compression) : sample;
        playbackEnergy += lastPlayback[i] * lastPlayback[i];
    }
    // Both halves of this overlap-save window must be exactly silent.
    // Keep the learned room response and work through all remaining
    // nonzero partitions before skipping the two convolutions.
    if (playbackEnergy > 0 || std::any_of(signal.begin(), signal.end(), [](float x) { return x != 0; })) {
        transform(signal.data(), history[newest]);
        historyTail = partitions;
    } else if (historyTail > 0) {
        history[newest].fill({});
        --historyTail;
    }
    track(microphone, playback);

    std::array<float, hop> trial{}, echo{}, residual{};
    if (historyTail > 0) {
        estimate(background, trial.data());
        estimate(foreground, echo.data());
    }
    float trialEnergy = 0, echoEnergy = 0, cross = 0;
    for (int i = 0; i < hop; ++i) {
        const float sample = sanitize(microphone[i]);
        microphoneEnergy += sample * sample;
        echoEnergy += echo[i] * echo[i];
        cross += sample * echo[i];
        residual[i] = sample - trial[i];
        output[i] = sample;
        trialEnergy += residual[i] * residual[i];
    }
    if (playbackEnergy > silentPlayback) playbackTail = partitions + 1;
    const bool active = playbackTail > 0;
    if (active) --playbackTail;
    if (!std::isfinite(trialEnergy) || !std::isfinite(echoEnergy) || echoEnergy > 64.f * hop ||
        trialEnergy > 64.f * hop) {
        clearFilters();
        suppression.fill(1.f);
        return;
    }

    // A muted microphone, changed output or quieter speaker must not turn a
    // previous estimate into audible playback. The least-squares projection
    // minimizes the block's energy. Use it only for a clear level change,
    // otherwise keep the filter at unity subject to a no-amplification bound.
    const float scale = std::max(0.f, cross) / (echoEnergy + 1.e-12f);
    coherence = std::clamp(scale * cross / (microphoneEnergy + 1.e-12f), 0.f, 1.f);
    residualScale = scale;
    // Similar pitches on independent microphones can correlate briefly.
    // Engage only after matching a physical delay and consecutive hops.
    const bool correlated = std::min(coherence, lastCoherence) > .38f && (reliable || trust > .2f);
    const float previousTrust = trust;
    trust = std::clamp(trust + (correlated ? .28f : -.008f), 0.f, 1.f);
    const float correction = coherence > .65f ? std::min(scale, 4.f) : std::min(1.f, 1.5f * scale);
    for (int i = 0; i < hop; ++i) {
        echo[i] *= correction;
        output[i] -= echo[i];
    }
    auto finish = [&] {
        // Observe the full residual even as the audible path fades in.
        // The classifier never trains on its own decisions.
        suppress(output, echo.data(), active);
        if (trust < 1.f || previousTrust < 1.f) {
            for (int i = 0; i < hop; ++i) {
                const float mix = previousTrust + (trust - previousTrust) * float(i + 1) / hop;
                output[i] = sanitize(microphone[i]) - mix * echo[i];
            }
        }
    };
    // Two consecutive, correlated observations of the same volume jump
    // are a better starting point than relearning the entire room.
    if (active && coherence > .78f && scale > .02f && scale < 5.f && (scale < .62f || scale > 1.6f)) {
        if (std::abs(pendingScale - scale) < .2f * scale) {
            for (auto& partition : foreground)
                for (auto& bin : partition)
                    bin *= scale;
            background = foreground;
            pendingScale = foregroundError = backgroundError = 0;
        } else
            pendingScale = scale;
        finish();
        return;
    }
    pendingScale = 0;
    if (active && microphoneEnergy > silentPlayback) {
        // Near-end speech can pull the adapting filter away from the echo path.
        // Promote it only after it clearly beats the foreground, and roll it back if it diverges.
        backgroundError = .7f * backgroundError + .3f * trialEnergy;
        // Compare the unscaled paths so a volume change can be learned.
        const float rawError = std::max(0.f, microphoneEnergy + echoEnergy - 2 * cross);
        foregroundError = .7f * foregroundError + .3f * rawError;
        if (backgroundError < .7f * foregroundError) {
            foreground = background;
            foregroundError = backgroundError;
        } else if (backgroundError > 2.5f * foregroundError + silentPlayback) {
            background = foreground;
            backgroundError = foregroundError;
            finish();
            return;
        }
        const bool nearDominates = microphoneEnergy > 3.f * echoEnergy && echoEnergy > silentPlayback;
        adapt(residual.data(), nearDominates && coherence < .3f ? .08f : 1.f);
    }
    finish();
}

void EchoCanceller::suppress(const float* output, const float* echo, bool active) {
    std::copy(errorFrame.begin() + hop, errorFrame.end(), errorFrame.begin());
    std::copy(echoFrame.begin() + hop, echoFrame.end(), echoFrame.begin());
    std::copy_n(output, hop, errorFrame.begin() + hop);
    std::copy_n(echo, hop, echoFrame.begin() + hop);
    Bins errorBins, echoBins;
    for (int i = 0; i < windowSize; ++i)
        signal[i] = errorFrame[i] * window[i];
    transform(signal.data(), errorBins);
    for (int i = 0; i < windowSize; ++i)
        signal[i] = echoFrame[i] * window[i];
    transform(signal.data(), echoBins);

    // Estimate how much of the modelled echo survives the linear filter from the
    // covariance of residual and echo power. Near-end speech is uncorrelated with it.
    Gains errorPower{};
    float frameCovariance = 0, frameVariance = 0;
    for (int k = 0; k < bins; ++k) {
        errorPower[k] = std::norm(errorBins[k]);
        const float echoPower = std::norm(echoBins[k]);
        meanError[k] = .95f * meanError[k] + .05f * errorPower[k];
        meanEcho[k] = .95f * meanEcho[k] + .05f * echoPower;
        frameCovariance += (errorPower[k] - meanError[k]) * (echoPower - meanEcho[k]);
        frameVariance += (echoPower - meanEcho[k]) * (echoPower - meanEcho[k]);
        // Room reverberation outlasts each block of the estimate.
        echoTail[k] = std::max(echoPower, .6f * echoTail[k]);
    }
    if (active) {
        covariance = .95f * covariance + .05f * frameCovariance;
        variance = .95f * variance + .05f * frameVariance;
    }
    const float leak = variance > 1e-12f ? std::clamp(covariance / variance, 0.f, .5f) : 0.f;
    evidence = guard.analyze(errorPower, echoTail, coherence, direct, residualScale, leak);
    const float independent = active && trust > 0 ? EchoEvidence::probability(evidence) : 1.f;
    dominanceScore = std::max(1.f - independent, coherence * trust);
    // Release immediately for local speech. Keep some protection through
    // quieter consonants and small gaps, then restore residual suppression.
    nearSpeech = std::max(nearSpeech * .97f, std::clamp((independent - .55f) * 2.5f, 0.f, 1.f));
    const float amount = trust * (1.f - .97f * nearSpeech);
    const float strength = std::clamp(1.f - independent / .57f, 0.f, 1.f);
    echoGuard = std::max(1.f - strength * .98f, echoGuard - .25f);
    const float weight = std::clamp(1.55f - 1.47f * independent, .05f, 1.f);
    // Only attenuate residuals when the echo matches on both hops.
    const float match = std::min(lastCoherence, coherence);
    lastCoherence = coherence;
    const float farOnly = std::clamp((match - .36f) * 4.5f, 0.f, 1.f);
    Gains raw{};
    for (int k = 0; k < bins; ++k) {
        const float local = std::clamp(1.f - 2.f * leak * echoTail[k] / (errorPower[k] + 1.e-9f), .08f, 1.f);
        // Even a very quiet interruption can dominate individual bands.
        // Reserve full attenuation for bins about 10 dB below the echo.
        const float residual = std::min(1.f, .095f * echoTail[k] / (errorPower[k] + 1.e-10f));
        const float gain = echoGuard * (1.f - weight * (1.f - local)) * (1.f - .94f * farOnly * residual);
        raw[k] = 1.f - amount * (1.f - gain);
    }
    for (int k = 0; k < bins; ++k)
        suppression[k] = .75f * raw[k] + .125f * (raw[std::max(0, k - 1)] + raw[std::min(bins - 1, k + 1)]);
}
}
