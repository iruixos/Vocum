#include "routing.hpp"
#include "engine/sample.hpp"

#include <pipewire/pipewire.h>
#include <pipewire/extensions/metadata.h>
#include <spa/param/audio/format-utils.h>
#include <spa/utils/json.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace vocum {
namespace {

constexpr size_t frame_size = 480;
constexpr size_t reserve_frames = frame_size + 96; // hop plus 2 ms of scheduling margin
constexpr size_t max_quantum = 8192;
// A full graph cycle may arrive with a partial inference hop still queued.
constexpr size_t queue_capacity = max_quantum + frame_size + reserve_frames;
constexpr char source_name[] = "vocum.microphone";
constexpr char capture_name[] = "vocum.capture";
using Clock = std::chrono::steady_clock;

void check(int result, const char* action) {
    if (result < 0)
        throw std::runtime_error(std::string(action) + ": " + std::strerror(-result));
}

// The PipeWire main loop and worker access these queues with the loop lock held.
// A slow consumer loses the oldest samples, keeping latency bounded during an overload.
class Queue {
public:
    size_t size() const { return count_; }
    uint64_t dropped() const { return dropped_; }
    void clear() { head_ = count_ = 0; }
    void discard(size_t length) { advance(std::min(length, count_)); }

    void push(const float* samples, size_t length) {
        if (length > data_.size() - count_) dropped_ += length - (data_.size() - count_);
        if (length >= data_.size()) {
            samples += length - data_.size();
            length = data_.size();
            clear();
        }
        if (length > data_.size() - count_) {
            size_t discard = length - (data_.size() - count_);
            advance(discard);
        }
        size_t tail = (head_ + count_) % data_.size();
        size_t first = std::min(length, data_.size() - tail);
        std::copy_n(samples, first, data_.begin() + tail);
        std::copy_n(samples + first, length - first, data_.begin());
        count_ += length;
    }

    size_t pop(float* dst, size_t length) {
        length = std::min(length, count_);
        size_t first = std::min(length, data_.size() - head_);
        std::copy_n(data_.begin() + head_, first, dst);
        std::copy_n(data_.begin(), length - first, dst + first);
        advance(length);
        return length;
    }
private:
    void advance(size_t n) {
        head_ = (head_ + n) % data_.size();
        count_ -= n;
    }
    std::array<float, queue_capacity> data_{};
    size_t head_ = 0;
    size_t count_ = 0;
    uint64_t dropped_ = 0;
};

// SPA offsets can wrap within mapped buffers. Empty chunks still advance the
// stream clock, and must produce silence even if their backing memory is stale.
bool capture_chunk(Queue& queue, const spa_data& plane) {
    if (!plane.chunk || !plane.maxsize) return false;
    size_t bytes = std::min(plane.chunk->size, plane.maxsize);
    size_t sample_count = bytes / sizeof(float);
    if (!sample_count) return false;
    if (plane.chunk->flags & (SPA_CHUNK_FLAG_EMPTY | SPA_CHUNK_FLAG_CORRUPTED)) {
        static constexpr std::array<float, queue_capacity> silence{};
        queue.push(silence.data(), std::min(sample_count, silence.size()));
        return true;
    }
    // Only packed mono F32 was negotiated. Do not interpret a malformed
    // buffer as samples or read a partial float at a wrapped boundary.
    if (!plane.data || reinterpret_cast<std::uintptr_t>(plane.data) % alignof(float) ||
        bytes % sizeof(float) || plane.maxsize % sizeof(float) ||
        (plane.chunk->stride != 0 && plane.chunk->stride != int(sizeof(float)))) return false;
    size_t offset = plane.chunk->offset % plane.maxsize;
    if (offset % sizeof(float)) return false;
    const auto* samples = static_cast<const float*>(plane.data);
    size_t first = std::min(sample_count, (plane.maxsize - offset) / sizeof(float));
    queue.push(samples + offset / sizeof(float), first);
    queue.push(samples, sample_count - first);
    return true;
}

// Keep the first samples of speech even when a 480-sample inference hop
// straddles a graph cycle. Count elapsed graph samples after the first hop.
// At most one partial hop can be waiting in the capture queue. Only consume
// samples actually delivered, using a short silent prefix in the first buffer.
struct Playout {
    size_t startup = 0;
    bool playing = false;
    bool recovery = false;
    int underruns = 0;

    void reset() {
        startup = 0;
        playing = recovery = false;
    }

