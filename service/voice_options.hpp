#pragma once

#include "engine/voice_settings.hpp"
#include <QJsonObject>
#include <optional>

namespace vocum {

inline QJsonObject voiceOptions(const VoiceSettings& v) {
    const QString mode = v.sensitivity == Sensitivity::Automatic ? "auto"
                         : v.sensitivity == Sensitivity::Manual  ? "manual"
                                                                 : "open";
    QJsonObject value{{"sensitivity", mode},
            {"threshold", int(v.threshold)},
            {"autoGain", v.autoGain},
            {"target", int(v.target)},
            {"volumeDb", int(v.volumeDb)},
            {"lowCut", v.lowCut}};
    if (v.nearby) value.insert("nearby", true);
    return value;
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
    // Beta 5 saved the other five fields. Preserve them at unity volume.
    const int volume = obj.contains("volumeDb") ? obj.value("volumeDb").toInt(v.maxVolume + 1) : 0;
    if (threshold < v.minThreshold || threshold > v.maxThreshold || target < v.minTarget ||
        target > v.maxTarget || volume < v.minVolume || volume > v.maxVolume ||
        !obj.value("autoGain").isBool() || !obj.value("lowCut").isBool())
        return std::nullopt;
    v.threshold = threshold;
    v.target = target;
    v.volumeDb = volume;
    v.autoGain = obj.value("autoGain").toBool();
    v.lowCut = obj.value("lowCut").toBool();
    if (obj.contains("nearby") && !obj.value("nearby").isBool()) return std::nullopt;
    v.nearby = obj.value("nearby").toBool();
    return v;
}

inline ProcessingSettings updatedSettings(ProcessingSettings next, const QJsonObject& command) {
    const int value = command.value("strength").toInt(-1);
    if (value >= 0 && value <= 100) next.strength = value;
    if (const auto voice = parseVoice(command.value("voice").toObject())) next.voice = *voice;
    const auto model = command.value("model").toString();
    if (model == "temporal") next.model = Model::Temporal;
    else if (model == "cadence") next.model = Model::Cadence;
    if (command.value("echo").isBool()) next.echo = command.value("echo").toBool();
    if (command.value("monitorRaw").isBool()) next.raw = command.value("monitorRaw").toBool();
    return next;
}
}
