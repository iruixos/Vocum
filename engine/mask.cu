#include "network.hpp"

// No toolkit headers or libdevice calls. One CUDA thread predicts one STFT bin.
extern "C" __attribute__((global)) void spectral_mask(const float* observations, float* gains) {
    const unsigned int bin = __nvvm_read_ptx_sreg_ctaid_x() * __nvvm_read_ptx_sreg_ntid_x()
                           + __nvvm_read_ptx_sreg_tid_x();
    if (bin < vocum::bins) gains[bin] = vocum::predict(observations + bin*vocum::features);
}