    size_t prefix(size_t queued, size_t frames) {
        if (playing) return 0;
        if (!queued || !frames) return frames;
        if (recovery && frames <= max_quantum / 2) {
            // A slow worker gets the original full-quantum startup buffer.
            playing = queued >= frames + frame_size;
            return playing ? 0 : frames;
        }
        // Two very large cycles won't fit together. Re-prime those with
        // the normal startup margin instead of discarding the first cycle.
        size_t elapsed = std::clamp(startup, queued, queued + frame_size - 1);
        startup = elapsed + frames;
        if (elapsed <= reserve_frames) return frames;
        size_t available = std::min(queued, elapsed - reserve_frames);
        playing = true;
        return frames - std::min(frames, available);
    }
};

size_t play_chunk(Queue& queue, Playout& state, spa_data& plane, uint64_t requested) {
    if (!plane.chunk) return 0;
    plane.chunk->offset = 0;
    plane.chunk->stride = sizeof(float);
    plane.chunk->size = 0;
    plane.chunk->flags = SPA_CHUNK_FLAG_EMPTY;
    if (!plane.data || reinterpret_cast<std::uintptr_t>(plane.data) % alignof(float) ||
        plane.maxsize < sizeof(float)) return 0;
    size_t capacity = plane.maxsize / sizeof(float);
    size_t frames = requested ? std::min<uint64_t>(requested, capacity) : capacity;
    size_t prefix = state.prefix(queue.size(), frames);
    auto* destination = static_cast<float*>(plane.data);
    std::fill_n(destination, prefix, 0.0f);
    size_t filled = queue.pop(destination + prefix, frames - prefix);
    if (prefix + filled < frames) {
        std::fill(destination + prefix + filled, destination + frames, 0.0f);
        state.startup = 0;
        state.playing = false;
        state.recovery = true;
        ++state.underruns;
    }
    plane.chunk->size = frames * sizeof(float);
    plane.chunk->flags = filled ? SPA_CHUNK_FLAG_NONE : SPA_CHUNK_FLAG_EMPTY;
    return frames;
}

// Each consumer can pause, reconnect or request a different graph quantum.
struct AudioOutput {
    pw_stream* stream = nullptr;
    Queue queue;
    Playout state;
    const std::atomic<unsigned>* generation = nullptr;
    unsigned accepted = 0;
    int quantum = 0;
    const float* review = nullptr;
    size_t played = 0;

    void reset() {
        queue.clear();
        state.reset();
    }
    void push(const float* samples) {
        if (stream && pw_stream_get_state(stream, nullptr) == PW_STREAM_STATE_STREAMING)
            queue.push(samples, frame_size);
    }
    size_t fill(spa_data& plane, uint64_t requested) {
        if (generation && ((accepted & 1u) || accepted != generation->load())) reset();
        if (!review) return play_chunk(queue, state, plane, requested);
        // The input stream has been destroyed. Only the chosen recording
        // can reach this private output, including the final partial block.
        if (!plane.chunk) return 0;
        if (!plane.data) {
            plane.chunk->size = 0;
            plane.chunk->flags = SPA_CHUNK_FLAG_EMPTY;
            return 0;
        }
        const size_t capacity = plane.maxsize / sizeof(float);
        const size_t frames = requested ? std::min<uint64_t>(requested, capacity) : capacity;
        const size_t n = std::min(frames, MicCheck::samples - played);
        std::memcpy(plane.data, review + played, n * sizeof(float));
        std::memset(static_cast<char*>(plane.data) + n * sizeof(float), 0, (frames - n) * sizeof(float));
        played += n;
        plane.chunk->offset = 0;
        plane.chunk->stride = sizeof(float);
        plane.chunk->size = frames * sizeof(float);
        plane.chunk->flags = n ? SPA_CHUNK_FLAG_NONE : SPA_CHUNK_FLAG_EMPTY;
        return frames;
    }
    void publish() {
        auto* buf = pw_stream_dequeue_buffer(stream);
        if (!buf) return;
        if (buf->buffer->n_datas) {
            auto& plane = buf->buffer->datas[0];
            buf->size = quantum = fill(plane, buf->requested);
            // A control can arrive while the callback is copying samples.
            if (generation && generation->load() != accepted && buf->size) {
                std::memset(plane.data, 0, plane.chunk->size);
                plane.chunk->flags = SPA_CHUNK_FLAG_EMPTY;
            }
        }
        pw_stream_queue_buffer(stream, buf);
    }
};

// The raw and filtered signals can differ in phase and by as much as
// 24 dB of manual trim. Crossfade only on a live headphone source change,
// using the current block. Neither input nor virtual-mic samples are edited.
struct HeadphoneMix {
    std::optional<bool> previous;
    std::array<float, frame_size> fade{};

