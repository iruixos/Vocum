#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace vocum::classifier {
template <size_t N, size_t M>
std::array<float, M> dense(const std::array<float, N>& x, const float (&weights)[N * M],
                           const float (&bias)[M]) {
    std::array<float, M> result{};
    for (size_t j = 0; j < M; ++j) {
        float sum = bias[j];
        for (size_t i = 0; i < N; ++i)
            sum += x[i] * weights[j * N + i];
        result[j] = M == 1 ? sum : std::max(0.f, sum);
    }
    return result;
}

template <size_t N, size_t A, size_t B>
float predict(const std::array<float, N>& input, const float (&mean)[N], const float (&inverseScale)[N],
              const float (&weights0)[N * A], const float (&bias0)[A], const float (&weights1)[A * B],
              const float (&bias1)[B], const float (&weights2)[B], const float (&bias2)[1]) {
    std::array<float, N> x{};
    for (size_t i = 0; i < N; ++i) {
        if (!std::isfinite(input[i])) return 0.f;
        x[i] = std::clamp((input[i] - mean[i]) * inverseScale[i], -6.f, 6.f);
    }
    const auto first = dense(x, weights0, bias0);
    const auto second = dense(first, weights1, bias1);
    return 1.f / (1.f + std::exp(-dense(second, weights2, bias2)[0]));
}
}
