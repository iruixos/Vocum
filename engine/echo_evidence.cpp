#include "echo_evidence.hpp"
#include <algorithm>
#include <cmath>

namespace vocum {
EchoEvidence::Input EchoEvidence::analyze(const Gains& error, const Gains& echo, float coherence, float direct,
                                          float residualScale, float leak) {
    constexpr float eps = 1.e-9f;
    constexpr int bands[] = {0, 4, 8, 13, 20, 29, 40, 56, 80, 110, 160, 240, 480};
    Input v{};
    float totalA = eps, totalB = eps, similarity = 0;
    for (int b = 0; b < 12; ++b) {
        float a = eps, r = eps;
        for (int k = bands[b]; k < bands[b + 1]; ++k) {
            a += error[k];
            r += echo[k];
            similarity += std::sqrt(error[k] * echo[k]);
        }
        totalA += a;
        totalB += r;
        v[b] = a;
        v[b + 12] = r;
    }
    float positive = 0.f;
    for (int b = 0; b < 12; ++b) {
        const float a = v[b], r = v[b + 12];
        if (a > r) positive += a;
        v[b] = std::log2(a / totalA);
        v[b + 12] = std::log2(r / totalB);
    }
    v[24] = std::log2(totalA);
    v[25] = std::log2(totalA / totalB);
    v[26] = positive / totalA;
    v[27] = similarity / std::sqrt(totalA * totalB);
    v[28] = coherence;
    v[29] = direct;
    v[30] = std::min(residualScale, 2.f);
    v[31] = std::sqrt(leak);
    for (int k = 0; k < 32; ++k) {
        v[32 + k] = history[k];
        history[k] += .21f * (v[k] - history[k]);
    }
    return v;
}
}