    const float* select(const float* input, const float* filtered, bool raw) {
        const float* next = raw ? input : filtered;
        const bool switching = previous && *previous != raw;
        previous = raw;
        if (!switching) return next;
        const float* from = raw ? filtered : input;
        for (size_t i = 0; i < frame_size; ++i) {
            const float t = float(i) / (frame_size - 1);
            fade[i] = (1.f - t) * from[i] + t * next[i];
        }
        return fade.data();
    }
};

struct MonitorUpdate {
    bool enabled;
    std::string error;
};

// All server events, including stream process events, run on this loop. Audio
// callbacks just copy buffers. Model inference runs independently on the caller.
class Connection {
public:
    ~Connection() {
        if (started) pw_thread_loop_stop(loop);
        close_monitor();
        close_reference();
        close_metadata();
        if (capture) spa_hook_remove(&capture_hook);
        spa_hook_remove(&output_hook);
        spa_hook_remove(&registry_hook);
        spa_hook_remove(&core_hook);
        if (capture) pw_stream_destroy(capture);
        if (output.stream) pw_stream_destroy(output.stream);
        if (registry) pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
        if (core) pw_core_disconnect(core);
        if (context) pw_context_destroy(context);
        if (loop) pw_thread_loop_destroy(loop);
    }

    void initialize_client() {
        static std::once_flag initialized;
        std::call_once(initialized, [] { pw_init(nullptr, nullptr); });
        loop = pw_thread_loop_new("vocum-pipewire", nullptr);
        if (!loop) throw std::runtime_error("Could not create the PipeWire event loop.");
        context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
        if (!context) throw std::runtime_error("Could not initialize the PipeWire client.");
    }

    void open(bool discover_default = false) {
        read_default = discover_default;
        initialize_client();
        core = pw_context_connect(context, pw_properties_new(PW_KEY_APP_NAME, "Vocum", nullptr), 0);
        if (!core)
            throw std::runtime_error(std::string("Cannot connect to PipeWire. Check your user audio session: ") +
                                     std::strerror(errno));
        pw_core_add_listener(core, &core_hook, &core_events, this);
        registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        if (!registry) throw std::runtime_error("PipeWire registry is unavailable.");
        pw_registry_add_listener(registry, &registry_hook, &registry_events, this);
        sync_seq = pw_core_sync(core, PW_ID_CORE, 0);
        check(sync_seq, "Synchronizing with PipeWire");
        check(pw_thread_loop_start(loop), "Starting the PipeWire event loop");
        started = true;
    }

    void lock() { pw_thread_loop_lock(loop); }
    void unlock() { pw_thread_loop_unlock(loop); }
    void wait() {
        timespec until{};
        pw_thread_loop_get_time(loop, &until, 100000000); // Check a stop request at least every 100 ms.
        pw_thread_loop_timed_wait_full(loop, &until);
    }
    void raise_error() const {
        if (!error.empty()) throw std::runtime_error(error);
    }
    void sync() {
        auto deadline = Clock::now() + std::chrono::seconds(3);
        while (!synced) {
            raise_error();
            if (Clock::now() >= deadline) throw std::runtime_error("PipeWire did not respond to device discovery.");
            wait();
        }
        raise_error();
    }

    struct Node {
        InputDevice device;
        std::string serial;
    };
    std::map<uint32_t, Node> inputs;
    bool source_exists = false;
    std::string default_source;

