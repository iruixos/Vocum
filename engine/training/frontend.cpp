// Expose the production feature extractor to the offline trainer and evaluator.
#include "../spectrum.hpp"
#include <algorithm>
extern "C" {
int feature_count() { return vocum::features; }
void* new_spectrum() { return new vocum::Spectrum; }
void delete_spectrum(vocum::Spectrum* s) { delete s; }
void extract(vocum::Spectrum* s, const float* samples, float* features, float* power) {
    s->analyze(samples);
    for (const auto& row : s->observations) features = std::copy(row.begin(), row.end(), features);
    std::copy(s->power.begin(), s->power.end(), power);
}
}
