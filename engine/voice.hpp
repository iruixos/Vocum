#pragma once
#include "activity.hpp"
#include "voice_settings.hpp"

namespace vocum {

struct VoiceLevels {
    float level = -100, threshold = -100, gain = 0, probability = 0;
    bool open = true, limiting = false;
};

// Runs on the audio worker after overlap-add. All state is local to this
// stream. The classifier and limiter use only samples already in hand.
class VoiceProcessor {
public:
    VoiceLevels process(VoiceFrame frame, float* output, VoiceSettings options,
                        float echoDominance = 0.f, int strength = VoiceSettings::fullGateStrength);

private:
    static constexpr int pauseHops = 24, memoryHops = 150;
    void highPass(float* output, bool enabled);
    float gainTarget(float power, float level, bool speaking, int target);
    bool shouldOpen(const VoiceSettings& options, float level, float probability, float threshold, float echo,
                    bool onset);
    void limit(float* output);
    Activity activity;
    VoiceSettings previous{};
    double z1 = 0, z2 = 0;
    float background = -72, envelope = 0, gainDb = 0, speechPower = 0, headroom = 1;
    int hold = 0, confidence = 0, gustRecovery = 0, speakingFor = 0, quietFor = 0;
    float previousEcho = 0, appliedDb = 0, previousFloor = 0;
    // Short-lived level estimate only. No audio, embeddings or voice identity.
    float localLevel = 0;
    int localFrames = 0, localAge = 0;
};

}
