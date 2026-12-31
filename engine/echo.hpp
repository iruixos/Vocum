#pragma once
#include "spectrum.hpp"
#include "echo_evidence.hpp"
#include <complex>
#include <memory>
#include <vector>

namespace vocum {

// Removes desktop playback that the microphone picks up from the speakers.
// Locate playback in the last second, then model 250 ms of the room
// response using a partitioned adaptive filter. A residual suppressor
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
    float dominance() const { return dominanceScore; }
    const EchoEvidence::Input& observation() const { return evidence; }
    // Gains for the Spectrum frame ending with the last output block.
    Gains suppression{};

private:
    struct Reference;
    std::unique_ptr<Reference> reference;
    using Bins = std::array<std::complex<float>, bins>;
    void transform(const float* input, Bins& spectrum);
    void synthesize(const Bins& spectrum, float* output);
    void estimate(const std::vector<Bins>& filter, float* echo);
    void adapt(const float* error, float rate);
    void suppress(const float* output, const float* echo, bool active);
    void clearFilters();
    void track(const float* mic, const float* playback);
    void trackDistortion(int match, float microphonePower);
    static constexpr int partitions = 25, stride = hop / 6, span = 3 * stride;
    std::array<float, span + partitions * stride> far{}, playbackLevel{};
    std::array<float, span> near{};
    std::array<float, partitions> focus{};
    std::array<float, 9> curveEvidence{};
    float compression = 0, nearSpeech = 0;
    int delay = -1, candidate = -1, scans = 0;
    float oldNear = 0, oldFar = 0, lastCoherence = 0, pendingScale = 0;
    bool reliable = false;
    float direct = 0, residualScale = 0, trust = 0, echoGuard = 1, dominanceScore = 0;
    EchoEvidence guard;
    EchoEvidence::Input evidence{};

    std::vector<Bins> history, background, foreground;
    std::array<float, windowSize> signal{}, window{}, errorFrame{}, echoFrame{};
    std::array<float, hop> lastPlayback{};
    std::array<GstFFTF32Complex, bins> scratch{};
    Gains normalizer{}, echoTail{}, meanError{}, meanEcho{};
    GstFFTF32 *forward = nullptr, *inverse = nullptr;
    float backgroundError = 0, foregroundError = 0;
    float covariance = 0, variance = 0, coherence = 0;
    int playbackTail = 0, historyTail = 0;
    int newest = 0, constrained = 0;
};
}
