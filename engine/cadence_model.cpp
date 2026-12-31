// C++ adaptation of Accordance rustyedge-ultra (MIT, © 2026 Zazen9).
// GigaEdge Enhance quality48 parameters (MIT, © 2026 Giga).
// See THIRD-PARTY.md and CADENCE.md for the complete notices and source revisions.
#include "cadence_model.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <numeric>
#include <type_traits>

namespace vocum::cadence {
namespace {
// The pinned safetensors payload is already a contiguous little-endian
// array of F32 tensors in name order. Singleton convolution axes have size
// one. Keep this layout in sync with the header checked in tests/test_beta.py.
template <int Out, int In>
struct Dense {
    float bias[Out], weight[Out][In];
};
template <int Taps>
struct Block {
    static constexpr int taps = Taps;
    float slope1[320], slope2[320], depth1[320][Taps], depth2[320];
    Dense<320, 320> first, second;
};
template <int In>
struct Recurrent {
    float recurrent[768][256], recurrentBias[768], input[768][In], inputBias[768];
};
struct Weights {
    Block<1> b0;
    Block<3> b1;
    Block<1> b2;
    Block<3> b3;
    Block<1> b4;
    Dense<2 * frequencies, bands> final;
    float scale1[bands], scale2[bands];
    Dense<bands, bands> point1, point2;
    Dense<320, 64> fullModulation;
    Dense<bands, 256> project;
    struct Norm {
        float bias[bands], gain[bands];
    } first, second;
    float offset[bands], gain[bands];
    Recurrent<160> gru1;
    Recurrent<256> gru2;
    float mel[frequencies][bands];
    Dense<2, 32> bandModulation;
    float fullFrequency[48];
    Dense<64, 96> full1;
    Dense<64, 64> full2;
    float bandFrequency[32];
    Dense<32, 64> band1;
    Dense<32, 32> band2;
};
static_assert(std::endian::native == std::endian::little && sizeof(Weights) == 8998736);
extern "C" const Weights vocum_cadence_weights;
asm(R"(
    .pushsection .rodata
    .balign 64
    .hidden vocum_cadence_weights
    .global vocum_cadence_weights
    .type vocum_cadence_weights,@object
vocum_cadence_weights:
    .incbin "engine/quality48.safetensors",7536
    .size vocum_cadence_weights, .-vocum_cadence_weights
    .if (. - vocum_cadence_weights) != 8998736
    .error "Unexpected Cadence model size"
    .endif
    .popsection
)");
constexpr const Weights& w = vocum_cadence_weights;

float logistic(float x) {
    return 1.f / (1.f + std::exp(-x));
}

template <int N>
float dot(const float (&row)[N], const float* input, float bias) {
    static_assert(N % 8 == 0);
    float sums[8]{};
    for (int i = 0; i < N; i += 8)
        for (int j = 0; j < 8; ++j) sums[j] += row[i + j] * input[i + j];
    for (float sum : sums) bias += sum;
    return bias;
}

template <int Out, int In>
auto linear(const Dense<Out, In>& layer, const std::array<float, std::size_t(In)>& x) {
    std::array<float, Out> y;
    for (int i = 0; i < Out; ++i) y[i] = dot(layer.weight[i], x.data(), layer.bias[i]);
    return y;
}

// Channel-major storage lets the innermost loop operate on independent bands.
template <int Out, int In>
void broadcast(const Dense<Out, In>& layer, const Band* x, Band* y) {
    for (int i = 0; i < Out; ++i) {
        y[i].fill(layer.bias[i]);
        for (int j = 0; j < In; ++j)
            for (int b = 0; b < bands; ++b) y[i][b] += layer.weight[i][j] * x[j][b];
    }
}

template <int In>
void step(const Recurrent<In>& layer, const float* input, std::array<float, 256>& hidden) {
    // Reset, update and candidate gates. All products see the same past state.
    std::array<float, 256> next;
    for (int i = 0; i < 256; ++i) {
        auto x = [&](int row) { return dot(layer.input[row], input, layer.inputBias[row]); };
        auto h = [&](int row) { return dot(layer.recurrent[row], hidden.data(), layer.recurrentBias[row]); };
        float reset = logistic(x(i) + h(i));
        float update = logistic(x(i + 256) + h(i + 256));
        float candidate = std::tanh(x(i + 512) + reset * h(i + 512));
        next[i] = candidate + update * (hidden[i] - candidate);
    }
    hidden = next;
}

void normalize(Band& values, const Weights::Norm& params) {
    float mean = std::accumulate(values.begin(), values.end(), 0.f) / bands;
    float variance = 0;
    for (float x : values) variance += (x - mean) * (x - mean);
    float scale = 1.f / std::sqrt(variance / bands + 1.e-5f);
    for (int i = 0; i < bands; ++i) values[i] = (values[i] - mean) * scale * params.gain[i] + params.bias[i];
}

float expand(float x) {
    x = std::clamp(x, -9.9f, 9.9f);
    return 10.f * std::log((10.f + x) / (10.f - x));
}
} // namespace

void Network::reset() {
    // All scratch channels are fully overwritten on the next frame.
    noise.fill(0);
    previousRatio.fill(0);
    lower.fill(0);
    upper.fill(0);
    history = {};
}

Band Network::track(const Band& mel) {
    // The two paths have identical noise trackers and see the same input.
    Band snr;
    for (int b = 0; b < bands; ++b) {
        float power = std::max(mel[b] * mel[b], 1.e-10f);
        float ratio = std::max(power / std::max(noise[b], 1.e-10f), 1.f);
        float speech = logistic(1.5f * (10.f * std::log10(ratio) - 3.f));
        snr[b] = std::log(2.f + (.95f * previousRatio[b] + .05f * (ratio - 1.f)));
        noise[b] = .98f * noise[b] + .02f * power * (1.f - speech);
        previousRatio[b] = ratio;
    }
    return snr;
}

Network::Channels Network::fullBand(const Band& snr) {
    std::array<float, 96> mean{};
    for (int i = 0; i < 48; ++i) {
        for (float value : snr) {
            float angle = (w.fullFrequency[i] * value) * (2.f * std::numbers::pi_v<float>);
            mean[i] += std::cos(angle);
            mean[i + 48] += std::sin(angle);
        }
        mean[i] /= bands;
        mean[i + 48] /= bands;
    }
    auto hidden = linear(w.full1, mean);
    for (float& x : hidden) x *= logistic(x);
    return linear(w.fullModulation, linear(w.full2, hidden));
}

std::array<Band, 2> Network::subBand(const Band& snr) {
    for (int i = 0; i < 32; ++i) {
        for (int b = 0; b < bands; ++b) {
            float angle = (w.bandFrequency[i] * snr[b]) * (2.f * std::numbers::pi_v<float>);
            waves[i][b] = std::cos(angle);
            waves[i + 32][b] = std::sin(angle);
        }
    }
    broadcast(w.band1, waves.data(), embedded.data());
    for (auto& channel : embedded)
        for (float& x : channel) x *= logistic(x);
    broadcast(w.band2, embedded.data(), waves.data());
    std::array<Band, 2> result;
    broadcast(w.bandModulation, waves.data(), result.data());
    return result;
}

void Network::blend(Channels& x, const auto& block, History* past) {
    constexpr auto Taps = std::remove_cvref_t<decltype(block)>::taps;
    static_assert(Taps == 1 || Taps == 3);
    Channels a;
    for (int i = 0; i < 320; ++i) {
        const auto& kernel = block.depth1[i];
        if constexpr (Taps == 3)
            a[i] = kernel[0] * past->older[i] + kernel[1] * past->previous[i] + kernel[2] * x[i];
        else
            a[i] = kernel[0] * x[i];
    }
    if constexpr (Taps == 3) *past = {past->previous, x};
    auto b = linear(block.first, a);
    for (int i = 0; i < 320; ++i) {
        if (b[i] < 0) b[i] *= block.slope1[i];
        b[i] *= block.depth2[i];
    }
    a = linear(block.second, b);
    for (int i = 0; i < 320; ++i) {
        x[i] += a[i];
        if (x[i] < 0) x[i] *= block.slope2[i];
    }
}

void Network::enhance(Spectrum& spectrum, Mask& amplitude) {
    Band mel{};
    for (int k = 0; k < frequencies; ++k) {
        auto [re, im] = spectrum[k];
        float magnitude = std::sqrt(re * re + im * im);
        for (int b = 0; b < bands; ++b) mel[b] += magnitude * w.mel[k][b];
    }
    for (int b = 0; b < bands; ++b) mel[b] = mel[b] * w.gain[b] + w.offset[b];

    const auto snr = track(mel);
    const auto global = fullBand(snr);
    Band input;
    for (int b = 0; b < bands; ++b) input[b] = mel[b] * (1.f + global[b]) + global[b + bands];
    normalize(input, w.first);
    step(w.gru1, input.data(), lower);
    step(w.gru2, lower.data(), upper);
    auto full = linear(w.project, upper);
    for (float& x : full) x = std::tanh(x);
    normalize(full, w.second);

    const auto local = subBand(snr);
    for (int b = 0; b < bands; ++b) {
        mel[b] = mel[b] * (1.f + local[0][b]) + local[1][b];
        full[b] = full[b] * (1.f + local[0][b]) + local[1][b];
        input[b] = mel[b] * w.scale1[b];
    }
    auto a = linear(w.point1, input);
    for (int b = 0; b < bands; ++b) a[b] = std::max(0.f, a[b]) * w.scale2[b];
    auto localOutput = linear(w.point2, a);
    Channels x;
    for (std::size_t b = 0; b < full.size(); ++b) {
        x[2 * b] = full[b];
        x[2 * b + 1] = logistic(localOutput[b] + mel[b]);
    }
    blend(x, w.b0);
    blend(x, w.b1, &history[0]);
    blend(x, w.b2);
    blend(x, w.b3, &history[1]);
    blend(x, w.b4);

    // The output groups split halfway through a complex pair (bin 384).
    auto component = [&](int row) {
        return expand(
            dot(w.final.weight[row], x.data() + (row >= frequencies ? bands : 0), w.final.bias[row]));
    };
    for (int k = 0; k < frequencies; ++k) {
        float re = component(2 * k), im = component(2 * k + 1);
        float norm = std::sqrt(re * re + im * im);
        amplitude[k] = std::min(norm, 1.f);
        float divisor = std::max(norm, 1.f);
        auto [r, i] = spectrum[k];
        spectrum[k] = {(r * re - i * im) / divisor, (r * im + i * re) / divisor};
    }
    spectrum.front().i = spectrum.back().i = 0.f;
}
} // namespace vocum::cadence
