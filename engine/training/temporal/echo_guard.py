"""Fit an optional post-cancellation echo confidence model using synthetic rooms."""

import argparse
import json
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from activity import export
from scipy import signal
from sklearn.metrics import roc_auc_score
from sklearn.neural_network import MLPClassifier

HOP = 480
RATE = 48000
N = RATE * 8


def room(seed, bank, keys, ambient):
    rng = np.random.default_rng(seed)

    def source(pool):
        return pool[rng.integers(len(pool), size=4)].astype("f").ravel()

    far = source(bank) * 10 ** rng.uniform(-1.75, -0.75)
    local = source(bank) * 10 ** rng.uniform(-2.55, -0.75)
    if rng.random() < 0.25:
        far += source(ambient) * 10 ** rng.uniform(-2.8, -1.2)
    # Include abrupt cuts, repeated changes in volume, distorted speakers,
    # independent device clocks, long room tails and weak direct paths.
    far = np.clip(far, -1, 1)
    shift = int(rng.uniform(0.001, 0.19) * RATE)
    response = np.zeros(shift + 7200, dtype="f")
    response[shift:] = (
        rng.normal(size=7200)
        * rng.uniform(0.001, 0.019)
        * np.exp(-np.arange(7200) / rng.uniform(170, 1900))
    )
    response[shift] = rng.uniform(0.2, 1)
    for _ in range(6):
        response[shift + rng.integers(45, 2700)] += rng.uniform(-0.22, 0.22)
    if rng.random() < 0.4:
        response *= -1
    if rng.random() < 0.45:
        loud = 10 ** rng.uniform(-1.3, -0.3)
        played = loud * np.tanh(far / loud)
    else:
        played = far
    echo = signal.fftconvolve(response, played)[:N]
    mode = rng.integers(6)
    if mode == 0:
        echo[int(rng.uniform(N / 4, 3 * N / 4)) :] *= 10 ** rng.uniform(-0.9, 0.6)
    if mode == 1:
        cut = int(rng.uniform(N / 4, 3 * N / 4))
        echo[cut:] = np.roll(echo, int(rng.uniform(-shift * 0.5, 1800)))[cut:]
    if mode in (2, 3):
        s = np.arange(N)
        echo = np.interp(s * (1 + rng.uniform(-80e-6, 80e-6)), s, echo)
    if mode == 4 and seed % 2:
        echo.fill(0)
    echo *= 10 ** rng.uniform(-0.95, 0.15)
    # Half the late blocks carry independent speech. Include weak near-end
    # voices and non-speech sounds so playback alone is the negative class.
    start = rng.integers(RATE // 3, RATE * 5)
    local[:start] = 0.0
    local[min(start + rng.integers(RATE * 2, RATE * 5), N) :] = 0.0
    if seed % 5 == 0:
        local[start : start + RATE * 2] += source(keys)[: RATE * 2] * 10 ** rng.uniform(-2.5, -1.15)
    noise = source(ambient) * 10 ** rng.uniform(-5.4, -3.0)
    mic = np.clip(local + echo + noise, -1, 1)

    def power(y):
        e = np.mean(y.reshape(-1, HOP) ** 2, axis=1)
        return np.maximum(e, np.r_[0, e[:-1]])

    goal = power(local) > np.maximum(2e-9, 0.0005 * power(echo))
    return np.stack([mic.reshape(-1, HOP), far.reshape(-1, HOP)], axis=1).astype("<f4"), goal


def broadband(seed):
    """Unvoiced interruptions, independent broadband inputs and slow devices."""
    rng = np.random.default_rng(seed)

    def noise():
        x = rng.normal(size=N).astype("f")
        if rng.random() < 0.5:
            x[1:] += rng.uniform(-0.95, 0.95) * x[:-1]
        return x * 10 ** rng.uniform(-1.65, -0.9)

    far = noise()
    lag = rng.integers(200, int(0.91 * RATE))
    echo = np.zeros_like(far)
    echo[lag:] = far[:-lag] * rng.uniform(0.2, 0.98)
    if seed % 3 == 0:
        echo[lag + 90 :] += far[: -lag - 90] * 0.15
    local = noise() * 10 ** rng.uniform(-1.1, -0.05)
    start = rng.integers(130, 410)
    end = start + rng.integers(20, 320)
    local[: start * HOP] = 0
    local[end * HOP :] = 0
    goal = np.zeros(N // HOP, dtype=bool)
    goal[start : end + 1] = True
    mic = np.clip(echo + local, -1, 1)
    return np.stack([mic.reshape(-1, HOP), far.reshape(-1, HOP)], axis=1).astype("<f4"), goal


def extract(root, tool, count, extra, seed, workers):
    banks = [np.load(root / (kind + ".npy"), mmap_mode="r") for kind in ("speech", "typing", "ambient")]

    def synth(i):
        x, y = room(i + seed, *banks) if i < count else broadband(i + seed)
        buf = subprocess.check_output([tool.resolve()], input=x.tobytes(), timeout=45)
        inputs = np.frombuffer(buf, dtype="<f4").reshape(len(y), 64)
        return inputs, y

    with ThreadPoolExecutor(workers) as pool:
        results = list(pool.map(synth, range(count + extra)))
    return [np.concatenate(x) for x in zip(*results)]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("root", type=Path)
    p.add_argument("tool", type=Path)
    p.add_argument("dest", type=Path)
    p.add_argument("--workers", type=int, default=4)
    args = p.parse_args()
    args.dest.mkdir(parents=True, exist_ok=True)
    for name, count, extra, seed in [("validation", 120, 16, 63142), ("train", 1080, 128, 16187)]:
        path = args.dest / (name + ".npz")
        if not path.exists():
            x, y = extract(args.root / name, args.tool, count, extra, seed, args.workers)
            np.savez(path, x=x, y=y)
            print(name, len(y), flush=True)
    train = np.load(args.dest / "train.npz")
    valid = np.load(args.dest / "validation.npz")
    x, y = train["x"], train["y"]
    vx, vy = valid["x"], valid["y"]
    mean = x.mean(axis=0, dtype=float).astype("f")
    scale = np.maximum(x.std(axis=0, dtype=float).astype("f"), 0.01)
    for a in (x, vx):
        a -= mean
        a /= scale
        np.clip(a, -6, 6, out=a)
    model = MLPClassifier(
        hidden_layer_sizes=(24, 12), batch_size=1024, learning_rate_init=0.002, random_state=371
    )
    best = float("inf")
    for epoch in range(16):
        model.partial_fit(x, y, classes=[False, True])
        probs = model.predict_proba(vx)[:, 1]
        loss = float(-np.log(np.maximum(np.where(vy, probs, 1 - probs), 1e-7)).mean())
        print(
            json.dumps(
                {
                    "epoch": epoch + 1,
                    "log_loss": loss,
                    "auc": roc_auc_score(vy, probs),
                    "reject_near": (probs[vy] < 0.1).mean(),
                    "reject_far": (probs[~vy] < 0.1).mean(),
                }
            ),
            flush=True,
        )
        if loss < best:
            best = loss
            export(model, mean, scale, args.dest / "echo_weights.hpp", name="echo", script="echo_guard")


if __name__ == "__main__":
    main()
