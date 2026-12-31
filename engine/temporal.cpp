#include "temporal.hpp"
#include <cmath>
#include <bit>

namespace vocum::temporal {
static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);
extern "C" const float vocum_temporal_weights[parameters];
// Embed one read-only copy in the engine, independent of its installation path.
asm(R"(
    .pushsection .rodata
    .balign 64
    .hidden vocum_temporal_weights
    .global vocum_temporal_weights
    .type vocum_temporal_weights,@object
vocum_temporal_weights:
    .incbin "engine/temporal.f32"
    .size vocum_temporal_weights, .-vocum_temporal_weights
    .if (. - vocum_temporal_weights) != 8376448
    .error "Unexpected Vocum Temporal model size"
    .endif
    .popsection
)");

const float* weights() { return vocum_temporal_weights; }

static float logistic(float x) { return 1.f/(1.f+std::exp(-x)); }

template<int Rows, int Cols>
static void linear(const float* p, const float* x, float* y) {
    static_assert(Cols%8 == 0);
    for (int row=0; row<Rows; ++row) {
        const float* w = p + row*Cols;
        float lanes[8]{};
        for (int i=0; i<Cols; i+=8)
            for (int j=0; j<8; ++j) lanes[j] += w[i+j]*x[i+j];
        float sum = p[Rows*Cols+row];
        for (float lane: lanes) sum += lane;
        y[row] = sum;
    }
}

void reference(Memory& m) {
    const float* p = weights();
    float* encoded = m.joined+width;
    linear<width,inputs>(p, m.input, encoded);
    for (int i=0; i<width; ++i) encoded[i] = std::tanh(encoded[i]);
    p += encoderSize;
    for (int layer=0; layer<2; ++layer) {
        float* state = layer ? m.joined : m.lower;
        linear<gates,width>(p, layer ? m.lower : encoded, m.fromInput);
        linear<gates,width>(p+matrixSize, state, m.fromState);
        p += 2*matrixSize;
        for (int i=0; i<width; ++i) {
            const float* x = m.fromInput+i;
            const float* h = m.fromState+i;
            float reset = logistic(x[0]+h[0]);
            float keep = logistic(x[width]+h[width]);
            float candidate = std::tanh(x[2*width]+reset*h[2*width]);
            state[i] = candidate + keep*(state[i]-candidate);
        }
    }
    linear<bands,2*width>(p, m.joined, m.output);
    for (float& v: m.output) v = logistic(v);
}
}
