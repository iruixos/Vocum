#pragma once

#include "engine/voice_settings.hpp"
#include "mic_check.hpp"
#include "timing.hpp"
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace vocum {

struct InputDevice {
    std::string id;   // PipeWire node.name, suitable for remembering across logins.
    std::string name;
    bool is_default = false;
};

// Read the registry and the session manager's optional default source. No capture.
std::vector<InputDevice> list_inputs();
// Load the client configuration and modules without a server connection.
void check_audio_client();

struct MonitorControl {
    enum class Request { None, Enable, Disable };
    std::atomic<Request> pending{Request::None};
    std::function<void(bool enabled, const std::string& error)> changed;
    // Odd generations transmit silence. A quick mute/unmute still invalidates
    // every block in flight, even if the worker never saw the odd generation.
    std::atomic<unsigned> epoch{0};
    std::atomic<MicCheck::Play> replay{MicCheck::Play::None};
    std::function<void(size_t, MicCheck::Play, const MicCheck::Result*, const std::string&)> check;
};

// Processes 480 normalized mono samples at 48 kHz per call, on the calling thread.
// While echo cancellation is enabled, playback holds the matching samples sent to the default
// speakers; otherwise it is null. All streams, including optional headphone playback
// and the speaker capture, exist only during this call. In listen-only mode
// the graph never publishes a virtual microphone or taps the speaker sink.
// The worker may return a nonempty setup description when settings change.
// This is a best-effort property of the live virtual mic, never a file.
using ProcessBlock = std::function<std::string(const float* input, const float* playback, float* output,
                                               const ProcessingSettings& settings, const StreamStatus& status)>;
// Returns the number of virtual microphone underruns during this run.
int run_audio(const std::string& input_id,
               const ProcessBlock& process,
               const std::function<void()>& ready,
               const std::atomic_bool& stop, MonitorControl& monitor,
               const std::atomic<ProcessingSettings>& settings, bool listen_only, bool low_latency);

}
