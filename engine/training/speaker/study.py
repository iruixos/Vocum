"""Evaluate isolation, missed targets, false passes and turn changes offline."""

import argparse
import csv
import hashlib
import sys
from pathlib import Path

import numpy as np
import torch
from scipy.signal import resample_poly
from separate import SpeakerMask, separate

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "temporal"))
from benchmark import RATE, active, read_keys, read_speech, rms, score, typing
from corpus import read_manifest


def save_weights(model, destination):
    # Store only arrays of model parameters. Enrollment stays in RAM.
    np.savez(destination, **{k: t.detach().cpu().numpy() for k, t in model.state_dict().items()})


def load_weights(model, weights):
    if weights.suffix == ".npz":
        with np.load(weights, allow_pickle=False) as archive:
            state = {key: torch.from_numpy(archive[key]) for key in archive.files}
    else:
        state = torch.load(weights, map_location="cpu", weights_only=True)
    model.load_state_dict(state)
    return model.eval()


@torch.no_grad()
def measure(root, model, out):
    expected = read_manifest(Path(__file__).resolve().parents[1] / "temporal" / "holdout.sha256")
    if {
        p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (root / "test").glob("*.flac")
    } != expected:
        raise ValueError("Unexpected test set")
    people = [read_speech(root / "test", i) for i in range(225, 233)]
    out.mkdir(parents=True, exist_ok=True)
    keys = read_keys(root / "keyboard.zip")
    rng = np.random.default_rng(564)
    rows = []
    grid = []
    for i, (x, _, ref) in enumerate(people):
        other = people[(i + 1) % 8][1]
        for key in ["blue", "red", "membrane", "pantograph"]:
            k = typing(rng, keys[key])
            if key == "blue":
                blue = k

        def apply(x, ref=ref):
            example = torch.from_numpy(ref.astype("f"))[None, :]
            raw = torch.from_numpy((x * 0.035).astype("f"))[None, :]
            y = separate(model, example, raw)[0].numpy() / 0.035
            if y.shape != x.shape or not np.isfinite(y).all():
                raise ValueError("Invalid speaker result")
            return y

        def db(a, b):
            return 20 * np.log10(rms(a) / rms(b))

        def append(name, ratio, metric, value, i=i):
            rows.append([225 + i, 225 + (i + 1) % 8, name, ratio, metric, float(value)])

        clean = apply(x)
        append("target_only", "", "level_change_db", db(clean, x))
        append("target_only", "", "si_sdr_db", score(x, clean))
        # Probe every wrong-speaker combination. The eight rotating pairs
        # below match the earlier comparison, but may hide false passes.
        for j, (_, voice, _) in enumerate(people):
            if i == j:
                continue
            rejected = apply(voice)
            together = x + voice
            estimate = apply(together)
            both = np.repeat(active(x) & active(voice), 480)
            grid.append(
                [
                    225 + i,
                    225 + j,
                    db(voice, rejected),
                    score(x[both], estimate[both]) - score(x[both], together[both]),
                ]
            )
            if j == (i + 1) % 8:
                wrong = rejected
        append("other_only", "", "attenuation_db", db(other, wrong))
        for ratio in (0, 12):
            turn = other * 10 ** (-ratio / 20)
            stream = np.concatenate((x, np.zeros(RATE // 4), turn))
            y = apply(stream)
            start = len(x) + int(0.75 * RATE)
            append("turns", ratio, "attenuation_db", db(stream[start:], y[start:]))
        for scene, ratio, background in [
            ("voice", 0, other),
            ("voice", 6, 0.501187234 * other),
            ("combined", 6, 0.5 * (other + blue)),
        ]:
            raw = x + background
            y = apply(raw)
            # Compare at the common sample rate of the earlier speaker baseline.
            a, b, z = [resample_poly(v, 1, 3) for v in [x, raw, y]]
            overlap = active(x)
            if scene == "voice":
                overlap &= active(other)
            mask = np.repeat(overlap, 160)
            append(scene, ratio, "si_sdr_gain_db", score(a, z) - score(a, b))
            append(
                scene, ratio, "active_gain_db", score(a[mask], z[mask]) - score(a[mask], b[mask])
            )
            if scene == "voice" and ratio == 0:
                # Switch only the enrollment and keep the original two-talker audio.
                mate = people[(i + 1) % 8][2]
                switched = apply(raw, mate)
                append("swapped", 0, "si_sdr_gain_db", score(other, switched) - score(other, raw))
                if i == 0:
                    np.savez(
                        out / "example.npz",
                        mixed=raw,
                        target=x,
                        other=other,
                        estimate=y,
                        swapped=switched,
                        other_alone=wrong,
                    )
    with (out / "all-pairs.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["target", "other", "other_only_reduction_db", "equal_active_gain_48k_db"])
        writer.writerows(grid)
    results = np.array(grid)
    print(
        "All pairs",
        len(grid),
        "mean reduction",
        round(results[:, 2].mean(), 2),
        "below 6 dB",
        int((results[:, 2] < 6).sum()),
        "worst",
        round(results[:, 2].min(), 2),
        "active overlap mean",
        round(results[:, 3].mean(), 2),
        "regressions",
        int((results[:, 3] < 0).sum()),
    )
    with (out / "isolation.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["target", "other", "scene", "ratio", "metric", "value"])
        writer.writerows(rows)
    for scene, ratio, metric in sorted({tuple(r[2:5]) for r in rows}):
        values = np.array([r[-1] for r in rows if r[2:5] == [scene, ratio, metric]])
        print(
            scene,
            ratio,
            metric,
            "mean",
            round(values.mean(), 2),
            "min",
            round(values.min(), 2),
            "max",
            round(values.max(), 2),
            "below 2 dB",
            int((values < 2).sum()),
            flush=True,
        )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("data", type=Path)
    p.add_argument("weights", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--export", type=Path)
    args = p.parse_args()
    torch.set_num_threads(4)
    model = load_weights(SpeakerMask(), args.weights)
    if args.export:
        save_weights(model, args.export)
        model = load_weights(SpeakerMask(), args.export)
    measure(args.data, model, args.out)
