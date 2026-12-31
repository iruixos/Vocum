#pragma once
#include "temporal_layout.hpp"
#include <array>

namespace vocum::temporal {
using Input = std::array<float, inputs>;
using Mask = std::array<float, bands>;

constexpr int band(int bin) {
    if (bin < 96) return bin;
    if (bin < 224) return 96 + (bin-96)/4;
    return bin < 480 ? 128 + (bin-224)/8 : 159;
}

const float* weights();
// Also supplies the Temporal estimate for Cadence on CPU-only systems.
void reference(Memory& m);
}
