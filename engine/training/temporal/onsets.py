"""Measure level change at sustained clean speech starts following a pause."""

import argparse
import csv
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf
from benchmark import HOP, RATE, normalized, rms


def onsets(test, out, build, cadence=False):
    models = [("classic", 0.85), ("temporal", 0.85), ("temporal", 1.0)]
    if cadence:
        models.extend([("cadence", 0.85), ("cadence", 1.0)])
    rows = []
    for file in sorted(test.glob("p???_???_mic1.flac")):
        x, rate = sf.read(file)
        if rate != RATE or x.ndim != 1:
            raise ValueError("Use mono 48 kHz recordings")
        x = np.pad(0.035 * normalized(x)[: RATE * 2], (RATE // 2, RATE // 2))
        x = np.pad(x, (0, -len(x) % HOP)).astype("<f4")
        power = np.mean(x.reshape(-1, HOP) ** 2, axis=1)
        active = power > power.max() * 0.01
        sustained = np.convolve(active.astype(int), np.ones(5), mode="full")[4:] >= 3
        start = HOP * np.flatnonzero(active & sustained)[0]
        for model, strength in models:
            proc = [build / (model + "-reference"), str(strength)]
            y = np.frombuffer(subprocess.check_output(proc, input=x.tobytes()), "<f4")[HOP:]
            for ms in (40, 100, 250):
                span = slice(start, start + 48 * ms)
                ratio = 20 * np.log10(rms(y[span]) / rms(x[span]))
                rows.append([file.name, model, strength, ms, ratio])
    with out.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["clip", "model", "strength", "ms", "change_from_input_db"])
        writer.writerows(rows)
    for model, strength in models:
        for ms in (40, 100, 250):
            values = np.array([r[-1] for r in rows if r[1:4] == [model, strength, ms]])
            print(
                model,
                strength,
                ms,
                "count",
                len(values),
                "median",
                round(np.median(values), 2),
                "worst",
                round(values.min(), 2),
                "loss >6 dB",
                sum(values < -6),
            )


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("test", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--build", type=Path, default=Path("build"))
    ap.add_argument("--cadence", action="store_true", help="also measure Cadence at 85%% and 100%%")
    args = ap.parse_args()
    onsets(args.test, args.out, args.build, args.cadence)
