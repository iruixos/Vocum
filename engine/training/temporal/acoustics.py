"""Randomized desk, case and switch transients for development mixtures."""

import numpy as np
from scipy.fft import irfft, rfft


def resonant(rng, size, rate):
    # A single desk rings at similar modes across multiple key strikes.
    # Let damping, microphone placement and key pressure vary independently.
    impulse = np.zeros(size, dtype="f")
    strikes = np.zeros(size, dtype="f")
    t = np.arange(6000) / rate
    i = int(rng.integers(0, 6000))
    period = rng.uniform(0.055, 0.25)
    while i < size:
        for factor, offset in [
            (1, 0),
            (rng.uniform(0.12, 0.95), int(rng.uniform(0.02, 0.13) * rate)),
        ]:
            start = i + offset
            if start >= size:
                continue
            amp = factor * rng.uniform(0.35, 1.6)
            impulse[start] += amp * rng.choice([-1.0, 1.0])
            n = min(size - start, len(t))
            spread = rng.uniform(0.00025, 0.008)
            attack = rng.normal(size=n) * np.exp(-t[:n] / spread)
            strikes[start : start + n] += amp * attack
        i += int(rate * period * rng.uniform(0.55, 1.55))
        if rng.random() < 0.15:
            i += int(rng.integers(2000, 24000))

    def unit(x):
        return x / (np.sqrt(np.mean(x * x)) + 1.0e-8)

    # Use a short, highly damped switch, a longer keycap resonance, and
    # low-frequency energy from vibration transmitted through a desk mount.
    body = np.zeros_like(t)
    base = rng.uniform(32, 215)
    for j in range(rng.integers(1, 6)):
        f = base * rng.uniform(0.7, 1.4)
        body += np.exp(-t * rng.uniform(14, 95)) * np.sin(2 * np.pi * f * t + rng.uniform(-3, 3))
    case = np.zeros_like(t)
    for j in range(rng.integers(2, 10)):
        f = rng.choice([rng.uniform(220, 2400), rng.uniform(2500, 13500)])
        case += np.exp(-t * rng.uniform(40, 600)) * np.sin(2 * np.pi * f * t + rng.uniform(-3, 3))

    def ring(x):
        return unit(irfft(rfft(impulse) * rfft(x.astype("f"), n=size), n=size))

    return unit(
        ring(body) * 10 ** rng.uniform(-1.5, 1.35)
        + ring(case) * 10 ** rng.uniform(-0.9, 0.7)
        + unit(strikes)
    )


def color(rng, audio):
    # Vary broad EQ, narrower resonances, bandwidth and early room reflections.
    n = len(audio)
    f = np.linspace(0, 24000, n // 2 + 1, dtype="f")
    anchors = np.array([0, 70, 130, 320, 600, 1000, 2000, 3000, 5000, 8000, 11500, 16500, 24000])
    shape = np.interp(f, anchors, np.exp(rng.normal(0, rng.uniform(0.3, 1.15), size=len(anchors))))
    shape *= (np.maximum(80, f) / 1200) ** rng.uniform(-0.7, 0.7)
    if rng.random() < 0.65:
        shape *= 1 - 1 / (1 + (f / rng.uniform(28, 250)) ** 2)
    if rng.random() < 0.5:
        shape /= 1 + (f / rng.uniform(3200, 20000)) ** rng.uniform(1.5, 7)
    if rng.random() < 0.43:
        center = rng.uniform(1000, 16000)
        shape *= 1 + 10 ** rng.uniform(0.1, 1.1) * np.exp(
            -(((f - center) / rng.uniform(120, 2800)) ** 2)
        )
    if rng.random() < 0.6:
        ir = np.zeros(n, dtype="f")
        decay = rng.uniform(0.04, 0.28)
        step = np.arange(14400) / 48000
        tail = rng.normal(size=len(step)) * np.exp(-step * 6.9 / decay)
        ir[65 : 65 + len(step)] = tail / np.linalg.norm(tail) * rng.uniform(0.04, 1.2)
        ir[0] = 1.0
        response = rfft(ir)
    else:
        response = 1.0
    x = irfft(rfft(audio.astype("f")) * shape.astype("f") * response, n=n)
    return x / max(np.sqrt(np.mean(x * x)), 1.0e-7)
