"""Exercise the installed microphone discovery protocol on a private, hardware-free PipeWire server."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time


def exercise(program, home):
    env = {"HOME": str(home), "PATH": os.defpath, "LANG": "C.UTF-8", "XDG_RUNTIME_DIR": str(home),
           "XDG_CONFIG_HOME": str(home / "config"), "PIPEWIRE_RUNTIME_DIR": str(home),
           "PIPEWIRE_REMOTE": "pipewire-0", "XDG_DATA_HOME": str(home / "data"),
           "XDG_STATE_HOME": str(home / "state"), "XDG_CACHE_HOME": str(home / "cache")}
    dropin = home / "config/pipewire/pipewire.conf.d"
    dropin.mkdir(parents=True)
    (dropin / "discovery.conf").write_text(
        "context.objects = [ { factory = metadata args = { metadata.name = default } } ]\n")

    def command(*args):
        return subprocess.check_output(args, text=True, env=env, timeout=8)

    def scan():
        return json.loads(command(*program))

    def source(name, description):
        command("pw-cli", "create-node", "adapter",
                "{ factory.name=support.null-audio-sink node.name=" + name +
                " node.description=" + description +
                " media.class=Audio/Source/Virtual object.linger=true audio.position=[ MONO ] }")

    def default(name):
        command("pw-metadata", "-n", "default", "0", "default.audio.source",
                json.dumps({"name": name}), "Spa:String:JSON")

    process = subprocess.Popen(["pipewire"], env=env)
    try:
        for _ in range(150):
            if (home / "pipewire-0").is_socket() or process.poll() is not None:
                break
            time.sleep(0.02)
        assert process.poll() is None and (home / "pipewire-0").is_socket()
        assert scan() == {"sources": []}
        source("vocum.test.a", "Alpha")
        source("vocum.test.z", "Zulu")
        source("vocum.microphone", "Self")
        devices = [{"id": "vocum.test.a", "name": "Alpha"}, {"id": "vocum.test.z", "name": "Zulu"}]
        assert scan() == {"sources": devices}
        for name in ("vocum.test.z", "vocum.test.a", "vocum.microphone", "unplugged"):
            default(name)
            result = scan()
            assert result["sources"] == devices, result
            assert result.get("default") == (name if name.startswith("vocum.test.") else None), result
        command("pw-metadata", "-n", "default", "0", "default.audio.source", "invalid", "Spa:String:JSON")
        assert scan() == {"sources": devices}
        default("vocum.test.z")
        source("vocum.test.z", "Duplicate")
        assert scan() == {"sources": devices[:1]}
    finally:
        process.terminate()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    missing = subprocess.run(program, capture_output=True, env=env, timeout=8)
    assert missing.returncode == 1 and json.loads(missing.stdout)["event"] == "error", missing
    print("PASS private PipeWire sources, default changes, missing server, stale, duplicate and self exclusion")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path, help="Built vocum-engine, or Vocum AppImage with --appimage")
    parser.add_argument("--appimage", action="store_true")
    args = parser.parse_args()
    action = ["--appimage-extract-and-run", "--list-inputs"] if args.appimage else ["--list"]
    with tempfile.TemporaryDirectory(prefix="vocum-discovery-") as directory:
        exercise([str(args.program.resolve()), *action], Path(directory))
