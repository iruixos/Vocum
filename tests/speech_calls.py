"""Two-voice regressions for the shipping DSP. Use two different local, public
speech examples, each at least four seconds of mono 48 kHz PCM16. No devices,
network access or saved output audio. See engine/VOICE.md for the protocol."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import subprocess
import wave

import numpy as np

RATE = 48000
HOP = 480


def read(path):
    with wave.open(str(path), "rb") as audio:
        if (audio.getframerate(), audio.getnchannels(), audio.getsampwidth()) != (RATE, 1, 2):
            raise ValueError("Expected mono PCM16 at 48 kHz")
        x = np.frombuffer(audio.readframes(4 * RATE), dtype="<i2").astype(float)
    if len(x) != 4 * RATE or not x.any():
        raise ValueError("Expected four seconds of nonempty speech")
    return x * (.30 / np.max(np.abs(x)))


def db(x):
    return 20 * np.log10(max(x, 1e-8))


def rms(x):
    return np.sqrt(np.mean(x * x))


def process(binary, mic, ref):
    # Match emitted blocks to source blocks. Keep one extra input hop to
    # flush the last output. Only the final voice track has both gate and AGC.
    frames = np.stack([np.pad(x, (0, HOP)).reshape(-1, HOP) for x in (mic, ref)], axis=1)
    data = subprocess.check_output([binary, "cadence", "85", "echo"], input=frames.astype("<f4").tobytes(),
                                   timeout=90, env=dict(os.environ, CUDA_VISIBLE_DEVICES=""))
    output = np.frombuffer(data, "<f4").reshape(-1, 4 * HOP + 7)[1:]
    if len(output) * HOP != len(mic) or not np.isfinite(output).all():
        raise RuntimeError("Invalid call reference output")
    return output[:, 3 * HOP:4 * HOP].flatten().astype(float)


def trial(binary, local, far, change):
    speaker = np.concatenate((far, np.roll(far, 12197), np.roll(far, 4271), np.roll(far, 3113)))
    near = np.concatenate((np.zeros(12 * RATE), local))
    if change == "pause":
        speaker[4 * RATE:8 * RATE] = 0

    def path(delay):
        def delayed(ms):
            return np.pad(speaker, (ms * RATE // 1000, 0))[:len(speaker)]
        return .48 * delayed(delay) + .19 * delayed(delay + 17) - .11 * delayed(delay + 52)

    spill = path(54)
    if change == "volume":
        # Speaker gain changes downstream of the digital reference.
        spill[8 * RATE:] *= .5
    elif change == "route":
        spill[8 * RATE:] = path(125)[8 * RATE:]
    control = process(binary, near + spill, np.zeros_like(speaker))
    actual = process(binary, near + spill, speaker)
    clean = process(binary, near, np.zeros_like(speaker))[12 * RATE:]
    if not clean.any():
        raise RuntimeError("No usable local speech in control")

    def measure(track):
        segment = track[12 * RATE:]
        gain = np.dot(clean, segment) / np.dot(clean, clean)
        wanted = gain * clean
        return db(gain), db(rms(wanted) / max(rms(segment - wanted), 1.e-8))

    # Score playback alone separately from overlap so muting both voices
    # can never look like good echo cancellation.
    steady = slice(10 * RATE, 12 * RATE)
    depth = db(rms(control[steady]) / max(rms(actual[steady]), 1.e-6))
    level, similarity = measure(actual)
    return depth, level, similarity - measure(control)[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("first", type=Path)
    parser.add_argument("second", type=Path)
    args = parser.parse_args()
    voices = read(args.first), read(args.second)
    if np.array_equal(*voices):
        raise ValueError("Use two different speakers")
    experiments = [(i, change) for i in range(2) for change in ("steady", "pause", "volume", "route")]

    def worker(case):
        i, change = case
        return trial(args.binary.resolve(strict=True), voices[i], voices[1 - i], change)

    failures = []
    print("near case playback_reduction_dB local_change_dB overlap_improvement_dB")
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for case, result in zip(experiments, pool.map(worker, experiments)):
            depth, level, improvement = result
            print(*case, *(round(value, 2) for value in result))
            if depth < 6 or not -6 < level < 6 or improvement <= 0:
                failures.append(case)
    if failures:
        raise SystemExit(f"Review local voice retention or echo in {failures}")


if __name__ == "__main__":
    main()
