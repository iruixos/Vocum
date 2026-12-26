"""Stress the production CUDA helper with isolated synthetic nodes. Requires a working GPU and WirePlumber 0.5+."""
import argparse
from contextlib import ExitStack, contextmanager
import json
import math
import os
from pathlib import Path
import selectors
import struct
import subprocess as sp
import tempfile
import time


@contextmanager
def child(args, env, **kwargs):
    proc = sp.Popen(args, env=env, **kwargs)
    try:
        yield proc
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except sp.TimeoutExpired:
                proc.kill()
                proc.wait()


def event(proc, kind, timeout=12):
    end = time.monotonic() + timeout
    with selectors.DefaultSelector() as poll:
        poll.register(proc.stdout, selectors.EVENT_READ)
        while poll.select(max(0., end - time.monotonic())):
            line = proc.stdout.readline()
            if not line:
                raise RuntimeError(f"Unexpected exit waiting for {kind}")
            message = json.loads(line)
            if message["event"] == kind:
                return message
            if message["event"] == "error":
                raise RuntimeError(message["message"])
    raise RuntimeError(f"Timed out waiting for {kind}")


def live_controls(engine, run, command, wait):
    """Use only the private sine source, the null sink and the real 48 kHz engine."""
    def graph():
        return {node["info"]["props"].get("node.name"): node["info"]["props"]["object.serial"]
                for node in json.loads(command("pw-dump")) if node["type"] == "PipeWire:Interface:Node"}

    def launch(*extra):
        worker = run(engine, "--input", "vocum.test.source", "--strength", "0", *extra,
                     stdin=sp.PIPE, stdout=sp.PIPE, bufsize=0)
        event(worker, "ready")
        return worker

    def change(**values):
        proc.stdin.write(json.dumps(values).encode() + b"\n")

    def levels(**expected):
        for _ in range(15):
            row = event(proc, "levels")
            if all(row[key] == value for key, value in expected.items()):
                return row
        raise AssertionError((expected, row))

    def stop():
        change(stop=True)
        stats = event(proc, "timing")
        assert proc.wait(4) == 0
        wait(lambda: not {"vocum.microphone", "vocum.monitor", "vocum.echo-reference"} & graph().keys(),
             "Leaked preview audio node")
        return stats["underruns"]

    proc = run(engine, "--input", "vocum.test.source", "--listen-input",
               stdin=sp.PIPE, stdout=sp.PIPE, bufsize=0)
    assert event(proc, "ready")["gpu"] == ""
    change(monitor=True, echo=True, strength=100, monitorRaw=False)
    assert event(proc, "monitor")["enabled"]
    raw = levels(strength=0, inputOnly=True, monitorRaw=True)
    assert raw["input"] > .01 and raw["output"] == raw["input"]
    assert not {"vocum.microphone", "vocum.echo-reference"} & graph().keys()
    stop()
    print("PASS raw Listen starts without a GPU context and never publishes or taps playback", flush=True)

    proc = launch("--listen-only")
    change(monitor=True, echo=True)
    assert event(proc, "monitor")["enabled"]
    assert levels()["output"] > .01
    nodes = graph()
    assert "vocum.monitor" in nodes and not {"vocum.microphone", "vocum.echo-reference"} & nodes.keys()
    stop()
    print("PASS standby Listen captures and plays without publishing a microphone or tapping playback", flush=True)

    proc = launch()
    original = graph()["vocum.microphone"]
    v = dict(sensitivity="open", threshold=-48, lowCut=False, autoGain=False, target=-22)
    for db, model in ((24, "classic"), (-24, "temporal"), (6, "cadence"), (-6, "classic"), (0, "cadence"), (0, "temporal")):
        change(voice=dict(v, volumeDb=db), model=model)
        levels(model=model, volumeDb=db)
        # Discard the peak window spanning the live change and the gain ramp.
        event(proc, "levels")
        peak = levels(model=model, volumeDb=db)["output"]
        assert abs(20 * math.log10(peak / .04) - db) < .15, (db, model, peak)
    change(voice=dict(v, volumeDb=25), model="bad", echo="bad")
    for _ in range(2):
        row = event(proc, "levels")
        assert row["model"] == "temporal" and row["volumeDb"] == 0
    for percent in (0, 50, 85, 100, 0):
        change(strength=percent)
        levels(strength=percent)
        assert graph()["vocum.microphone"] == original
    for _ in range(3):
        change(echo=True, strength=85)
        wait(lambda: "vocum.echo-reference" in graph(), "Live echo missing")
        change(monitor=True)
        assert event(proc, "monitor")["enabled"]
        wait(lambda: "vocum.echo-reference" not in graph(), "Listening left echo enabled")
        for raw in (True, False):
            change(monitorRaw=raw)
            levels(monitorRaw=raw, strength=85)
            assert graph()["vocum.microphone"] == original
        change(monitor=False)
        assert not event(proc, "monitor")["enabled"]
        wait(lambda: "vocum.echo-reference" in graph(), "Echo did not resume")
        change(echo=False)
        wait(lambda: "vocum.echo-reference" not in graph(), "Live echo did not stop")
        assert graph()["vocum.microphone"] == original
    print("PASS live volume +24/-24/+6/-6/0 dB, all three models, echo and Listen on one virtual mic.",
          "Underruns", stop(), flush=True)


