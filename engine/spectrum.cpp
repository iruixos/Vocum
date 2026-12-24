#include "spectrum.hpp"
#include "sample.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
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

void Spectrum::resetModelHistory() {
    // Keep the previous hop and overlap-add tail. The new mask fades in
    // through the same analysis window, without a gap in the stream.
    started = false;
    previousReal.fill(0);
    previousImag.fill(0);
    oldEnergy.fill(0);
    previousLog.fill(0);
    recentPitch = 0;
    lastMask.fill(1.f);
    runningMin.fill(std::numeric_limits<float>::max());
    counter = oldest = 0;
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
    const Pitch pitch = estimatePitch(frame);
    Gains level{}, snr{}, meanSnr{}, logAverage{};
    float voiceSnr = 0, total = 1e-8f, bass = 1e-8f;
    // Track local power minima across 4 x 200 ms windows. The MLP sees
    // both this noise estimate and the unnormalized observation.
    for (int k=0; k<bins; ++k) {
        const auto &[real, imaginary] = coefficients[k];
        power[k] = real*real + imaginary*imaginary;
        average[k] = started ? .80f*average[k] + .20f*power[k] : power[k];
        // After a long mute the decay can stick on subnormal floats.
        // This cutoff is over twenty orders below the feature noise floor.
        if (average[k] < 1.e-30f) average[k] = 0.f;
        if (!started) for (auto& block : blockMin) block[k] = power[k];
        runningMin[k] = std::min(runningMin[k], average[k]);
        float floor = runningMin[k];
        for (const auto& block : blockMin) floor = std::min(floor, block[k]);
        // Cap the dynamic range after silence to avoid an indefinite zero estimate.
        floor = std::max(floor, .00015f*average[k]);
        const float logFloor = std::log2(floor + 1e-8f);
        level[k] = std::log2(power[k]+1e-8f);
        snr[k] = level[k] - logFloor;
        logAverage[k] = std::log2(average[k]+1e-8f);
        meanSnr[k] = logAverage[k] - logFloor;
        if (k >= 4 && k<=80) voiceSnr += std::min(8.f, meanSnr[k])/77.f;
        total += power[k];
        if (k<=28) bass += power[k];
    }
    // A clack concentrates energy into a few milliseconds. Measure both
    // waveform and high-frequency attacks on the existing 20 ms window.
    float peak = 0, energy = 0, edgePeak = 0, edgeEnergy = 0;
    for (int i=0; i<windowSize; i+=48) {
        float local = 0, edge = 0;
        for (int j=i; j<i+48; ++j) {
            float delta = j ? frame[j]-frame[j-1] : 0;
            local += frame[j]*frame[j];
            edge += delta*delta;
        }
        energy += local;
        edgeEnergy += edge;
        peak = std::max(peak,local);
        edgePeak = std::max(edgePeak,edge);
    }
    // A moving motor produces sustained, relatively stationary bands even
    // as its individual harmonics drift across adjacent bins.
    float mid = 1e-8f, high = 1e-8f, midLog = 0, highLog = 0, rise = 0;
    for (int k=4; k<160; ++k) {
        if (k<64) {
            mid += power[k];
            midLog += level[k];
        } else {
            high += power[k];
            highLog += level[k];
        }
        rise += std::clamp(level[k]-previousLog[k],-8.f,8.f);
    }
    const float logTotal = std::log2(total);
    const float logHigh = std::log2(high);
    const float logMid = std::log2(mid);
    const float midJump = started ? logMid-std::log2(slowMid) : 0;
    const float highJump = started ? logHigh-std::log2(slowHigh) : 0;
    slowMid = started ? .94f*slowMid+.06f*mid : mid;
    slowHigh = started ? .94f*slowHigh+.06f*high : high;
    const float totalDelta = started ? logTotal-lastTotal : 0;
    const float transient = std::log2(1+19*peak/(energy+1e-8f));
    const float sharp = std::log2(1+19*edgePeak/(edgeEnergy+1e-8f));
    const float midFlatness = (logMid-std::log2(60.f)-midLog/60)/6;
    const float highFlatness = (logHigh-std::log2(96.f)-highLog/96)/6;
    const float highDelta = started ? logHigh-lastHigh : 0;
    const float lowDelta = started ? logMid-lastMid : 0;
    const float pitchHistory = recentPitch;
    recentPitch = .87f*recentPitch+.13f*pitch.confidence;
    if (recentPitch < 1.e-30f) recentPitch = 0.f;
    // Let a sharp onset shed the preceding vowel's gain. Speech tails
    // and gradual changes keep the normal release, without lookahead.
    const float onset = std::clamp((highDelta-1.f)*.28f,0.f,1.f);
    const float impact = std::clamp((sharp-2.f)*.7f,0.f,1.f);
    release = .55f - .47f*onset*impact;
    lastTotal = logTotal;
    lastHigh = logHigh;
    lastMid = logMid;
    const float harmonicSpacing = (windowSize/6.f) / pitch.period;
    const int step = std::lround(harmonicSpacing);
    const float bassFraction = std::log2(bass/total)/6.f;
    // Fixed coordinates of Classic's input bins are shared by every hop.
    static const Gains frequency = [] {
        Gains values;
        for (int k = 0; k < bins; ++k) values[k] = std::log2(1.f+k)/8.f;
        return values;
    }();
    for (int k=0; k<bins; ++k) {
        auto idx = [k](int d) { return std::clamp(k+d, 0, bins-1); };
        float nearLevel = (level[idx(-1)]+level[idx(1)])*.5f;
        float wideLevel = (level[idx(-4)]+level[idx(4)]+level[idx(-8)]+level[idx(8)])*.25f;
        float position = k/harmonicSpacing;
        float context = 0, history = 0;
        for (int d=-3;d<=3;d++) {
            context += power[idx(d)];
            history += average[idx(d)];
        }
        observations[k] = {
            frequency[k], level[k]/12.f, snr[k]/6.f, meanSnr[k]/6.f,
            (level[k]-nearLevel)/6.f, (level[k]-wideLevel)/6.f,
            (snr[idx(-1)]+snr[idx(1)])/12.f, (snr[idx(-3)]+snr[idx(3)])/12.f,
            (level[k]-previousLog[k])/6.f, voiceSnr/6.f, bassFraction,
            pitch.confidence, std::abs(position-std::round(position))*2.f,
            (snr[idx(-step)]+snr[idx(step)])/12.f, logTotal/12.f,
            logAverage[k]/12.f,
            transient/4.f, sharp/4.f, midFlatness, highFlatness,
            (logMid-logTotal)/8.f, (logHigh-logTotal)/8.f, totalDelta/8.f,
            lowDelta/8.f, highDelta/8.f, rise/(156*5.f), pitchHistory,
            (average[k] - power[k])/(average[k] + power[k] + 1e-8f),
            std::clamp(midJump/8.f,-2.f,2.f), std::clamp(highJump/8.f,-2.f,2.f),
            (context-history)/(context+history+1e-8f),
            (level[k]-std::log2(context/7+1e-8f))/6.f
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

void Spectrum::reconstruct(const Gains& gains, float strength, float* output,
                           const Gains* echo, bool recurrent) {
    for (int k=0; k<bins; ++k) {
        float mask = gains[k];
        if (!recurrent) {
            // The classic filter smooths isolated bins. Temporal learns its own release.
            mask = .75f*gains[k] + .125f*(gains[std::max(0,k-1)] + gains[std::min(bins-1,k+1)]);
            mask = lastMask[k] = std::max(release*lastMask[k], std::clamp(mask, .025f, 1.f));
        }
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
    // Either spectral mask can spread sound into a neighbouring muted hop.
    // Keep the next overlap tail intact and silence only the hop being emitted.
    if (std::all_of(frame.begin(), frame.begin()+hop, [](float x){ return x == 0; }))
        std::fill_n(output, hop, 0.f);
}
}
