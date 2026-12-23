"""A trained network on a recording, sample for sample in its place, as the plug-in would play it without its limit of the reduction.

    python -m zygote_ml.enhance noise-grid-b in.wav out.wav

For networks that hear one signal: those against clipping, reverberation in Hybrid and music also want what the signal processing made."""
from __future__ import annotations

import sys

import numpy as np
import soundfile as sf
import torch
from scipy.signal import resample_poly

from .evaluate import answer
from .features import FS


def main():
    name, source, target = sys.argv[1:4]
    x, fs = sf.read(source, dtype="float32", always_2d=True)
    if fs != FS:
        g = int(np.gcd(fs, FS))
        x = resample_poly(x, FS // g, fs // g, axis=0).astype(np.float32)
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    y = answer(name, torch.from_numpy(x.T.copy()).to(device), (), device)
    sf.write(target, y.cpu().numpy().T, FS, subtype="FLOAT")
    print(f"{target}: {x.shape[0] / FS:.1f} s, {x.shape[1]} channels")


if __name__ == "__main__":
    main()
