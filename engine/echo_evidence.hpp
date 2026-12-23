#pragma once
#include "spectrum.hpp"

namespace vocum {

// Statistical evidence of leakage after the linear echo filter. The echo
// reference and residual are already available in these matching windows.
class EchoEvidence {
public:
    using Input = std::array<float, 64>;
    Input analyze(const Gains& error, const Gains& echo, float coherence, float direct, float residualScale,
                  float leak);
    static float probability(const Input& input);

private:
    std::array<float, 32> history{};
};

}
