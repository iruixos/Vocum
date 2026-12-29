#include "activity.hpp"

#include <algorithm>
#include <cmath>

namespace vocum {
namespace {
constexpr int edges[] = {0, 2, 4, 6, 9, 13, 18, 24, 32, 43, 56, 74, 100, 136, 186, 270, 480};
constexpr float epsilon = 1.e-12f;
}

Activity::Analysis Activity::analyze(VoiceFrame frame) {
    Analysis result{};
    auto& input = result.features;
    float total = epsilon, kept = 0, maskMean = 0, harmonic = 0, strongest = 0;
    float lowSpeech = 0, highSpeech = 0, middle = 0, treble = 0;
    float voiceBand = 0, squaredPower = 0;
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
                if (k >= 9 && k < 160) {
                    voiceBand += p;
                    squaredPower += p * p;
                }
            }
            energy += band;
            input[b] = band;
        }
        input[16 + pair] = speech / energy;
        total += energy;
        kept += speech;
        if (pair > 0) result.upperSpeechPower += speech;
        if (pair == 1) lowSpeech = speech; // 200–400 Hz
        if (pair >= 2) {
            highSpeech += speech;
            if (pair < 5) middle += energy; // 450–2750 Hz
            else treble += energy;          // 2800 Hz and up
        }
    }
    // Estimated speech from 200 Hz up. The one-sided transform and
    // sine window each contribute a factor of 1/2 to the power.
    result.upperSpeechPower /= hop * hop;
    // A single deep gust can arrive without warning. Broaden the check
    // only when the preceding windows also show sustained low pressure.
    // Features 0 and 27 store log2(band / total) and log2(total), so
    // their sum tracks the 0/50 Hz band's log power without a new filter.
    const float bass = input[0] + input[1]; // below 200 Hz
    const bool gust = input[0] > .90f * total && bass > .99f * total;
    // Require energy in both low bands (over 1/4 and 1/256 of power)
    // and about -57 dBFS in the first. A single deep tone followed
    // by the first harmonics of a low voice is a different case.
    const bool wind = initialized && average[0] > -2.f && average[1] > -8.f &&
                      average[0] + average[27] > std::log2(2.e-6f * hop * hop);
    // A short breath can have a confident mask across many high bins.
    // Measure concentration from 450 Hz to 8 kHz before masking. Power
    // spread evenly across 40 bins gives a ratio of 1/40. Narrow peaks
    // in an initial consonant can still start a word.
    constexpr float audible = 2.5e-6f * hop * hop; // about -56 dBFS
    const bool diffuse = squaredPower < .025f * voiceBand * voiceBand;
    result.diffuseHiss = diffuse && treble > 1.5f * middle && (wind || treble > audible);
    result.speechInWind = wind && !diffuse && highSpeech >= audible;
    // Extra support for a quiet onset requires retained energy on both
    // sides of 450 Hz and distinct peaks. A high whistle alone cannot qualify.
    result.focusedSpeech = result.speechInWind && lowSpeech >= audible && middle > treble &&
                           squaredPower >= .10f * voiceBand * voiceBand;
    // Keep a quiet voice with distinct upper harmonics eligible to open.
    const bool mixed = wind && input[0] > .10f * total && bass > .80f * total &&
                       highSpeech < .05f * total && !result.speechInWind;
    result.rumbleOnly = gust || mixed;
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
    input[39] = 0.f; // Reserved model flag in the trained classifier.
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
