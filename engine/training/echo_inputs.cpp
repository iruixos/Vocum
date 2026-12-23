#include "engine/echo.hpp"
#include <cstdio>
int main() {
    using namespace vocum;
    EchoCanceller canceller;
    std::array<float, hop> mic, playback, out;
    while (const auto n = std::fread(mic.data(), sizeof(float), hop, stdin)) {
        if (n != hop || std::fread(playback.data(), sizeof(float), hop, stdin) != hop) return 1;
        canceller.process(mic.data(), playback.data(), out.data());
        const auto& v = canceller.observation();
        if (std::fwrite(v.data(), sizeof(float), v.size(), stdout) != v.size()) return 1;
    }
    return std::ferror(stdin) ? 1 : 0;
}
