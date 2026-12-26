"""Recreate the pre-beta VCTK and recorded keyboard benchmark with native runners."""

import argparse
import csv
import hashlib
import io
import subprocess
import zipfile
from pathlib import Path

import numpy as np
import soundfile as sf
from corpus import read_manifest
from scipy.signal import resample_poly

RATE = 48000
HOP = 480
N = 4 * RATE
KEYS = ["blue", "red", "membrane", "pantograph"]


def rms(x):
    return np.sqrt(np.mean(np.square(x, dtype=np.float64)) + 1.0e-20)


def normalized(x):
    return x / rms(x)


def score(x, y):
    x, y = x.astype(float), y.astype(float)
    reference = x * (np.dot(x, y) / np.dot(x, x))
    return 20 * np.log10(rms(reference) / rms(y - reference))


def read_speech(root, i):
    paths = sorted(root.glob(f"p{i}_*_mic1.flac"))
    assert len(paths) == 8
    clips = []
    for path in paths:
        x, rate = sf.read(path)
        assert rate == RATE and x.ndim == 1
        clips.append(normalized(x))
    enrollment = np.concatenate(clips[:3])
    target = np.concatenate(clips[3:6])[:N]
    other = np.concatenate(clips[6:])
    assert len(target) == N and len(other) >= N
    return normalized(target), normalized(other[:N]), enrollment * 0.035


def read_keys(archive):
    if (
        hashlib.sha256(archive.read_bytes()).hexdigest()
        != "6deb36c7eb6b3765f0fc69719e84faf1b7f0f15b00e2080be01f549709e36ec3"
    ):
        raise ValueError("Incorrect test keyboard archive")
    keys = {k: [] for k in KEYS}
    with zipfile.ZipFile(archive) as z:
        rows = z.read("wav_keyboard_sound_test.csv").decode().splitlines()
        for row in list(csv.reader(rows))[1:]:
            _, key, file = row[0].split("\\")
            x, rate = sf.read(io.BytesIO(z.read(key + "/" + file)))
            keys[key].append(resample_poly(x, RATE, rate))
    return keys


def typing(rng, samples):
    x = np.zeros(N)
    start = 0
    while start < N:
        key = samples[rng.integers(len(samples))]
        count = min(len(key), N - start)
        x[start : start + count] += key[:count] * rng.uniform(0.6, 1.2)
        start += int(rng.uniform(0.085, 0.23) * RATE)
    return normalized(x)


def active(x):
    power = np.mean(x.reshape(-1, HOP) ** 2, axis=1)
    return power > power.max() * 0.01


def measure(root, binaries, out, render=False):
    archive = root / "keyboard.zip"
    expected = read_manifest(Path(__file__).with_name("holdout.sha256"))
    if {
        p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (root / "test").glob("*.flac")
    } != expected:
        raise ValueError("Unexpected test set")
    people = [read_speech(root / "test", i) for i in range(225, 233)]
    keys = read_keys(archive)
    rng = np.random.default_rng(564)
    zero = np.zeros(N)
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    for i, (x, _, _) in enumerate(people):
        other = people[(i + 1) % 8][1]
        cases = [("clean", "", x, zero), ("voice_alone", "", zero, other)]
        cases.extend(("voice", r, x, other * 10 ** (-r / 20)) for r in (0, 6))
        for k in KEYS:
            n = typing(rng, keys[k])
            cases.append((k + "_alone", "", zero, n))
            cases.extend((k, r, x, n * 10 ** (-r / 20)) for r in (0, 10))
            if k == "blue":
                cases.append(("combined", 6, x, 0.5 * other + 0.5 * n))
        for case, ratio, clean, noise in cases:
            mix = clean + noise
            scale = min(0.035, 0.9 / np.abs(mix).max())
            raw = mix * scale
            ref = clean * scale
            content = np.pad(raw, (0, RATE // 10)).astype("<f4").tobytes()
            audio = {"raw": raw, "target": ref}
            for name, binary, strength in binaries:
                result = subprocess.check_output([binary, str(strength)], input=content)
                filtered = np.frombuffer(result, "<f4")[HOP : HOP + N].astype(float)
                if len(filtered) != N or not np.isfinite(filtered).all():
                    raise ValueError("Invalid filter output")
                audio[name] = filtered
                a, b, y = ref, raw, filtered
                if case.startswith("voice") or case == "combined":
                    a, b, y = [resample_poly(v, 1, 3) for v in (a, b, y)]
                change = 20 * np.log10(rms(y) / rms(b))
                full = strong = quality = ""
                if case == "clean":
                    quality = score(a, y)
                elif np.any(clean):
                    frames = active(clean)
                    if case == "voice":
                        frames &= active(noise)
                    keep = np.repeat(frames, len(y) // len(frames))
                    full = score(a, y) - score(a, b)
                    strong = score(a[keep], y[keep]) - score(a[keep], b[keep])
                rows.append(
                    {
                        "model": name,
                        "speaker": i + 225,
                        "case": case,
                        "ratio": ratio,
                        "improvement": full,
                        "active": strong,
                        "level_change": change,
                        "clean_sisdr": quality,
                    }
                )
            if (
                render
                and i == 0
                and case in ("blue", "blue_alone", "voice", "combined", "clean")
                and (case == "combined" or ratio in (0, ""))
            ):
                gain = 0.87 / max(np.max(abs(a)) for a in audio.values())
                for name, y in audio.items():
                    if name == "target" and case in ("clean", "blue_alone"):
                        continue
                    sf.write(out / f"{case}-{name}.wav", y * gain, RATE, subtype="PCM_16")
    with open(out / "scores.csv", "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    for name, _, _ in binaries:

        def mean(cases, key, name=name):
            return round(
                np.mean([float(r[key]) for r in rows if r["model"] == name and r["case"] in cases]),
                2,
            )

        print(
            name,
            "typing (active, full)",
            mean(KEYS, "active"),
            mean(KEYS, "improvement"),
            "noise reduction",
            -mean([k + "_alone" for k in KEYS], "level_change"),
            "clean",
            mean(["clean"], "clean_sisdr"),
            "level",
            mean(["clean"], "level_change"),
            "overlap",
            mean(["voice"], "active"),
            "combined",
            mean(["combined"], "improvement"),
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--render", action="store_true")
    parser.add_argument("--cadence", action="store_true", help="also measure Cadence at 85%% and 100%%")
    args = parser.parse_args()
    runners = [
        ("classic", args.build / "classic-reference", 0.85),
        ("temporal", args.build / "temporal-reference", 0.85),
        ("full", args.build / "temporal-reference", 1.0),
    ]
    if args.cadence:
        runners.extend([
            ("cadence", args.build / "cadence-reference", 0.85),
            ("cadence-full", args.build / "cadence-reference", 1.0),
        ])
    measure(args.root, runners, args.out, args.render)
