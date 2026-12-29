#pragma once

#include "spectrum.hpp"

namespace vocum {

// The offline fitter and live engine share this frontend. No audio, profiles
// or inferred levels persist beyond a running microphone session.
class Activity {
public:
    static constexpr int width = 40;
    using Input = std::array<float, 2 * width>;
    struct Analysis {
        Input features;
        bool rumbleOnly;
        bool diffuseHiss;
        bool speechInWind;
        bool focusedSpeech;
        float upperSpeechPower;
    };
    Analysis analyze(VoiceFrame frame, bool classic);
    static float probability(const Input& input);

private:
    std::array<float, width> average{};
    bool initialized = false;
};

}
