#include "activity.hpp"
#include "activity_weights.hpp"
#include "classifier.hpp"

namespace vocum {
float Activity::probability(const Input& input) {
    using namespace activity_weights;
    return classifier::predict(input, mean, inverseScale, weights0, bias0, weights1, bias1, weights2, bias2);
}
}
