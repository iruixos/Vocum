#include "echo_evidence.hpp"
#include "echo_weights.hpp"
#include "classifier.hpp"

namespace vocum {
float EchoEvidence::probability(const Input& input) {
    using namespace echo_weights;
    return classifier::predict(input, mean, inverseScale, weights0, bias0, weights1, bias1, weights2, bias2);
}
}
