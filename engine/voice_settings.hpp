#pragma once
#include <cstdint>

namespace vocum {
enum class Sensitivity : std::uint8_t { Open, Automatic, Manual };

// A complete snapshot fits in a single atomic load on the audio worker.
struct alignas(8) VoiceSettings {
    static constexpr int minThreshold = -72, maxThreshold = -20;
    static constexpr int minTarget = -28, maxTarget = -16;
    static constexpr int minVolume = -24, warnVolume = 12, maxVolume = 24;
    static constexpr int fullGateStrength = 85;
    Sensitivity sensitivity = Sensitivity::Open;
    bool autoGain = false;
    bool lowCut = false;
    std::int8_t threshold = -48;
    std::int8_t target = -22;
    std::int8_t volumeDb = 0;
    bool enabled() const { return autoGain || lowCut || sensitivity != Sensitivity::Open || volumeDb != 0; }
    bool operator==(const VoiceSettings&) const = default;
};
}
