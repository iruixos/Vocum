// Checks the echo canceller against a simulated room, without a GPU or audio session.
// Build and run with: make test
#include "engine/echo.hpp"

#include <cmath>
#include <cstddef>
#include <cstdio>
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
}

int main() {
    const Result clean = simulate(0.f);
    expect(clean.linear >= 20, "clean speaker: linear echo reduction", clean.linear, "dB");
    expect(clean.total >= 20, "clean speaker: total echo reduction", clean.total, "dB");
    expect(clean.nearLoss <= 1.5, "clean speaker: near voice change in double talk", clean.nearLoss, "dB");

    const Result clipped = simulate(1.f);
    expect(clipped.total >= 10, "clipping speaker: total echo reduction", clipped.total, "dB");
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
    return failures ? 1 : 0;
}
