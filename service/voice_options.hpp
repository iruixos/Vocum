#pragma once

#include "engine/voice_settings.hpp"
#include <QJsonObject>
#include <optional>

namespace vocum {

inline QJsonObject voiceOptions(const VoiceSettings& v) {
    const QString mode = v.sensitivity == Sensitivity::Automatic ? "auto"
                         : v.sensitivity == Sensitivity::Manual  ? "manual"
                                                                 : "open";
    return {{"sensitivity", mode},
            {"threshold", int(v.threshold)},
            {"autoGain", v.autoGain},
            {"target", int(v.target)},
            {"lowCut", v.lowCut}};
}

// Reject a partial or corrupt update as a unit. In particular a malformed
// threshold must never silently turn the gate on or change microphone gain.
inline std::optional<VoiceSettings> parseVoice(const QJsonObject& obj) {
    VoiceSettings v;
    const auto mode = obj.value("sensitivity").toString();
    if (mode == "auto")
        v.sensitivity = Sensitivity::Automatic;
    else if (mode == "manual")
        v.sensitivity = Sensitivity::Manual;
    else if (mode != "open")
        return std::nullopt;
    const int threshold = obj.value("threshold").toInt(0);
    const int target = obj.value("target").toInt(0);
    if (threshold < v.minThreshold || threshold > v.maxThreshold || target < v.minTarget ||
        target > v.maxTarget || !obj.value("autoGain").isBool() || !obj.value("lowCut").isBool())
        return std::nullopt;
    v.threshold = threshold;
    v.target = target;
    v.autoGain = obj.value("autoGain").toBool();
    v.lowCut = obj.value("lowCut").toBool();
    return v;
}
}
