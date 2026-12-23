#include "echo.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace vocum {

namespace {
constexpr int partitions = 25;          // 25 hops cover 250 ms of speaker latency and room echo.
constexpr float step = .7f;             // The background filter may diverge; the foreground keeps the last good copy.
constexpr float regularization = windowSize * partitions * 1e-6f;
constexpr float silentPlayback = hop * 1e-8f;
constexpr float quietMicrophone = hop * 1e-5f;  // About -50 dBFS.

float sanitize(float sample) { return std::isfinite(sample) ? std::clamp(sample, -2.f, 2.f) : 0.f; }
}

EchoCanceller::EchoCanceller()
    : history(partitions), background(partitions), foreground(partitions) {
    for (int i = 0; i < windowSize; ++i)
        window[i] = std::sin(std::numbers::pi_v<float> * (i + .5f) / windowSize);
    suppression.fill(1.f);
    forward = gst_fft_f32_new(windowSize, false);
    inverse = gst_fft_f32_new(windowSize, true);
    if (!forward || !inverse) {
        if (forward) gst_fft_f32_free(forward);
        if (inverse) gst_fft_f32_free(inverse);
        throw std::runtime_error("Could not initialize the echo canceller transforms.");
    }
}
EchoCanceller::~EchoCanceller() {
    gst_fft_f32_free(forward);
    gst_fft_f32_free(inverse);
}

void EchoCanceller::transform(const float* input, Bins& spectrum) {
    gst_fft_f32_fft(forward, input, scratch.data());
    for (int k=0; k<bins; ++k) spectrum[k] = {scratch[k].r, scratch[k].i};
}

void EchoCanceller::synthesize(const Bins& spectrum, float* output) {
    for (int k=0; k<bins; ++k) scratch[k] = {spectrum[k].real(), spectrum[k].imag()};
    gst_fft_f32_inverse_fft(inverse, scratch.data(), output);
    for (int i=0; i<windowSize; ++i) output[i] /= windowSize;
}

void EchoCanceller::clearFilters() {
    for (auto* filter : {&background, &foreground})
        for (auto& partition : *filter) partition.fill({});
    backgroundError = foregroundError = outputLevel = microphoneLevel = 0;
}

// Overlap-save: the second half of each circular product is a linear convolution.
void EchoCanceller::estimate(const std::vector<Bins>& filter, float* echo) {
    Bins sum{};
    for (int p=0; p<partitions; ++p) {
        const auto& playback = history[(newest + partitions - p) % partitions];
        for (int k=0; k<bins; ++k) sum[k] += filter[p][k] * playback[k];
    }
    synthesize(sum, signal.data());
    std::copy_n(signal.begin() + hop, hop, echo);
}

void EchoCanceller::adapt(const float* error) {
    std::fill_n(signal.begin(), hop, 0.f);
    std::copy_n(error, hop, signal.begin() + hop);
    Bins gradient;
    transform(signal.data(), gradient);
    // Normalize each bin by the playback power across the whole modelled path.
    for (int k=0; k<bins; ++k) {
        float power = 0;
        for (const auto& block : history) power += std::norm(block[k]);
        normalizer[k] = .7f*normalizer[k] + .3f*power;
        gradient[k] *= step / (normalizer[k] + regularization);
    }
    for (int p=0; p<partitions; ++p) {
        const auto& playback = history[(newest + partitions - p) % partitions];
        for (int k=0; k<bins; ++k) background[p][k] += std::conj(playback[k]) * gradient[k];
    }
    // Trim one partition per hop back to a causal, hop-length response.
    synthesize(background[constrained], signal.data());
    std::fill(signal.begin() + hop, signal.end(), 0.f);
    transform(signal.data(), background[constrained]);
    constrained = (constrained + 1) % partitions;
}

