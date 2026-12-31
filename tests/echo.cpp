// Checks the echo canceller against a simulated room, without a GPU or audio session.
// Build and run with: make test
#include "engine/echo.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <numbers>
#include <random>
#include <vector>

namespace {
using namespace vocum;

// Speech-like source: coloured noise shaped into syllables with pauses between them.
class Talker {
public:
    Talker(unsigned seed, double syllablesPerSecond) : random(seed), rate(syllablesPerSecond) {}
    float next() {
        float x = noise(random) + 1.3f*a - .6f*b;
        b = a;
        a = x;
        time += 1. / 48000;
        float envelope = std::max(0., std::sin(2 * std::numbers::pi * rate * time));
        return .05f * x * envelope * envelope;
    }
private:
    std::mt19937 random;
    std::normal_distribution<float> noise{0, 1};
    double rate, time = 0;
    float a = 0, b = 0;
};

// A 30 ms speaker delay followed by a decaying reverberant tail.
class Room {
public:
    explicit Room(float distortion) : distortion(distortion) {
        std::mt19937 random(3);
        std::normal_distribution<float> noise(0, 1);
        constexpr int delay = 48 * 30;
        response.assign(48 * 120, 0.f);
        response[delay] = .6f;
        for (size_t i = delay + 1; i < response.size(); ++i)
            response[i] = .03f * noise(random) * std::exp(-float(i - delay) / (48 * 25));
        played.assign(2 * response.size(), 0.f);
    }
    float next(float speaker) {
        // A loud, cheap speaker clips its peaks. Each sample is stored twice so the
        // newest response.size() samples are always contiguous.
        const size_t length = response.size();
        position = (position + 1) % length;
        played[position] = played[position + length] = speaker + distortion * (std::tanh(8 * speaker) / 8 - speaker);
        const float* newest = played.data() + position + length;
        float echo = 0;
        for (size_t k = 0; k < length; ++k) echo += response[k] * newest[-ptrdiff_t(k)];
        return echo;
    }
private:
    float distortion;
    std::vector<float> response, played;
    size_t position = 0;
};

struct Result {
    double linear, total, nearLoss;
};

// Ten seconds of far-end speech, then three seconds of both sides talking. The
// final output passes through a unity Spectrum so the residual gains apply.
Result simulate(float distortion) {
    EchoCanceller canceller;
    Spectrum spectrum;
    Gains unity;
    unity.fill(1.f);
    Room room(distortion);
    Talker far(1, 2.1), near(2, 2.9);
    std::mt19937 random(5);
    std::normal_distribution<float> hiss(0, 1e-4f);
    std::array<float, hop> microphone{}, playback{}, voice{}, cancelled{}, output{};
    double microphoneEnergy = 0, cancelledEnergy = 0, outputEnergy = 0, voiceEnergy = 0, talkEnergy = 0;
    for (int block = 0; block < 1300; ++block) {
        const bool doubleTalk = block >= 1000;
        for (int i = 0; i < hop; ++i) {
            playback[i] = far.next();
            voice[i] = doubleTalk ? near.next() : 0.f;
            microphone[i] = room.next(playback[i]) + voice[i] + hiss(random);
        }
        canceller.process(microphone.data(), playback.data(), cancelled.data());
        spectrum.analyze(cancelled.data());
        spectrum.reconstruct(unity, 1.f, output.data(), &canceller.suppression);
        for (int i = 0; i < hop; ++i) {
            if (!std::isfinite(output[i])) return {0, 0, 99};
            if (block >= 700 && !doubleTalk) {
                microphoneEnergy += microphone[i] * microphone[i];
                cancelledEnergy += cancelled[i] * cancelled[i];
                outputEnergy += output[i] * output[i];
            } else if (doubleTalk) {
                voiceEnergy += voice[i] * voice[i];
                talkEnergy += output[i] * output[i];
            }
        }
    }
    return {10 * std::log10(microphoneEnergy / cancelledEnergy), 10 * std::log10(microphoneEnergy / outputEnergy),
            std::abs(10 * std::log10(talkEnergy / voiceEnergy))};
}

int failures = 0;
void expect(bool passed, const char* description, double value, const char* unit) {
    std::printf("%s  %-48s %6.1f %s\n", passed ? "pass" : "FAIL", description, value, unit);
    if (!passed) ++failures;
}

void changingPlayback() {
    EchoCanceller filter;
    Spectrum spectrum;
    Gains unity;
    unity.fill(1.f);
    std::mt19937 random(504);
    std::normal_distribution<float> noise(0.f, .085f);
    using Block = std::array<float,hop>;
    std::array<Block,4> delay{};
    Block speaker{}, mic{}, cancelled{}, output{};
    double muted = 0, before = 0, after = 0, loss = 0;
    for (int b=0; b<800; ++b) {
        auto& played = delay[b%delay.size()];
        for (int i=0; i<hop; ++i) {
            speaker[i] = noise(random);
            mic[i] = played[i] * (b < 500 ? .58f : b < 600 ? .058f : b < 700 ? 0.f : .58f);
        }
        played = speaker;
        if (b == 705) {
            speaker[0] = std::numeric_limits<float>::quiet_NaN();
            mic[1] = std::numeric_limits<float>::infinity();
        }
        filter.process(mic.data(), speaker.data(), cancelled.data());
        spectrum.analyze(cancelled.data());
        spectrum.reconstruct(unity, 0.f, output.data(), &filter.suppression);
        for (int i=0; i<hop; ++i) {
            if (!std::isfinite(output[i]) || !std::isfinite(cancelled[i])) {
                expect(false, "echo output must stay finite", b, "hops");
                return;
            }
            if (b>=500 && b<550) before += mic[i]*mic[i];
            if (b>=501 && b<551) after += output[i]*output[i];
            if (b>=600 && b<700) muted = std::max(muted,double(std::abs(cancelled[i])));
            if (b>=601 && b<701) muted = std::max(muted,double(std::abs(output[i])));
            if (b>=401 && b<499) loss += output[i]*output[i];
        }
    }
    expect(loss<.01, "established echo path before level change", loss, "energy");
    expect(after < .5*before, "20 dB speaker drop: no amplified echo", 10*std::log10(before/(after+1.e-15)), "dB");
    expect(muted == 0, "muted mic with active speakers: exact silence", muted, "peak");
}


// Replay a non-integral 731 ms path, interrupt it, then switch to a fast
// device during playback. Check the actual reconstructed audio, including
// the previous microphone hop while the reference moves in the background.
void changingDelay() {
    EchoCanceller filter;
    Spectrum spectrum;
    Gains unity;
    unity.fill(1.f);
    using Block = std::array<float, hop>;
    Block speaker{}, mic{}, local{}, previousVoice{}, previousMic{}, cancelled{}, output{};
    std::vector<float> ring(100 * hop);
    int cursor = 0;
    std::mt19937 random(702);
    std::normal_distribution<float> noise(0.f, .085f);
    double micEnergy[2]{}, outputEnergy[2]{}, peak = 0, projected = 0, voiceEnergy = 0;
    for (int b = 0; b < 1300; ++b) {
        const int delay = b < 700 ? 73 * hop + 53 : 2 * hop + 91;
        for (int i = 0; i < hop; ++i) {
            speaker[i] = noise(random);
            local[i] = b >= 500 && b < 620 ? .3f * noise(random) : 0;
            ring[cursor] = speaker[i];
            mic[i] = local[i] + .62f * ring[(cursor + ring.size() - delay) % ring.size()];
            if (b >= 650 && b < 690) mic[i] = 0;
            cursor = (cursor + 1) % ring.size();
        }
        filter.process(mic.data(), speaker.data(), cancelled.data());
        spectrum.analyze(cancelled.data());
        spectrum.reconstruct(unity, 0.f, output.data(), &filter.suppression);
        for (int i = 0; i < hop; ++i) {
            if (!std::isfinite(output[i])) {
                expect(false, "finite audio during delay change", b, "hops");
                return;
            }
            if ((b >= 400 && b < 500) || b >= 1100) {
                const int path = b < 500 ? 0 : 1;
                micEnergy[path] += previousMic[i] * previousMic[i];
                outputEnergy[path] += output[i] * output[i];
            }
            if (b >= 651 && b < 691) peak = std::max(peak, double(std::abs(output[i])));
            projected += previousVoice[i] * output[i];
            voiceEnergy += previousVoice[i] * previousVoice[i];
        }
        previousVoice = local;
        previousMic = mic;
    }
    auto reduction = [&](int path) { return 10 * std::log10(micEnergy[path] / (outputEnergy[path] + 1.e-15)); };
    expect(reduction(0) > 18, "long playback delay", reduction(0), "dB");
    expect(reduction(1) > 18, "return to short playback delay", reduction(1), "dB");
    expect(peak == 0, "muted mic with delayed playback", peak, "peak");
    const double gain = 20 * std::log10(projected / voiceEnergy);
    expect(std::abs(gain) < 1.5, "local broadband signal keeps its timing", gain, "dB");
}
}

