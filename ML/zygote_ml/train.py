"""Trains one network within a fixed time.

    python -m zygote_ml.train noise --minutes 50
    python -m zygote_ml.train reverb --minutes 30 --init noise-voice      starts from the weights of another run

A run lives in ML/runs/<task>-<net>: configuration, log, last state (every two minutes, to continue after a power cut:
start the same command again) and the best averaged weights by validation. The clock counts training time only and
continues with the state, so the budget holds across restarts. All runs together may use two hours (ML/runs/clock.json)."""
from __future__ import annotations

import argparse
import json
import math
import time
from pathlib import Path

import torch

from . import nets
from .features import BANDS, Front
from .mixer import FS, Mixer

ROOT = Path(__file__).resolve().parents[2]
RUNS = ROOT / "ML" / "runs"
LIMIT = 120 * 60  # seconds of training for all networks together
WARM = 0.5  # seconds at the start of every example that do not count: the trackers settle


def ideal(S, M, front):
    """Band gains that would leave the target, and the band powers."""
    n = 1024 * 1024
    s = (S.real ** 2 + S.imag ** 2) @ front.gather.T / n
    m = (M.real ** 2 + M.imag ** 2) @ front.gather.T / n
    d = M - S
    v = (d.real ** 2 + d.imag ** 2) @ front.gather.T / n
    return torch.sqrt(s / (s + v + 1e-13)), s, m


def compressed(X, c=0.3):
    a = X.abs().clamp(min=1e-6)
    return a ** c, X / a * a ** c


def spectral_loss(Y, S, first, scale):
    """Compressed magnitude and complex spectrum; the level of the example is taken out."""
    ym, yc = compressed(Y[:, first:] * scale)
    sm, sc = compressed(S[:, first:] * scale)
    over = torch.relu(sm - ym)  # losing voice is worse than leaving noise
    return ((ym - sm) ** 2).mean() + 0.35 * (yc - sc).abs().pow(2).mean() + 0.6 * (over ** 2).mean()


def lowest(X, count, memory):
    """The lowest bins divided by their running level, real and imaginary part as channels."""
    from .features import exponential
    L = X[:, :, :count]
    p = exponential((L.real ** 2 + L.imag ** 2), memory)
    L = L / torch.sqrt(p + 1e-6)
    return torch.stack([L.real, L.imag], 1)


def late(x, frames):
    """x delayed by some frames (dimension 1)."""
    return x if frames == 0 else torch.nn.functional.pad(x, (0,) * (2 * (x.dim() - 2)) + (frames, 0))[:, : x.shape[1]]


def clock(name, seconds=None):
    """Seconds trained by the other runs; with `seconds` it notes those of this one."""
    path = RUNS / "clock.json"
    c = json.loads(path.read_text()) if path.exists() else {}
    if seconds is not None:
        c[name] = round(seconds, 1)
        path.write_text(json.dumps(c, indent=1))
    return sum(v for k, v in c.items() if k != name)


def deep_filter(X, q, order):
    """q: batch x order x 2 x frames x bins. Sum over the last `order` frames of the lowest bins."""
    low = q.shape[-1]
    L = X[:, :, :low]
    y = 0
    for i in range(order):
        past = torch.nn.functional.pad(L, (0, 0, i, 0))[:, : L.shape[1]]
        y = y + torch.complex(q[:, i, 0], q[:, i, 1]) * past
    return y


