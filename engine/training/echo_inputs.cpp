#include "engine/echo.hpp"
#include <cstdio>
int main() {
    using namespace vocum;
    EchoCanceller canceller;
    std::array<float, hop> mic, playback, out;
    while (const auto bytes = std::fread(mic.data(), 1, sizeof(mic), stdin)) {
        if (bytes != sizeof(mic) || std::fread(playback.data(), sizeof(float), hop, stdin) != hop) return 1;
        canceller.process(mic.data(), playback.data(), out.data());
        const auto& v = canceller.observation();
        if (std::fwrite(v.data(), sizeof(float), v.size(), stdout) != v.size()) return 1;
    }
    return std::ferror(stdin) || std::fflush(stdout) ? 1 : 0;
}
