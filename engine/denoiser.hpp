#pragma once

#include <memory>
#include <string>

namespace vocum {

// Construct, use, and destroy on the same worker thread. Each hop contains
// 480 mono floating-point samples at 48 kHz. The overlap adds one hop of delay.
class Denoiser {
public:
    Denoiser();
    ~Denoiser();
    Denoiser(const Denoiser&) = delete;
    Denoiser& operator=(const Denoiser&) = delete;

    std::string gpuName() const;
    void process(const float* input, float* output, float strength);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}
