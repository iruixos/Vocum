#include "audio/routing.hpp"
#include "engine/denoiser.hpp"
#include "engine/echo.hpp"
#include "engine/voice.hpp"
#include "voice_options.hpp"
#include <optional>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QStandardPaths>
#include <pipewire/version.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <stdexcept>
#include <thread>
#include <unistd.h>

namespace {
constexpr int hop = 480;
std::atomic_bool stopping{false};
static_assert(std::atomic_bool::is_always_lock_free);
using VoiceControl = std::atomic<vocum::VoiceSettings>;
static_assert(VoiceControl::is_always_lock_free);

extern "C" void requestStop(int) {
    stopping.store(true, std::memory_order_relaxed);
}

void report(const QJsonObject& event) {
    const QByteArray message = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
    if (!std::fwrite(message.constData(), message.size(), 1, stdout) || std::fflush(stdout) != 0)
        stopping.store(true);
}

void listInputs() {
    QJsonArray sources;
    QJsonObject result;
    for (const auto& device : vocum::list_inputs()) {
        const auto id = QString::fromStdString(device.id);
        if (device.is_default) result.insert("default", id);
        sources.append(QJsonObject{{"id", id}, {"name", QString::fromStdString(device.name)}});
    }
    result.insert("sources", sources);
    report(result);
}

void listGpus() {
    QJsonArray devices;
    for (const auto& card : vocum::listGpus()) {
        if (card.id.empty()) continue;
        devices.append(QJsonObject{{"id", QString::fromStdString(card.id)},
                                   {"name", QString::fromStdString(card.name)},
                                   {"bus", QString::fromStdString(card.bus)}});
    }
    report({{"gpus", devices}});
}

// Control messages arrive independently of graph activity. Closing the GUI pipe
// ends the session even if the selected microphone stops delivering buffers.
void readControls(std::atomic<int>& strength, VoiceControl& voice, vocum::MonitorControl& monitor,
                  std::atomic<vocum::Model>& model, std::atomic_bool& echo) {
    pollfd input{STDIN_FILENO, POLLIN, 0};
    QByteArray pending;
    while (!stopping.load()) {
        int polled = ::poll(&input, 1, 75);
        if (polled < 0 && errno == EINTR) continue;
        if (polled == 0) continue;
        if (polled < 0 || (input.revents & (POLLERR | POLLNVAL))) break;
        char data[512];
        const ssize_t size = ::read(STDIN_FILENO, data, sizeof(data));
        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) break;
        pending.append(data, size);
        qsizetype end;
        while ((end = pending.indexOf('\n')) >= 0) {
            const auto command = QJsonDocument::fromJson(pending.left(end)).object();
            pending.remove(0, end + 1);
            if (command.value("stop").toBool()) {
                stopping.store(true);
                return;
            }
            int value = command.value("strength").toInt(-1);
            if (value >= 0 && value <= 100) strength.store(value);
            if (const auto settings = vocum::parseVoice(command.value("voice").toObject()))
                voice.store(*settings, std::memory_order_relaxed);
            const auto selected = command.value("model").toString();
            if (selected == "temporal" || selected == "classic")
                model.store(selected == "classic" ? vocum::Model::Classic : vocum::Model::Temporal);
            if (command.value("echo").isBool()) echo.store(command.value("echo").toBool());
            if (command.value("monitorRaw").isBool())
                monitor.raw.store(command.value("monitorRaw").toBool(), std::memory_order_relaxed);
            const auto listen = command.value("monitor");
            if (listen.isBool()) {
                using Request = vocum::MonitorControl::Request;
                monitor.pending.store(listen.toBool() ? Request::Enable : Request::Disable);
            }
        }
        if (pending.size() > 2048) break;
    }
    stopping.store(true);
}

QString modelName(vocum::Model model) {
    return model == vocum::Model::Temporal ? "temporal" : "classic";
}

