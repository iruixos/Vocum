// Offline F32 runner. Default to the shipping CPU signal path. The separate
// upstream-reference target can also reproduce quality48 without the rumble cut.
#include "engine/cadence.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>

int main(int argc, char** argv) {
    char* end = nullptr;
    const float strength = argc > 1 ? std::strtof(argv[1], &end) : 1.f;
    if ((end && (*end || end == argv[1])) || !(strength >= 0 && strength <= 1)) return 2;
#ifdef VOCUM_CADENCE_REFERENCE
    if (argc > 3 || (argc == 3 && std::string_view(argv[2]) != "--original")) return 2;
    constexpr int n = vocum::cadence::length / 2;
    vocum::cadence::Reference filter(argc != 3);
#else
    if (argc > 2) return 2;
    constexpr int n = vocum::hop;
    vocum::cadence::Cadence filter;
    vocum::Spectrum spectrum;
    vocum::temporal::Memory memory{};
    vocum::temporal::Input features;
    vocum::Gains mask;
#endif
    std::array<float, n> input, output;
    while (const auto bytes = std::fread(input.data(), 1, sizeof(input), stdin)) {
        if (bytes != sizeof(input)) return 1;
#ifdef VOCUM_CADENCE_REFERENCE
        filter.process(input.data(), output.data(), strength);
#else
        spectrum.analyze(input.data(), &features);
        std::copy(features.begin(), features.end(), memory.input);
        vocum::temporal::reference(memory);
        for (int k = 0; k < vocum::bins; ++k) mask[k] = memory.output[vocum::temporal::band(k)];
        filter.process(input.data(), output.data(), strength, &mask);
#endif
        if (std::fwrite(output.data(), sizeof(float), n, stdout) != n) return 1;
    }
    return std::ferror(stdin) || std::fflush(stdout) ? 1 : 0;
}
