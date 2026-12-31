// Exercise the production transitions without opening a microphone. Run with
// --gpu on CUDA hosts to require both models and test rapid switching.
#include "engine/cadence.hpp"
#include "engine/denoiser.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string_view>

namespace {
using namespace vocum;
using Block = std::array<float, hop>;

void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

void testReset() {
    cadence::Cadence filter;
    std::array<Block, 12> input{}, first{};
    std::mt19937 rng(41);
    for (auto& block : input)
        for (float& x : block) x = std::uniform_real_distribution<float>(-.2f, .2f)(rng);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) filter.reset();
        for (size_t i = 0; i < input.size(); ++i) {
            Gains t;
            for (int k = 0; k < bins; ++k) {
                const float nearOne = std::nextafter(1.f, 0.f);
                t[k] = i < 4 ? 1.f : i < 8 ? nearOne : float(k) / (bins - 1);
            }
            Block output;
            filter.process(input[i].data(), output.data(), 1.f, &t);
            for (float x : output) require(std::isfinite(x), "Non-finite output near unity");
            if (pass) require(first[i] == output, "Previous Cadence session leaked into a restart");
            else first[i] = output;
        }
    }
    std::puts("PASS exact Cadence restart and finite masks near unity");
}

void testSession(bool gpu) {
    constexpr auto c = Model::Cadence, t = Model::Temporal;
    // Include one-block visits, interrupted warmup and both directions of every pair.
    constexpr std::array order{c,c,t,c,t,c,c,c,t,t,t,t,c,t,c,t,t,c,t,t,t,c,c};
    for (float strength : {0.f, .85f, 1.f}) {
        Denoiser filter(c, true);
        require((filter.gpuIndex() >= 0) == gpu, "Unexpected processing device");
        if (!gpu) {
            bool locked = false;
            try { filter.setModel(t); }
            catch (const std::logic_error&) { locked = true; }
            require(locked, "CPU session allowed a CUDA-only model");
        }
        std::mt19937 rng(55);
        Block hot{}, quiet{}, emitted{};
        hot.fill(.25f);
        for (const auto model : {c, gpu ? t : c}) {
            filter.setModel(model);
            for (int i = 0; i < 9; ++i) filter.process(hot.data(), emitted.data(), strength);
            filter.resetStream();
            for (int i = 0; i < 4; ++i) {
                filter.process(quiet.data(), emitted.data(), strength);
                require(quiet == emitted, "Stale filter history after mute");
            }
        }
        Block previous{}, input{}, output{};
        for (size_t i = 0; i < order.size() * 5; ++i) {
            filter.setModel(gpu ? order[i % order.size()] : c);
            for (float& x : input)
                x = i % 7 == 2 ? 0.f : std::uniform_real_distribution<float>(-.2f, .2f)(rng);
            filter.process(input.data(), output.data(), strength);
            for (int j = 0; j < hop; ++j) {
                require(std::isfinite(output[j]), "Non-finite output during switch");
                if (strength == 0.f)
                    require(std::abs(output[j] - previous[j]) < 1.e-6f, "Lost alignment at 0% strength");
            }
            if (previous == Block{}) require(output == Block{}, "Sound on digitally muted input");
            previous = input;
        }
    }
    std::puts(gpu ? "PASS two-way live switching, alignment and exact mute"
                  : "PASS Cadence CPU session, model lock, alignment and exact mute");
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 2 || (argc == 2 && std::string_view(argv[1]) != "--gpu")) return 2;
    testReset();
    testSession(argc == 2);
}
