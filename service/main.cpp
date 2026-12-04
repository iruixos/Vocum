#include "audio/routing.hpp"
#include "engine/denoiser.hpp"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QStandardPaths>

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
    for (const auto& device : vocum::list_inputs()) {
        sources.append(QJsonObject{{"id", QString::fromStdString(device.id)},
                                   {"name", QString::fromStdString(device.name)}});
    }
    report({{"sources", sources}});
}

// Control messages arrive independently of graph activity. Closing the GUI pipe
// ends the session even if the selected microphone stops delivering buffers.
void readControls(std::atomic<int>& strength, vocum::MonitorControl& monitor) {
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

void stream(const QString& source, int initialStrength) {
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) throw std::runtime_error("Open Vocum in your desktop login session.");
    QLockFile lock(runtime + "/vocum-microphone.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        throw std::runtime_error("Could not reserve the virtual microphone. Check for another running Vocum session.");

    std::atomic<int> strength{initialStrength};
    vocum::MonitorControl monitor;
    monitor.changed = [](bool enabled, const std::string& error) {
        QJsonObject event{{"event", "monitor"}, {"enabled", enabled}};
        if (!error.empty()) event.insert("message", QString::fromStdString(error));
        report(event);
    };
    std::jthread controls([&] { readControls(strength, monitor); });
    // Ensure the control reader exits before its thread is joined during exception unwinding.
    struct StopOnExit { ~StopOnExit() { stopping.store(true); } } stopOnExit;

    vocum::Denoiser denoiser;
    if (stopping.load()) return;
    const QString gpu = QString::fromStdString(denoiser.gpuName());
    float peakIn = 0, peakOut = 0;
    int blocks = 0;
    auto filter = [&](const float* in, float* out) {
        denoiser.process(in, out, strength.load(std::memory_order_relaxed) / 100.0f);
        for (int i = 0; i < hop; ++i) {
            peakIn = std::max(peakIn, std::abs(in[i]));
            peakOut = std::max(peakOut, std::abs(out[i]));
        }
        if (++blocks == 10) {
            // Metering is expendable when the UI is busy. Avoid blocking the
            // audio worker on a full pipe; these short writes fit in PIPE_BUF.
            pollfd pipe{STDOUT_FILENO, POLLOUT, 0};
            if (::poll(&pipe, 1, 0) == 1 && (pipe.revents & POLLOUT))
                report({{"event", "levels"}, {"input", std::min(peakIn, 1.0f)}, {"output", std::min(peakOut, 1.0f)}});
            peakIn = peakOut = 0;
            blocks = 0;
        }
    };
    auto ready = [&gpu] { report({{"event", "ready"}, {"gpu", gpu}}); };
    vocum::run_audio(source.toStdString(), filter, ready, stopping, monitor);
}

// Exercise the same loaded model, CUDA kernel, transforms and overlap-add path
// as a real session, without accessing any microphone or modifying the graph.
void checkGpu() {
    vocum::Denoiser denoiser;
    std::array<float, hop> input{}, output{};
    uint32_t random = 19;
    double inputEnergy = 0, outputEnergy = 0;
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    constexpr int warmup = 30, frames = 150;
    for (int frame = 0; frame < warmup + frames; ++frame) {
        if (frame == warmup) start = Clock::now();
        for (auto& sample : input) {
            random = random * 1664525U + 1013904223U;
            sample = (static_cast<float>(random >> 8) / 8388608.0f - 1.0f) * 0.08f;
        }
        denoiser.process(input.data(), output.data(), 1.0f);
        for (int i = 0; i < hop; ++i) {
            if (!std::isfinite(output[i])) throw std::runtime_error("The CUDA noise filter returned non-finite audio.");
            if (frame >= warmup) {
                inputEnergy += input[i] * input[i];
                outputEnergy += output[i] * output[i];
            }
        }
    }
    auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start);
    report({{"event", "check"}, {"gpu", QString::fromStdString(denoiser.gpuName())},
            {"sample_rate", 48000}, {"block_ms", 10}, {"mean_processing_ms", elapsed.count() / frames},
            {"test_noise_reduction_db", 10.0 * std::log10(inputEnergy / std::max(outputEnergy, 1e-20))}});
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    std::signal(SIGTERM, requestStop);
    std::signal(SIGINT, requestStop);
    std::signal(SIGPIPE, SIG_IGN);
    const QStringList args = app.arguments().mid(1);
    try {
        if (args == QStringList{"--list"}) {
            listInputs();
        } else if (args == QStringList{"--check"}) {
            checkGpu();
        } else if (args.size() == 4 && args[0] == "--input" && !args[1].isEmpty() && args[2] == "--strength") {
            bool numeric = false;
            int strength = args[3].toInt(&numeric);
            if (!numeric || strength < 0 || strength > 100) throw std::runtime_error("Strength must be an integer from 0 to 100.");
            stream(args[1], strength);
        } else {
            throw std::runtime_error("Use --list, --check, or --input DEVICE --strength 0..100.");
        }
    } catch (const std::exception& e) {
        report({{"event", "error"}, {"message", QString::fromUtf8(e.what())}});
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
