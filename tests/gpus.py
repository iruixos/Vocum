"""Exercise the shipping helper against two identical simulated GPUs and an unsupported card."""
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


def check(engine, directory):
    def run(*args, error=None, **switches):
        env = dict(PATH=os.defpath, HOME=directory, LD_LIBRARY_PATH=directory, **switches)
        result = subprocess.run([engine, *args], env=env, capture_output=True, text=True, timeout=10)
        row = json.loads(result.stdout)
        if error:
            assert result.returncode == 1 and row["event"] == "error" and error in row["message"], row
        else:
            assert result.returncode == 0, row
            return row["gpus"]

    # No simulated card can initialize. Only Cadence in Automatic can start.
    cpu = subprocess.run([engine, "--check-cadence"], env=dict(PATH=os.defpath, HOME=directory,
                         LD_LIBRARY_PATH=directory), capture_output=True, timeout=30, check=True)
    report = json.loads(cpu.stdout)
    assert report["processor"] == "cpu" and report["gpu"] == "" and report["model"] == "cadence"
    assert report["algorithmic_delay_ms"] == report["block_ms"] == 10
    assert report["test_noise_reduction_db"] > 15
    run("--check-cadence", "--gpu", "unknown", error="unavailable")
    default = subprocess.run([engine, "--check"], env=dict(PATH=os.defpath, HOME=directory,
                             LD_LIBRARY_PATH=directory), capture_output=True, timeout=30, check=True)
    assert json.loads(default.stdout)["model"] == "cadence"
    run("--check-classic", error="Use --list")
    print("PASS Cadence CPU path, pinned-device error, noise suppression and latency", report)
    cards = run("--list-gpus")
    assert len(cards) == 2 and cards[0]["name"] == cards[1]["name"]
    assert cards[0]["bus"] != cards[1]["bus"] and cards[0]["id"] != cards[1]["id"]
    assert run("--list-gpus", REVERSE="1") == cards[::-1]
    run("--check-temporal", error="opened first card")
    run("--check-temporal", REVERSE="1", error="opened second card")
    for model in ("--check-temporal", "--check-cadence"):
        if model == "--check-temporal":
            run(model, BUSY="1", error="opened second card")
            run(model, BUSY="2", REVERSE="1", error="opened first card")
            run(model, BUSY="12", error="second card busy")
        run(model, "--gpu", cards[0]["id"], BUSY="1", error="first card busy")
        run(model, "--gpu", cards[1]["id"], error="opened second card")
        run(model, "--gpu", cards[1]["id"], REVERSE="1", error="opened second card")
        run(model, "--gpu", cards[1]["id"], REMOVE="1", error="unavailable")
        run(model, "--gpu", cards[0]["id"], DUPLICATE="1", error="unavailable")
        run(model, "--gpu", "unknown", error="unavailable")
    print("PASS CUDA discovery, automatic fallback, pinned GPU, both models, missing, duplicate and unsupported GPUs")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="vocum-gpu-test-") as scratch:
        subprocess.run([*shlex.split(os.getenv("CXX", "c++")), "-std=c++20", "-shared", "-fPIC",
                        Path(__file__).with_name("gpu_driver.cpp"), "-o", Path(scratch)/"libcuda.so.1"], check=True)
        check(Path(sys.argv[1]).resolve(), scratch)
