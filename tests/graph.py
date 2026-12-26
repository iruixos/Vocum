"""Measure the virtual mic in a private PipeWire graph with a known mono source.

No desktop session, physical devices, persistent graph settings or real microphones.
Use the policy-only WirePlumber profile. All children share a private runtime path.
"""

import argparse
import contextlib
import json
import os
import selectors
import subprocess
import tempfile
import time
from pathlib import Path

import numpy as np

RATE = 48000


def lag(data):
    direct, filtered = data.T
    windows = []
    for start in range(12000, len(data) - 18000, 12000):
        x = direct[start : start + 12000].astype(float)
        y = filtered[start : start + 18000].astype(float)
        if np.std(x) < 0.002:
            continue
        # Only the valid offsets of this FFT correlation are free of wraparound.
        spectrum = np.fft.rfft(y) * np.fft.rfft(x, len(y)).conj()
        corr = np.fft.irfft(spectrum, len(y))[: len(y) - len(x) + 1]
        # Normalize before selecting the peak. A louder neighbouring pitch
        # period can otherwise beat the exact match on a rising syllable.
        # All candidate windows overlap at len(x). Sum the energy on either
        # side of that boundary, starting there. Subtracting two cumulative
        # totals can erase a gate's tiny tail and give a correlation above 1.
        left = np.cumsum(y[: len(x)][::-1] ** 2)[::-1]
        right = np.concatenate(([0.0], np.cumsum(y[len(x) :] ** 2)))
        norms = np.sqrt(left[: len(corr)] + right)
        corr /= np.linalg.norm(x) * norms + 1e-10
        offset = int(np.argmax(corr))
        if corr[offset] > 0.8:
            windows.append(offset)
    if len(windows) < 4:
        raise ValueError("Too few usable correlation windows")
    return {
        "lag_ms": round(float(np.median(windows)) / 48, 3),
        "samples": windows,
        "spread_samples": max(windows) - min(windows),
    }


@contextlib.contextmanager
def child(argv, env, **kwargs):
    p = subprocess.Popen(argv, env=env, **kwargs)
    try:
        yield p
    finally:
        if p.poll() is None:
            p.terminate()
        try:
            p.wait(3)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()


