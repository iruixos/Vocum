#pragma once

// Both the CUDA kernel and the startup cross-check use the identical model.
#ifdef __CUDA_ARCH__
#define NN_CONSTANT __attribute__((constant))
#define NN_DEVICE __attribute__((device))
#else
#include <cmath>
#define NN_CONSTANT
#define NN_DEVICE
#endif
#include "geometry.hpp"
#include "weights.hpp"

namespace vocum {

static_assert(sizeof(layer1[0]) == (features + 1)*sizeof(float),
              "Rebuild the neural network for this feature layout");

template<int Outputs, int InputsPlusBias>
NN_DEVICE inline void hiddenLayer(const float (&weights)[Outputs][InputsPlusBias],
                                  const float* input, float* output) {
    for (int i=0; i<Outputs; ++i) {
        float sum = weights[i][InputsPlusBias-1];
        for (int j=0; j<InputsPlusBias-1; ++j) sum += weights[i][j]*input[j];
        output[i] = sum > 0.f ? sum : 0.f;
    }
}

NN_DEVICE inline float predict(const float* input) {
    float a[32], b[16];
    hiddenLayer(layer1, input, a);
    hiddenLayer(layer2, a, b);
    float sum = layer3[0][16];
    for (int i=0;i<16;++i) sum += layer3[0][i]*b[i];
    // The network estimates clean spectral power / total spectral power.
#ifdef __CUDA_ARCH__
    float exponential;
    asm("ex2.approx.f32 %0, %1;" : "=f"(exponential) : "f"(-1.44269504f*sum));
    return 1.f/(1.f+exponential);
#else
    return 1.f/(1.f+std::exp(-sum));
#endif
}

}
#undef NN_CONSTANT
#undef NN_DEVICE
