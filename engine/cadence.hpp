#pragma once

#include "cadence_model.hpp"
#include "spectrum.hpp"

namespace vocum::cadence {
// Keep GigaEdge's 32 ms analysis. The live path emits 10 ms and the
// independent reference path follows the upstream 16 ms framing.
template <int Step>
class Filter {
  public:
    explicit Filter(bool rumbleCut = true);
    ~Filter();
    Filter(const Filter&) = delete;
    Filter& operator=(const Filter&) = delete;
    void process(const float* input, float* output, float strength, const Gains* temporal = nullptr,
                 const Gains* echo = nullptr);
    void reset();

  private:
    static_assert(Step > 0 && Step <= length / 2);
    static constexpr int start = length - 2 * Step;
    Network network;
    bool cut, first = true;
    std::array<float, length> history{}, window{}, time{};
    std::array<float, Step> weight{}, nextWeight{}, tail{};
    Spectrum spectrum{};
    GstFFTF32 *forward, *inverse;
};
using Cadence = Filter<hop>;
using Reference = Filter<length / 2>;
} // namespace vocum::cadence