    std::vector<InputDevice> devices() const {
        std::map<std::string, size_t> counts;
        for (const auto& [_, node] : inputs) ++counts[node.device.id];
        std::vector<InputDevice> result;
        for (const auto& [_, node] : inputs) {
            const auto& device = node.device;
            // A node.name is also the saved login identity. Never pick one
            // of two competing nodes just because it was registered first.
            if (counts[device.id] == 1)
                result.push_back({device.id, device.name, device.id == default_source});
        }
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            return a.name == b.name ? a.id < b.id : a.name < b.name;
        });
        return result;
    }

    // A node latency request lets PipeWire negotiate the graph period.
    // Never force a quantum or modify the server's persistent settings.
    const char* latency = "480/48000";
    void connect_audio(const std::string& id, bool listen_only, bool low_latency) {
        if (low_latency) latency = "128/48000";
        if (source_exists)
            throw std::runtime_error("Vocum Microphone already exists. Stop the other Vocum session first.");
        auto matches = [&](const auto& item) { return item.second.device.id == id; };
        auto found = std::find_if(inputs.begin(), inputs.end(), matches);
        if (found == inputs.end()) throw std::runtime_error("The selected microphone is unavailable. Refresh the inputs.");
        if (std::count_if(inputs.begin(), inputs.end(), matches) != 1)
            throw std::runtime_error("Multiple inputs share the saved microphone ID. Reconnect the device and refresh.");
        target_id = found->first;
        // Pin capture to this device instance, even if its name is reused on hotplug.
        const auto& serial = found->second.serial;
        auto* capture_props = pw_properties_new(
            PW_KEY_NODE_NAME, capture_name, PW_KEY_MEDIA_NAME, "Vocum capture",
            PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Communication",
            PW_KEY_TARGET_OBJECT, serial.empty() ? id.c_str() : serial.c_str(),
            "node.dont-fallback", "true", "node.dont-move", "true", PW_KEY_NODE_DONT_RECONNECT, "true",
            PW_KEY_NODE_GROUP, "vocum.processing", PW_KEY_NODE_LATENCY, latency, nullptr);
        add_stream(capture, capture_hook, capture_events, "Vocum capture", capture_props, PW_DIRECTION_INPUT,
                   PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_DONT_RECONNECT);
        if (listen_only) return;
        auto* source_props = pw_properties_new(
            PW_KEY_NODE_NAME, source_name, PW_KEY_NODE_DESCRIPTION, "Vocum Microphone",
            PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_CLASS, "Audio/Source",
            PW_KEY_NODE_VIRTUAL, "true", PW_KEY_OBJECT_LINGER, "false",
            PW_KEY_PRIORITY_SESSION, "-1", PW_KEY_NODE_GROUP, "vocum.processing",
            PW_KEY_NODE_LATENCY, latency, nullptr);
        add_stream(output.stream, output_hook, output_events, "Vocum Microphone", source_props, PW_DIRECTION_OUTPUT, 0);
    }

    bool initialized_audio() const {
        return pw_stream_get_state(capture, nullptr) == PW_STREAM_STATE_STREAMING &&
               (!output.stream || pw_stream_get_state(output.stream, nullptr) >= PW_STREAM_STATE_PAUSED) &&
               input_received;
    }
    int underruns() const { return output.state.underruns; }
    void change_buffers(bool normal) {
        latency = normal ? "480/48000" : "128/48000";
        const spa_dict_item item = SPA_DICT_ITEM_INIT(PW_KEY_NODE_LATENCY, latency);
        const spa_dict properties = SPA_DICT_INIT(&item, 1);
        for (auto* stream : {capture, output.stream, reference, monitor.stream})
            if (stream) pw_stream_update_properties(stream, &properties);
    }
    void attach(const std::atomic<unsigned>& generation) {
        output.generation = monitor.generation = &generation;
    }
    void snapshot(StreamStatus& status) const {
        status.underruns = output.state.underruns;
        status.lost = captured.dropped() + output.queue.dropped();
        status.queued = captured.size() + output.queue.size();
        status.quantum = output.quantum;
    }
    void invalidate(unsigned epoch) {
        captured.clear();
        played.clear();
        output.reset();
        monitor.reset();
        headphones = {};
        output.accepted = monitor.accepted = epoch;
        // The first capture buffer can straddle the unmute instant.
        skip_input = !(epoch & 1u);
    }
    void describe(const std::string& setup) {
        if (setup.empty() || !output.stream) return;
        const spa_dict_item item = SPA_DICT_ITEM_INIT("vocum.sampler.v1", setup.c_str());
        const spa_dict properties = SPA_DICT_INIT(&item, 1);
        // A server ignoring this optional property must never interrupt a call.
        pw_stream_update_properties(output.stream, &properties);
    }
    Queue captured;
    // The two capture callbacks can arrive in either order. Give a late
    // playback block a fraction of the existing 2 ms scheduling margin.
    // The worker releases the loop lock while waiting. The microphone
    // timestamp bounds the entire cycle, including multi-hop buffers.
    void match_playback() {
        if (played.size() >= captured.size() || pw_stream_get_state(reference, nullptr) != PW_STREAM_STATE_STREAMING)
            return;
        const auto remaining = last_input + std::chrono::microseconds(250) - Clock::now();
        if (remaining <= Clock::duration::zero()) return;
        timespec until{};
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count();
        if (pw_thread_loop_get_time(loop, &until, ns) < 0) return;
        waiting_for_playback = true;
        pw_thread_loop_timed_wait_full(loop, &until);
        waiting_for_playback = false;
    }

    bool take_frame(float* input, float* playback) {
        if (!reference) {
            captured.pop(input, frame_size);
            return false;
        }
        match_playback();
        // When streams start or change, align the most recent samples
        // and zero-fill any missing leading reference. Never stall input.
        size_t pending = captured.size();
        if (played.size() > pending) played.discard(played.size() - pending);
        size_t missing = std::min(frame_size, pending - played.size());
        std::fill_n(playback, missing, 0.0f);
        size_t filled = missing + played.pop(playback + missing, frame_size - missing);
        std::fill(playback + filled, playback + frame_size, 0.0f);
        captured.pop(input, frame_size);
        return reference && pw_stream_get_state(reference, nullptr) == PW_STREAM_STATE_STREAMING;
    }
    void submit(const float* filtered, const float* input, bool raw) {
        output.push(filtered);
        if (monitor.stream) monitor.push(headphones.select(input, filtered, raw));
    }
    void finish_capture() {
        spa_hook_remove(&capture_hook);
        pw_stream_destroy(capture);
        capture = nullptr;
        target_id = PW_ID_ANY;
        captured.clear();
    }
    void select_review(const float* samples) {
        close_monitor();
        monitor.review = samples;
        monitor.played = 0;
    }
    size_t played_samples() const { return monitor.played; }
    Clock::time_point last_input = Clock::now();

    std::optional<MonitorUpdate> update_monitor(MonitorControl::Request request) {
        if (request == MonitorControl::Request::Disable) {
            close_monitor();
            return MonitorUpdate{false, {}};
        }
        if (request == MonitorControl::Request::Enable && !monitor.stream) {
            // Keep only capture and the virtual mic in vocum.processing.
            // Grouping either playback stream with them can reschedule
            // the microphone by a whole quantum on each Listen toggle.
            auto* props = pw_properties_new(
                PW_KEY_NODE_NAME, "vocum.monitor", PW_KEY_MEDIA_NAME, "Vocum monitor",
                PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                PW_KEY_MEDIA_CLASS, "Stream/Output/Audio", PW_KEY_NODE_LATENCY, latency,
                PW_KEY_NODE_DONT_RECONNECT, "true", nullptr);
            monitor_wait_start = Clock::now();
            try {
                add_stream(monitor.stream, monitor_hook, monitor_events, "Vocum monitor", props,
                           PW_DIRECTION_OUTPUT, PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_DONT_RECONNECT);
            } catch (const std::runtime_error& e) {
                close_monitor();
                return MonitorUpdate{false, std::string("Could not start listening. ") + e.what()};
            }
        }
        if (!monitor.stream) return std::nullopt;
        const char* detail = nullptr;
        auto state = pw_stream_get_state(monitor.stream, &detail);
        if (state == PW_STREAM_STATE_STREAMING) {
            if (!monitor_announced || request == MonitorControl::Request::Enable) {
                monitor_announced = true;
                return MonitorUpdate{true, {}};
            }
        } else if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED ||
                   Clock::now() - monitor_wait_start >= std::chrono::seconds(5)) {
            std::string message = "Could not play the microphone. Check your audio output and try again.";
            if (detail && *detail) message += std::string(" ") + detail;
            close_monitor();
            return MonitorUpdate{false, std::move(message)};
        }
        return std::nullopt;
    }

    void update_reference(bool wanted) {
        // Listening plays the filtered voice on the default output. Learning that
        // as echo would cancel the speaker, so the filter holds until it ends.
        if (!wanted || monitor.stream) {
            close_reference();
            return;
        }
        if (reference) {
            auto state = pw_stream_get_state(reference, nullptr);
            if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
                close_reference();
                reference_retry = Clock::now() + std::chrono::seconds(2);
            }
            return;
        }
        if (Clock::now() < reference_retry) return;
        // Follow the default output, and stay passive so an idle sink can suspend.
        auto* props = pw_properties_new(
            PW_KEY_NODE_NAME, "vocum.echo-reference", PW_KEY_MEDIA_NAME, "Vocum echo reference",
            PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture",
            PW_KEY_STREAM_CAPTURE_SINK, "true", PW_KEY_NODE_PASSIVE, "true",
            PW_KEY_NODE_LATENCY, latency, nullptr);
        try {
            add_stream(reference, reference_hook, reference_events, "Vocum echo reference", props,
                       PW_DIRECTION_INPUT, PW_STREAM_FLAG_AUTOCONNECT);
        } catch (const std::runtime_error&) {
            close_reference();
            reference_retry = Clock::now() + std::chrono::seconds(2);
        }
    }

