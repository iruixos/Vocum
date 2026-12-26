"""Run successive foreground and background changes without resetting model state."""

import argparse
import csv
import sys
from pathlib import Path

import numpy as np
from benchmark import KEYS, RATE, N, active, read_keys, read_speech, rms, score, typing

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from evaluate import filter_audio, fixture


def run(root, out, build, cadence=False):
    models = [("classic", 0.85), ("temporal", 0.85), ("temporal", 1.0)]
    if cadence:
        models.extend([("cadence", 0.85), ("cadence", 1.0)])
    rng = np.random.default_rng(90839)
    keys = read_keys(root / "keyboard.zip")
    rows = []
    for i in range(8):
        x, second, _ = read_speech(root / "test", 225 + i)
        noise = typing(rng, keys[KEYS[i % 4]])
        white = fixture(rng, "hiss", N)
        fan = fixture(rng, "fan", N)
        z = np.zeros(N)
        scenarios = [
            ("pause", z, z),
            ("typing_after_pause", z, noise),
            ("soft_return", x * 0.2, z),
            ("hiss_after_speech", z, white),
            ("voice_over_fan", second, fan * 0.5),
            ("typing_after_speech", z, noise),
            ("voice_over_typing", x, noise),
            ("pause_again", z, z),
            ("clean_return", second, z),
        ]
        signal = np.concatenate([c + n for _, c, n in scenarios])
        for name, strength in models:
            y = (
                filter_audio(build / (name + "-reference"), signal * 0.035, strength).reshape(-1, N)
                / 0.035
            )
            for (scene, c, n), audio in zip(scenarios, y):
                if not np.any(c) and not np.any(n):
                    key = "max_after_100ms"
                    value = max(abs(audio[RATE // 10 :]))
                elif not np.any(c):
                    key = "attenuation_db"
                    value = 20 * np.log10(rms(n) / rms(audio))
                elif not np.any(n):
                    key = "speech_level_db"
                    value = 20 * np.log10(rms(audio) / rms(c))
                else:
                    key = "active_sisdr_gain_db"
                    mask = np.repeat(active(c), 480)
                    value = score(c[mask], audio[mask]) - score(c[mask], (c + n)[mask])
                rows.append([225 + i, name, strength, scene, key, value])
    with out.open("w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(["speaker", "model", "strength", "scene", "metric", "value"])
        writer.writerows(rows)
    for scene, _, _ in scenarios:
        print(scene, end=" ")
        for name, strength in models:
            values = [r[-1] for r in rows if r[1:4] == [name, strength, scene]]
            print(f"{name} {strength} {np.mean(values):.2f} min {np.min(values):.2f}", end="  ")
        print()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--cadence", action="store_true", help="also measure Cadence at 85%% and 100%%")
    args = parser.parse_args()
    run(args.root, args.out, args.build, args.cadence)
