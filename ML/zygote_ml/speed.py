"""What a finished network costs on this computer, for docs/machine_learning/onnx_pipeline.md.

    python -m zygote_ml.speed noise-voice        (the graphics card has to be free)

One frame lasts 5.33 ms. "Frame by frame" is what a real-time plug-in needs: the input goes to the card, the answer comes back,
then the next frame. "At once" is offline work on a whole recording."""
from __future__ import annotations

import sys
import time

import numpy as np
import torch

from . import nets
from .enhance import load
from .export import RUNS, frames
from .features import FS, HOP


def main():
    name = sys.argv[1]
    torch.set_num_threads(1)
    net = load(name)
    x = torch.randn(1, 4 * FS) * 0.02
    with torch.no_grad():
        f, low, *_ = frames(net, x)
    count, step = f.shape[1], 1000 * HOP / FS
    rows = []

    @torch.no_grad()
    def stream(n, device, half, frames_=400):
        n = n.to(device)
        state, t = None, []
        before = torch.zeros(1, 2, 1, low.shape[3])
        for i in range(frames_):
            t0 = time.perf_counter()
            a, b = f[:, i: i + 1].to(device), torch.cat([before, low[:, :, i: i + 1]], 2).to(device)
            with torch.autocast(device, torch.float16, enabled=half):
                g, p, q, w, state = n(a, b, state, True)
            g.cpu(), q.cpu()
            t.append(1000 * (time.perf_counter() - t0))
            before = low[:, :, i: i + 1]
        return float(np.median(t[50:])), float(np.percentile(t[50:], 99))

    if torch.cuda.is_available():
        rows.append(("PyTorch, GeForce, frame by frame, 32 bit", *stream(load(name), "cuda", False)))
        rows.append(("PyTorch, GeForce, frame by frame, 16 bit", *stream(load(name), "cuda", True)))
        n = load(name).cuda()
        a, b = f.cuda(), low.cuda()
        for half in (False, True):
            for _ in range(3):
                torch.cuda.synchronize()
                t0 = time.perf_counter()
                with torch.no_grad(), torch.autocast("cuda", torch.float16, enabled=half):
                    n(a, b)
                torch.cuda.synchronize()
                d = 1000 * (time.perf_counter() - t0) / count
            rows.append((f"PyTorch, GeForce, at once, {16 if half else 32} bit", d, d))
        print(f"video memory of one network: {torch.cuda.max_memory_allocated() / 2 ** 20:.0f} MB")
    rows.append(("PyTorch, one core, frame by frame, 32 bit", *stream(load(name), "cpu", False)))
    import onnxruntime as ort
    o = ort.SessionOptions()
    o.intra_op_num_threads = 1
    s = ort.InferenceSession(str(RUNS / name / f"{name}.onnx"), o, providers=["CPUExecutionProvider"])
    for _ in range(2):
        t0 = time.perf_counter()
        s.run(None, {"features": f.numpy(), "low": low.numpy()})
        d = 1000 * (time.perf_counter() - t0) / count
    rows.append(("ONNX Runtime, one core, at once, 32 bit", d, d))
    print(f"{name}, {nets.count(net) / 1e6:.2f} M weights; one frame lasts {step:.2f} ms")
    for r in rows:
        print("%-44s %6.3f ms per frame (99 %%: %.3f), %5.1f %% of real time" % (*r, 100 * r[1] / step))


if __name__ == "__main__":
    main()
