// Offline only. Supply complete 480-sample hops of mono little-endian float32.
#include "../spectrum.hpp"
#ifdef VOCUM_EVAL_CUDA
#include "../denoiser.hpp"
#endif
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cmath>

int main(int argc, char** argv) {
    char* end = nullptr;
    float strength = argc>1 ? std::strtof(argv[1], &end) : 1.f;
    if (argc>2 || (end && (*end || end==argv[1])) || !(strength >= 0 && strength <= 1)) return 2;
    std::array<float,vocum::hop> input,output;
#ifdef VOCUM_EVAL_CUDA
    vocum::Denoiser denoiser;
#else
    vocum::Spectrum spectrum;
    vocum::temporal::Memory m{};
    vocum::temporal::Input features;
    vocum::Gains masks;
#endif
    while (const auto bytes = std::fread(input.data(), 1, sizeof(input), stdin)) {
        if (bytes != sizeof(input)) return 1;
#ifdef VOCUM_EVAL_CUDA
        denoiser.process(input.data(),output.data(),strength);
#else
        spectrum.analyze(input.data(), &features);
        std::copy(features.begin(),features.end(),m.input);
        vocum::temporal::reference(m);
        for (int k=0;k<vocum::bins;++k) masks[k]=m.output[vocum::temporal::band(k)];
        spectrum.reconstruct(masks,strength,output.data(),nullptr,true);
#endif
        if (std::fwrite(output.data(),sizeof(float),output.size(),stdout)!=output.size()) return 1;
    }
    return std::ferror(stdin) || std::fflush(stdout) ? 1 : 0;
}
