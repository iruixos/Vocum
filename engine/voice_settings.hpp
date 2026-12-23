#pragma once
#include <cstdint>

namespace vocum {
enum class Sensitivity : std::uint8_t { Open, Automatic, Manual };

// A complete snapshot fits in a single atomic load on the audio worker.
struct alignas(8) VoiceSettings {
    static constexpr int minThreshold = -72, maxThreshold = -20;
    static constexpr int minTarget = -28, maxTarget = -16;
    Sensitivity sensitivity = Sensitivity::Open;
    bool autoGain = false;
    bool lowCut = false;
    std::int8_t threshold = -48;
    std::int8_t target = -22;
    bool enabled() const { return autoGain || lowCut || sensitivity != Sensitivity::Open; }
    bool operator==(const VoiceSettings&) const = default;
};
}