def measure(
    root, source, engine, model, quantum, duration, echo, classic, voice=False, stress_listen=False,
    low_latency=False, cpu=False,
):
    work = str(root)
    env = {
        "HOME": work,
        "PATH": os.defpath,
        "XDG_RUNTIME_DIR": work,
        "PIPEWIRE_RUNTIME_DIR": work,
        "PIPEWIRE_REMOTE": "pipewire-0",
        "XDG_CONFIG_HOME": work + "/config",
        "XDG_DATA_HOME": work + "/data",
        "XDG_STATE_HOME": work + "/state",
        "XDG_CACHE_HOME": work + "/cache",
    }

    if cpu:
        env["CUDA_VISIBLE_DEVICES"] = ""

    def command(*args):
        return subprocess.check_output(args, env=env, timeout=4, text=True)

    with contextlib.ExitStack() as stack:

        def run(*args, **kwargs):
            return stack.enter_context(child(args, env, **kwargs))

        server = run("pipewire")
        for i in range(100):
            if (root / "pipewire-0").is_socket():
                break
            time.sleep(0.02)
        if not (root / "pipewire-0").is_socket() or server.poll() is not None:
            raise RuntimeError("Private server failed to start")
        policy = run("wireplumber", "-p", "policy")
        time.sleep(0.4)
        if policy.poll() is not None:
            raise RuntimeError("Private policy manager failed to start")
        if quantum:
            command("pw-metadata", "-n", "settings", "0", "clock.force-quantum", str(quantum))
        common = ["--raw", "--rate", str(RATE), "--format", "f32", "--target", "0"]
        run(
            "pw-cat",
            "-p",
            *common,
            "--channels",
            "1",
            "-P",
            "{ node.name = vocum.test.generator media.class = Audio/Source node.virtual = true }",
            "-",
            stdin=source,
        )
        time.sleep(0.25)
        options = [] if classic else ["--model", model]
        preset = {
            "sensitivity": "auto",
            "autoGain": True,
            "target": -22,
            "threshold": -48,
            "lowCut": False,
        }
        if voice:
            options.extend(["--voice", json.dumps(preset)])
        if echo or stress_listen:
            # Synthetic default sink. The private graph never connects to real speakers.
            command(
                "pw-cli",
                "create-node",
                "adapter",
                "{ factory.name=support.null-audio-sink node.name=vocum.test.sink "
                "media.class=Audio/Sink object.linger=true audio.position=[ MONO ] }",
            )
        if echo:
            options.append("--echo")
        if low_latency:
            options.append("--low-latency")
        p = run(
            str(engine),
            "--input",
            "vocum.test.generator",
            "--strength",
            "85",
            *options,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            bufsize=0,
        )
        listener = stack.enter_context(selectors.DefaultSelector())
        listener.register(p.stdout, selectors.EVENT_READ)

        def event(kind, timeout=8):
            deadline = time.monotonic() + timeout
            while listener.select(max(deadline - time.monotonic(), 0)):
                line = p.stdout.readline()
                if not line:
                    raise RuntimeError("Engine exited")
                obj = json.loads(line)
                if obj.get("event") == "error":
                    raise RuntimeError(obj["message"])
                if obj.get("event") == kind:
                    return obj
            raise RuntimeError("Missing engine event " + kind)

        ready = event("ready")
        if cpu and not ready.get("cpuOnly"):
            raise RuntimeError("Expected Cadence on the CPU")
        if low_latency and ready.get("requestedFrames") != 128:
            raise RuntimeError("Audio helper did not apply the short buffer request")
        if voice:
            initial = event("levels")
            if not -68 <= initial["thresholdDb"] <= -38:
                raise RuntimeError(f"Missing automatic gate at startup {initial}")
        raw = stack.enter_context((root / "stereo.raw").open("w+b"))
        recorder = run(
            "pw-cat",
            "-r",
            *common,
            "--channels",
            "2",
            "-P",
            "{ node.name = vocum.test.recorder }",
            "-",
            stdout=raw,
        )
        time.sleep(0.25)
        command("pw-link", "vocum.test.generator:capture_MONO", "vocum.test.recorder:input_FL")
        command("pw-link", "vocum.microphone:capture_MONO", "vocum.test.recorder:input_FR")

        def listen(enabled):
            p.stdin.write((json.dumps({"monitor": enabled}) + "\n").encode())
            response = event("monitor")
            if response["enabled"] != enabled:
                raise RuntimeError(f"Unexpected monitor state {response}")

        # Vary the switch offset against both the analysis hop and graph
        # cycle. Leaving the recorder connected exposes accumulated delay.
        switches = 0
        end = time.monotonic() + duration
        if stress_listen:
            while time.monotonic() + 1 < end:
                for enabled in (True, False):
                    time.sleep((0.31, 0.42, 0.36, 0.40, 0.33)[switches % 5])
                    listen(enabled)
                    switches += 1
        time.sleep(max(0, end - time.monotonic()))
        recorder.terminate()
        recorder.wait(3)
        if voice:
            # Drain old meter readings until the running stream acknowledges
            # the new threshold, then verify that a bad message cannot alter it.
            def send(settings):
                p.stdin.write((json.dumps({"voice": settings}) + "\n").encode())

            manual = dict(preset, sensitivity="manual", threshold=-32, autoGain=False, lowCut=True)
            send(manual)
            for _ in range(1 + int(10 * duration) + 20):
                updated = event("levels")
                if updated["thresholdDb"] == -32 and updated["gainDb"] == 0:
                    break
            else:
                raise RuntimeError("Could not set a live manual threshold")
            send(dict(manual, threshold=-93))
            for _ in range(3):
                if event("levels")["thresholdDb"] != -32:
                    raise RuntimeError("Bad voice settings changed the microphone")
            if model == "cadence" and not classic:
                # Cadence was introduced after the original two-model Sampler.
                # Check the applied live preview on the output node itself.
                nodes = [obj["info"]["props"] for obj in json.loads(command("pw-dump"))
                         if obj["type"].endswith(":Node")]
                mic, = (node for node in nodes if node.get("node.name") == "vocum.microphone")
                setup = mic["vocum.sampler.v1"]
                if isinstance(setup, str):
                    setup = json.loads(setup)
                if (setup["model"] != model or setup["strength"] != 85 or setup["echo"] != echo
                        or setup["voice"] != dict(manual, volumeDb=0)):
                    raise RuntimeError("Cadence did not publish its active Voice & Filter settings")
            send(preset)
            for _ in range(10):
                if -68 <= event("levels")["thresholdDb"] <= -38:
                    break
            else:
                raise RuntimeError("Could not restore automatic voice controls")
        if echo:

            def reference_present():
                return "vocum.echo-reference" in command("pw-cli", "list-objects", "Node")

            if not reference_present():
                raise RuntimeError("Expected desktop reference")
            for enabled in (True, False):
                listen(enabled)
                time.sleep(0.25)
                if reference_present() == enabled:
                    raise RuntimeError("Unexpected speaker reference state while changing Listen")
        p.stdin.write(b'{"stop":true}\n')
        p.wait(4)
        if p.returncode:
            raise RuntimeError("Engine did not exit cleanly")
        remaining = p.stdout.read().decode().splitlines()
        summary = next((j for j in map(json.loads, remaining) if j.get("event") == "timing"), {})
        raw.seek(0)
        result = dict(
            model="stock" if classic else model,
            quantum=quantum,
            low_latency=low_latency,
            cpu_only=ready.get("cpuOnly", False),
            echo=echo,
            voice=voice,
            **lag(np.fromfile(raw, "<f4").reshape(-1, 2)),
            **summary,
        )
        if stress_listen:
            result["switches"] = switches
            if not switches or summary.get("underruns") != 0 or result["spread_samples"] >= (quantum or 128):
                raise RuntimeError(f"Unstable microphone while switching Listen {result}")
        return result