def check(engine, home, disconnect):
    env = dict(HOME=str(home), PATH=os.defpath, LANG="C.UTF-8", XDG_RUNTIME_DIR=str(home),
               XDG_CONFIG_HOME=str(home / "config"), XDG_STATE_HOME=str(home / "state"),
               XDG_CACHE_HOME=str(home / "cache"), XDG_DATA_HOME=str(home / "data"),
               PIPEWIRE_RUNTIME_DIR=str(home), PIPEWIRE_REMOTE="pipewire-0")

    def command(*args):
        return sp.check_output(args, env=env, timeout=8, text=True)

    def wait(until, description):
        for _ in range(100):
            if until():
                return
            time.sleep(.03)
        raise RuntimeError(description)

    with ExitStack() as stack:
        def run(*args, **kwargs):
            return stack.enter_context(child(args, env, **kwargs))

        server = run("pipewire")
        wait(lambda: (home / "pipewire-0").is_socket() and server.poll() is None, "Private server unavailable")
        policy = run("wireplumber", "-p", "policy")
        time.sleep(.5)
        assert policy.poll() is None
        command("pw-cli", "create-node", "adapter", "{ factory.name=support.null-audio-sink "
                "node.name=vocum.test.sink media.class=Audio/Sink object.linger=true audio.position=[ MONO ] }")

        def generator():
            tone = stack.enter_context(tempfile.TemporaryFile(dir=home))
            cycle = struct.pack("<48f", *(.04 * math.sin(math.tau * i / 48) for i in range(48)))
            tone.write(cycle * 60000)
            tone.seek(0)
            return run("pw-cat", "-p", "--raw", "--rate", "48000", "--format", "f32", "--target", "0",
                       "--channels", "1", "-P", "{ node.name = vocum.test.source media.class = Audio/Source "
                       "node.virtual = true }", "-", stdin=tone)

        def start():
            return run(engine, "--input", "vocum.test.source", "--strength", "85", "--model", "temporal",
                       "--echo", stdin=sp.PIPE, stdout=sp.PIPE, bufsize=0)

        def nodes():
            return command("pw-cli", "list-objects", "Node")

        source = generator()
        wait(lambda: "vocum.test.source" in nodes(), "Missing source")
        if not disconnect:
            live_controls(engine, run, command, wait)
        proc = start()
        event(proc, "ready")
        event(proc, "levels")
        assert "vocum.microphone" in nodes()
        inputs = json.loads(command(engine, "--list"))["sources"]
        assert [entry["id"] for entry in inputs] == ["vocum.test.source"], inputs
        second = start()
        assert "reserve" in event(second, "error")["message"] and second.wait(4) == 1
        for enabled in (True, False):
            proc.stdin.write(json.dumps({"monitor": enabled}).encode() + b"\n")
            assert event(proc, "monitor")["enabled"] == enabled
        for value in (0, 100, 85):
            proc.stdin.write(json.dumps({"strength": value}).encode() + b"\n")
        event(proc, "levels")
        if disconnect:
            source.terminate()
            source.wait(4)
            detail = event(proc, "error")["message"]
            assert proc.wait(4) == 1
            wait(lambda: "vocum.microphone" not in nodes(), "Virtual mic leaked after unplug")
            print("PASS device loss and graph cleanup", detail, flush=True)
            source = generator()
            wait(lambda: "vocum.test.source" in nodes(), "Missing replacement")
            proc = start()
            event(proc, "ready")
            event(proc, "levels")
            server.terminate()
            server.wait(4)
            detail = event(proc, "error")["message"]
            assert proc.wait(4) == 1
            print("PASS reconnect followed by server loss", detail, flush=True)
        else:
            # A dead GUI closes the control channel without a stop message.
            proc.stdin.close()
            event(proc, "timing")
            assert proc.wait(4) == 0
            wait(lambda: "vocum.microphone" not in nodes(), "Virtual mic leaked on EOF")
            for _ in range(3):
                proc = start()
                event(proc, "ready")
                proc.stdin.write(b'{"stop":true}\n')
                event(proc, "timing")
                assert proc.wait(4) == 0
                wait(lambda: "vocum.microphone" not in nodes(), "Stale virtual mic")
            print("PASS server restart, exclusive lock, monitor changes, EOF and three rapid restarts")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vocum-recovery-") as tmp:
        for disconnect in (True, False):
            check(args.engine.resolve(), Path(tmp), disconnect)
