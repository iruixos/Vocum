"""Research only. Local voice conditioning with no imported models or profiles."""

import sys
from pathlib import Path

import torch
import torch.nn.functional as F
from torch import nn

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "temporal"))
from model import HOP, analysis, features, objective, window


def descriptor(x, win):
    frames, z, power = analysis(x, win)
    observed = features(frames, z, power)
    # Relative spectrum and a short autocorrelation expose voice harmonics.
    spectral = observed[:, :, :160]
    rel = spectral - spectral[:, :, :96].mean(-1, keepdim=True)
    cepstrum = torch.fft.irfft(torch.log(z.abs() + 0.001), n=960)
    harmonic = cepstrum[..., 48:432:3] * 8
    return torch.cat((observed, rel, harmonic), -1), z


class SpeakerMask(nn.Module):
    """One recurrent trunk shared by the example voice and incoming voice."""

    def __init__(self):
        super().__init__()
        self.front = nn.Sequential(nn.Linear(800, 256), nn.LayerNorm(256), nn.SiLU())
        self.listen = nn.GRU(256, 192, batch_first=True)
        self.project = nn.Sequential(nn.Linear(192, 128), nn.LayerNorm(128))
        self.condition = nn.Sequential(
            nn.Linear(256 + 192 + 3 * 128, 320), nn.LayerNorm(320), nn.SiLU()
        )
        self.memory = nn.GRU(320, 320, batch_first=True, num_layers=2)
        self.gain = nn.Linear(640, 160)

    def describe(self, x):
        f = self.front(x)
        state, _ = self.listen(f)
        voice = self.project(state)
        return f, state, voice

    def profile(self, x):
        voice = self.describe(x)[-1]
        # Pool the full enrollment only. No time normalization of live frames.
        return F.normalize(voice.mean(1), dim=-1) * 128**0.5

    def forward(self, x, profile):
        f, state, voice = self.describe(x)
        reference = profile[:, None].expand_as(voice)
        y = self.condition(torch.cat((f, state, voice, reference, voice * reference), -1))
        h, _ = self.memory(y)
        return torch.sigmoid(self.gain(torch.cat((y, h), -1)))


def loss(model, reference, positive, clean, other, speaker, win):
    # Enrollment and target always come from different utterances.
    example = descriptor(reference, win)[0]
    target = descriptor(positive, win)[0]
    voice = model.profile(torch.cat((example, target), 0))
    profile, target_profile = voice.chunk(2)
    same = speaker[:, None] == speaker[None, :]
    logits = (profile @ target_profile.T) / 128 * 15
    # Repeated in-batch speakers are all positives.
    contrast = (logits.logsumexp(1) - logits.masked_fill(~same, -torch.inf).logsumexp(1)).mean()
    mix = descriptor(clean + other, win)[0]
    pred = model(mix, profile)
    c = analysis(clean, win)[2]
    n = analysis(other, win)[2]
    return objective(pred, c, n), contrast


@torch.no_grad()
def separate(model, reference, audio):
    win = window(audio.device)
    profile = model.profile(descriptor(reference, win)[0])
    x, z = descriptor(F.pad(audio, (0, HOP)), win)
    gain = model(x, profile)
    full = torch.cat(
        (
            gain[..., :96],
            gain[..., 96:128].repeat_interleave(4, -1),
            gain[..., 128:].repeat_interleave(8, -1),
            gain[..., -1:],
        ),
        -1,
    )
    frames = torch.fft.irfft(z * full) * win
    return (frames[:, 1:, :HOP] + frames[:, :-1, HOP:]).flatten(1)