class Trainer:
    def __init__(self, a):
        self.a = a
        self.dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
        torch.backends.cudnn.benchmark = True
        torch.set_num_threads(2)
        self.dir = RUNS / f"{a.task}-{a.net}{a.tag}"
        self.dir.mkdir(parents=True, exist_ok=True)
        torch.manual_seed(a.seed)
        self.front = Front(self.dev)
        self.net = (nets.BandNet(a.groups or 2, a.layers or 2) if a.net == "band" else nets.VoiceNet(a.groups or 3, a.layers or 3)).to(self.dev)
        self.mean = nets.build(self.net.config).to(self.dev)
        if a.init:
            self.net.load_state_dict(torch.load(RUNS / a.init / "best.pt", map_location=self.dev, weights_only=True)["mean"])
        self.mean.load_state_dict(self.net.state_dict())
        self.opt = torch.optim.AdamW(self.net.parameters(), a.lr, (0.9, 0.98), weight_decay=0.01)
        self.scaler = torch.amp.GradScaler("cuda", enabled=self.dev.type == "cuda")
        self.step, self.spent, self.best = 0, 0.0, 1e9
        state = self.dir / "last.pt"
        if state.exists() and not a.fresh:
            s = torch.load(state, map_location=self.dev, weights_only=True)
            for k in ("net", "mean", "opt", "scaler"):
                getattr(self, k).load_state_dict(s[k])
            self.step, self.spent, self.best = s["step"], s["spent"], s["best"]
            print(f"continuing at step {self.step}, {self.spent / 60:.1f} min spent", flush=True)
        self.train_mix = Mixer(a.task, "train", self.dev, a.seed + self.step)
        self.valid_mix = Mixer(a.task, "valid", self.dev, 1234)
        self.valid = [tuple(t.cpu() for t in self.scene(self.valid_mix, 8)) for _ in range(10)]
        (self.dir / "config.json").write_text(json.dumps({"task": a.task, "net": self.net.config, "parameters": nets.count(self.net), "arguments": vars(a),
                                                          "data": {k: getattr(self.train_mix, k).info["source"] for k in ("speech", "singing", "noise")}, "rooms": "MOTUS (CC BY 4.0) and synthetic"}, indent=1))

    def scene(self, mixer, batch):
        n = int(self.a.seconds * FS)
        return mixer.make(batch, n)

    def loss(self, net, scene, ahead, details=False):
        mix, target = scene
        X, S = self.front.stft(mix), self.front.stft(target)
        with torch.no_grad():
            f, _ = self.front.features(X)
            f = torch.cat([f, torch.full_like(f[:, :, :1], ahead / nets.AHEAD)], 2)
            # What the output is compared with lies `ahead` frames behind the newest frame.
            newest, X, S = X, late(X, ahead), late(S, ahead)
            want, s, m = ideal(S, X, self.front)
        first = int(WARM * FS / 256)
        scale = 30.0 / X[:, first:].abs().pow(2).mean((1, 2), keepdim=True).sqrt().clamp(min=1e-5)
        with torch.autocast("cuda", torch.float16, enabled=self.dev.type == "cuda"):
            if self.net.config["kind"] == "band":
                g, p, _ = net(f)
                q = None
            else:
                low = lowest(newest, nets.VoiceNet.LOW, self.front.memory)
                g, p, q, alpha = net(f, low)
        g, p = g.float(), p.float()
        # Bands that carry nothing in either signal teach nothing.
        weight = (m[:, first:] > 1e-11).float() * (0.3 + 0.7 * torch.clamp(torch.log10(m[:, first:] / 1e-11) / 5, 0, 1))
        d = g[:, first:].clamp(min=1e-4) ** 0.5 - want[:, first:].clamp(min=1e-4) ** 0.5
        bands = ((d ** 2 + 8 * d ** 4) * weight).sum() / weight.sum().clamp(min=1)
        Y = X * (g @ self.front.spread.T)
        if q is not None:
            fine = deep_filter(newest, q.float(), nets.VoiceNet.ORDER)
            al = alpha.float()
            Y = torch.cat([al * fine + (1 - al) * Y[:, :, : nets.VoiceNet.LOW], Y[:, :, nets.VoiceNet.LOW:]], 2)
        whole = spectral_loss(Y, S, first, scale)
        # Presence: a voice in this frame.
        loud = s.mean(2)
        there = (loud > loud.amax(1, keepdim=True) * 1e-3).float()[:, first:]
        pr = p[:, first:, 0].clamp(1e-4, 1 - 1e-4)
        seen = -(there * pr.log() + (1 - there) * (1 - pr).log()).mean()
        total = 2.0 * bands + whole + 0.05 * seen
        return (total, bands, whole, seen, Y, X, S) if details else total

    @torch.no_grad()
    def check(self):
        out = torch.zeros(4, device=self.dev)
        self.mean.eval()
        for i, s in enumerate(self.valid):
            t = self.loss(self.mean, [v.to(self.dev) for v in s], (i % 2) * nets.AHEAD, True)
            out += torch.stack([v.detach() for v in t[:4]]) / len(self.valid)
        self.mean.train()
        return out.tolist()

    def save(self, name="last.pt"):
        t = self.dir / (name + ".tmp")
        torch.save({"net": self.net.state_dict(), "mean": self.mean.state_dict(), "opt": self.opt.state_dict(), "scaler": self.scaler.state_dict(), "step": self.step, "spent": self.spent, "best": self.best, "config": self.net.config}, t)
        t.replace(self.dir / name)

    def rate(self):
        """Warm-up, then a cosine over the time budget (not over a number of steps: the clock decides)."""
        x = min(1.0, self.spent / (self.a.minutes * 60))
        # (validation is not training and does not count)
        return self.a.lr * min(1.0, (self.step + 1) / 300) * (0.03 + 0.97 * 0.5 * (1 + math.cos(math.pi * x)))

    def run(self):
        a, name = self.a, self.dir.name
        budget = min(self.a.minutes * 60, LIMIT - clock(name))
        print(f"{nets.count(self.net) / 1e6:.2f} M parameters, {budget / 60:.1f} min for this run, {clock(name) / 60:.1f} used by the others", flush=True)
        log = open(self.dir / "log.txt", "a", encoding="utf-8")
        shown, saved, tick = time.time(), time.time(), time.time()
        total = torch.zeros((), device=self.dev)
        count = 0
        while self.spent < budget and self.step < a.steps:
            for g in self.opt.param_groups:
                g["lr"] = self.rate()
            l = self.loss(self.net, self.scene(self.train_mix, a.batch), 0 if self.step % 5 < 2 else nets.AHEAD)
            self.opt.zero_grad(set_to_none=True)
            self.scaler.scale(l).backward()
            self.scaler.unscale_(self.opt)
            torch.nn.utils.clip_grad_norm_(self.net.parameters(), 1.0)
            self.scaler.step(self.opt)
            self.scaler.update()
            self.step += 1
            total += l.detach()
            count += 1
            keep = min(0.998, (1 + self.step) / (20 + self.step))
            with torch.no_grad():
                torch._foreach_lerp_(list(self.mean.parameters()), list(self.net.parameters()), 1 - keep)
            if self.step % 60 == 0:
                self.train_mix.renew()
            if self.step % a.every == 0 or self.step == a.steps:
                if self.dev.type == "cuda":
                    torch.cuda.synchronize()
                now = time.time()
                self.spent += now - tick
                clock(name, self.spent)
                v = self.check()
                line = f"step {self.step} {self.spent / 60:.1f} min lr {self.rate():.2e} train {float(total) / count:.4f} valid {v[0]:.4f} (bands {v[1]:.4f} spectrum {v[2]:.4f} presence {v[3]:.3f}) {(now - shown) / count * 1000:.0f} ms/step"
                if self.dev.type == "cuda":
                    line += f" {torch.cuda.max_memory_allocated() / 2 ** 30:.1f} GB"
                if v[0] < self.best:
                    self.best = v[0]
                    self.save("best.pt")
                    line += " *"
                print(line, flush=True)
                log.write(line + "\n")
                log.flush()
                total.zero_()
                count = 0
                if time.time() - saved > 120:
                    self.save()
                    saved = time.time()
                shown = tick = time.time()
        self.save()
        print(f"finished: {self.step} steps, {self.spent / 60:.1f} min, best {self.best:.4f}", flush=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("task", choices=["noise", "reverb", "wind", "bleed"])
    p.add_argument("--net", choices=["band", "voice"], default="voice")
    p.add_argument("--minutes", type=float, default=9)
    p.add_argument("--steps", type=int, default=10 ** 9)
    p.add_argument("--batch", type=int, default=8)
    p.add_argument("--init", default="")
    p.add_argument("--seconds", type=float, default=4.0)
    p.add_argument("--lr", type=float, default=1.2e-3)
    p.add_argument("--every", type=int, default=250)
    p.add_argument("--groups", type=int, default=0)
    p.add_argument("--layers", type=int, default=0)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--tag", default="")
    p.add_argument("--fresh", action="store_true")
    Trainer(p.parse_args()).run()


if __name__ == "__main__":
    main()
