// Extract the same 10 ms decisions used by the live path for offline training.
#include "engine/activity.hpp"
#include "engine/denoiser.hpp"
#include <cstdio>
#include <string_view>

int main(int argc, char** argv) {
    using namespace vocum;
    if (argc != 2) return 2;
    const bool classic = std::string_view(argv[1]) == "classic";
    if (!classic && std::string_view(argv[1]) != "temporal") return 2;
    Denoiser denoiser(classic ? Model::Classic : Model::Temporal);
    Activity detector;
    std::array<float, hop> input{}, output{};
    while (const auto n = std::fread(input.data(), sizeof(float), hop, stdin)) {
        if (n != hop) return 1;
        denoiser.process(input.data(), output.data(), 1.f);
        const auto values = detector.analyze(denoiser.frame(), classic);
        if (std::fwrite(values.data(), sizeof(float), values.size(), stdout) != values.size()) return 1;
    }
    return std::ferror(stdin) ? 1 : 0;
}
