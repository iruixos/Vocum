// Offline comparison on the same Denoiser and VoiceProcessor as the live
// engine. Read 480 native float samples per hop, followed by the matching
// playback hop when "echo" is requested. See VOICE.md for output fields.
#include "engine/denoiser.hpp"
#include "engine/echo.hpp"
#include "engine/voice.hpp"

#include <charconv>
#include <cstdio>
#include <optional>
#include <string_view>

int main(int argc, char** argv) {
    using namespace vocum;
    if (argc < 3 || argc > 4) return 2;
    const bool classic = std::string_view(argv[1]) == "classic";
    const bool cadence = std::string_view(argv[1]) == "cadence";
    if (!cadence && !classic && std::string_view(argv[1]) != "temporal") return 2;
    const std::string_view strength(argv[2]);
    const char* end = strength.data() + strength.size();
    int percent = 0;
    const auto parsed = std::from_chars(strength.data(), end, percent);
    if (parsed.ec != std::errc{} || parsed.ptr != end || percent < 0 || percent > 100) return 2;
    std::optional<EchoCanceller> echo;
    const bool lowCut = argc == 4 && std::string_view(argv[3]) == "low-cut";
    if (argc == 4 && !lowCut) {
        if (std::string_view(argv[3]) != "echo") return 2;
        echo.emplace();
    }
    Denoiser denoiser(cadence ? Model::Cadence : classic ? Model::Classic : Model::Temporal);
    std::array<float, hop> input{}, playback{}, clean{}, base{};
    const std::array<VoiceSettings, 3> modes{{
        {Sensitivity::Automatic, false, lowCut},
        {Sensitivity::Open, true, lowCut},
        {Sensitivity::Automatic, true, lowCut},
    }};
    std::array<VoiceProcessor, modes.size()> voices;
    while (const auto bytes = std::fread(input.data(), 1, sizeof(input), stdin)) {
        if (bytes != sizeof(input)) return 1;
        if (echo) {
            if (std::fread(playback.data(), sizeof(float), hop, stdin) != hop) return 1;
            echo->process(input.data(), playback.data(), clean.data());
        }
        denoiser.process(echo ? clean.data() : input.data(), base.data(), percent / 100.f,
                         echo ? &echo->suppression : nullptr);
        if (std::fwrite(base.data(), sizeof(float), hop, stdout) != hop) return 1;
        const float dominance = echo ? echo->dominance() : 0.f;
        VoiceLevels v;
        for (size_t i = 0; i < voices.size(); ++i) {
            auto output = base;
            v = voices[i].process(denoiser.frame(), classic, output.data(), modes[i], dominance, percent);
            if (std::fwrite(output.data(), sizeof(float), hop, stdout) != hop) return 1;
        }
        const float row[] = {v.probability, float(v.open),     v.level,  v.threshold,
                             v.gain,        float(v.limiting), dominance};
        if (std::fwrite(row, sizeof(float), std::size(row), stdout) != std::size(row)) return 1;
    }
    return std::ferror(stdin) || std::fflush(stdout) ? 1 : 0;
}
