#pragma once
#include <algorithm>
#include <cmath>

namespace vocum {
// Preserve normal F32 headroom. A broken source must not feed infinities
// or NaNs into the private raw monitor, the filter or its meters.
inline float sanitize(float sample) {
    return std::isfinite(sample) ? std::clamp(sample, -2.f, 2.f) : 0.f;
}
}
