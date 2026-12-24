// Exercise the actual callback code without connecting to a sound server.
#include "../audio/routing.cpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace vocum;

void require(bool ok, const char* reason) {
    if (!ok) {
        std::fprintf(stderr, "Playout failed: %s\n", reason);
        std::exit(1);
    }
}

struct Sink {
    Queue q;
    Playout state;
    std::vector<float> out;
    spa_chunk chunk{};
    spa_data data{};
    size_t produced = 0, consumed = 0;

    void submit(size_t count) {
        while (count--) {
            std::array<float, frame_size> in;
            for (float& v: in) v = ++produced;
            q.push(in.data(), in.size());
        }
    }
    void play(size_t period) {
        out.resize(period);
        data.chunk = &chunk;
        data.data = out.data();
        data.maxsize = out.size() * sizeof(float);
        require(play_chunk(q, state, data, period) == period, "wrong callback size");
        require(chunk.size == period*sizeof(float), "wrong SPA byte count");
        bool any = false;
        for (float v: out) {
            if (v != 0) {
                require(v == ++consumed, "output reordered, skipped or duplicated");
                any = true;
            }
        }
        require(bool(chunk.flags & SPA_CHUNK_FLAG_EMPTY) == !any, "wrong SPA empty flag");
    }
};

void checkChunks() {
    Queue q;
    std::array<float, 4> in{1, 2, 3, 4}, out{};
    spa_chunk chunk{};
    spa_data data{};
    data.chunk = &chunk;
    data.data = in.data();
    data.maxsize = sizeof(in);
    chunk.size = sizeof(in);
    chunk.offset = sizeof(in) + sizeof(float);
    require(capture_chunk(q, data), "valid wrapped buffer");
    require(q.pop(out.data(), 4) == 4 && out == std::array<float, 4>{2, 3, 4, 1}, "wrapped samples");
    for (auto flag : {SPA_CHUNK_FLAG_EMPTY, SPA_CHUNK_FLAG_CORRUPTED}) {
        chunk.flags = flag;
        require(capture_chunk(q, data) && q.pop(out.data(), 4) == 4 && out == std::array<float, 4>{},
                "stale data must never be captured");
    }
    chunk.flags = 0;
    chunk.offset = 1;
    require(!capture_chunk(q, data), "misaligned offset");
    chunk.offset = 0;
    chunk.size = sizeof(float) + 1;
    require(!capture_chunk(q, data), "partial sample");
    chunk.size = sizeof(in);
    chunk.stride = 8;
    require(!capture_chunk(q, data), "unexpected stride");
    chunk.stride = sizeof(float);
    data.data = reinterpret_cast<char*>(in.data()) + 1;
    require(!capture_chunk(q, data) && !q.size(), "misaligned data");
    q.push(in.data(), in.size());
    Playout state;
    for (void* buffer : {data.data, static_cast<void*>(nullptr)}) {
        data.data = buffer;
        chunk.size = sizeof(in);
        chunk.flags = 0;
        require(!play_chunk(q, state, data, 4) && !chunk.size && chunk.flags == SPA_CHUNK_FLAG_EMPTY &&
                q.size() == in.size(), "invalid destination leaked data or consumed samples");
    }
    data.data = out.data();
    require(play_chunk(q, state, data, UINT64_MAX) == out.size() && chunk.size == sizeof(out),
            "host request clamped to mapped buffer");
    std::puts("PASS wrapped, empty, corrupt, misaligned, partial, missing and oversized PipeWire buffers");
}

int main() {
    HeadphoneMix mix;
    std::array<float, frame_size> raw{}, filtered{};
    raw.fill(-.8f);
    filtered.fill(.8f);
    require(mix.select(raw.data(), filtered.data(), true) == raw.data(), "first raw block was altered");
    for (bool original : {false, true}) {
        const float* blended = mix.select(raw.data(), filtered.data(), original);
        require(blended[0] == (original ? .8f : -.8f) && blended[frame_size - 1] == -blended[0],
                "source switch must finish in one hop");
        for (size_t i = 1; i < frame_size; ++i) {
            require(std::abs(blended[i] - blended[i-1]) < .0034f, "headphone source discontinuity");
            require(filtered[i] == .8f && raw[i] == -.8f, "headphone switch changed outgoing audio");
        }
        require(mix.select(raw.data(), filtered.data(), original) == (original ? raw.data() : filtered.data()),
                "steady headphone source must stay transparent");
    }
    std::puts("PASS isolated, click-free headphone source transitions within one block");
    raw = {NAN, INFINITY, -INFINITY, -1.e20f, 1.e20f, 1.2f};
    for (float& sample : raw) sample = sanitize(sample);
    require(raw[0] == 0 && raw[1] == 0 && raw[2] == 0 && raw[3] == -2 && raw[4] == 2 && raw[5] == 1.2f,
            "invalid raw samples or lost headroom");
    for (bool original : {true, false, true}) {
        const float* samples = mix.select(raw.data(), filtered.data(), original);
        for (size_t i = 0; i < frame_size; ++i)
            require(std::isfinite(samples[i]) && std::abs(samples[i]) <= 2.f && filtered[i] == .8f,
                    "invalid headphone samples or edits to the virtual microphone");
    }
    std::puts("PASS invalid raw samples removed before headphone playback and source switches");
    checkChunks();
    for (size_t period: {64, 96, 128, 192, 240, 256, 320, 441, 480, 512, 960, 1024, 2048, 4096, 6144, 8192}) {
        for (size_t offset = 0; offset < frame_size; offset += 13) {
            Sink s;
            size_t residual = offset;
            for (int block = 0; block < 140; ++block) {
                residual += period;
                s.submit(residual / frame_size);
                residual %= frame_size;
                auto before = s.consumed;
                s.play(period);
                if (before) require(s.consumed == before + period, "unexpected gap");
                require(!s.state.underruns, "startup underrun");
            }
            require(s.consumed > 120 * period, "startup too long");
            while (s.state.playing) s.play(period);
            require(s.state.underruns == 1, "starvation should leave no old samples");
            for (int block = 0; block < 40; ++block) {
                residual += period;
                s.submit(residual / frame_size);
                residual %= frame_size;
                s.play(period);
            }
            require(s.state.playing && s.state.underruns == 1, "second underrun after recovery");
        }
    }
    Sink s;
    s.submit(2);
    s.play(256);
    for (int i = 0; i < 5; ++i) s.play(256);
    require(s.state.underruns == 1 && s.state.recovery, "starvation should re-prime once");
    s.submit(1);
    s.play(256);
    require(!s.state.playing, "recovery buffer too short");
    s.submit(1);
    s.play(256);
    require(s.state.playing && s.state.underruns == 1, "failed to restart");
    s.state.reset();
    require(!s.state.recovery && !s.state.playing && !s.state.startup, "stale connection state");
    std::puts("PASS 16 graph periods through 8192 frames, 37 alignments, continuous samples, recovery and reset");
}
