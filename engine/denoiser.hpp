#pragma once

#include "spectrum.hpp"
#include "voice_settings.hpp"
#include <memory>
#include <string>
#include <vector>

namespace vocum {

// Construct, use, and destroy on the same worker thread. Each hop contains
// 480 mono floating-point samples at 48 kHz. The overlap adds one hop of delay.


struct Gpu {
    std::string id, name, bus;
    int device; // CUDA handle valid for this driver instance only. Never persist it.
};
std::vector<Gpu> listGpus();

class Denoiser {
public:
    explicit Denoiser(Model model = Model::Cadence, bool switchable = false, const std::string& gpuId = {});
    ~Denoiser();
    Denoiser(const Denoiser&) = delete;
    Denoiser& operator=(const Denoiser&) = delete;

    std::string gpuName() const;
    // Names in this session's CUDA order, without PCI addresses or UUIDs.
    const std::vector<std::string>& gpuModels() const;
    int gpuIndex() const;
    void setModel(Model model);
    void resetStream();
    void process(const float* input, float* output, float strength, const Gains* echo = nullptr);
    VoiceFrame frame() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}