private:
    void close_reference() {
        played.clear();
        if (!reference) return;
        spa_hook_remove(&reference_hook);
        pw_stream_destroy(reference);
        reference = nullptr;
    }
    void close_monitor() {
        if (!monitor.stream) return;
        spa_hook_remove(&monitor_hook);
        pw_stream_destroy(monitor.stream);
        monitor.stream = nullptr;
        monitor.reset();
        headphones.previous.reset();
        monitor_announced = false;
    }
    void notify() { pw_thread_loop_signal(loop, false); }
    void fail(std::string message) {
        if (error.empty()) error = std::move(message);
        notify();
    }
    void add_stream(pw_stream*& stream, spa_hook& listener, const pw_stream_events& events,
                    const char* name, pw_properties* props, pw_direction dir, int flags) {
        stream = pw_stream_new(core, name, props);
        if (!stream) throw std::runtime_error("Could not create the PipeWire audio stream.");
        pw_stream_add_listener(stream, &listener, &events, this);
        alignas(8) uint8_t storage[256];
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage, sizeof(storage));
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.rate = 48000;
        info.channels = 1;
        info.position[0] = SPA_AUDIO_CHANNEL_MONO;
        const spa_pod* format = spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info);
        check(pw_stream_connect(stream, dir, PW_ID_ANY,
                                static_cast<pw_stream_flags>(flags | PW_STREAM_FLAG_MAP_BUFFERS),
                                &format, 1), "Connecting audio stream");
    }

    static void done(void* data, uint32_t id, int seq) {
        auto& s = *static_cast<Connection*>(data);
        if (id == PW_ID_CORE && seq == s.sync_seq) { s.synced = true; s.notify(); }
    }
    static void core_error(void* data, uint32_t id, int, int, const char* message) {
        // Stream-specific failures are handled by the affected stream.
        if (id == PW_ID_CORE)
            static_cast<Connection*>(data)->fail(std::string("PipeWire disconnected: ") +
                                                  (message ? message : "connection lost"));
    }
    void close_metadata() {
        if (metadata) {
            spa_hook_remove(&metadata_hook);
            pw_proxy_destroy(reinterpret_cast<pw_proxy*>(metadata));
            metadata = nullptr;
        }
        metadata_id = PW_ID_ANY;
        default_source.clear();
    }
    static int property(void* data, uint32_t subject, const char* key, const char*, const char* value) {
        if (subject != PW_ID_CORE || (key && std::strcmp(key, "default.audio.source"))) return 0;
        auto& s = *static_cast<Connection*>(data);
        s.default_source.clear();
        char name[1024]{};
        if (key && value && spa_json_str_object_find(value, std::strlen(value), "name", name, sizeof(name)) > 0)
            s.default_source = name;
        return 0;
    }
    static void global(void* data, uint32_t id, uint32_t permissions, const char* type, uint32_t version,
                       const spa_dict* props) {
        if (!props) return;
        auto& s = *static_cast<Connection*>(data);
        if (s.read_default && !s.metadata && (permissions & PW_PERM_R) && !std::strcmp(type, PW_TYPE_INTERFACE_Metadata)) {
            const auto* name = spa_dict_lookup(props, PW_KEY_METADATA_NAME);
            if (!name || std::strcmp(name, "default")) return;
            s.metadata = static_cast<pw_metadata*>(pw_registry_bind(s.registry, id, type,
                                                                    std::min(version, uint32_t(PW_VERSION_METADATA)), 0));
            if (!s.metadata) return;
            s.metadata_id = id;
            // The original registry sync precedes the metadata bind. Wait
            // for the initial values too, within the same discovery deadline.
            if (pw_metadata_add_listener(s.metadata, &s.metadata_hook, &metadata_events, &s) < 0)
                return s.close_metadata();
            const int seq = pw_core_sync(s.core, PW_ID_CORE, s.sync_seq);
            if (seq < 0) return s.close_metadata();
            s.sync_seq = seq;
            return;
        }
        if (std::strcmp(type, PW_TYPE_INTERFACE_Node)) return;
        const char* cls = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
        const char* name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
        if (!cls || !name || !*name || (std::strcmp(cls, "Audio/Source") && std::strcmp(cls, "Audio/Source/Virtual"))) return;
        if (!std::strcmp(name, source_name)) { s.source_exists = true; return; }
        const char* desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
        const char* serial = spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL);
        s.inputs[id] = {{name, desc && *desc ? desc : name}, serial ? serial : ""};
    }
    static void removed(void* data, uint32_t id) {
        auto& s = *static_cast<Connection*>(data);
        if (id == s.metadata_id) s.close_metadata();
        s.inputs.erase(id);
        if (id == s.target_id) s.fail("The selected microphone was disconnected.");
    }
    static void state_changed(void* data, pw_stream_state old, pw_stream_state state, const char* error) {
        auto& s = *static_cast<Connection*>(data);
        if (state == PW_STREAM_STATE_ERROR || (state == PW_STREAM_STATE_UNCONNECTED && old > PW_STREAM_STATE_UNCONNECTED))
            s.fail(error ? error : "PipeWire disconnected the audio stream.");
        else s.notify();
    }
    static void output_state_changed(void* data, pw_stream_state old, pw_stream_state state, const char* error) {
        if (state != PW_STREAM_STATE_STREAMING) static_cast<Connection*>(data)->output.reset();
        state_changed(data, old, state, error);
    }
    static void monitor_state_changed(void* data, pw_stream_state old, pw_stream_state state, const char*) {
        auto& s = *static_cast<Connection*>(data);
        if (state != PW_STREAM_STATE_STREAMING) s.monitor.reset();
        if (old == PW_STREAM_STATE_STREAMING) s.monitor_wait_start = Clock::now();
        s.notify();
    }
    static void receive(void* data) {
        auto& s = *static_cast<Connection*>(data);
        auto* buf = pw_stream_dequeue_buffer(s.capture);
        if (!buf) return;
        if (buf->buffer->n_datas && capture_chunk(s.captured, buf->buffer->datas[0])) {
            if (s.skip_input) {
                s.captured.clear();
                s.skip_input = false;
            }
            s.input_received = true;
            s.last_input = Clock::now();
            s.notify();
        }
        pw_stream_queue_buffer(s.capture, buf);
    }
    static void reference_state_changed(void* data, pw_stream_state, pw_stream_state state, const char*) {
        auto& s = *static_cast<Connection*>(data);
        if (state != PW_STREAM_STATE_STREAMING) s.played.clear();
        s.notify();
    }
    static void receive_playback(void* data) {
        auto& s = *static_cast<Connection*>(data);
        auto* buf = pw_stream_dequeue_buffer(s.reference);
        if (!buf) return;
        if (buf->buffer->n_datas && capture_chunk(s.played, buf->buffer->datas[0]) && s.waiting_for_playback)
            s.notify();
        pw_stream_queue_buffer(s.reference, buf);
    }
    static void publish(void* data) {
        static_cast<Connection*>(data)->output.publish();
    }
    static void play_monitor(void* data) {
        static_cast<Connection*>(data)->monitor.publish();
    }

    pw_thread_loop* loop = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_registry* registry = nullptr;
    pw_metadata* metadata = nullptr;
    spa_hook metadata_hook{};
    uint32_t metadata_id = PW_ID_ANY;
    bool read_default = false;
    pw_stream* capture = nullptr;
    pw_stream* reference = nullptr;
    Queue played;
    bool waiting_for_playback = false;
    AudioOutput output, monitor;
    HeadphoneMix headphones;
    spa_hook core_hook{}, registry_hook{}, capture_hook{}, output_hook{}, monitor_hook{}, reference_hook{};
    int sync_seq = 0;
    bool started = false, synced = false, input_received = false, monitor_announced = false, skip_input = false;
    Clock::time_point monitor_wait_start, reference_retry;
    uint32_t target_id = PW_ID_ANY;
    std::string error;
    static const pw_core_events core_events;
    static const pw_registry_events registry_events;
    static const pw_metadata_events metadata_events;
    static const pw_stream_events capture_events, output_events, monitor_events, reference_events;
};