// Describe what the worker actually used, including unsaved live previews.
// No device identifiers, microphone paths, account data or signal samples.
struct SamplerState {
    vocum::Model model;
    int strength;
    vocum::VoiceSettings voice;
    bool echo, reference, listening, raw;
    bool operator==(const SamplerState&) const = default;

    std::string encode(const QJsonObject& gpu) const {
        QJsonObject state{{"version", VOCUM_VERSION}, {"model", modelName(model)},
                          {"strength", strength}, {"voice", vocum::voiceOptions(voice)},
                          {"echo", echo}, {"echoActive", reference},
                          {"listen", !listening ? "off" : raw ? "raw" : "filtered"},
                          {"gpu", gpu}};
        return QJsonDocument(state).toJson(QJsonDocument::Compact).toStdString();
    }
};

void stream(const QString& source, int initialStrength, vocum::Model model, bool cancelEcho,
            vocum::VoiceSettings initialVoice, bool listenOnly, const QString& gpuId, bool inputOnly = false) {
    if (inputOnly && !listenOnly) throw std::logic_error("Raw listening requires a private stream.");
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) throw std::runtime_error("Open Vocum in your desktop login session.");
    QLockFile lock(runtime + "/vocum-microphone.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        throw std::runtime_error("Could not reserve the virtual microphone. Check for another running Vocum session.");

    std::atomic<int> strength{initialStrength};
    std::atomic<vocum::Model> selected{model};
    std::atomic_bool echoEnabled{cancelEcho};
    VoiceControl voice{initialVoice};
    vocum::MonitorControl monitor;
    bool listening = false;
    monitor.changed = [&](bool enabled, const std::string& error) {
        listening = enabled;
        QJsonObject event{{"event", "monitor"}, {"enabled", enabled}};
        if (!error.empty()) event.insert("message", QString::fromStdString(error));
        report(event);
    };
    std::jthread controls([&] { readControls(strength, voice, monitor, selected, echoEnabled); });
    // Ensure the control reader exits before its thread is joined during exception unwinding.
    struct StopOnExit { ~StopOnExit() { stopping.store(true); } } stopOnExit;

    // Raw standby listening is independent of the driver and any saved GPU.
    std::optional<vocum::Denoiser> denoiser;
    if (!inputOnly) denoiser.emplace(model, true, gpuId.toStdString());
    if (stopping.load()) return;
    const QString gpu = denoiser ? QString::fromStdString(denoiser->gpuName()) : QString();
    QJsonObject gpuInfo;
    std::optional<SamplerState> published;
    if (!listenOnly && denoiser) {
        QJsonArray names;
        for (const auto& name : denoiser->gpuModels()) names.append(QString::fromStdString(name));
        gpuInfo = {{"models", names}, {"selected", denoiser->gpuIndex()}, {"automatic", gpuId.isEmpty()}};
    }
    float peakIn = 0, peakOut = 0;
    int blocks = 0;
    std::optional<vocum::EchoCanceller> echo;
    vocum::VoiceProcessor processor;
    float peakLevel = -100;
    bool limiting = false;
    std::array<float, hop> cancelled{};
    auto filter = [&](const float* in, const float* playback, float* out) {
        const int percent = inputOnly ? 0 : strength.load(std::memory_order_relaxed);
        const bool requestedEcho = echoEnabled.load(std::memory_order_relaxed);
        const auto settings = inputOnly ? vocum::VoiceSettings{} : voice.load(std::memory_order_relaxed);
        vocum::VoiceLevels status;
        if (denoiser) {
            model = selected.load(std::memory_order_relaxed);
            denoiser->setModel(model);
            if (playback && requestedEcho) {
                if (!echo) echo.emplace();
                echo->process(in, playback, cancelled.data());
            } else {
                // Drop the acoustic history across disconnected devices and monitoring.
                echo.reset();
            }
            denoiser->process(echo ? cancelled.data() : in, out, percent / 100.0f,
                              echo ? &echo->suppression : nullptr);
            status = processor.process(denoiser->frame(), model == vocum::Model::Classic,
                                       out, settings, echo ? echo->dominance() : 0.f, percent);
        } else {
            std::copy_n(in, hop, out);
        }
        float power = 0;
        for (int i = 0; i < hop; ++i) {
            peakIn = std::max(peakIn, std::abs(in[i]));
            peakOut = std::max(peakOut, std::abs(out[i]));
            if (!settings.enabled()) power += out[i]*out[i];
        }
        peakLevel = std::max(peakLevel, settings.enabled() ? status.level :
                             10.f*std::log10(std::max(1.e-10f, power/hop)));
        limiting |= status.limiting;
        if (++blocks == 10) {
            // Metering is expendable when the UI is busy. Avoid blocking the
            // audio worker on a full pipe; these short writes fit in PIPE_BUF.
            pollfd pipe{STDOUT_FILENO, POLLOUT, 0};
            if (::poll(&pipe, 1, 0) == 1 && (pipe.revents & POLLOUT))
                report({{"event", "levels"}, {"input", std::min(peakIn, 1.0f)},
                        {"output", std::min(peakOut, 1.0f)}, {"playback", echo.has_value()},
                        {"model", modelName(model)}, {"volumeDb", int(settings.volumeDb)},
                        {"strength", percent}, {"inputOnly", inputOnly},
                        {"monitorRaw", inputOnly || monitor.raw.load(std::memory_order_relaxed)},
                        {"softGate", settings.sensitivity == vocum::Sensitivity::Automatic &&
                                     percent < vocum::VoiceSettings::fullGateStrength},
                        {"levelDb", peakLevel}, {"gateOpen", status.open},
                        {"thresholdDb", settings.sensitivity == vocum::Sensitivity::Open ? -100.f : status.threshold},
                        {"gainDb", status.gain}, {"limiting", limiting}});
            peakIn = peakOut = 0;
            peakLevel = -100;
            limiting = false;
            blocks = 0;
        }
        if (!listenOnly) {
            SamplerState state{model, percent, settings, requestedEcho, echo.has_value(), listening,
                               listening && monitor.raw.load(std::memory_order_relaxed)};
            if (published != state) {
                published = state;
                return state.encode(gpuInfo);
            }
        }
        return std::string{};
    };
    auto ready = [&] { report({{"event", "ready"}, {"gpu", gpu}, {"model", modelName(model)}}); };
    const int underruns = vocum::run_audio(source.toStdString(), filter, ready, stopping, monitor,
                                           echoEnabled, listenOnly);
    report({{"event", "timing"}, {"underruns", underruns}});
}

