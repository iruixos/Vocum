#pragma once
#include "spectrum.hpp"
#include <complex>
#include <vector>

namespace vocum {

// Removes desktop playback that the microphone picks up from the speakers.
// A partitioned frequency-domain adaptive filter models 250 ms of the
// speaker-to-microphone path in hop-sized blocks, then a residual suppressor
// supplies per-bin gains for the denoiser's next reconstruction. Construct,
// use, and destroy on the audio worker thread. Adds no delay.
class EchoCanceller {
public:
    EchoCanceller();
    ~EchoCanceller();
    EchoCanceller(const EchoCanceller&) = delete;
    EchoCanceller& operator=(const EchoCanceller&) = delete;
    // Each block holds one hop of 48 kHz mono samples, taken from the same graph cycles.
    void process(const float* microphone, const float* playback, float* output);
    // Gains for the Spectrum frame ending with the last output block.
    Gains suppression{};

private:
    using Bins = std::array<std::complex<float>, bins>;
    void transform(const float* input, Bins& spectrum);
    void synthesize(const Bins& spectrum, float* output);
    void estimate(const std::vector<Bins>& filter, float* echo);
    void adapt(const float* error);
    void suppress(const float* output, const float* echo, bool active);
    void clearFilters();

    std::vector<Bins> history, background, foreground;
    std::array<float, windowSize> signal{}, window{}, errorFrame{}, echoFrame{};
    std::array<float, hop> lastPlayback{};
    std::array<GstFFTF32Complex, bins> scratch{};
    Gains normalizer{}, echoTail{}, meanError{}, meanEcho{};
    GstFFTF32 *forward = nullptr, *inverse = nullptr;
    float backgroundError = 0, foregroundError = 0, outputLevel = 0, microphoneLevel = 0;
    float covariance = 0, variance = 0;
    int newest = 0, constrained = 0;
};
}
