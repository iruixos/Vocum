#pragma once

// Flat float32 layout shared by the CUDA kernels and the CPU self-test.
// All matrix rows are contiguous, followed by one bias per row.
namespace vocum::temporal {
constexpr int inputs = 512;
constexpr int bands = 160;
constexpr int width = 384;
constexpr int gates = 3 * width;
constexpr int encoderSize = (inputs + 1) * width;
constexpr int matrixSize = (width + 1) * gates;
constexpr int decoderOffset = encoderSize + 4 * matrixSize;
constexpr int parameters = decoderOffset + (2 * width + 1) * bands;
static_assert(parameters == 2094112);

struct Memory {
    float input[inputs];
    float lower[width];
    // The decoder reads the top GRU state followed by the encoder output.
    float joined[2 * width];
    float fromInput[gates], fromState[gates];
    float output[bands];
};
}
