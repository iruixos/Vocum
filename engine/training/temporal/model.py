"""Vocum Temporal, a causal full-band gain estimator. No imported weights."""

import math

import torch
import torch.nn.functional as F
from torch import nn

HOP = 480
BANDS = 160
WIDTH = 384
INPUTS = 512


def bands(x):
    # Keep 50 Hz resolution through 4.8 kHz. Pool 4 or 8 bins above it.
    return torch.cat(
        (
            x[..., :96],
            x[..., 96:224].unflatten(-1, (32, 4)).mean(-1),
            x[..., 224:480].unflatten(-1, (32, 8)).mean(-1),
        ),
        dim=-1,
    )


def window(device):
    return ((torch.arange(960, device=device) + 0.5) * (math.pi / 960)).sin()


def previous(x):
    return F.pad(x[:, :-1], (0, 0, 1, 0))


def analysis(x, win):
    frames = F.pad(x, (HOP, 0)).unfold(-1, 960, HOP)
    z = torch.fft.rfft(frames * win)
    power = bands(z.real.square() + z.imag.square())
    return frames, z, power


def features(frames, z, power):
    old = previous(z)
    dot = z.real * old.real + z.imag * old.imag
    # Compensate the alternating phase from the 50% hop.
    dot[..., 1::2].neg_()
    coherence = bands(dot) * torch.rsqrt(power * previous(power) + 1.0e-12)
    level = torch.log2(power + 1.0e-9)
    delta = ((level - previous(level)) * 0.125).clamp(-2.0, 2.0)
    delta[:, 0].zero_()

    def attack(x):
        e = x.unflatten(-1, (16, 60)).square().sum(-1)
        return torch.log2(1 + 16 * e / (e.sum(-1, keepdim=True) + 1.0e-9)) * 0.5 - 0.5

    return torch.cat(
        (
            (level + 5) / 9,
            delta,
            coherence,
            attack(frames),
            attack(F.pad(frames[..., 1:] - frames[..., :-1], (1, 0))),
        ),
        dim=-1,
    )


class Temporal(nn.Module):
    def __init__(self):
        super().__init__()
        self.encode = nn.Linear(INPUTS, WIDTH)
        self.context = nn.GRU(WIDTH, WIDTH, num_layers=2, batch_first=True)
        self.mask = nn.Linear(2 * WIDTH, BANDS)

    def forward(self, inputs, state=None):
        encoded = torch.tanh(self.encode(inputs))
        context, state = self.context(encoded, state)
        return torch.sigmoid(self.mask(torch.cat((context, encoded), -1))), state


def objective(gain, clean, noise):
    # Approximate the optimal band gain. Compressed amplitude emphasizes
    # quiet consonants, linear energy penalizes loud clacks and missing vowels.
    total = clean + noise
    target = clean / (total + 1.0e-10)
    error = gain.float() - target
    error2 = (torch.sqrt(gain.float() + 1.0e-5) - torch.sqrt(target + 1.0e-5)).square()

    def weighted(loss, weight):
        return ((loss * weight).sum((1, 2)) / (weight.sum((1, 2)) + 1.0e-7)).mean()

    return (
        weighted(error.square(), total.pow(0.92))
        + weighted(error2, total.pow(0.37))
        + 0.5 * weighted(error.square(), total.pow(0.45) * (1 + 0.65 * target))
    )
