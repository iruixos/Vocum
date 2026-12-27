#include "activity.hpp"

#include <algorithm>
#include <cmath>

namespace vocum {
namespace {
constexpr int edges[] = {0, 2, 4, 6, 9, 13, 18, 24, 32, 43, 56, 74, 100, 136, 186, 270, 480};
constexpr float epsilon = 1.e-12f;
}

Activity::Analysis Activity::analyze(VoiceFrame frame, bool classic) {
    Analysis result{};
    auto& input = result.features;
    float total = epsilon, kept = 0, maskMean = 0, harmonic = 0, strongest = 0;
    // Relative band energy plus the *unblended* denoiser's estimate in
    // eight wider bands. Moving the suppression slider cannot train the
    // detector to mistake a key strike for a louder voice.
    for (int pair = 0; pair < 8; ++pair) {
        float energy = epsilon, speech = 0;
        for (int b = 2 * pair; b < 2 * pair + 2; ++b) {
            float band = 0;
            for (int k = edges[b]; k < edges[b + 1]; ++k) {
                const float p = frame.power[k], m = frame.mask[k];
                band += p;
                speech += p * m * m;
                maskMean += m;
                if (k >= 2 && k <= 80) {
                    harmonic += p;
                    strongest = std::max(strongest, p);
                }
            }
            energy += band;
            input[b] = band;
        }
        input[16 + pair] = speech / energy;
        total += energy;
        kept += speech;
        if (pair > 0) result.upperSpeechPower += speech;
    }
    // Estimated speech from 200 Hz up. The one-sided transform and
    // sine window each contribute a factor of 1/2 to the power.
    result.upperSpeechPower /= hop * hop;
    // Check the existing linear powers before logging the model features.
    // At 50 Hz per bin, require both dominance at DC/50 Hz and very
    // little energy from 200 Hz up. Leave room for low voices with harmonics.
    result.rumbleOnly = input[0] > .90f * total && input[0] + input[1] > .99f * total;
    for (int b = 0; b < 16; ++b)
        input[b] = std::log2(input[b] / total + 1.e-7f);
    input[24] = kept / total;
    input[25] = maskMean / 480;
    input[26] = strongest / (harmonic + epsilon);
    input[27] = std::log2(total);
    // Millisecond impacts, waveform periodicity and onset position. The
    // pending output is the first 10 ms of this already available frame.
    std::array<float, windowSize / 6> low{};
    float peak = 0, maxEnergy = 0, maxEdge = 0, energy = epsilon, edge = epsilon;
    for (int ms = 0; ms < 20; ++ms) {
        float local = 0, delta = 0;
        for (int i = ms * 48; i < (ms + 1) * 48; ++i) {
            const float x = frame.samples[i];
            const float dx = i ? x - frame.samples[i - 1] : 0;
            local += x * x;
            delta += dx * dx;
            peak = std::max(peak, x * x);
            low[i / 6] += x;
        }
        input[28 + ms / 5] += local;
        maxEnergy = std::max(local, maxEnergy);
        maxEdge = std::max(delta, maxEdge);
        energy += local;
        edge += delta;
    }
    for (int i = 28; i < 32; ++i)
        input[i] /= energy;
    input[32] = maxEnergy / energy;
    input[33] = maxEdge / edge;
    input[34] = std::log2(1 + windowSize * peak / energy);
    input[35] = std::log2(edge / energy);
    for (int lag = 18; lag <= 106; ++lag) {
        float product = 0, a = epsilon, b = epsilon;
        for (int i = lag; i < int(low.size()); ++i) {
            product += low[i] * low[i - lag];
            a += low[i] * low[i];
            b += low[i - lag] * low[i - lag];
        }
        const float corr = product / std::sqrt(a * b);
        if (corr > input[36]) {
            input[36] = corr;
            input[37] = float(lag) / 106;
        }
    }
    input[38] = std::log2(energy);
    input[39] = classic ? 1.f : 0.f;
    // An exact mute has no spectral distribution. Keep its arbitrary log
    // values out of the next onset's running history.
    if (energy < 1.e-10f) {
        initialized = false;
        return result;
    }
    for (int j = 0; j < width; ++j) {
        input[width + j] = initialized ? average[j] : input[j];
        average[j] = .82f * input[width + j] + .18f * input[j];
    }
    initialized = true;
    return result;
}
}
