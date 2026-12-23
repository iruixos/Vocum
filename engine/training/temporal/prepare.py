"""Build disjoint waveform banks for Vocum's causal mask training."""

import argparse
import hashlib
import io
import sys
import tarfile
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy import signal
from scipy.fft import irfft, rfft

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from acoustics import color, resonant
from train import appliance, keyboard, noise

RATE = 48000
LENGTH = RATE * 2
SOURCES = {
    "kad.tar.gz": "1e33b9f5a10b55ff5e82aa11b570de33dad110198a40d453ab7727672723ae26",
    "presses.zip": "447956b285e92b6881d7de31215eb0364d7dbb448006f7c40f4860ad54479dd3",
}


def mono(data):
    x, rate = sf.read(data, dtype="float32", always_2d=True)
    if rate != RATE or not np.isfinite(x).all():
        raise ValueError("Expected finite 48 kHz source")
    return x.mean(1)


def normalize(x):
    return x / max(np.sqrt(np.mean(x * x)), 1e-7)


def read_clicks(path, validation):
    for file, digest in SOURCES.items():
        with (path / file).open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                raise ValueError(f"Check the source archive {file}")
    banks = [[], []]
    with tarfile.open(path / "kad.tar.gz", "r|gz") as archive:
        for e in archive:
            parts = e.name.split("/")
            if (
                len(parts) != 3
                or parts[1] != "mechanical_keyboard_dataset"
                or not e.name.endswith(".wav")
            ):
                continue
            if (parts[2][0].lower() in "xyz") != validation:
                continue
            audio = mono(io.BytesIO(archive.extractfile(e).read()))
            envelope = np.max(np.abs(audio[: len(audio) // 48 * 48]).reshape(-1, 48), axis=1)
            peaks = signal.find_peaks(
                envelope, distance=270, height=np.quantile(envelope, 0.998) * 0.25
            )[0]
            for p in peaks:
                x = audio[max(0, p * 48 - 960) : p * 48 + 11040]
                if len(x) > 4800:
                    banks[0].append(normalize(x))
    with zipfile.ZipFile(path / "presses.zip") as z:
        for name in sorted(z.namelist()):
            if name.endswith(".wav") and (name.startswith("LowP/") == validation):
                banks[1].append(normalize(mono(io.BytesIO(z.read(name)))))
    if min(map(len, banks)) < 5:
        raise ValueError(f"Missing keyboard samples {list(map(len, banks))}")
    print("Click pools", list(map(len, banks)), flush=True)
    return banks


def room(rng, audio):
    # Independent spectral tilt, proximity, resonances and early reflections.
    n = len(audio)
    f = np.linspace(0, 24000, n // 2 + 1, dtype=np.float32)
    shape = (np.maximum(160, f) / 1400) ** rng.uniform(-0.47, 0.47)
    shape *= np.interp(
        f, [0, 200, 800, 2500, 5500, 10000, 24000], np.exp(rng.uniform(-0.7, 0.7, 7))
    )
    if rng.random() < 0.3:
        shape /= 1 + (f / rng.uniform(4000, 19000)) ** rng.uniform(2, 8)
    shape *= 1 - 1 / (1 + (f / rng.uniform(25, 120)) ** 2)
    y = irfft(rfft(audio.astype("f")) * shape, n=n)
    if rng.random() < 0.75:
        for _ in range(rng.integers(2, 8)):
            d = int(rng.integers(90, 3500))
            y[d:] += y[:-d] * rng.uniform(-0.32, 0.32)
    return normalize(y)


def recorded(rng, banks):
    bank = banks[int(rng.random() < 0.46)]
    y = np.zeros(LENGTH, dtype="f")
    speed = rng.uniform(0.68, 1.4)
    interval = rng.uniform(0.07, 0.24)
    i = int(rng.integers(0, 5000))
    while i < LENGTH:
        click = bank[rng.integers(len(bank))]
        samples = np.arange(0, len(click), speed * rng.uniform(0.9, 1.1))
        x = np.interp(samples, np.arange(len(click)), click)
        # Keep random repetitions smooth at the cut boundaries.
        x[:96] *= np.linspace(0, 1, 96)
        x[-480:] *= np.linspace(1, 0, 480)
        length = min(LENGTH - i, len(x))
        y[i : i + length] += x[:length] * rng.uniform(0.35, 1.4)
        i += int(RATE * interval * rng.uniform(0.58, 1.36))
        if rng.random() < 0.14:
            i += int(rng.integers(3500, 20000))
    return normalize(y)


def background(rng):
    mode = rng.integers(6)
    if mode < 2:
        return appliance(rng, LENGTH)
    if mode == 2:
        t = np.arange(LENGTH) / RATE
        a = rng.uniform(38, 215) * t * 2 * np.pi
        return normalize(
            np.sin(a) + rng.uniform(0, 0.5) * np.sin(2 * a) + rng.normal(0, 0.02, LENGTH)
        )
    if mode == 3:
        return normalize(rng.normal(size=LENGTH))
    return noise(rng, LENGTH)


def speech(rng, path):
    x = mono(path)
    # Many source recordings include nearly a second of low room tone.
    peak = np.mean(x[: len(x) // 480 * 480].reshape(-1, 480) ** 2, axis=1)
    voice = np.flatnonzero(peak > peak.max() * 0.006)
    start, end = max(0, voice[0] - 14) * 480, (voice[-1] + 17) * 480
    x = x[start:end]
    if rng.random() < 0.5:
        x = np.interp(np.arange(0, len(x), rng.uniform(0.86, 1.14)), np.arange(len(x)), x)
    if len(x) > LENGTH:
        i = rng.integers(len(x) - LENGTH + 1)
        x = x[i : i + LENGTH]
    else:
        x = np.pad(x, (0, LENGTH - len(x)))
    return room(rng, x)


def save_bank(root, name, count, make):
    out = np.lib.format.open_memmap(
        root / (name + ".npy"), mode="w+", dtype="f2", shape=(count, LENGTH)
    )

    def write(i):
        x = make(i)
        if not np.isfinite(x).all() or np.max(abs(x)) > 1000:
            raise ValueError((name, i))
        out[i] = x

    with ThreadPoolExecutor(6) as pool:
        for _ in pool.map(write, range(count)):
            pass
    out.flush()
    print(name, out.shape, flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("data", type=Path)
    ap.add_argument("--part", choices=["speech", "noise", "all"], default="all")
    args = ap.parse_args()
    for split in ("train", "validation"):
        folder = args.data / split
        folder.mkdir(parents=True, exist_ok=True)
        val = split == "validation"
        count = 128 if val else 2400
        seed = 720005 if val else 720004
        if args.part != "speech":
            banks = read_clicks(args.data, val)

            def clicks(i, seed=seed, val=val, banks=banks):
                rng = np.random.default_rng([seed, 1, i])
                if val:
                    x = recorded(rng, banks) if i % 3 else keyboard(rng, LENGTH)
                    return room(rng, x)
                mode = i % 8
                if mode < 3:
                    x = recorded(rng, banks)
                elif mode == 3:
                    x = keyboard(rng, LENGTH)
                elif mode == 4:
                    x = recorded(rng, banks) + resonant(rng, LENGTH, RATE)
                else:
                    x = resonant(rng, LENGTH, RATE)
                if rng.random() < 0.55:
                    # Broadband room tone under the keystrokes.
                    x += rng.normal(0, 10 ** rng.uniform(-3, -1), LENGTH)
                return color(rng, x)

            def ambient(i, seed=seed, val=val):
                rng = np.random.default_rng([seed, 2, i])
                x = background(rng)
                if val:
                    return room(rng, x)
                if i % 5 == 0:
                    # Low rumble and fluctuating air conditioning.
                    f = np.arange(LENGTH // 2 + 1) / 2
                    x = irfft(rfft(rng.normal(size=LENGTH)) / (1 + (f / rng.uniform(45, 350)) ** 3))
                    x = normalize(x) + rng.normal(0, 10 ** rng.uniform(-3, -1), LENGTH)
                return color(rng, x)

            save_bank(folder, "typing", count, clicks)
            save_bank(folder, "ambient", count, ambient)
        if args.part != "noise":
            files = sorted(folder.glob("p???_???_mic1.flac"))
            if not files or any(
                (int(f.name[1:4]) <= 232 or (int(f.name[1:4]) <= 240) != val) for f in files
            ):
                raise ValueError("Expected disjoint train and validation speakers")
            save_bank(
                folder,
                "speech",
                len(files),
                lambda i, seed=seed, files=files: speech(
                    np.random.default_rng([seed, 3, i]), files[i]
                ),
            )


if __name__ == "__main__":
    main()
