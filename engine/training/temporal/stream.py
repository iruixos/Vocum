"""Fine-tune returning speech and abrupt background changes across long sessions."""

import argparse
import math
import time
from pathlib import Path

import torch
from fit import Mixer
from model import HOP, Temporal, analysis, features, objective


class Stream(Mixer):
    def reset(self, seed):
        self.generator.manual_seed(seed)
        self.context = None
        self.last = torch.zeros(self.batch, 2, 2 * HOP, device=self.device)
        self.offset = 0

    def draw(self, model, waveform):
        def rand():
            return torch.rand(self.batch, 1, device=self.device, generator=self.generator)

        x, n = self.wave()
        steps = self.steps.float()
        t = steps.shape[1]
        # Switch from a pause to speech, and between a speaker and a noisy
        # background. A motor or key sequence can start well into a call.
        transition = ((steps - t * (0.15 + 0.7 * rand())) / (64 + 1440 * rand())).clamp(0, 1)
        mode = rand()
        x = x * torch.where(mode < 0.15, 1 - transition, torch.where(mode < 0.34, transition, 1.0))
        n = n * torch.where(
            mode < 0.08,
            transition,
            torch.where((mode >= 0.15) & (mode < 0.24), 1 - transition, 1.0),
        )
        scene = rand()
        x = x * (scene > 0.18)
        n = n * (scene > 0.065) * (scene < 0.865)
        # Avoid label artifacts from hard cuts between independent recordings.
        ramp = (torch.minimum(steps, t - 1 - steps) / 160).clamp(0, 1)
        waves = torch.stack((x, n), 1) * ramp
        waves = torch.cat((self.last, waves), 2)
        self.last = waves[:, :, -2 * HOP :]
        # The previous two hops give the correct cross-frame differences.
        frames, z, power = analysis(waves.sum(1), self.win)
        inputs = features(frames, z, power)[:, 2:]
        if self.offset == 0:
            inputs[:, 0, 160:320] = 0
        gains, state = model(inputs, self.context)
        self.context = state.detach()
        self.offset += 1
        a = analysis(waves[:, 0], self.win)[2][:, 2:]
        b = analysis(waves[:, 1], self.win)[2][:, 2:]
        main = objective(gains, a, b)

        # Balance short spans with loud vowels so a quiet return matters.
        def spans(v):
            return v.reshape(-1, 40, v.size(-1))

        local = objective(spans(gains), spans(a), spans(b))
        if not waveform:
            return main + 0.55 * local
        # Optimize the actual overlap-add result over intervals where both
        # contributing windows have trainable masks. A log energy term keeps
        # isolated strikes and clean voice errors visible at different levels.
        full = torch.cat(
            (
                gains[..., :96],
                gains[..., 96:128].repeat_interleave(4, -1),
                gains[..., 128:].repeat_interleave(8, -1),
                gains[..., -1:],
            ),
            -1,
        )
        frames = torch.fft.irfft(z[:, 2:] * full) * self.win
        audio = (frames[:, 1:, :HOP] + frames[:, :-1, HOP:]).flatten(1)
        target = waves[:, 0, 2 * HOP : -HOP]
        interference = waves[:, 1, 2 * HOP : -HOP]
        e = (target - audio).square()
        level = (target.square() + interference.square()).mean(1)
        loss = torch.log1p(1000 * e.mean(1) / (level + 1.0e-7)).mean()
        active = target.unflatten(-1, (-1, HOP)).square().mean(-1)
        keep = active > 0.008 * active.amax(1, keepdim=True)
        residual = (e.unflatten(-1, (-1, HOP)).mean(-1) * keep).sum(1)
        speech = torch.log1p(300 * residual / (active.sum(1) + 1.0e-5)).mean()
        return main + 0.3 * local + 0.04 * loss + 0.04 * speech


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("data", type=Path)
    p.add_argument("checkpoint", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--steps", type=int, default=12000)
    p.add_argument("--batch", type=int, default=32)
    p.add_argument("--device", default="cuda")
    p.add_argument("--seed", type=int, default=25011)
    p.add_argument("--waveform", action="store_true", help="refine the exact overlap-add waveform")
    args = p.parse_args()
    if args.steps < 1 or args.batch < 1:
        p.error("Expected a positive step count and batch size.")
    args.out.mkdir(parents=True, exist_ok=True)
    torch.manual_seed(args.seed)
    torch.set_num_threads(4)
    torch.set_float32_matmul_precision("high")
    model = Temporal().to(args.device)
    model.load_state_dict(torch.load(args.checkpoint, weights_only=True, map_location=args.device))
    optimizer = torch.optim.AdamW(model.parameters(), lr=0.00025, fused=args.device == "cuda")
    train, valid = [
        Stream(args.data / key, args.device, args.batch, 160, args.seed + i)
        for i, key in enumerate(("train", "validation"), 1)
    ]
    best = math.inf
    start = time.perf_counter()
    for step in range(1, args.steps + 1):
        if (step - 1) % 16 == 0:
            train.reset(args.seed + step)
        model.train()
        rate = (0.00012 if args.waveform else 0.00026) * (
            0.17 + 0.83 * math.cos(0.5 * math.pi * step / args.steps) ** 2
        )
        optimizer.param_groups[0]["lr"] = rate
        optimizer.zero_grad(set_to_none=True)
        loss = train.draw(model, args.waveform)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(model.parameters(), 0.6)
        optimizer.step()
        if step in (1, 10, 50) or step % 100 == 0:
            print(f"{step} loss {loss.item():.6f} {time.perf_counter() - start:.1f}s", flush=True)
        if step % 500 == 0 or step == args.steps:
            model.eval()
            with torch.no_grad():
                valid.reset(args.seed + 90000)
                score = (
                    torch.stack([valid.draw(model, args.waveform) for _ in range(24)]).mean().item()
                )
            print(f"{step} validation {score:.6f}", flush=True)
            if not math.isfinite(score):
                raise FloatingPointError("Divergent loss")
            if score < best:
                best = score
                torch.save(model.state_dict(), args.out / "best.tmp")
                (args.out / "best.tmp").replace(args.out / "best.pt")


if __name__ == "__main__":
    main()