// Exercise the same loaded model, CUDA kernel, transforms and overlap-add path
// as a real session, without accessing any microphone or modifying the graph.
void checkGpu(vocum::Model model, const QString& gpuId) {
    vocum::Denoiser denoiser(model, false, gpuId.toStdString());
    std::array<float, hop> input{}, output{};
    uint32_t random = 19;
    double inputEnergy = 0, outputEnergy = 0;
    using Clock = std::chrono::steady_clock;
    constexpr int warmup = 50, frames = 1000;
    std::array<double, frames> timings{};
    double total = 0;
    for (int frame = 0; frame < warmup + frames; ++frame) {
        for (auto& sample : input) {
            random = random * 1664525U + 1013904223U;
            sample = (static_cast<float>(random >> 8) / 8388608.0f - 1.0f) * 0.08f;
        }
        const auto start = Clock::now();
        denoiser.process(input.data(), output.data(), 1.0f);
        if (frame >= warmup) {
            double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            timings[frame - warmup] = ms;
            total += ms;
        }
        for (int i = 0; i < hop; ++i) {
            if (!std::isfinite(output[i])) throw std::runtime_error("The CUDA noise filter returned non-finite audio.");
            if (frame >= warmup) {
                inputEnergy += input[i] * input[i];
                outputEnergy += output[i] * output[i];
            }
        }
    }
    std::sort(timings.begin(), timings.end());
    report({{"event", "check"}, {"gpu", QString::fromStdString(denoiser.gpuName())},
            {"sample_rate", 48000}, {"block_ms", 10}, {"model", modelName(model)},
            {"algorithmic_delay_ms", 10}, {"mean_processing_ms", total / frames},
            {"p99_processing_ms", timings[frames * 99 / 100 - 1]},
            {"test_noise_reduction_db", 10.0 * std::log10(inputEnergy / std::max(outputEnergy, 1e-20))}});
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    std::signal(SIGTERM, requestStop);
    std::signal(SIGINT, requestStop);
    std::signal(SIGPIPE, SIG_IGN);
    QStringList args = app.arguments().mid(1);
    try {
        QString gpuId;
        if (args.size() >= 3 && args.at(args.size()-2) == "--gpu" &&
            (args.first() == "--input" || args.first() == "--check" || args.first() == "--check-classic")) {
            gpuId = args.takeLast();
            args.removeLast();
            if (gpuId.isEmpty()) throw std::runtime_error("Missing NVIDIA GPU identifier.");
        }
        if (args == QStringList{"--check-runtime"}) {
            // This probe must never initialize CUDA or connect to the audio graph.
            vocum::check_audio_client();
            report({{"event", "runtime"}, {"qt", qVersion()}, {"pipewire", pw_get_library_version()}});
        } else if (args == QStringList{"--list"}) {
            listInputs();
        } else if (args == QStringList{"--list-gpus"}) {
            listGpus();
        } else if (args == QStringList{"--check"} || args == QStringList{"--check-classic"}) {
            checkGpu(args[0] == "--check" ? vocum::Model::Temporal : vocum::Model::Classic, gpuId);
        } else if (args.size() == 3 && args[0] == "--input" && !args[1].isEmpty() && args[2] == "--listen-input" && gpuId.isEmpty()) {
            stream(args[1], 0, vocum::Model::Temporal, false, {}, true, {}, true);
        } else if (args.size() >= 4 && args[0] == "--input" && !args[1].isEmpty() && args[2] == "--strength") {
            bool numeric = false;
            int strength = args[3].toInt(&numeric);
            if (!numeric || strength < 0 || strength > 100) throw std::runtime_error("Strength must be an integer from 0 to 100.");
            auto model = vocum::Model::Temporal;
            auto options = args.mid(4);
            const bool listenOnly = !options.empty() && options.back() == "--listen-only";
            if (listenOnly) options.removeLast();
            const bool echo = !options.empty() && options.back() == "--echo";
            if (echo) options.removeLast();
            vocum::VoiceSettings voice;
            if (options.size() >= 2 && options.at(options.size()-2) == "--voice") {
                const auto parsed = vocum::parseVoice(QJsonDocument::fromJson(options.takeLast().toUtf8()).object());
                if (!parsed) throw std::runtime_error("Invalid voice settings.");
                voice = *parsed;
                options.removeLast();
            }
            if (options == QStringList{"--model", "classic"}) model = vocum::Model::Classic;
            else if (!options.empty() && options != QStringList{"--model", "temporal"})
                throw std::runtime_error("Expected [--model temporal|classic] [--voice JSON] [--echo] [--listen-only].");
            stream(args[1], strength, model, echo, voice, listenOnly, gpuId);
        } else {
            throw std::runtime_error("Use --list, --list-gpus, --check-runtime, --check [--gpu ID], --check-classic [--gpu ID], --input DEVICE --listen-input, or --input DEVICE --strength 0..100 [--model temporal|classic] [--voice JSON] [--echo] [--listen-only] [--gpu ID].");
        }
    } catch (const std::exception& e) {
        report({{"event", "error"}, {"message", QString::fromUtf8(e.what())}});
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
