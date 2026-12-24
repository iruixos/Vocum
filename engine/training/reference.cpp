// Evaluation-only runner. stdin/stdout carry mono float32, 480 samples per hop.
// Keep this tool outside the application to prevent implicit CPU fallback.
#include "../spectrum.hpp"
#include "../network.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    char* end = nullptr;
    const float strength = argc>1 ? std::strtof(argv[1], &end) : 1.f;
    if (argc>2 || (end && (*end || end==argv[1])) || !(strength >= 0 && strength <= 1)) return 2;
    vocum::Spectrum spectrum;
    std::array<float,vocum::hop> input,output;
    vocum::Gains masks;
    while (const auto bytes = std::fread(input.data(), 1, sizeof(input), stdin)) {
        if (bytes != sizeof(input)) return 1;
        spectrum.analyze(input.data());
        for (int k=0;k<vocum::bins;++k) masks[k]=vocum::predict(spectrum.observations[k].data());
        spectrum.reconstruct(masks,strength,output.data());
        if (std::fwrite(output.data(),sizeof(float),output.size(),stdout)!=output.size()) return 1;
    }
    return std::ferror(stdin) || std::fflush(stdout) ? 1 : 0;
}
