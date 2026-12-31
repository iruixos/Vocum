#include "spectrum.hpp"
#include "sample.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace vocum {

namespace {
// The offline training build uses FFTW. The shipped engine uses GStreamer.
#ifdef VOCUM_TRAINING_FFTW
void freePlan(fftwf_plan plan) { if (plan) fftwf_destroy_plan(plan); }
#else
void freePlan(GstFFTF32 *plan) { if (plan) gst_fft_f32_free(plan); }
#endif
}

Spectrum::Spectrum() {
    for (int i = 0; i < windowSize; ++i)
        window[i] = std::sin(std::numbers::pi_v<float> * (i + .5f) / windowSize);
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

void Spectrum::resetStream() {
    frame.fill(0.f);
    tail.fill(0.f);
    previousReal.fill(0.f);
    previousImag.fill(0.f);
    oldEnergy.fill(0.f);
    oldLevel.fill(0.f);
    started = false;
}

// This path mirrors training/temporal/model.py. Analyze only the current
// window and retain one spectrum for phase and level differences.
void Spectrum::extractTemporal(temporal::Input& data) {
    for (int band=0, k=0; band<temporal::bands; ++band) {
        int count = band < 96 ? 1 : band < 128 ? 4 : 8;
        float energy = 0, dot = 0;
        for (int j=0; j<count; ++j, ++k) {
            const auto& [re, im] = coefficients[k];
            power[k] = re*re + im*im;
            energy += power[k];
            float correlation = re*previousReal[k] + im*previousImag[k];
            dot += (k%2 ? -correlation : correlation);
            previousReal[k] = re;
            previousImag[k] = im;
        }
        energy /= count;
        float level = std::log2(energy+1.e-9f);
        data[band] = (level+5.f)/9.f;
        data[band+160] = started ? std::clamp((level-oldLevel[band])*.125f,-2.f,2.f) : 0.f;
        data[band+320] = (dot/count)/std::sqrt(energy*oldEnergy[band]+1.e-12f);
        oldLevel[band] = level;
        oldEnergy[band] = energy;
    }
    // Time and edge energy in 1.25 ms slices reveal short mechanical impacts.
    for (int edge=0; edge<2; ++edge) {
        float sum = 1.e-9f;
        float* slices = data.data()+480+edge*16;
        for (int i=0; i<16; ++i) {
            float power = 0;
            for (int j=60*i; j<60*i+60; ++j) {
                float x = edge ? (j ? frame[j]-frame[j-1] : 0.f) : frame[j];
                power += x*x;
            }
            slices[i] = power;
            sum += power;
        }
        for (int i=0; i<16; ++i)
            slices[i] = .5f*std::log2(1.f+16.f*slices[i]/sum)-.5f;
    }
    started = true;
}

void Spectrum::analyze(const float* input, temporal::Input* recurrent) {
    std::copy(frame.begin()+hop, frame.end(), frame.begin());
    for (int i=0; i<hop; ++i) frame[hop+i] = sanitize(input[i]);
    for (int i=0; i<windowSize; ++i) signal[i] = frame[i]*window[i];
#ifdef VOCUM_TRAINING_FFTW
    fftwf_execute(forward);
#else
    gst_fft_f32_fft(forward, signal.data(), coefficients.data());
#endif
    if (recurrent) return extractTemporal(*recurrent);
    // Some analysis and echo tests need the spectrum without model features.
    for (int k = 0; k < bins; ++k) {
        const auto& [real, imag] = coefficients[k];
        power[k] = real * real + imag * imag;
    }
}

void Spectrum::reconstruct(const Gains& gains, float strength, float* output, const Gains* echo) {
    for (int k=0; k<bins; ++k) {
        const float mask = gains[k];
        float gain = 1.f + strength*(mask-1.f);
        if (echo) gain *= (*echo)[k];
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
    // A spectral mask can spread sound into a neighbouring muted hop.
    // Keep the next overlap tail intact and silence only the hop being emitted.
    if (std::all_of(frame.begin(), frame.begin()+hop, [](float x){ return x == 0; }))
        std::fill_n(output, hop, 0.f);
}
}
