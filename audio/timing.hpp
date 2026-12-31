#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace vocum {

// Worker time covers DSP, not the PipeWire graph, hardware or network. Buffer
// depth is measured separately. A single cold block never triggers recovery.
struct StreamStatus {
    unsigned epoch = 0;
    bool muted() const { return epoch % 2; }
    std::uint64_t missed = 0, lost = 0;
    int underruns = 0, quantum = 0, queued = 0;
    double p95 = 0;
    bool pressure = false, normalBuffers = false;
};

class Timing {
public:
    StreamStatus status;

    void observe(double ms, bool shortBuffers) {
        auto& s = status;
        const bool late = ms > 10;
        s.missed += late;
        history[position++] = ms;
        count = std::min(count + 1, history.size());
        if (position == history.size()) position = 0;
        if (++stride == 10) {
            auto sorted = history;
            const auto index = (count * 95 - 1) / 100;
            std::nth_element(sorted.begin(), sorted.begin() + index, sorted.begin() + count);
            s.p95 = sorted[index];
            stride = 0;
        }
        const bool failed = late || lastUnderruns != s.underruns || lastLost != s.lost;
        lastUnderruns = s.underruns;
        lastLost = s.lost;
        // Count distinct trouble spots in a rolling second. One event can
        // miss a deadline AND underrun and mustn't consume two strikes.
        strikes -= trouble[position];
        trouble[position] = failed;
        strikes += failed;
        if (strikes >= 4) {
            s.pressure = true;
            if (shortBuffers && !s.normalBuffers) {
                if (probing > 0) cooldown = std::min(12000, cooldown * 2);
                probing = 0;
                s.normalBuffers = true;
            }
        }
        if (failed) healthy = 0;
        else if (healthy < 12000) ++healthy;
        if (probing && --probing == 0) cooldown = 1500;
        if (healthy >= 500) s.pressure = false;
        if (s.normalBuffers && healthy >= cooldown) {
            s.normalBuffers = false;
            probing = 500;
        }
    }

private:
    std::array<double, 100> history{};
    std::array<bool, 100> trouble{};
    size_t position = 0, count = 0;
    int stride = 0, strikes = 0, healthy = 0, probing = 0, cooldown = 1500;
    int lastUnderruns = 0;
    std::uint64_t lastLost = 0;
};
}
