#pragma once

#include <array>
#include <gst/fft/gstfftf32.h>

namespace vocum::cadence {
constexpr int length = 1536;
constexpr int frequencies = length / 2 + 1;
constexpr int bands = 160;
using Band = std::array<float, bands>;
using Spectrum = std::array<GstFFTF32Complex, frequencies>;
using Mask = std::array<float, frequencies>;

// GigaEdge Enhance quality48, one state per microphone session.
// Spectra are unnormalised, with full-scale time samples in [-1, 1].
class Network {
  public:
    void reset();
    void enhance(Spectrum& spectrum, Mask& amplitude);

  private:
    using Hidden = std::array<float, 256>;
    using Channels = std::array<float, 2 * std::size_t(bands)>;
    struct History {
        Channels older{}, previous{};
    };
    Band noise{}, previousRatio{};
    Hidden lower{}, upper{};
    std::array<History, 2> history{};
    std::array<Band, 64> waves{};
    std::array<Band, 32> embedded{};

    Band track(const Band& mel);
    Channels fullBand(const Band& snr);
    std::array<Band, 2> subBand(const Band& snr);
    void blend(Channels& x, const auto& weights, History* past = nullptr);
};
} // namespace vocum::cadence
