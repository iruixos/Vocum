#pragma once
#include <array>
#ifdef VOCUM_TRAINING_FFTW
#include <fftw3.h>
#else
#include <gst/fft/gstfftf32.h>
#endif

namespace vocum {
constexpr int hop = 480;
constexpr int windowSize = hop * 2;
constexpr int bins = hop + 1;
constexpr int features = 16;
using Gains = std::array<float, bins>;
using Features = std::array<std::array<float, features>, bins>;

class Spectrum {
public:
    Spectrum();
    ~Spectrum();
    Spectrum(const Spectrum&) = delete;
    Spectrum& operator=(const Spectrum&) = delete;
    void analyze(const float* input);
    void reconstruct(const Gains& gains, float strength, float* output);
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
    Gains average{}, runningMin{}, previousLog{}, lastMask{};
    std::array<Gains, 4> blockMin{};
    int counter = 0, oldest = 0;
    bool started = false;
};
}
