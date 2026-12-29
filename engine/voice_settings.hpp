#pragma once
#include <cstdint>

namespace vocum {
enum class Model : std::uint8_t { Cadence, Temporal };
enum class Sensitivity : std::uint8_t { Open, Automatic, Manual };

struct VoiceSettings {
    static constexpr int minThreshold = -72, maxThreshold = -20;
    static constexpr int minTarget = -28, maxTarget = -16;
    static constexpr int minVolume = -24, warnVolume = 12, maxVolume = 24;
    static constexpr int fullGateStrength = 85;
    Sensitivity sensitivity = Sensitivity::Open;
    bool autoGain : 1 = false;
    bool lowCut : 1 = false;
    std::int8_t threshold = -48;
    std::int8_t target = -22;
    std::int8_t volumeDb = 0;
    bool nearby = false;
    bool enabled() const { return autoGain || lowCut || sensitivity != Sensitivity::Open || volumeDb != 0; }
    bool operator==(const VoiceSettings&) const = default;
};

// One control message becomes visible at one audio block boundary. The
// worker, headphone mixer and live setup description all use that block's copy.
struct alignas(8) ProcessingSettings {
    VoiceSettings voice;
    std::uint8_t strength;
    Model model : 2;
    bool echo : 1;
    bool raw : 1;
    bool operator==(const ProcessingSettings&) const = default;
};
}