void EchoCanceller::process(const float* microphone, const float* playback, float* output) {
    newest = (newest + 1) % partitions;
    std::copy(lastPlayback.begin(), lastPlayback.end(), signal.begin());
    float playbackEnergy = 0, microphoneEnergy = 0;
    for (int i=0; i<hop; ++i) {
        lastPlayback[i] = signal[hop+i] = sanitize(playback[i]);
        playbackEnergy += lastPlayback[i] * lastPlayback[i];
    }
    transform(signal.data(), history[newest]);

    std::array<float, hop> trial{}, echo{}, residual{};
    estimate(background, trial.data());
    estimate(foreground, echo.data());
    float trialEnergy = 0, outputEnergy = 0;
    for (int i=0; i<hop; ++i) {
        const float sample = sanitize(microphone[i]);
        microphoneEnergy += sample * sample;
        residual[i] = sample - trial[i];
        output[i] = sample - echo[i];
        trialEnergy += residual[i] * residual[i];
        outputEnergy += output[i] * output[i];
    }
    const bool active = playbackEnergy > silentPlayback;
    if (active) {
        // Near-end speech can pull the adapting filter away from the echo path.
        // Promote it only after it clearly beats the foreground, and roll it back if it diverges.
        backgroundError = .7f*backgroundError + .3f*trialEnergy;
        foregroundError = .7f*foregroundError + .3f*outputEnergy;
        adapt(residual.data());
        if (backgroundError < .7f*foregroundError) {
            foreground = background;
            foregroundError = backgroundError;
        } else if (backgroundError > 4.f*foregroundError + silentPlayback) {
            background = foreground;
            backgroundError = foregroundError;
        }
    }
    // Cancellation never adds energy. Start over if the model has stopped matching the room.
    // Average over several hops: the microphone is briefly near silent before each echo arrives.
    outputLevel = .8f*outputLevel + .2f*outputEnergy;
    microphoneLevel = .8f*microphoneLevel + .2f*microphoneEnergy;
    if (outputLevel > 4.f*microphoneLevel + quietMicrophone) {
        clearFilters();
        for (int i=0; i<hop; ++i) output[i] = sanitize(microphone[i]);
        echo.fill(0.f);
    }
    suppress(output, echo.data(), active);
}

void EchoCanceller::suppress(const float* output, const float* echo, bool active) {
    std::copy(errorFrame.begin() + hop, errorFrame.end(), errorFrame.begin());
    std::copy(echoFrame.begin() + hop, echoFrame.end(), echoFrame.begin());
    std::copy_n(output, hop, errorFrame.begin() + hop);
    std::copy_n(echo, hop, echoFrame.begin() + hop);
    Bins errorBins, echoBins;
    for (int i=0; i<windowSize; ++i) signal[i] = errorFrame[i]*window[i];
    transform(signal.data(), errorBins);
    for (int i=0; i<windowSize; ++i) signal[i] = echoFrame[i]*window[i];
    transform(signal.data(), echoBins);

    // Estimate how much of the modelled echo survives the linear filter from the
    // covariance of residual and echo power. Near-end speech is uncorrelated with it.
    Gains errorPower{};
    float frameCovariance = 0, frameVariance = 0;
    for (int k=0; k<bins; ++k) {
        errorPower[k] = std::norm(errorBins[k]);
        const float echoPower = std::norm(echoBins[k]);
        meanError[k] = .95f*meanError[k] + .05f*errorPower[k];
        meanEcho[k] = .95f*meanEcho[k] + .05f*echoPower;
        frameCovariance += (errorPower[k]-meanError[k]) * (echoPower-meanEcho[k]);
        frameVariance += (echoPower-meanEcho[k]) * (echoPower-meanEcho[k]);
        // Room reverberation outlasts each block of the estimate.
        echoTail[k] = std::max(echoPower, .6f*echoTail[k]);
    }
    if (active) {
        covariance = .95f*covariance + .05f*frameCovariance;
        variance = .95f*variance + .05f*frameVariance;
    }
    const float leak = variance > 1e-12f ? std::clamp(covariance/variance, 0.f, .5f) : 0.f;
    Gains raw{};
    for (int k=0; k<bins; ++k)
        raw[k] = std::clamp(1.f - 2.f*leak*echoTail[k]/(errorPower[k] + 1e-9f), .08f, 1.f);
    for (int k=0; k<bins; ++k)
        suppression[k] = .75f*raw[k] + .125f*(raw[std::max(0,k-1)] + raw[std::min(bins-1,k+1)]);
}
}
