#pragma once
#include "geometry.hpp"
#include "temporal.hpp"
#include <array>
#ifdef VOCUM_TRAINING_FFTW
#include <fftw3.h>
#else
#include <gst/fft/gstfftf32.h>
#endif

namespace vocum {
using Gains = std::array<float, bins>;
using Features = std::array<std::array<float, features>, bins>;

// Read-only view of the denoiser's existing 20 ms window. Reconstruction
// emits the first half of this window. A view expires at the next analysis.
struct VoiceFrame {
    const std::array<float, windowSize>& samples;
    const Gains& power;
    const Gains& mask;
};

class Spectrum {
public:
    Spectrum();
    ~Spectrum();
    Spectrum(const Spectrum&) = delete;
    Spectrum& operator=(const Spectrum&) = delete;
    void analyze(const float* input, temporal::Input* recurrent = nullptr);
    void resetModelHistory();
    void reconstruct(const Gains& gains, float strength, float* output,
                     const Gains* echo = nullptr, bool recurrent = false);
    Features observations{};
    Gains power{};
    VoiceFrame view(const Gains& mask) const { return {frame, power, mask}; }

private:
    std::array<float, windowSize> frame{}, signal{}, window{};
#ifdef VOCUM_TRAINING_FFTW
    using ComplexBin = fftwf_complex;
    using Plan = fftwf_plan;
#else
    using ComplexBin = GstFFTF32Complex;
    using Plan = GstFFTF32*;
#endif
    std::array<ComplexBin, bins> coefficients{};
    std::array<float, hop> tail{};
    Plan forward = nullptr, inverse = nullptr;
    void extractTemporal(temporal::Input& features);
    std::array<float,bins> previousReal{}, previousImag{};
    temporal::Mask oldEnergy{}, oldLevel{};
    Gains average{}, runningMin{}, previousLog{}, lastMask{};
    std::array<Gains, 4> blockMin{};
    int counter = 0, oldest = 0;
    float slowMid = 0, slowHigh = 0;
    float release = .55f;
    float lastTotal = 0, lastHigh = 0, lastMid = 0, recentPitch = 0;
    bool started = false;
};
}
