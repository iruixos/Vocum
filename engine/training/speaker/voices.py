"""Build a voice bank for the separate, offline target-speaker experiment."""

import argparse
import hashlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import soundfile as sf

RATE = 48000
SAMPLES = 3 * RATE


def read(file, digest):
    if hashlib.sha256(file.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Unexpected recording {file.name}")
    x, rate = sf.read(file, dtype="float32")
    if rate != RATE or x.ndim != 1 or not np.isfinite(x).all():
        raise ValueError("Expected finite mono 48 kHz speech")
    power = np.mean(x[: len(x) // 480 * 480].reshape(-1, 480) ** 2, axis=1)
    active = np.flatnonzero(power > 0.01 * power.max())
    start = max(0, active[0] - 7) * 480
    end = min(len(x), (active[-1] + 12) * 480)
    a = x[start:end]
    # Repeat short utterances with a small pause for random excerpts.
    if len(a) < SAMPLES:
        a = np.tile(np.pad(a, (0, 4800)), 1 + SAMPLES // len(a))
    a = a[:SAMPLES]
    return (a / max(1.0e-7, np.std(a))).astype(np.float16)


def prepare(root, split):
    sha = Path(__file__).resolve().parents[1] / "temporal" / "development.sha256"
    expected = {
        name: h
        for h, name in (row.split() for row in sha.read_text().splitlines())
        if (int(name[1:4]) <= 240) == (split == "validation")
    }
    if min(int(name[1:4]) for name in expected) <= 232:
        raise ValueError("Unexpected held-out speaker")
    folder = root / split
    names = sorted(expected)
    out = np.lib.format.open_memmap(
        folder / "voices.npy", mode="w+", dtype="f2", shape=(len(names), SAMPLES)
    )

    def save(i):
        name = names[i]
        out[i] = read(folder / name, expected[name])

    with ThreadPoolExecutor(5) as pool:
        for _ in pool.map(save, range(len(names))):
            pass
    out.flush()
    np.save(folder / "identities.npy", np.array([int(name[1:4]) for name in names]))
    print(split, out.shape, flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("data", type=Path)
    args = p.parse_args()
    for split in ("train", "validation"):
        prepare(args.data, split)
