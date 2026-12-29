#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
#include <sys/mman.h>

namespace vocum {

// One private, explicitly started session. Neither track is ever sent to the
// GUI, the virtual source or a file. The helper exits when the check closes.
class MicCheck {
public:
    static constexpr size_t hop = 480, blocks = 1000, samples = hop * blocks;
    enum class Play { None, Stop, Original, Filtered };
    struct Result {
        double quietDb = -100, reduction = 0, voiceDb = -100, change = 0;
        bool quiet = false, speech = false, passed = false, silence = false;
        bool clippedIn = false, clippedOut = false;
    };

    MicCheck() : tracks(std::make_unique_for_overwrite<Tracks>()) {
        // Best effort on hosts with a low locked-memory limit. The mapping is
        // page-aligned and private to this allocation.
        madvise(tracks.get(), sizeof(Tracks), MADV_DONTDUMP);
        locked = mlock(tracks.get(), sizeof(Tracks)) == 0;
    }
    ~MicCheck() {
        explicit_bzero(tracks.get(), sizeof(Tracks));
        if (locked) munlock(tracks.get(), sizeof(Tracks));
    }
    MicCheck(const MicCheck&) = delete;
    MicCheck& operator=(const MicCheck&) = delete;

    size_t recorded() const { return frames ? frames - 1 : 0; }
    bool complete() const { return recorded() == blocks; }

    void append(const float* input, const float* output) {
        if (complete()) return;
        // Both filters output the previous hop. Keep the first input
        // and final delayed output, discarding only the unmatched halves.
        if (frames < blocks) std::copy_n(input, hop, tracks->raw.begin() + frames * hop);
        if (frames) std::copy_n(output, hop, tracks->wet.begin() + (frames - 1) * hop);
        ++frames;
    }
    const float* track(Play choice) const {
        if (!complete()) return nullptr;
        if (choice == Play::Original) return tracks->raw.data();
        if (choice == Play::Filtered) return tracks->wet.data();
        return nullptr;
    }

    Result measure() const {
        Result result;
        if (!complete()) return result;
        // Matched 100 ms windows. Ignore settling time and the transition at
        // two seconds. Never present the numerical floor as measured silence.
        constexpr size_t width = 10 * hop;
        struct Pair { double raw = 0, wet = 0; };
        std::array<Pair, samples / width> windows{};
        for (size_t i = 0; i < samples; ++i) {
            const double x = tracks->raw[i], y = tracks->wet[i];
            result.clippedIn |= std::abs(x) >= .999;
            result.clippedOut |= std::abs(y) >= .999;
            windows[i / width].raw += x * x / width;
            windows[i / width].wet += y * y / width;
        }
        const auto db = [](double p) { return 10 * std::log10(std::max(p, 1.e-10)); };
        auto byInput = [](Pair a, Pair b) { return a.raw < b.raw; };
        std::sort(windows.begin() + 2, windows.begin() + 19, byInput);
        Pair quiet;
        for (int i = 6; i < 15; ++i) {
            quiet.raw += windows[i].raw / 9;
            quiet.wet += windows[i].wet / 9;
        }
        result.quietDb = db(quiet.raw);
        result.quiet = quiet.raw > 1.e-9 && db(windows[16].raw) - db(windows[4].raw) <= 12;
        result.silence = quiet.wet <= 1.e-10;
        result.reduction = result.quietDb - db(quiet.wet);

        Pair voice;
        int count = 0;
        for (size_t i = 24; i < windows.size(); ++i) {
            const auto w = windows[i];
            if (w.raw < std::max(1.e-6, quiet.raw * 10)) continue;
            voice.raw += w.raw;
            voice.wet += w.wet;
            ++count;
        }
        result.speech = count >= 5;
        if (result.speech) {
            result.passed = voice.wet / count > 1.e-10;
            result.voiceDb = db(voice.wet / count);
            result.change = result.voiceDb - db(voice.raw / count);
        }
        return result;
    }

private:
    struct alignas(4096) Tracks {
        std::array<float, samples> raw, wet;
    };
    std::unique_ptr<Tracks> tracks;
    size_t frames = 0;
    bool locked = false;
};
}