const pw_core_events Connection::core_events = [] {
    pw_core_events e{}; e.version = PW_VERSION_CORE_EVENTS; e.done = done; e.error = core_error; return e;
}();
const pw_registry_events Connection::registry_events = [] {
    pw_registry_events e{}; e.version = PW_VERSION_REGISTRY_EVENTS; e.global = global; e.global_remove = removed; return e;
}();
const pw_metadata_events Connection::metadata_events = [] {
    pw_metadata_events e{}; e.version = PW_VERSION_METADATA_EVENTS; e.property = property; return e;
}();
const pw_stream_events Connection::capture_events = [] {
    pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS; e.state_changed = state_changed; e.process = receive; return e;
}();
const pw_stream_events Connection::output_events = [] {
    pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS; e.state_changed = output_state_changed; e.process = publish; return e;
}();
const pw_stream_events Connection::monitor_events = [] {
    pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS; e.state_changed = monitor_state_changed; e.process = play_monitor; return e;
}();
const pw_stream_events Connection::reference_events = [] {
    pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS; e.state_changed = reference_state_changed; e.process = receive_playback; return e;
}();

void review(Connection& session, std::unique_lock<Connection>& guard, const MicCheck& recording,
            MonitorControl& control, const std::atomic_bool& stop) {
    using Play = MicCheck::Play;
    using Request = MonitorControl::Request;
    guard.unlock();
    const auto result = recording.measure();
    guard.lock();
    auto track = Play::Stop;
    auto finished = Clock::time_point{};
    std::string error;
    while (!stop.load()) {
        session.raise_error();
        auto action = control.replay.exchange(Play::None);
        if (action != Play::None) {
            error.clear();
            track = action;
            session.select_review(recording.track(track));
            finished = {};
        }
        if (track != Play::Stop) {
            const auto event = session.update_monitor(action == Play::None ? Request::None : Request::Enable);
            if (event && !event->enabled) {
                error = event->error;
                track = Play::Stop;
            } else if (session.played_samples() == MicCheck::samples) {
                // Give the final graph cycle time to reach the headphones.
                if (finished == Clock::time_point{}) finished = Clock::now() + std::chrono::milliseconds(200);
                if (Clock::now() >= finished) {
                    track = Play::Stop;
                    session.select_review(nullptr);
                }
            }
        }
        const size_t progress = session.played_samples() / MicCheck::hop;
        guard.unlock();
        control.check(progress, track, &result, error);
        guard.lock();
        session.wait();
    }
}

} // namespace

