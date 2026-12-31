// One warp per output row. The weights and recurrent state stay on the GPU.
#include "temporal_layout.hpp"
using namespace vocum::temporal;
#define DEVICE __attribute__((device)) inline
#define GLOBAL extern "C" __attribute__((global))

DEVICE unsigned index1d() {
    return __nvvm_read_ptx_sreg_ctaid_x() * __nvvm_read_ptx_sreg_ntid_x()
         + __nvvm_read_ptx_sreg_tid_x();
}
DEVICE float sigmoid(float x) {
    float e;
    asm("ex2.approx.f32 %0, %1;" : "=f"(e) : "f"(-1.44269504f*x));
    return 1.f/(1.f+e);
}
DEVICE float tanhActivation(float x) { return 2.f*sigmoid(2.f*x)-1.f; }

template<int Rows, int Cols>
DEVICE float dot(const float* weights, const float* x, int row, int lane) {
    float y = 0;
    for (int i=lane; i<Cols; i+=32) y += weights[row*Cols+i]*x[i];
    for (int shift=16; shift; shift/=2) {
        float other;
        asm("shfl.down.b32 %0, %1, %2, 31;" : "=f"(other) : "f"(y), "r"(shift));
        y += other;
    }
    return y + weights[Rows*Cols+row];
}

GLOBAL void encode(const float* p, Memory* m) {
    int row = index1d()/32, lane = index1d()%32;
    if (row >= width) return;
    float y = dot<width,inputs>(p, m->input, row, lane);
    if (!lane) m->joined[width+row] = tanhActivation(y);
}

GLOBAL void project(const float* p, Memory* m, int layer) {
    int row = index1d()/32, lane = index1d()%32;
    if (row >= 2*gates) return;
    bool recurrent = row >= gates;
    if (recurrent) row -= gates;
    const float* x = recurrent ? (layer ? m->joined : m->lower)
                               : (layer ? m->lower : m->joined+width);
    p += encoderSize + (layer*2 + int(recurrent))*matrixSize;
    float y = dot<gates,width>(p, x, row, lane);
    if (!lane) (recurrent ? m->fromState : m->fromInput)[row] = y;
}

GLOBAL void recurrent_step(Memory* m, int layer) {
    int i = index1d();
    if (i >= width) return;
    float* state = layer ? m->joined : m->lower;
    const float* x = m->fromInput+i;
    const float* h = m->fromState+i;
    float reset = sigmoid(x[0]+h[0]);
    float keep = sigmoid(x[width]+h[width]);
    float candidate = tanhActivation(x[2*width]+reset*h[2*width]);
    state[i] = candidate + keep*(state[i]-candidate);
}

GLOBAL void decode(const float* p, Memory* m) {
    int row = index1d()/32, lane = index1d()%32;
    if (row >= bands) return;
    float y = dot<bands,2*width>(p+decoderOffset, m->joined, row, lane);
    if (!lane) m->output[row] = sigmoid(y);
}
