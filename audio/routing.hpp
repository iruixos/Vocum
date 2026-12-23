#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace vocum {

struct InputDevice {
    std::string id;   // PipeWire node.name, suitable for remembering across logins.
    std::string name;
};

// Enumeration only reads the registry. Throws std::runtime_error on connection failure.
std::vector<InputDevice> list_inputs();

struct MonitorControl {
    enum class Request { None, Enable, Disable };
    std::atomic<Request> pending{Request::None};
    std::function<void(bool enabled, const std::string& error)> changed;
};

// Processes 480 normalized mono samples at 48 kHz per call, on the calling thread.
// While cancel_echo is set, playback holds the matching samples sent to the default
// speakers; otherwise it is null. All streams, including optional filtered playback
// and the speaker capture, exist only during this call.
// Returns the number of virtual microphone underruns during this run.
int run_audio(const std::string& input_id,
               const std::function<void(const float* input, const float* playback, float* output)>& process,
               const std::function<void()>& ready,
               const std::atomic_bool& stop, MonitorControl& monitor, bool cancel_echo);

}