void check_audio_client() {
    Connection session;
    session.initialize_client();
}

std::vector<InputDevice> list_inputs() {
    Connection session;
    session.open(true);
    std::lock_guard guard(session);
    session.sync();
    return session.devices();
}

int run_audio(const std::string& input_id, const ProcessBlock& process,
               const std::function<void()>& ready, const std::atomic_bool& stop, MonitorControl& monitor,
               const std::atomic<ProcessingSettings>& settings, bool listen_only, bool low_latency) {
    if (monitor.check && !listen_only) throw std::logic_error("Mic check requires a private session.");
    auto recording = monitor.check ? std::make_unique<MicCheck>() : nullptr;
    Connection session;
    session.attach(monitor.epoch);
    session.open();
    std::unique_lock guard(session);
    session.sync();
    if (stop.load()) return 0;
    session.connect_audio(input_id, listen_only, low_latency);
    auto deadline = Clock::now() + std::chrono::seconds(5);
    while (!session.initialized_audio()) {
        session.raise_error();
        if (stop.load()) return 0;
        if (Clock::now() >= deadline)
            throw std::runtime_error("The microphone did not start. Check the selected device and WirePlumber.");
        session.wait();
    }
    guard.unlock();
    ready();
    guard.lock();

    std::array<float, frame_size> input{}, playback{}, output{};
    Timing timing;
    auto& status = timing.status;
    while (!stop.load()) {
        session.raise_error();
        const auto epoch = monitor.epoch.load();
        if (epoch != status.epoch) {
            status.epoch = epoch;
            session.invalidate(epoch);
        }
        auto request = monitor.pending.exchange(MonitorControl::Request::None);
        if (recording) request = MonitorControl::Request::None;
        else if (status.muted() && request == MonitorControl::Request::Enable)
            request = MonitorControl::Request::Disable;
        if (auto update = session.update_monitor(request)) {
            guard.unlock();
            monitor.changed(update->enabled, update->error);
            guard.lock();
        }
        const auto current = settings.load(std::memory_order_relaxed);
        session.update_reference(!listen_only && current.echo && !status.muted());
        if (session.captured.size() < frame_size) {
            if (Clock::now() - session.last_input > std::chrono::seconds(5))
                throw std::runtime_error("The selected microphone stopped sending audio.");
            session.wait();
            continue;
        }
        bool echo = session.take_frame(input.data(), playback.data());
        session.snapshot(status);
        guard.unlock();
        const auto start = Clock::now();
        if (status.muted()) input.fill(0.f);
        else for (float& sample : input) sample = sanitize(sample);
        const auto setup = process(input.data(), echo ? playback.data() : nullptr, output.data(), current, status);
        const bool normal = status.normalBuffers;
        if (!status.muted()) timing.observe(std::chrono::duration<double, std::milli>(Clock::now() - start).count(), low_latency);
        if (recording) {
            recording->append(input.data(), output.data());
            if (!recording->complete() && recording->recorded() % 10 == 0)
                monitor.check(recording->recorded(), MicCheck::Play::None, nullptr, {});
        }
        guard.lock();
        if (recording && recording->complete()) {
            session.finish_capture();
            review(session, guard, *recording, monitor, stop);
            break;
        }
        if (normal != status.normalBuffers) session.change_buffers(status.normalBuffers);
        if (!status.muted() && epoch == monitor.epoch.load())
            session.submit(output.data(), input.data(), current.raw);
        session.describe(setup);
    }
    return session.underruns();
}

} // namespace vocum
