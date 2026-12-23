"""Stress the production CUDA helper with isolated synthetic nodes. Requires a working GPU and WirePlumber 0.5+."""
import argparse
from contextlib import ExitStack, contextmanager
import json
import os
from pathlib import Path
import selectors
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
            return run("pw-cat", "-p", "--raw", "--rate", "48000", "--format", "f32", "--target", "0",
                       "--channels", "1", "-P", "{ node.name = vocum.test.source media.class = Audio/Source "
                       "node.virtual = true }", "-", stdin=stack.enter_context(open("/dev/zero", "rb")))

        def start():
            return run(engine, "--input", "vocum.test.source", "--strength", "85", "--model", "temporal",
                       "--echo", stdin=sp.PIPE, stdout=sp.PIPE, bufsize=0)

        def nodes():
            return command("pw-cli", "list-objects", "Node")

        source = generator()
        wait(lambda: "vocum.test.source" in nodes(), "Missing source")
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
