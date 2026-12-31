// Exercises the production voice path without a microphone, GPU or desktop session.
#include "engine/voice.hpp"
#include "service/voice_options.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>

namespace {
using namespace vocum;
using Block = std::array<float, hop>;
constexpr VoiceSettings automatic{Sensitivity::Automatic, true};
int failures = 0;
void expect(bool ok, const char* description) {
    std::printf("%s  %s\n", ok ? "pass" : "FAIL", description);
    if (!ok) ++failures;
}

struct Fixture {
    VoiceProcessor processor;
    Spectrum spectrum;
    Gains mask{};
    Block input{}, output{};
    VoiceLevels tick(VoiceSettings options, float echo = 0.f, int strength = 85) {
        spectrum.analyze(input.data());
        return processor.process(spectrum.view(mask), output.data(), options, echo, strength);
    }
    void voiced(float a) {
        // Synthetic harmonics and a speech-like mask. Recordings are tested
        // separately through the complete denoiser and CUDA kernels.
        for (int k = 0; k < bins; ++k)
            mask[k] = k < 75 ? .98f : .12f;
        for (int i = 0; i < hop; ++i) {
            const double t = 2 * std::numbers::pi * i / hop;
            input[i] =
                a * (std::sin(2 * t) + .6 * std::sin(4 * t) + .4 * std::sin(6 * t) + .2 * std::cos(10 * t));
        }
    }
    float peak() const {
        float result = 0;
        for (float x : output)
            result = std::max(std::abs(x), result);
        return result;
    }
};

void testOptions() {
    bool ok = true;
    for (auto mode : {Sensitivity::Open, Sensitivity::Automatic, Sensitivity::Manual}) {
        for (auto target : {-28, -22, -16}) {
            for (auto threshold : {-72, -48, -20}) {
                VoiceSettings v{mode, true, true};
                v.target = target;
                v.threshold = threshold;
                for (int volume : {VoiceSettings::minVolume, 0, VoiceSettings::maxVolume}) {
                    v.volumeDb = volume;
                    ok &= parseVoice(voiceOptions(v)) == v;
                }
            }
        }
    }
    auto focused = automatic;
    focused.nearby = true;
    auto invalid = voiceOptions(focused);
    invalid.insert("nearby", 1);
    expect(parseVoice(voiceOptions(focused)) == focused && !parseVoice(invalid),
           "nearby speech opt-in is preserved and malformed settings rejected");
    expect(ok, "all voice modes and range boundaries round trip");
    auto legacy = voiceOptions(automatic);
    legacy.remove("volumeDb");
    expect(parseVoice(legacy) == automatic, "Beta 5 settings keep sensitivity and AGC at unity volume");
    ok = !parseVoice({}).has_value();
    for (auto bad :
         {QJsonObject{{"sensitivity", "always"}}, QJsonObject{{"threshold", -73}},
          QJsonObject{{"threshold", -19}}, QJsonObject{{"target", -30}}, QJsonObject{{"target", -15}},
          QJsonObject{{"volumeDb", -25}}, QJsonObject{{"volumeDb", 25}}, QJsonObject{{"volumeDb", false}},
          QJsonObject{{"volumeDb", 1.5}}, QJsonObject{{"volumeDb", "0"}}, QJsonObject{{"volumeDb", QJsonValue::Null}},
          QJsonObject{{"target", -22.5}}, QJsonObject{{"lowCut", 1}}, QJsonObject{{"autoGain", "false"}}}) {
        auto o = voiceOptions(automatic);
        o.insert(bad.begin().key(), bad.begin().value());
        ok &= !parseVoice(o).has_value();
    }
    expect(ok, "incomplete, out-of-range or mistyped voice settings rejected");
    const ProcessingSettings initial{{}, 85, Model::Temporal, false, false};
    const auto changed = updatedSettings(initial, {{"strength", 0}, {"voice", voiceOptions(automatic)},
                                                    {"model", "cadence"}, {"echo", true}, {"monitorRaw", true}});
    expect(changed == ProcessingSettings{automatic, 0, Model::Cadence, true, true},
           "one live control snapshot includes the model, voice, strength, echo and headphone source");
    const auto cadence = updatedSettings(changed, {{"model", "cadence"}});
    expect(cadence == ProcessingSettings{automatic, 0, Model::Cadence, true, true} &&
           updatedSettings(cadence, {{"model", "temporal"}}).model == Model::Temporal,
           "Cadence and Temporal can be selected without changing other controls");
    expect(updatedSettings(changed, {{"strength", 101}, {"voice", QJsonObject{}}, {"echo", 1},
                                     {"model", "bad"}, {"monitorRaw", "false"}}) == changed,
           "malformed live controls preserve active values");
    expect(updatedSettings(changed, {{"strength", 100}, {"monitorRaw", false}}) ==
           ProcessingSettings{automatic, 100, Model::Cadence, true, false}, "unrelated controls survive partial edits");
}

void testNearby() {
    Fixture f;
    auto options = automatic;
    options.autoGain = false;
    options.nearby = true;
    auto run = [&](float level, int duration) {
        f.voiced(level);
        VoiceLevels state;
        while (duration--) {
            f.output = f.input;
            state = f.tick(options);
        }
        return state;
    };
    expect(run(.1f, 100).open, "nearby mode opens normally on strong speech");
    run(0, 65);
    expect(!run(.003f, 70).open, "much quieter speech cannot immediately reopen after a clear phrase");
    expect(run(.08f, 4).open, "foreground speech resumes after a pause");
    run(0, 610);
    expect(run(.003f, 20).open, "nearby preference decays after a longer pause");
    run(.1f, 130);
    run(0, 65);
    options.nearby = false;
    expect(run(.003f, 20).open, "disabling nearby preference immediately forgets the reference");
}

void testManual() {
    Fixture f;
    f.input.fill(.0008f);
    f.output = f.input;
    f.tick({});
    expect(f.input == f.output, "defaults leave every sample untouched");
    VoiceSettings manual{Sensitivity::Manual};
    f.output = f.input;
    auto status = f.tick(manual);
    expect(!status.open && f.peak() == 0, "quiet manual gate is silent");
    f.input.fill(.01f);
    f.output = f.input;
    status = f.tick(manual);
    expect(status.open && f.output.front() < .0001f && f.output[80] == .01f, "manual attack within one hop");
    f.input.fill(.0008f);
    for (int i = 0; i < 12; ++i) {
        f.output = f.input;
        status = f.tick(manual);
    }
    expect(status.open && f.output == f.input, "hold protects short pauses");
    bool smooth = true;
    float last = f.input.front();
    for (int i = 0; i < 18; ++i) {
        f.output = f.input;
        status = f.tick(manual);
        for (float x : f.output) {
            smooth &= x <= last + 1.e-9f && last - x < 1.e-6f;
            last = x;
        }
    }
    expect(smooth && !status.open && f.peak() == 0, "smooth release reaches digital silence");
    f.output = f.input;
    f.tick({});
    expect(f.output.back() == f.input.back(), "disabling a closed gate restores audio");
}

float tone(int hz) {
    Fixture f;
    VoiceSettings low;
    low.lowCut = true;
    double power = 0;
    for (int b = 0; b < 50; ++b) {
        for (int i = 0; i < hop; ++i)
            f.input[i] = .1f * std::sin(2 * std::numbers::pi * hz * (i + b * hop) / 48000.);
        f.output = f.input;
        f.tick(low);
        if (b >= 30)
            for (float x : f.output)
                power += x * x;
    }
    return 10 * std::log10(power / (20 * hop * .005));
}

void testGusts() {
    // A low pressure wave with a faint broadband floor. A confident low
    // mask can make the unguarded classifier mistake this for an onset.
    auto gust = [](Fixture& f, unsigned& state, int block, float amplitude = .005f) {
        f.mask.fill(.04f);
        std::fill_n(f.mask.begin(), 4, .998f);
        for (int i = 0; i < hop; ++i) {
            const double t = (block * hop + i) / 48000.;
            state = state * 1664525u + 1013904223u;
            const float noise = (int(state >> 16) - 32768) / 18000.f;
            f.input[i] = amplitude * (std::sin(2 * std::numbers::pi * 31 * t) + .032f * noise);
        }
        f.output = f.input;
    };
    VoiceSettings settings{Sensitivity::Automatic, false, true};
    settings.volumeDb = 6;
    Fixture f;
    unsigned seed = 713;
    bool quiet = true;
    float threshold = 0;
    for (int j = 0; j < 80; ++j) {
        gust(f, seed, j);
        const auto s = f.tick(settings);
        quiet &= !s.open && f.peak() == 0;
        threshold = s.threshold;
    }
    expect(quiet, "a low-frequency gust alone cannot open Automatic with rumble reduction at 85%");
    expect(threshold > -60.f && threshold < -52.f, "Automatic tracks the fan floor during quieter gusts");
    f.voiced(.012f);
    VoiceLevels s;
    for (int j = 0; j < 40; ++j) {
        f.output = f.input;
        s = f.tick(settings);
    }
    expect(s.open && f.peak() > .01f, "speech opens after the gust");
    bool held = true, closed = true;
    for (int j = 0; j < 80; ++j) {
        gust(f, seed, j);
        s = f.tick(settings);
        if (j < 16) held &= s.open && f.peak() > 0;
        if (j >= 25) closed &= !s.open && f.peak() == 0;
    }
    expect(held && closed, "wind preserves the speech hold and fade without renewing the hold");
    Fixture lowVoice;
    seed = 713;
    bool stayedQuiet = true;
    for (int j = 0; j < 50; ++j) {
        gust(lowVoice, seed, j, .008f);
        stayedQuiet &= !lowVoice.tick(settings).open && lowVoice.peak() == 0;
    }
    // 70 Hz with upper harmonics and only moderate mask support. The
    // next word should not have to wait for a second classifier decision.
    for (int i = 0; i < hop; ++i) {
        const double t = 2 * std::numbers::pi * 70 * i / 48000.;
        lowVoice.input[i] = .005f * (std::sin(t) + .6 * std::sin(2 * t) + .4 * std::sin(3 * t) + .2 * std::cos(5 * t));
        lowVoice.mask[i] = i < 75 ? .85f : .12f;
    }
    lowVoice.output = lowVoice.input;
    expect(stayedQuiet && lowVoice.tick(settings).open && lowVoice.peak() > 0,
           "a low voice with harmonics starts promptly after a stronger gust");
    bool unchanged = true;
    for (auto mode : {Sensitivity::Open, Sensitivity::Manual, Sensitivity::Automatic}) {
        Fixture control;
        VoiceSettings options{mode, false, mode != Sensitivity::Automatic};
        options.threshold = -72;
        seed = 713;
        bool passed = false;
        for (int j = 0; j < 80; ++j) {
            gust(control, seed, j);
            passed |= control.tick(options).open && control.peak() > 0;
        }
        unchanged &= passed;
    }
    expect(unchanged, "Always open, Manual and Automatic without low cut retain their own decisions");
}

void testAirflowEvidence() {
    // Isolate the spectral checks from classifier confidence and timing.
    Activity detector;
    std::array<float, windowSize> samples{};
    samples.fill(.01f);
    Gains power{}, mask{};
    mask.fill(1);
    auto analyze = [&] { return detector.analyze({samples, power, mask}); };
    power[1] = 16;
    power[2] = 6;
    power[4] = 1;
    expect(!analyze().rumbleOnly && analyze().rumbleOnly,
           "mixed wind needs prior pressure across both low bands");
    power[12] = 1;
    const auto word = analyze();
    expect(word.speechInWind && word.focusedSpeech && !word.rumbleOnly && !word.diffuseHiss,
           "a distinct upper harmonic separates a quiet word from wind");
    mask[4] = 0;
    const auto whistle = analyze();
    expect(whistle.speechInWind && !whistle.focusedSpeech,
           "a single retained high tone still needs normal speech confidence");
    mask[4] = 1;
    power[100] = 2;
    expect(!analyze().focusedSpeech, "treble-dominated noise cannot relax speech confidence");
    power[100] = 0;
    mask[12] = 0;
    expect(analyze().rumbleOnly, "a rejected band cannot supply evidence of a new word");
    samples.fill(0);
    power.fill(0);
    analyze();
    samples.fill(.01f);
    power[1] = 16;
    power[2] = 6;
    power[4] = 1;
    expect(!analyze().rumbleOnly, "digital mute clears recent wind history");

    // Equal power in a wide hiss and a narrow consonant.
    power.fill(0);
    std::fill_n(power.begin() + 64, 80, .125f);
    const auto breath = analyze();
    power.fill(0);
    std::fill_n(power.begin() + 64, 8, 1.25f);
    expect(breath.diffuseHiss && !analyze().diffuseHiss,
           "isolated breath noise and a concentrated s sound are treated differently");
}

void testSuppression() {
    Fixture f;
    f.input.fill(.01f);
    auto measure = [&](int amount, Sensitivity sensitivity = Sensitivity::Automatic) {
        VoiceSettings settings{sensitivity};
        settings.threshold = -20;
        for (int i = 0; i < 18; ++i) {
            f.output = f.input;
            f.tick(settings, 0, amount);
        }
        return f.peak();
    };
    const float high = measure(100), normal = measure(85);
    const float halfway = measure(50), low = measure(25), zero = measure(0);
    expect(high == 0 && normal == 0 && halfway > normal && low > halfway && low < zero &&
           std::abs(zero - .01f) < 1e-7f, "automatic room attenuation follows suppression down to zero");
    expect(measure(0, Sensitivity::Manual) == 0, "0% never defeats a manual threshold");
    expect(measure(0) > .0099f && measure(85) == 0, "automatic depth recovers on a live return to 85%");
}

void testVolume() {
    Fixture f;
    VoiceSettings v;
    f.input.fill(.04f);
    f.output = f.input;
    f.tick(v);
    bool smooth = true;
    float prev = f.output.back();
    for (int db : {12, -24, 6, -6, 24, -24, 0}) {
        v.volumeDb = db;
        f.output = f.input;
        f.tick(v);
        for (float x : f.output) {
            smooth &= std::abs(x - prev) < .00133f;
            prev = x;
        }
        smooth &= std::abs(prev - .04f * std::pow(10.f, db / 20.f)) < 1e-6f;
    }
    expect(smooth, "volume reaches both extremes and unity smoothly within a hop");
    v.volumeDb = 24;
    f.output.fill(.8f);
    const auto peak = f.tick(v);
    expect(peak.limiting && f.peak() <= .88001f, "boost limits peaks with automatic gain off");
    f.input.fill(0);
    f.tick(v);
    f.tick(v);
    expect(f.peak() == 0, "boost preserves digital mute");
    Fixture reference, quiet;
    quiet.voiced(.012f);
    reference.voiced(.012f);
    VoiceSettings lower = automatic;
    lower.volumeDb = -12;
    bool independent = true;
    for (int i = 0; i < 160; ++i) {
        reference.output = reference.input;
        quiet.output = quiet.input;
        auto a = reference.tick(automatic), b = quiet.tick(lower);
        independent &= a.open == b.open && a.gain == b.gain && a.level == b.level;
    }
    expect(independent && reference.peak() > .01f &&
           std::abs(20 * std::log10(quiet.peak() / reference.peak()) + 12) < .01,
           "automatic gain and sensitivity preserve the requested reduction");
}

void testGainReturn() {
    auto warm = [](Fixture& f) {
        f.voiced(.004f);
        for (int i = 0; i < 150; ++i) {
            f.output = f.input;
            f.tick(automatic);
        }
    };
    auto gap = [](Fixture& f, int count) {
        f.input.fill(0);
        bool silent = true;
        for (int i = 0; i < count; ++i) {
            f.output = f.input;
            const auto s = f.tick(automatic);
            if (i > 24) silent &= f.peak() == 0 && s.gain <= 0;
        }
        return silent;
    };
    auto resume = [](Fixture& f, float level, float echo = 0) {
        f.voiced(level);
        float peakGain = 0;
        bool confirmed = true;
        for (int i = 0; i < 12; ++i) {
            f.output = f.input;
            const auto s = f.tick(automatic, echo);
            if (i < 2) confirmed &= s.gain <= 0;
            peakGain = std::max(peakGain, s.gain);
        }
        expect(confirmed, "unconfirmed return receives no stored boost");
        return peakGain;
    };
    Fixture quiet, loud, echo, stale, reset;
    warm(quiet);
    expect(gap(quiet, 65), "a pause never applies the remembered boost");
    const float gain = resume(quiet, .004f);
    expect(gain >= 7 && gain < 12, "quiet speech recovers bounded gain within 120 ms");
    warm(loud);
    gap(loud, 65);
    expect(resume(loud, .20f) <= 0, "a loud return cannot inherit the previous quiet boost");
    warm(echo);
    gap(echo, 65);
    expect(resume(echo, .004f, 1.f) <= 0, "playback cannot reactivate the remembered boost");
    warm(stale);
    gap(stale, 151);
    expect(resume(stale, .004f) < 3, "after a long silence gain starts conservatively");
    warm(reset);
    gap(reset, 60);
    reset.tick({});
    expect(resume(reset, .004f) < 3, "turning automatic gain off clears the remembered boost");
}

void testGainDips() {
    auto warm = [](Fixture& f) {
        f.voiced(.004f);
        VoiceLevels status;
        for (int i = 0; i < 150; ++i) {
            f.output = f.input;
            status = f.tick(automatic);
        }
        return status.gain;
    };
    auto weak = [](Fixture& f, float level = .0004f) {
        f.mask.fill(0);
        f.output.fill(level);
        return f.tick(automatic);
    };

    Fixture speech;
    const float start = warm(speech);
    const auto first = weak(speech);
    expect(start > 12.f && first.open && std::abs(first.gain - (start - 2.5f)) < .001f,
           "one weak speech mask releases only 2.5 dB of earned boost");
    expect(speech.output[0] > speech.output[96] && speech.output[96] > speech.output.back(),
           "a weak-frame gain release spans the whole hop");
    float old = first.gain;
    bool decreasing = true;
    for (int i = 0; i < 8; ++i) {
        const auto next = weak(speech);
        decreasing &= next.gain <= old && next.gain >= old - 2.501f;
        old = next.gain;
        if (i >= 4) decreasing &= old <= 0;
    }
    expect(decreasing, "weak frames cannot restore boost or extend it beyond 60 ms");

    Fixture impact, echo, loud, muted;
    warm(impact);
    impact.input.fill(0);
    impact.input[17] = .2f;
    expect(weak(impact).gain <= 0, "a rejected impact still drops boost immediately");
    warm(echo);
    echo.output = echo.input;
    echo.tick(automatic, 1.f); // The next output corresponds to this echo decision.
    expect(weak(echo).gain <= 0, "playback rejection overrides a smooth release");
    warm(loud);
    expect(weak(loud, .3f).gain <= 0, "unexpected loud input never inherits a weak-frame boost");
    warm(muted);
    muted.input.fill(0);
    weak(muted);
    expect(weak(muted).gain <= 0 && muted.peak() == 0, "digital mute clears the applied boost");
}

void testGain() {
    Fixture f;
    f.voiced(.01f);
    VoiceLevels s;
    for (int i = 0; i < 180; ++i) {
        f.output = f.input;
        s = f.tick(automatic);
    }
    expect(s.open && s.gain > 8 && s.gain <= 15, "quiet voiced signal gets bounded gain");
    f.output.fill(.01f);
    f.output.front() = 1.f;
    f.output.back() = -1.5f;
    s = f.tick(automatic);
    expect(s.limiting && f.peak() <= .88001f && f.peak() > .7f, "limiter protects the first and last sample");
    f.voiced(.21f);
    for (int i = 0; i < 180; ++i) {
        f.output = f.input;
        s = f.tick(automatic);
    }
    expect(s.gain < -3 && s.gain >= -18, "loud voice is attenuated");
    f.input.fill(0);
    f.output.fill(.12f);
    f.tick(automatic);
    f.output.fill(.12f);
    f.tick(automatic);
    expect(f.peak() == 0, "no overlap or filter tail on a digital mute");
    Fixture far;
    far.voiced(.01f);
    for (int i = 0; i < 150; ++i) {
        far.output = far.input;
        s = far.tick(automatic, 1.f);
    }
    expect(!s.open && s.gain == 0 && far.peak() == 0, "playback-dominated speech cannot open or build gain");
    far.input.fill(0);
    far.output.fill(std::numeric_limits<float>::quiet_NaN());
    far.tick(automatic);
    expect(std::all_of(far.output.begin(), far.output.end(), [](float v) { return std::isfinite(v); }),
           "processing handles non-finite samples");
}
}

int main() {
    testOptions();
    testNearby();
    testManual();
    testGusts();
    testAirflowEvidence();
    testSuppression();
    testVolume();
    testGain();
    testGainReturn();
    testGainDips();
    expect(tone(20) < -20 && std::abs(tone(200)) < .15, "70 Hz low cut rejects rumble and preserves 200 Hz");
    return failures ? 1 : 0;
}
