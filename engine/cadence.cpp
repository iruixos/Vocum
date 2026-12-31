// GigaEdge framing adapted from Accordance rustyedge-ultra. See THIRD-PARTY.md.
#include "cadence.hpp"
#include "sample.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace vocum::cadence {
namespace {
template <size_t N>
float interpolate(const std::array<float, N>& curve, int index, int last) {
    int pos = index * (int(N) - 1);
    int k = pos / last;
    return curve[k] + (curve[std::min(k + 1, int(N - 1))] - curve[k]) * float(pos % last) / last;
}
} // namespace

template <int Step>
Filter<Step>::Filter(bool rumbleCut)
    : cut(rumbleCut), forward(gst_fft_f32_new(length, false)), inverse(gst_fft_f32_new(length, true)) {
    if (!forward || !inverse) {
        if (forward) gst_fft_f32_free(forward);
        if (inverse) gst_fft_f32_free(inverse);
        throw std::runtime_error("Could not initialize Cadence transforms.");
    }
    for (int i = 0; i < length; ++i) window[i] = float(.5 - .5 * std::cos(2 * std::numbers::pi * i / length));

    // Dual-window overlap-add. Taper the leading edge of the shorter
    // synthesis window and normalize the two contributions for unity dry gain.
    for (int i = 0; i < Step; ++i) {
        float a = window[start + i], b = window[start + i + Step];
        float fade = start ? float(.5 - .5 * std::cos(std::numbers::pi * i / Step)) : 1.f;
        float scale = 1.f / (length * (a * a * fade + b * b));
        weight[i] = a * fade * scale;
        nextWeight[i] = b * scale;
    }
}

template <int Step>
Filter<Step>::~Filter() {
    gst_fft_f32_free(forward);
    gst_fft_f32_free(inverse);
}

template <int Step>
void Filter<Step>::reset() {
    network.reset();
    first = true;
    history.fill(0.f);
    tail.fill(0.f);
}

template <int Step>
void Filter<Step>::process(const float* input, float* output, float strength, const Gains* temporal,
                           const Gains* echo) {
    std::copy(history.begin() + Step, history.end(), history.begin());
    for (int i = 0; i < Step; ++i) history[length - Step + i] = sanitize(input[i]);
    if (first)
        for (int i = 1; i < Step; ++i) history[length - Step - i] = history[length - Step + i];
    for (int i = 0; i < length; ++i) time[i] = history[i] * window[i];
    gst_fft_f32_fft(forward, time.data(), spectrum.data());
    const auto dry = spectrum;
    Mask mask;
    network.enhance(spectrum, mask);
    if (cut) {
        spectrum[0] = spectrum[1] = {};
        mask[0] = mask[1] = 0;
    }
    strength = std::clamp(strength, 0.f, 1.f);
    for (int k = 0; k < frequencies; ++k) {
        const float residual = echo ? interpolate(*echo, k, frequencies - 1) : 1.f;
        auto& [re, im] = spectrum[k];
        if (temporal) {
            // Bound the complex mask with independent evidence from Temporal.
            // Let uncertain bands follow quality48, limit leaked clicks where
            // Temporal rejects speech, and restore confident speech gently.
            const float t = std::clamp(interpolate(*temporal, k, frequencies - 1), 0.f, 1.f);
            const float ceiling = std::min(1.f, t * (2.f - t));
            // Keep the recovery threshold below the ceiling even after
            // rounding. Restore more of the dry signal at speech onsets.
            const float recovery = t * ceiling;
            if (mask[k] > ceiling) {
                const float scale = ceiling / mask[k];
                re *= scale;
                im *= scale;
            } else if (mask[k] < recovery) {
                const float mix = (recovery - mask[k]) / (1.f - mask[k]);
                re += mix * (dry[k].r - re);
                im += mix * (dry[k].i - im);
            }
        }
        re = residual * (strength * re + (1.f - strength) * dry[k].r);
        im = residual * (strength * im + (1.f - strength) * dry[k].i);
    }
    gst_fft_f32_inverse_fft(inverse, spectrum.data(), time.data());
    const bool silent = first || std::all_of(history.begin() + start, history.begin() + start + Step,
                                             [](float x) { return x == 0.f; });
    for (int i = 0; i < Step; ++i) {
        output[i] = silent ? 0.f : tail[i] + time[start + i] * weight[i];
        tail[i] = time[start + i + Step] * nextWeight[i];
    }
    first = false;
}

template class Filter<hop>;
#ifdef VOCUM_CADENCE_REFERENCE
template class Filter<length / 2>;
#endif
} // namespace vocum::cadence
