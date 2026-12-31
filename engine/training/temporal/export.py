"""Export only the trained float32 matrices in the runtime's declared order."""

import argparse
import hashlib
from pathlib import Path

import numpy as np
import torch
from model import Temporal


def export(source, target):
    model = Temporal()
    model.load_state_dict(torch.load(source, weights_only=True, map_location="cpu"))
    params = model.state_dict()
    keys = ["encode.weight", "encode.bias"]
    for layer in range(2):
        for branch in ("ih", "hh"):
            keys.extend(f"context.{part}_{branch}_l{layer}" for part in ("weight", "bias"))
    keys += ["mask.weight", "mask.bias"]
    data = np.concatenate([params[k].numpy().ravel() for k in keys]).astype("<f4")
    if set(keys) != set(params) or data.size != 2094112 or not np.isfinite(data).all():
        raise ValueError("Invalid dimensions or non-finite parameters")
    raw = data.tobytes()
    target.write_bytes(raw)
    print(hashlib.sha256(raw).hexdigest(), target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkpoint", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    export(args.checkpoint, args.output)
