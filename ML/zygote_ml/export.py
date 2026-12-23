"""Packs trained weights for the plug-in, and exports the same network to ONNX.

    python -m zygote_ml.export noise-band            ML/runs/noise-band/best.pt -> Models/noise-band.zrn, ML/runs/.../noise-band.onnx

Checks: the packed 8-bit weights give the results of the original ones; ONNX Runtime agrees with PyTorch. The .zrn file
carries test frames with the expected results, so the plug-in repeats the first check itself before it uses a model."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

import numpy as np
import torch

from . import nets
from .features import FS, HOP, Front
from .mixer import Mixer
from .train import RUNS, lowest

ROOT = Path(__file__).resolve().parents[2]
MODELS = ROOT / "ML" / "exports"  # what ships is copied to Models/ by hand, after the validation


def fnv(data: bytes) -> int:
    h = 14695981039346656037
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def rows(w):
    """One byte per weight, and a scale for every row."""
    scale = (w.abs().amax(1) / 127).clamp(min=1e-12)
    return scale, torch.round(w / scale[:, None]).clamp(-127, 127).to(torch.int8)


def packed(v):
    """The value a weight has in the plug-in."""
    if v.dim() == 2:
        s, q = rows(v)
        return s[:, None] * q.float()
    return v.half().float()


def load(name, half=True, file="best.pt"):
    s = torch.load(RUNS / name / file, map_location="cpu", weights_only=True)
    net = nets.build(s["config"])
    w = {k: (packed(v) if half else v) for k, v in s["mean"].items()}
    net.load_state_dict(w)
    return net.eval(), s


def frames(net, x, ahead=1.0):
    """Features and outputs for some audio, on the CPU in 32-bit arithmetic."""
    front = Front("cpu")
    X = front.stft(x)
    f, _ = front.features(X)
    f = torch.cat([f, torch.full_like(f[:, :, :1], ahead)], 2)
    if net.config["kind"] == "band":
        g, p, _ = net(f)
        return f, None, g, p, None, None
    low = lowest(X, nets.VoiceNet.LOW, front.memory)
    g, p, q, a = net(f, low)
    return f, low, g, p, q, a


def pack(name, count=40):
    net, s = load(name)
    run = json.loads((RUNS / name / "config.json").read_text())
    voice = net.config["kind"] == "voice"
    task = run["task"]
    x = Mixer(task, "valid", torch.device("cpu"), 77).make(1, FS)[0]
    with torch.no_grad():
        f, low, g, p, q, a = frames(net, x)
    # What the finished network was measured to do in the plug-in; without a measurement the plug-in says so.
    measured = RUNS / name / "benchmark.txt"
    benchmark = measured.read_text(encoding="utf-8").strip() if measured.exists() else ""
    d = json.dumps({"id": f"Z-{task.capitalize()}Net-{'L' if voice else 'S'}", "task": task, "version": 1, "architecture": net.config, "parameters": nets.count(net), "sampleRate": FS, "step": HOP,
                    "precision": "matrices int8 per row, the rest float16", "data": run["data"], "rooms": run["rooms"], "steps": s["step"], "minutes": round(s["spent"] / 60, 1), "validation": round(s["best"], 5),
                    "licence": "AGPL-3.0, trained by the ZYGOTE REPAIR project", **({"benchmark": benchmark} if benchmark else {})}, separators=(",", ":")).encode()
    out = bytearray(b"ZRN1" + struct.pack("<i", len(d)) + d + struct.pack("<i", len(task)) + task.encode())
    c = net.config
    out += struct.pack("<4i", int(voice), c["groups"], c["layers"], c.get("channels", 0))
    exact, _ = load(name, False)
    for k, v in exact.state_dict().items():
        if v.dim() == 2:
            scale, whole = rows(v)
            out += scale.numpy().astype("<f4").tobytes() + whole.numpy().tobytes()
        else:
            out += v.half().numpy().astype("<f2").tobytes()
    out += struct.pack("<i", count)
    for t in range(count):
        out += f[0, t].numpy().astype("<f4").tobytes()
        if voice:
            out += low[0, :, t].numpy().astype("<f4").tobytes()
        out += g[0, t].numpy().astype("<f4").tobytes() + p[0, t].numpy().astype("<f4").tobytes()
        if voice:
            out += q[0, :, :, t].numpy().astype("<f4").tobytes() + a[0, t].numpy().astype("<f4").tobytes()
    out += struct.pack("<Q", fnv(bytes(out)))
    MODELS.mkdir(exist_ok=True)
    path = MODELS / f"{name}.zrn"
    path.write_bytes(out)
    print(f"{path.name}: {nets.count(net) / 1e3:.0f} k parameters, {len(out) / 2 ** 20:.2f} MB, sha256 {hashlib.sha256(out).hexdigest()[:16]}")
    full, _ = load(name, False)
    with torch.no_grad():
        g2 = frames(full, x)[2]
    d = (g - g2).abs()
    print(f"packed weights against 32-bit: difference of a gain {float(d.mean()):.5f} in the mean, {float(d.max()):.4f} at most")
    return net, f, low, g


def to_onnx(name, net, f, low, g):
    import onnx
    import onnxruntime as ort

    class Whole(torch.nn.Module):
        def __init__(self, n):
            super().__init__()
            self.n = n

        def forward(self, features, low=None):
            return self.n(features)[:2] if low is None else self.n(features, low)

    path = RUNS / name / f"{name}.onnx"
    voice = low is not None
    args = (f, low) if voice else (f,)
    torch.onnx.export(Whole(net), args, str(path), input_names=["features", "low"][: len(args)], output_names=["gains", "presence", "filter", "amount"][: 4 if voice else 2],
                      dynamic_axes={"features": {0: "batch", 1: "frames"}, **({"low": {0: "batch", 2: "frames"}} if voice else {}), "gains": {0: "batch", 1: "frames"}}, opset_version=17, dynamo=False)
    onnx.checker.check_model(onnx.load(str(path)))
    s = ort.InferenceSession(str(path), providers=["CPUExecutionProvider"])
    r = s.run(None, dict(zip(["features", "low"], [v.numpy() for v in args])))
    print(f"{path.name}: ONNX Runtime against PyTorch, largest difference {np.abs(r[0] - g.numpy()).max():.2e}")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("names", nargs="+")
    p.add_argument("--no-onnx", action="store_true")
    a = p.parse_args()
    for n in a.names:
        r = pack(n)
        if not a.no_onnx:
            to_onnx(n, *r)