int main() {
    const Result clean = simulate(0.f);
    expect(clean.linear >= 20, "clean speaker: linear echo reduction", clean.linear, "dB");
    expect(clean.total >= 20, "clean speaker: total echo reduction", clean.total, "dB");
    expect(clean.nearLoss <= 1.5, "clean speaker: near voice change in double talk", clean.nearLoss, "dB");

    const Result clipped = simulate(1.f);
    expect(clipped.total >= 24, "clipping speaker: total echo reduction", clipped.total, "dB");
    expect(clipped.total > clipped.linear, "clipping speaker: residual stage gain", clipped.total - clipped.linear, "dB");
    expect(clipped.nearLoss <= 1.5, "clipping speaker: near voice change in double talk", clipped.nearLoss, "dB");

    // Without playback, the microphone passes through untouched.
    EchoCanceller canceller;
    Talker voice(4, 2.5);
    std::array<float, hop> microphone{}, silence{}, output{};
    double difference = 0;
    for (int block = 0; block < 200; ++block) {
        for (auto& sample : microphone) sample = voice.next();
        canceller.process(microphone.data(), silence.data(), output.data());
        for (int i = 0; i < hop; ++i) difference = std::max(difference, double(std::abs(output[i] - microphone[i])));
    }
    expect(difference == 0, "silent playback: largest sample change", difference, "");
    changingPlayback();
    changingDelay();
    return failures ? 1 : 0;
}
