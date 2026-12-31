"""Train an experimental speaker-conditioned separator on the development split only."""

import argparse
import math
import time
from pathlib import Path

import numpy as np
import torch
from separate import HOP, SpeakerMask, loss, window


class Pairs:
    def __init__(self, root, background, part, device, batch, frames, seed):
        folder = root / part
        self.bank = torch.from_numpy(np.load(folder / "voices.npy", allow_pickle=False)).to(device)
        self.keys = torch.from_numpy(
            np.load(background / part / "typing.npy", allow_pickle=False)
        ).to(device)
        who = np.load(folder / "identities.npy", allow_pickle=False)
        spk, indices, counts = np.unique(who, return_index=True, return_counts=True)
        if (
            len(who) != len(self.bank)
            or counts.min() < 2
            or not np.all(np.diff(who) >= 0)
            or np.any(spk <= 232)
            or np.any((spk <= 240) != (part == "validation"))
        ):
            raise ValueError("Expected separate ordered development speakers")
        self.indices = torch.tensor(indices, device=device)
        self.counts = torch.tensor(counts, device=device)
        self.device, self.batch = device, batch
        self.step = torch.arange(HOP * frames, device=device)[None, :]
        self.freq = torch.fft.rfftfreq(HOP * frames, 1 / 48000, device=device)[None, :]
        self.generator = torch.Generator(device=device).manual_seed(seed)

    def draw(self):
        def rand():
            return torch.rand(self.batch, 1, device=self.device, generator=self.generator)

        def pick(n):
            return (rand() * n).long()

        n = len(self.indices)
        a = pick(n)
        b = (a + 1 + pick(n - 1)) % n
        target = pick(self.counts[a])
        enroll = (target + 1 + pick(self.counts[a] - 1)) % self.counts[a]

        # The speed variation for the same person is shared across utterances.
        def clip(rows, rate):
            position = pick(self.bank.shape[1] - self.step.shape[1] * 1.1 - 2) + rate * self.step
            pos = position.long()
            x = self.bank[rows, pos].float()
            return x + (position - pos) * (self.bank[rows, pos + 1].float() - x)

        rate = 0.93 + 0.14 * rand()
        x = clip(self.indices[a] + target, rate)
        e = clip(self.indices[a] + enroll, rate)
        y = clip(self.indices[b] + pick(self.counts[b]), 0.93 + 0.14 * rand())
        f = self.freq

        def response():
            tilt = torch.exp2((rand() - 0.5) * 0.45 * torch.log2((f + 100) / 1100))
            cutoff = rand() * 95 + 12
            return tilt * f / (f + cutoff) / (1 + (f / (6000 + rand() * 18000)) ** 6)

        shared = response()
        filters = torch.stack(
            (
                torch.where(rand() < 0.6, shared, response()),
                shared,
                torch.where(rand() < 0.5, shared, response()),
            ),
            1,
        )
        stems = torch.stack((e, x, y), 1)
        wave = torch.fft.irfft(torch.fft.rfft(stems) * filters)
        wave = wave * torch.rsqrt(0.005 + wave.square().mean(-1, keepdim=True))
        e, x, y = wave.unbind(1)
        scale = 0.012 * torch.exp2(2.3 * rand())
        positive = x * scale
        # Include isolated negative examples, clean targets and alternating
        # turns. A different person can be louder than the enrolled voice.
        mode = rand()
        fade = ((self.step - (0.18 + 0.64 * rand()) * self.step.shape[1]) / 650).clamp(0, 1)
        x = x * (mode > 0.135)
        y = y * (mode < 0.83)
        first = (mode >= 0.135) & (mode < 0.25)
        last = (mode >= 0.25) & (mode < 0.35)
        x = x * torch.where(first, 1 - fade, torch.where(last, fade, 1.0))
        y = y * torch.where(first, fade, torch.where(last, 1 - fade, 1.0))
        keys = self.keys[
            pick(len(self.keys)), self.step + pick(self.keys.shape[1] - self.step.shape[1] + 1)
        ].float()
        y = y * torch.exp2(rand() * 2.7 - 1.6) + keys * (rand() < 0.16) * 0.4
        # Avoid making absence predictable from the total level.
        return e * (0.01 + rand() * 0.06), positive, x * scale, y * scale, a[:, 0]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("data", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--background", type=Path)
    p.add_argument("--device", default="cuda")
    p.add_argument("--seed", type=int, default=341222)
    p.add_argument("--batch", type=int, default=32)
    p.add_argument("--frames", type=int, default=144)
    p.add_argument("--steps", type=int, default=32000)
    args = p.parse_args()
    if not 10 <= args.frames <= 190 or args.steps < 1 or args.batch < 2:
        p.error("Expected 10..190 frames, positive steps, batch >=2")
    torch.set_num_threads(4)
    torch.manual_seed(args.seed)
    torch.set_float32_matmul_precision("high")
    model = SpeakerMask().to(args.device)
    win = window(args.device)
    train, valid = [
        Pairs(
            args.data,
            args.background or args.data,
            split,
            args.device,
            args.batch,
            args.frames,
            args.seed + i,
        )
        for i, split in enumerate(("train", "validation"), 1)
    ]
    optimizer = torch.optim.AdamW(model.parameters(), lr=0.001, fused=args.device == "cuda")
    args.out.mkdir(parents=True, exist_ok=True)
    print("Parameters", sum(p.numel() for p in model.parameters()), flush=True)
    best = math.inf
    start = time.perf_counter()
    for step in range(1, args.steps + 1):
        model.train()
        rate = (
            0.001
            * min(1.0, step / 400)
            * (0.12 + 0.88 * math.cos(step / args.steps * math.pi / 2) ** 2)
        )
        optimizer.param_groups[0]["lr"] = rate
        optimizer.zero_grad(set_to_none=True)
        mask, contrast = loss(model, *train.draw(), win)
        total = mask + 0.025 * contrast
        total.backward()
        torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
        optimizer.step()
        if step in (1, 10, 50) or step % 100 == 0:
            print(
                f"{step} mask {mask.item():.5f} contrast {contrast.item():.4f} {time.perf_counter() - start:.1f}s",
                flush=True,
            )
        if step % 500 == 0 or step == args.steps:
            model.eval()
            with torch.no_grad():
                valid.generator.manual_seed(args.seed + 2)
                value = (
                    torch.stack([loss(model, *valid.draw(), win)[0] for _ in range(16)])
                    .mean()
                    .item()
                )
            if not math.isfinite(value):
                raise FloatingPointError("Divergent training")
            print(f"{step} validation {value:.6f}", flush=True)
            if value < best:
                best = value
                torch.save(model.state_dict(), args.out / "best.tmp")
                (args.out / "best.tmp").replace(args.out / "best.pt")


if __name__ == "__main__":
    main()
