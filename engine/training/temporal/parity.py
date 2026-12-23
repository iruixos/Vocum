"""Compare the complete C++ signal path with the training-time graph."""

import argparse
import subprocess
from pathlib import Path

import numpy as np
import torch
from model import HOP, Temporal, window
from validate import apply


def load_weights(path):
    model = Temporal()
    values = np.fromfile(path, dtype="<f4")
    offset = 0
    state = model.state_dict()
    keys = ["encode.weight", "encode.bias"]
    for layer in (0, 1):
        for matrix in ("ih", "hh"):
            keys.extend(f"context.{kind}_{matrix}_l{layer}" for kind in ("weight", "bias"))
    keys += ["mask.weight", "mask.bias"]
    for k in keys:
        parameter = state[k]
        n = parameter.numel()
        parameter.copy_(torch.from_numpy(values[offset : offset + n].reshape(parameter.shape)))
        offset += n
    if len(values) != offset or not np.isfinite(values).all():
        raise ValueError("Wrong Temporal file format")
    model.load_state_dict(state)
    return model.eval()


@torch.no_grad()
def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument(
        "--weights", type=Path, default=Path(__file__).resolve().parents[2] / "temporal.f32"
    )
    parser.add_argument("--speech", type=Path)
    args = parser.parse_args()
    torch.set_num_threads(2)
    rng = np.random.default_rng(92107)
    model = load_weights(args.weights)
    win = window("cpu")
    noise = rng.normal(0, 0.05, HOP * 320).astype("<f4")
    noise[: HOP * 50] = 0
    noise[HOP * 200 :] *= 0.05
    tone = np.sin(np.arange(len(noise)) * 2 * np.pi * 173.6 / 48000).astype("<f4") * 0.1
    # A pure sinusoid leaves hundreds of effectively empty FFT bins. Small
    # differences between GStreamer FFT and torch.fft in those bins affect
    # normalized phase. Keep a separate -66 dB relative bound for that case.
    samples = [("noise", noise), ("tone", noise + tone)]
    if args.speech:
        import soundfile as sf

        speech, rate = sf.read(args.speech, dtype="float32")
        if rate != 48000 or speech.ndim != 1:
            raise ValueError("Use mono 48 kHz")
        samples.append(("speech", np.pad(speech, (0, -len(speech) % HOP))))
    for case, audio in samples:
        x = torch.from_numpy(audio).unsqueeze(0)
        expected = apply(model, x, win, 0.85)[0].numpy()
        raw = subprocess.check_output(
            [args.binary.resolve(), ".85"], input=np.pad(audio, (0, HOP)).tobytes()
        )
        output = np.frombuffer(raw, "<f4")[HOP:]
        peak = np.max(np.abs(output - expected))
        rel = np.linalg.norm(output - expected) / max(1e-6, np.linalg.norm(expected))
        print(f"{case} peak difference {peak:.7g}, relative RMS {rel:.7g}")
        tolerance = 0.0005 if case == "tone" else 0.00001
        if not (peak < tolerance and rel < tolerance):
            raise ValueError("Training/inference mismatch")


if __name__ == "__main__":
    main()
