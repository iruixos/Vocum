"""Train on randomized time-domain mixtures. Only development data is read."""

import argparse
import math
import time
from pathlib import Path

import numpy as np
import torch
from model import HOP, Temporal, analysis, features, objective, window


class Mixer:
    def __init__(self, folder, device, batch, frames, seed):
        self.device, self.batch = device, batch
        self.win = window(device)
        self.steps = torch.arange(frames * HOP, device=device).view(1, -1)
        self.hz = torch.fft.rfftfreq(frames * HOP, d=1 / 48000, device=device).view(1, -1)
        self.generator = torch.Generator(device=device).manual_seed(seed)
        self.bank = {}
        for key in ("speech", "typing", "ambient"):
            x = np.load(folder / (key + ".npy"), allow_pickle=False)
            if x.shape[1] != 96000 or x.dtype != np.float16:
                raise ValueError("Run prepare.py first")
            self.bank[key] = torch.from_numpy(x).to(device)

    def wave(self):
        def rand():
            return torch.rand(self.batch, 1, device=self.device, generator=self.generator)

        def pick(key):
            bank = self.bank[key]
            start = (rand() * (bank.shape[1] - self.steps.shape[1] + 1)).long()
            rows = (rand() * len(bank)).long()
            return bank[rows, self.steps + start].float()

        def norm(x):
            return x * torch.rsqrt(x.square().mean(1, keepdim=True) + 0.001)

        # Include clean speech, typing over a running appliance, silent
        # targets, sporadic background noises and abrupt changes in level.
        mode = rand()
        keys = pick("typing") * (mode < 0.74)
        bed = pick("ambient") * (mode > 0.42) * torch.exp2(rand() * 4 - 2)
        # Blend a second impact source or desk rumble under a subset of
        # typing scenes. Fine timing is independent of the voiced syllables.
        raw = keys + bed + pick("typing") * (rand() < 0.25) * torch.exp2(rand() * 4 - 3)
        change = ((self.steps.float() - rand() * self.steps.shape[1]) / 960).clamp(0, 1)
        change = 1 - change * (rand() - 0.5) * 1.95 * (rand() < 0.32)
        # Apply a common microphone response to both stems. The same room
        # may be captured by an inexpensive laptop, a USB mic or a headset.
        f = self.hz
        low = rand().square() * 220 + 5
        high = 3600 + rand() * 35000
        tilt = torch.exp2((rand() - 0.5) * torch.log2((f + 100) / 1100))
        eq = tilt * (f / (f + low)) / (1 + (f / high).pow(8))
        eq = eq * (1 + rand() * 4 / (1 + ((f - 12000 * rand()) / (200 + rand() * 2200)).square()))
        eq = torch.where(rand() < 0.2, 1.0, eq)
        stems = torch.stack((pick("speech"), raw * change), dim=1)
        # Randomize the case/desk resonances per training draw. Reflections
        # and desk vibration do not follow the same path as the speaker.
        freq = 40 * torch.exp2(6 * rand())
        width = freq * (0.035 + rand() * 0.34)
        extra = 1 + (rand() < 0.52) * torch.exp2(6 * rand()) / (1 + ((f - freq) / width).square())
        extra = extra * (1 + rand() * 0.68 * torch.cos(f * rand() * 0.185))
        shaped = torch.stack((eq, eq * extra), dim=1)
        filtered = torch.fft.irfft(torch.fft.rfft(stems) * shaped)
        x = norm(filtered[:, 0]) * (rand() > 0.105)
        n = norm(filtered[:, 1]) * (rand() > 0.10)
        gain = 0.0035 * torch.exp2(5.45 * rand())
        # Include longer gaps so the network sees returning quiet speech.
        cutoff = self.steps.float() - rand() * self.steps.shape[1]
        ramp = (cutoff / 750).clamp(0, 1)
        x = torch.where(rand() < 0.1, x * ramp, x)
        clean = x * gain
        noise = n * gain * torch.exp2(rand() * 5.0 - 3.8)
        scale = 0.94 / (clean + noise).abs().amax(1, keepdim=True).clamp_min(0.94)
        clean, noise = clean * scale, noise * scale
        return clean, noise

    def sample(self):
        clean, noise = self.wave()
        frames, z, total = analysis(clean + noise, self.win)
        inp = features(frames, z, total)
        a = analysis(clean, self.win)[2]
        b = analysis(noise, self.win)[2]
        return inp, a, b


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--steps", type=int, default=48000)
    parser.add_argument("--batch", type=int, default=48)
    parser.add_argument("--frames", type=int, default=112)
    parser.add_argument("--device", default="cuda")
    parser.add_argument("--seed", type=int, default=25122026)
    parser.add_argument("--resume", type=Path)
    args = parser.parse_args()
    if not 1 <= args.frames <= 200 or args.batch < 1 or args.steps < 1:
        parser.error("Expected positive batch, steps and 1 to 200 frames")
    args.out.mkdir(parents=True, exist_ok=True)
    torch.manual_seed(args.seed)
    torch.set_num_threads(4)
    torch.set_float32_matmul_precision("high")
    model = Temporal().to(args.device)
    optimizer = torch.optim.AdamW(model.parameters(), lr=0.0015, fused=args.device == "cuda")
    train = Mixer(args.data / "train", args.device, args.batch, args.frames, args.seed + 1)
    valid = Mixer(
        args.data / "validation", args.device, min(args.batch, 48), args.frames, args.seed + 2
    )
    first = 1
    best = math.inf
    if args.resume:
        ckpt = torch.load(args.resume, map_location=args.device, weights_only=True)
        model.load_state_dict(ckpt["model"])
        optimizer.load_state_dict(ckpt["optimizer"])
        first = ckpt["step"] + 1
        best = ckpt["best"]
        train.generator.set_state(ckpt["generator"].cpu())
    print(
        "Parameters",
        sum(p.numel() for p in model.parameters()),
        "batch",
        args.batch,
        "frames",
        args.frames,
        flush=True,
    )
    start = time.perf_counter()
    every = min(500, max(1, args.steps // 2))
    for step in range(first, args.steps + 1):
        model.train()
        rate = (
            0.00135
            * min(1.0, step / 300)
            * (0.1 + 0.9 * math.cos(0.5 * math.pi * step / args.steps) ** 2)
        )
        optimizer.param_groups[0]["lr"] = rate
        inp, s, n = train.sample()
        optimizer.zero_grad(set_to_none=True)
        gain, _ = model(inp)
        loss = objective(gain, s, n)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(model.parameters(), 0.8)
        optimizer.step()
        if step in (1, 10, 50) or step % 100 == 0:
            elapsed = time.perf_counter() - start
            print(f"{step:6d} training {loss.item():.5f} lr {rate:.6f} {elapsed:.1f}s", flush=True)
        if step % every == 0 or step == args.steps:
            model.eval()
            with torch.no_grad():
                valid.generator.manual_seed(args.seed + 2)
                scores = []
                for _ in range(12):
                    inp, s, n = valid.sample()
                    scores.append(objective(model(inp)[0], s, n))
                value = torch.stack(scores).mean().item()
            if not math.isfinite(value):
                raise FloatingPointError("Divergent training")
            print(f"{step:6d} validation {value:.6f}", flush=True)
            if value < best:
                best = value
                torch.save(model.state_dict(), args.out / "best.tmp")
                (args.out / "best.tmp").replace(args.out / "best.pt")
            torch.save(
                {
                    "step": step,
                    "best": best,
                    "model": model.state_dict(),
                    "optimizer": optimizer.state_dict(),
                    "generator": train.generator.get_state(),
                },
                args.out / "last.tmp",
            )
            (args.out / "last.tmp").replace(args.out / "last.pt")


if __name__ == "__main__":
    main()
