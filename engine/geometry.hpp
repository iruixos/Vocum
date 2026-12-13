#pragma once

// The spectral frontend and the CUDA kernel use the same feature stride.
namespace vocum {
constexpr int hop = 480;
constexpr int windowSize = hop * 2;
constexpr int bins = hop + 1;
constexpr int features = 32;
}
