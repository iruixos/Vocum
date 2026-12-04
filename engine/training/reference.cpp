// Evaluation-only runner. stdin/stdout carry mono float32, 480 samples per hop.
// Keep this tool outside the application to prevent implicit CPU fallback.
#include "../spectrum.hpp"
#include "../network.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    const float strength = argc>1 ? std::strtof(argv[1],nullptr) : 1.f;
    vocum::Spectrum spectrum;
    std::array<float,vocum::hop> input,output;
    vocum::Gains masks;
    while (std::fread(input.data(),sizeof(float),input.size(),stdin)==input.size()) {
        spectrum.analyze(input.data());
        for (int k=0;k<vocum::bins;++k) masks[k]=vocum::predict(spectrum.observations[k].data());
        spectrum.reconstruct(masks,strength,output.data());
        if (std::fwrite(output.data(),sizeof(float),output.size(),stdout)!=output.size()) return 1;
    }
    return std::ferror(stdin) ? 1 : 0;
}