def main():
    import soundfile as sf

    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("engine", type=Path)
    ap.add_argument("speech", type=Path, help="public 48 kHz mono speech clip")
    ap.add_argument("--duration", type=float, default=3.5)
    ap.add_argument("--quantum", type=int, nargs="+", default=[128, 256, 512, 1024])
    ap.add_argument("--model", choices=["temporal", "classic", "cadence"], default="temporal")
    ap.add_argument("--cpu", action="store_true", help="hide CUDA and require CPU-only Cadence")
    ap.add_argument("--low-latency", action="store_true", help="request 128 frames (quantum 0 leaves negotiation open)")
    ap.add_argument("--echo", action="store_true")
    ap.add_argument("--voice", action="store_true", help="enable and exercise the call preset")
    ap.add_argument(
        "--stress-listen", action="store_true", help="switch Listen repeatedly during capture"
    )
    ap.add_argument("--stock", action="store_true", help="run the 1.2.4 helper for comparison")
    args = ap.parse_args()
    if args.cpu and (args.stock or args.model != "cadence"):
        ap.error("--cpu requires --model cadence")
    x, rate = sf.read(args.speech)
    if (
        x.ndim != 1
        or rate != RATE
        or len(x) < RATE
        or np.std(x) < 1e-6
        or args.duration < 2
        or args.duration > 60
        or (args.stock and (args.low_latency or args.echo or args.voice or args.stress_listen))
    ):
        ap.error(
            "Use a 48 kHz mono clip and a duration of 2 to 60 seconds. Use stock without extra processing options."
        )
    x = x * (0.035 / np.std(x))
    for q in args.quantum:
        if q not in (0, 64, 128, 256, 480, 512, 1024, 2048):
            ap.error("Unexpected graph quantum")
        with tempfile.TemporaryDirectory(prefix="vocum-private-") as folder:
            root = Path(folder)
            with (root / "input.raw").open("w+b") as source:
                np.tile(x, 1 + int((args.duration + 12) * RATE / len(x))).astype("<f4").tofile(source)
                source.seek(0)
                result = measure(
                    root,
                    source,
                    args.engine.resolve(),
                    args.model,
                    q,
                    args.duration,
                    args.echo,
                    args.stock,
                    args.voice,
                    args.stress_listen,
                    args.low_latency,
                    args.cpu,
                )
                print(json.dumps(result), flush=True)


if __name__ == "__main__":
    main()
