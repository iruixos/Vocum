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
using Controls = std::atomic<vocum::ProcessingSettings>;
static_assert(Controls::is_always_lock_free);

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
void readControls(Controls& settings, vocum::MonitorControl& monitor) {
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
            if (monitor.check) {
                using Play = vocum::MicCheck::Play;
                const auto play = command.value("replay").toString();
                if (play == "original") monitor.replay.store(Play::Original);
                if (play == "filtered") monitor.replay.store(Play::Filtered);
                if (play == "stop") monitor.replay.store(Play::Stop);
                // A comparison uses one frozen setup and never enables Listen.
                continue;
            }
            const auto muted = command.value("mute");
            if (muted.isBool() && muted.toBool() != bool(monitor.epoch.load() & 1u))
                monitor.epoch.fetch_add(1);
            // This thread is the sole writer. Publish the complete command
            // before requesting a change to the private headphone stream.
            settings.store(vocum::updatedSettings(settings.load(std::memory_order_relaxed), command),
                           std::memory_order_relaxed);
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
    return model == vocum::Model::Cadence ? "cadence" : "temporal";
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

void checkEvent(size_t blocks, vocum::MicCheck::Play play, const vocum::MicCheck::Result* result,
                const std::string& error) {
    using Play = vocum::MicCheck::Play;
    const auto state = !result ? "recording" : play == Play::Original ? "original" :
                       play == Play::Filtered ? "filtered" : "ready";
    QJsonObject event{{"event", "check"}, {"state", state}, {"position", int(blocks)}};
    if (!error.empty()) event.insert("message", QString::fromStdString(error));
    if (result) {
        event.insert("quiet", result->quiet);
        event.insert("reduction", result->reduction);
        event.insert("silence", result->silence);
        event.insert("speech", result->speech);
        event.insert("passed", result->passed);
        event.insert("change", result->change);
        event.insert("voiceDb", result->voiceDb);
        event.insert("clippedIn", result->clippedIn);
        event.insert("clippedOut", result->clippedOut);
    }
    report(event);
}

void stream(const QString& source, int initialStrength, vocum::Model model, bool cancelEcho,
            vocum::VoiceSettings initialVoice, bool listenOnly, const QString& gpuId, bool lowLatency,
            bool inputOnly = false, bool check = false) {
    if (inputOnly && !listenOnly) throw std::logic_error("Raw listening requires a private stream.");
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) throw std::runtime_error("Open Vocum in your desktop login session.");
    QLockFile lock(runtime + "/vocum-microphone.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        throw std::runtime_error("Could not reserve the virtual microphone. Check for another running Vocum session.");

    Controls controlsState{vocum::ProcessingSettings{initialVoice, static_cast<std::uint8_t>(initialStrength),
                                                    model, cancelEcho, inputOnly}};
    vocum::MonitorControl monitor;
    if (check) monitor.check = checkEvent;
    bool listening = false;
    monitor.changed = [&](bool enabled, const std::string& error) {
        listening = enabled;
        QJsonObject event{{"event", "monitor"}, {"enabled", enabled}};
        if (!error.empty()) event.insert("message", QString::fromStdString(error));
        report(event);
    };
    std::jthread controls([&] { readControls(controlsState, monitor); });
    // Ensure the control reader exits before its thread is joined during exception unwinding.
    struct StopOnExit { ~StopOnExit() { stopping.store(true); } } stopOnExit;

    // Raw standby listening is independent of the driver and any saved GPU.
    std::optional<vocum::Denoiser> denoiser;
    if (!inputOnly) {
        try {
            denoiser.emplace(model, true, gpuId.toStdString());
        } catch (const std::runtime_error& error) {
            if (model == vocum::Model::Cadence && gpuId.isEmpty()) throw;
            throw std::runtime_error(std::string(error.what()) +
                " For CPU filtering, choose Cadence and set the processing GPU to Automatic.");
        }
    }
    if (stopping.load()) return;
    const QString gpu = denoiser ? QString::fromStdString(denoiser->gpuName()) : QString();
    const bool cpuOnly = denoiser && denoiser->gpuIndex() < 0;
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
    unsigned epoch = 0;
    auto filter = [&](const float* in, const float* playback, float* out, const vocum::ProcessingSettings& current,
                      const vocum::StreamStatus& timing) {
        if (epoch != timing.epoch) {
            epoch = timing.epoch;
            echo.reset();
            processor = {};
            if (denoiser) denoiser->resetStream();
            peakIn = peakOut = 0;
            peakLevel = -100;
            limiting = false;
            report({{"event", "mute"}, {"muted", timing.muted()}});
        }
        const int percent = inputOnly ? 0 : current.strength;
        const auto settings = inputOnly ? vocum::VoiceSettings{} : current.voice;
        vocum::VoiceLevels status;
        if (timing.muted()) {
            std::fill_n(out, hop, 0.f);
            status.open = false;
        } else if (denoiser) {
            model = cpuOnly ? vocum::Model::Cadence : current.model;
            denoiser->setModel(model);
            if (playback && current.echo) {
                if (!echo) echo.emplace();
                echo->process(in, playback, cancelled.data());
            } else {
                // Drop the acoustic history across disconnected devices and monitoring.
                echo.reset();
            }
            denoiser->process(echo ? cancelled.data() : in, out, percent / 100.0f,
                              echo ? &echo->suppression : nullptr);
            status = processor.process(denoiser->frame(), out, settings, echo ? echo->dominance() : 0.f, percent);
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
                        {"muted", timing.muted()}, {"late", qint64(timing.missed)}, {"p95", timing.p95},
                        {"lost", qint64(timing.lost)}, {"underruns", timing.underruns}, {"quantum", timing.quantum},
                        {"queued", timing.queued}, {"normalBuffers", timing.normalBuffers},
                        {"pressure", timing.pressure}, {"shortBuffers", lowLatency},
                        {"output", std::min(peakOut, 1.0f)}, {"playback", echo.has_value()},
                        {"model", modelName(model)}, {"volumeDb", int(settings.volumeDb)},
                        {"strength", percent}, {"inputOnly", inputOnly},
                        {"monitorRaw", inputOnly || current.raw},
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
            SamplerState state{model, percent, settings, current.echo, echo.has_value(), listening,
                               listening && current.raw};
            if (published != state) {
                published = state;
                return state.encode(gpuInfo);
            }
        }
        return std::string{};
    };
    auto ready = [&] { report({{"event", "ready"}, {"gpu", gpu}, {"cpuOnly", cpuOnly},
                               {"requestedFrames", lowLatency ? 128 : 480}, {"model", modelName(model)}}); };
    const int underruns = vocum::run_audio(source.toStdString(), filter, ready, stopping, monitor,
                                           controlsState, listenOnly, lowLatency);
    report({{"event", "timing"}, {"underruns", underruns}});
}

// Exercise the same loaded model, transforms and overlap-add path
// as a real session, without accessing any microphone or modifying the graph.
void checkModel(vocum::Model model, const QString& gpuId) {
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
            if (!std::isfinite(output[i])) throw std::runtime_error("The noise filter returned non-finite audio.");
            if (frame >= warmup) {
                inputEnergy += input[i] * input[i];
                outputEnergy += output[i] * output[i];
            }
        }
    }
    std::sort(timings.begin(), timings.end());
    report({{"event", "check"}, {"gpu", QString::fromStdString(denoiser.gpuName())},
            {"processor", denoiser.gpuIndex() < 0 ? "cpu" : model == vocum::Model::Cadence ? "cpu+cuda" : "cuda"},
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
            (args.first() == "--input" || args.first() == "--check" || args.first() == "--check-temporal" ||
             args.first() == "--check-cadence")) {
            gpuId = args.takeLast();
            args.removeLast();
            if (gpuId.isEmpty()) throw std::runtime_error("Missing NVIDIA GPU identifier.");
        }
        const bool lowLatency = args.size() >= 4 && args.first() == "--input" && args.last() == "--low-latency";
        if (lowLatency) args.removeLast();
        if (args == QStringList{"--check-runtime"}) {
            // This probe must never initialize CUDA or connect to the audio graph.
            vocum::check_audio_client();
            report({{"event", "runtime"}, {"qt", qVersion()}, {"pipewire", pw_get_library_version()}});
        } else if (args == QStringList{"--list"}) {
            listInputs();
        } else if (args == QStringList{"--list-gpus"}) {
            listGpus();
        } else if (args == QStringList{"--check-cadence"} || args == QStringList{"--check"}) {
            checkModel(vocum::Model::Cadence, gpuId);
        } else if (args == QStringList{"--check-temporal"}) {
            checkModel(vocum::Model::Temporal, gpuId);
        } else if (args.size() == 3 && args[0] == "--input" && !args[1].isEmpty() && args[2] == "--listen-input" && gpuId.isEmpty()) {
            stream(args[1], 0, vocum::Model::Cadence, false, {}, true, {}, lowLatency, true);
        } else if (args.size() >= 4 && args[0] == "--input" && !args[1].isEmpty() && args[2] == "--strength") {
            bool numeric = false;
            int strength = args[3].toInt(&numeric);
            if (!numeric || strength < 0 || strength > 100) throw std::runtime_error("Strength must be an integer from 0 to 100.");
            auto model = vocum::Model::Cadence;
            auto options = args.mid(4);
            const bool check = !options.empty() && options.back() == "--mic-check";
            const bool listenOnly = check || (!options.empty() && options.back() == "--listen-only");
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
            if (options == QStringList{"--model", "temporal"}) model = vocum::Model::Temporal;
            else if (!options.empty() && options != QStringList{"--model", "cadence"})
                throw std::runtime_error("Expected [--model cadence|temporal] [--voice JSON] [--echo] [--listen-only|--mic-check].");
            stream(args[1], strength, model, echo, voice, listenOnly, gpuId, lowLatency, false, check);
        } else {
            throw std::runtime_error("Use --list, --list-gpus, --check-runtime, --check [--gpu ID], --check-temporal [--gpu ID], --check-cadence [--gpu ID], --input DEVICE --listen-input [--low-latency], or --input DEVICE --strength 0..100 [--model cadence|temporal] [--voice JSON] [--echo] [--listen-only|--mic-check] [--low-latency] [--gpu ID].");
        }
    } catch (const std::exception& e) {
        report({{"event", "error"}, {"message", QString::fromUtf8(e.what())}});
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
