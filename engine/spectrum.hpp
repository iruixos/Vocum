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

class Spectrum {
public:
    Spectrum();
    ~Spectrum();
    Spectrum(const Spectrum&) = delete;
    Spectrum& operator=(const Spectrum&) = delete;
    void analyze(const float* input, temporal::Input* recurrent = nullptr);
    void reconstruct(const Gains& gains, float strength, float* output,
                     const Gains* echo = nullptr, bool recurrent = false);
    Features observations{};
    Gains power{};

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
