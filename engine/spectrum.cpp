#include "spectrum.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace vocum {

namespace {
// Keep the original FFT implementation available to reproduce the trained weights.
#ifdef VOCUM_TRAINING_FFTW
void freePlan(fftwf_plan plan) { if (plan) fftwf_destroy_plan(plan); }
#else
void freePlan(GstFFTF32 *plan) { if (plan) gst_fft_f32_free(plan); }
#endif
}

Spectrum::Spectrum() {
    for (int i = 0; i < windowSize; ++i)
        window[i] = std::sin(std::numbers::pi_v<float> * (i + .5f) / windowSize);
    lastMask.fill(1.f);
    runningMin.fill(std::numeric_limits<float>::max());
#ifdef VOCUM_TRAINING_FFTW
    forward = fftwf_plan_dft_r2c_1d(windowSize, signal.data(), coefficients.data(), FFTW_ESTIMATE);
    inverse = fftwf_plan_dft_c2r_1d(windowSize, coefficients.data(), signal.data(), FFTW_ESTIMATE);
#else
    forward = gst_fft_f32_new(windowSize, false);
    inverse = gst_fft_f32_new(windowSize, true);
#endif
    if (!forward || !inverse) {
        freePlan(forward);
        freePlan(inverse);
        throw std::runtime_error("Could not initialize the audio transforms.");
    }
}
Spectrum::~Spectrum() {
    freePlan(forward);
    freePlan(inverse);
}

struct Pitch { float period, confidence; };

static Pitch estimatePitch(const std::array<float, windowSize>& frame) {
    // Box-filter before decimation to keep treble out of the pitch detector.
    constexpr int decimation = 6;
    constexpr int size = windowSize / decimation;
    std::array<float, size> x{};
    for (int i = 0; i < windowSize; ++i) x[i / decimation] += frame[i];
    Pitch best{80, 0};
    for (int lag = 18; lag <= 110; ++lag) {
        float cross = 0, a = 1e-7f, b = 1e-7f;
        for (int i = lag; i < size; ++i) {
            cross += x[i] * x[i-lag];
            a += x[i] * x[i];
            b += x[i-lag] * x[i-lag];
        }
        float score = cross / std::sqrt(a*b) - .0012f * lag;
        if (score > best.confidence) best = {float(lag), score};
    }
    return best;
}

void Spectrum::analyze(const float* input) {
    std::copy(frame.begin()+hop, frame.end(), frame.begin());
    for (int i=0; i<hop; ++i) frame[hop+i] = std::isfinite(input[i]) ? std::clamp(input[i], -2.f, 2.f) : 0.f;
    for (int i=0; i<windowSize; ++i) signal[i] = frame[i]*window[i];
#ifdef VOCUM_TRAINING_FFTW
    fftwf_execute(forward);
#else
    gst_fft_f32_fft(forward, signal.data(), coefficients.data());
#endif
    const Pitch pitch = estimatePitch(frame);
    Gains level{}, snr{}, meanSnr{};
    float voiceSnr = 0, total = 1e-8f, bass = 1e-8f;
    // Track local power minima across 4 x 200 ms windows. The MLP sees
    // both this noise estimate and the unnormalized observation.
    for (int k=0; k<bins; ++k) {
        const auto &[real, imaginary] = coefficients[k];
        power[k] = real*real + imaginary*imaginary;
        average[k] = started ? .80f*average[k] + .20f*power[k] : power[k];
        if (!started) for (auto& block : blockMin) block[k] = power[k];
        runningMin[k] = std::min(runningMin[k], average[k]);
        float floor = runningMin[k];
        for (const auto& block : blockMin) floor = std::min(floor, block[k]);
        // Cap the dynamic range after silence to avoid an indefinite zero estimate.
        floor = std::max(floor, .00015f*average[k]);
        const float logFloor = std::log2(floor + 1e-8f);
        level[k] = std::log2(power[k]+1e-8f);
        snr[k] = level[k] - logFloor;
        meanSnr[k] = std::log2(average[k]+1e-8f) - logFloor;
        if (k >= 4 && k<=80) voiceSnr += std::min(8.f, meanSnr[k])/77.f;
        total += power[k];
        if (k<=28) bass += power[k];
    }
    const float harmonicSpacing = (windowSize/6.f) / pitch.period;
    for (int k=0; k<bins; ++k) {
        auto idx = [k](int d) { return std::clamp(k+d, 0, bins-1); };
        float nearLevel = (level[idx(-1)]+level[idx(1)])*.5f;
        float wideLevel = (level[idx(-4)]+level[idx(4)]+level[idx(-8)]+level[idx(8)])*.25f;
        int step = std::lround(harmonicSpacing);
        float position = k/harmonicSpacing;
        observations[k] = {
            std::log2(1.f+k)/8.f, level[k]/12.f, snr[k]/6.f, meanSnr[k]/6.f,
            (level[k]-nearLevel)/6.f, (level[k]-wideLevel)/6.f,
            (snr[idx(-1)]+snr[idx(1)])/12.f, (snr[idx(-3)]+snr[idx(3)])/12.f,
            (level[k]-previousLog[k])/6.f, voiceSnr/6.f, std::log2(bass/total)/6.f,
            pitch.confidence, std::abs(position-std::round(position))*2.f,
            (snr[idx(-step)]+snr[idx(step)])/12.f, std::log2(total)/12.f,
            std::log2(average[k]+1e-8f)/12.f
        };
    }
    previousLog = level;
    if (++counter == 20) {
        blockMin[oldest] = runningMin;
        oldest = (oldest+1) % int(blockMin.size());
        runningMin.fill(std::numeric_limits<float>::max());
        counter = 0;
    }
    started = true;
}

void Spectrum::reconstruct(const Gains& gains, float strength, float* output) {
    for (int k=0; k<bins; ++k) {
        // Smooth isolated bins and give voiced decays a short release.
        float mask = .75f*gains[k] + .125f*(gains[std::max(0,k-1)] + gains[std::min(bins-1,k+1)]);
        lastMask[k] = std::max(.55f*lastMask[k], std::clamp(mask, .025f, 1.f));
        float gain = 1.f + strength*(lastMask[k]-1.f);
        auto &[real, imaginary] = coefficients[k];
        real *= gain;
        imaginary *= gain;
    }
#ifdef VOCUM_TRAINING_FFTW
    fftwf_execute(inverse);
#else
    gst_fft_f32_inverse_fft(inverse, coefficients.data(), signal.data());
#endif
    for (int i=0; i<hop; ++i) {
        output[i] = signal[i]*window[i]/windowSize + tail[i];
        tail[i] = signal[i+hop]*window[i+hop]/windowSize;
    }
}
}
