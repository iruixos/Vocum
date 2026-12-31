"""Assess a candidate using only the held-out development speakers and sources."""

import argparse
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F
from model import HOP, Temporal, analysis, features, window


def apply(model, x, win, strength):
    frames, z, total = analysis(F.pad(x, (0, HOP)), win)
    gain = model(features(frames, z, total))[0]
    full = torch.cat(
        (
            gain[..., :96],
            gain[..., 96:128].repeat_interleave(4, -1),
            gain[..., 128:].repeat_interleave(8, -1),
            gain[..., -1:],
        ),
        -1,
    )
    output = torch.fft.irfft(z * (1 + strength * (full - 1))) * win
    emitted = output[:, 1:, :HOP] + output[:, :-1, HOP:]
    muted = (frames[:, 1:, :HOP] == 0).all(dim=-1, keepdim=True)
    return emitted.masked_fill(muted, 0).flatten(1)


def power(x):
    return x.square().mean(1, keepdim=True).clamp_min(1e-15)


def score(x, y):
    ref = x * (x * y).sum(1, keepdim=True) / x.square().sum(1, keepdim=True)
    return 10 * torch.log10(power(ref) / power(y - ref))


@torch.no_grad()
def benchmark(folder, model, device, strength):
    win = window(device)

    def get(name):
        x = (
            torch.from_numpy(np.load(folder / (name + ".npy"), allow_pickle=False)[:128])
            .to(device)
            .float()
        )
        return x * 0.035

    x = get("speech")
    y = apply(model, x, win, strength)
    print(
        "Clean SI-SDR",
        round(score(x, y).mean().item(), 3),
        "level change",
        round((10 * torch.log10(power(y) / power(x))).mean().item(), 3),
    )
    for name in ("typing", "ambient"):
        n = get(name)
        y = apply(model, n, win, strength)
        print(
            name, "alone reduction", round((10 * torch.log10(power(n) / power(y))).mean().item(), 2)
        )
        for ratio in (0, 10):
            mix = x + n * 10 ** (-ratio / 20)
            y = apply(model, mix, win, strength)
            keep = (
                x.unflatten(1, (-1, 480)).square().mean(-1)
                > 0.01 * x.unflatten(1, (-1, 480)).square().mean(-1).amax(-1, keepdim=True)
            ).repeat_interleave(480, 1)
            print(
                name,
                ratio,
                "dB, SI-SDR improvement, whole and active",
                [
                    round((score(x * w, y * w) - score(x * w, mix * w)).mean().item(), 3)
                    for w in (1, keep)
                ],
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path)
    parser.add_argument("model", type=Path)
    parser.add_argument("--strength", type=float, default=0.85)
    args = parser.parse_args()
    torch.set_num_threads(6)
    model = Temporal()
    model.load_state_dict(torch.load(args.model, map_location="cpu", weights_only=True))
    benchmark(args.data / "validation", model.eval(), "cpu", args.strength)
