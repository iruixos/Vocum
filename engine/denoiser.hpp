#pragma once

#include "spectrum.hpp"
#include <memory>
#include <string>

namespace vocum {

// Construct, use, and destroy on the same worker thread. Each hop contains
// 480 mono floating-point samples at 48 kHz. The overlap adds one hop of delay.
enum class Model { Temporal, Classic };

class Denoiser {
public:
    explicit Denoiser(Model model = Model::Temporal, bool switchable = false);
    ~Denoiser();
    Denoiser(const Denoiser&) = delete;
    Denoiser& operator=(const Denoiser&) = delete;

    std::string gpuName() const;
    void setModel(Model model);
    void process(const float* input, float* output, float strength, const Gains* echo = nullptr);
    VoiceFrame frame() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}
