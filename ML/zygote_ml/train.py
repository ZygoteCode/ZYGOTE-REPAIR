"""Trains one network within a fixed time.

    python -m zygote_ml.train noise --minutes 180                                 three hours at most
    python -m zygote_ml.train noise --live --minutes 90 --init noise-grid        starts from the weights of another run
    python -m zygote_ml.train noise --width 96 --blocks 6 --across 48 --look 2 --tag=-studio

A run ends by itself when it is trained enough: it learns at full rate until the validation of the last sixth of the time is
less than 1.5 % better than that of the time around the middle (medians: single values swing by more than that), but at least for
a third of --minutes. Then the rate falls to nothing during half of the time spent, which is where a network gains its last part.
--minutes is the most it may take, whatever happens. The clock counts training time only and continues with the state: after an
interruption start the same command again.

A run lives in ML/runs/<task>-<net><tag>: configuration, log, last state and the best averaged weights by validation. A file
ML/runs/stop ends it at the next step, with everything saved; with --yield 1 it also makes room as soon as somebody uses the
computer (guard.py)."""
from __future__ import annotations

import argparse
import json
import math
import statistics
import sys
import time

import torch

from . import guard, nets
from .chain import LOW, Chain, first_tap, unclipped
from .features import HOP, SIZE, exponential
from .losses import Resolutions
from .mixer import Mixer

RUNS = guard.RUNS
WARM = 94  # frames at the start of a recording that do not count: the trackers settle
FRAMES, ROUNDS, GROUPS = 512, 6, 4  # a scene is read in six pieces of 2.7 s; four sets of scenes are in work at a time


def lowest(X, count, memory):
    """The lowest bins divided by their running level, real and imaginary part as channels."""
    L = X[:, :, :count]
    p = exponential((L.real ** 2 + L.imag ** 2), memory)
    L = L / torch.sqrt(p + 1e-6)
    return torch.stack([L.real, L.imag], 1)


def ideal(S, M, front):
    """Band gains that would leave the target, and the band powers."""
    n = SIZE * SIZE
    s = (S.real ** 2 + S.imag ** 2) @ front.gather.T / n
    m = (M.real ** 2 + M.imag ** 2) @ front.gather.T / n
    d = M - S
    v = (d.real ** 2 + d.imag ** 2) @ front.gather.T / n
    return torch.sqrt(s / (s + v + 1e-13)), s, m


def hear(front, *signals):
    """What a network hears of some recordings: 120 measures per frame and the lowest bins (real, imaginary, level); of every further
    signal of the same recordings the lowest bins, against the levels of the first."""
    X = front.stft(signals[0])
    f, _, level = front.features(X, LOW)
    low = [lowest(X, LOW, front.memory), level[:, None]]
    if len(signals) > 1:
        L = X[:, :, :LOW]
        p = torch.sqrt(exponential(L.real ** 2 + L.imag ** 2, front.memory) + 1e-6)
        for x in signals[1:]:
            E = front.stft(x)[:, :, :LOW]
            low.append(torch.stack([E.real / p, E.imag / p], 1).clamp(-8, 8))
    return f, torch.cat(low, 1)


def clock(name, seconds):
    """Seconds trained by every run."""
    path = RUNS / "clock.json"
    c = json.loads(path.read_text()) if path.exists() else {}
    c[name] = round(seconds, 1)
    path.write_text(json.dumps(c, indent=1))


class Scene:
    """Sounds of 16 s, read piece by piece. In the plug-in a network runs for hours: with separate clips of 4 s it met its own
    memory, and the running loudness and floor of its input, only as they are in the first seconds, and got worse after those."""

    def __init__(self, mixer, chain, batch, delay, pace=1):
        self.offset = pace - 1  # the first answer for a piece holds from its second frame on, when the network has heard two
        self.chain, self.delay, self.at, self.state, self.again = chain, delay, 0, None, 2
        n = FRAMES * ROUNDS * HOP
        parts = [mixer.make(b, n) for b in ([batch] if batch < 16 else [batch // 2, batch - batch // 2])]
        signals = [torch.cat(v) for v in zip(*parts)]  # what is heard, the target, further signals of the same recordings
        mix, target, more = signals[0], signals[1], signals[2:]
        front, f, low, top = chain.front, [], [], []
        for k in range(0, batch, 6):
            a, b = hear(front, mix[k: k + 6], *(m[k: k + 6] for m in more))
            f.append(a)
            low.append(b.half())
            S = front.stft(target[k: k + 6])
            top.append(((S.real ** 2 + S.imag ** 2) @ front.gather.T / SIZE ** 2).mean(2).amax(1))
        self.features, self.low, self.top = torch.cat(f), torch.cat(low), torch.cat(top)
        self.scale = 30.0 / mix.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-5) * math.sqrt(0.75)
        self.usual = target.pow(2).mean(1).clamp(min=1e-10)
        self.mix, self.target = ((v * 32767).round().to(torch.int16) for v in (mix, target))
        self.other = (more[0] * 32767).round().to(torch.int16) if more else None
        self.partly = mixer.task == "clip"  # of a clipped recording only the samples change that were cut off

    def to(self, device):
        for k in ("features", "low", "top", "scale", "usual", "mix", "target", "other"):
            if getattr(self, k) is not None:
                setattr(self, k, getattr(self, k).to(device))
        return self

    def piece(self, before):
        """Input of the network, and the frames its answers are for with `before` steps of context."""
        a, b = self.at * FRAMES, (self.at + 1) * FRAMES
        f = self.features[:, a:b]
        low = torch.nn.functional.pad(self.low, (0, 0, 1, 0))[:, :, a: b + 1].float()
        flag = torch.full_like(f[:, :, :1], 0.0 if self.chain.live else 1.0)
        frames = lambda x: self.chain.frames(x.float() / 32767, a + self.offset, FRAMES, before)
        return torch.cat([f, flag], 2), low, frames(self.mix), None if self.other is None else frames(self.other), frames

    def sound(self):
        """The target where the overlap-add of this piece is complete, the samples of the piece that is, and what is known already."""
        o = (self.at * FRAMES + self.offset + 1 - self.delay) * HOP - SIZE
        lo = SIZE if self.at else max(SIZE, (WARM + self.delay) * HOP)
        hi = min(FRAMES * HOP, self.target.shape[1] - o)
        cut = lambda v: v[:, o + lo: o + hi].float() / 32767
        return cut(self.target), slice(lo, hi), (cut(self.mix), cut(self.other)) if self.partly else None


class Trainer:
    def __init__(self, a):
        self.a = a
        self.dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
        torch.backends.cudnn.benchmark = True
        torch.set_num_threads(2)
        self.dir = RUNS / f"{a.task}-grid{'-live' if a.live else ''}{a.tag}"
        self.dir.mkdir(parents=True, exist_ok=True)
        torch.manual_seed(a.seed)
        self.chain = Chain(self.dev, a.live)
        extra = 2 * Mixer.MORE.get(a.task, 0)
        self.net = nets.Grid(a.width, a.blocks, a.across, a.look, extra=extra, still=0 if a.live else nets.AHEAD, pace=a.pace).to(self.dev)
        self.delay = self.net.delay
        self.before = first_tap(self.delay, self.net.ORDER) + self.net.ORDER - 1
        self.mean = nets.build(self.net.config).to(self.dev)
        if a.init:
            nets.adopt(self.net, torch.load(RUNS / a.init / "best.pt", map_location=self.dev, weights_only=True)["mean"])
        self.mean.load_state_dict(self.net.state_dict())
        self.opt = torch.optim.AdamW(self.net.parameters(), a.lr, (0.9, 0.98), weight_decay=0.01)
        self.scaler = torch.amp.GradScaler("cuda", enabled=self.dev.type == "cuda")
        self.step, self.spent, self.best = 0, 0.0, 1e9
        self.history, self.cool = [], None  # (seconds, validation); seconds at which the rate began to fall
        state = self.dir / "last.pt"
        if state.exists() and not a.fresh:
            s = torch.load(state, map_location=self.dev, weights_only=True)
            for k in ("net", "mean", "opt", "scaler"):
                getattr(self, k).load_state_dict(s[k])
            self.step, self.spent, self.best, self.history, self.cool = (s[k] for k in ("step", "spent", "best", "history", "cool"))
            print(f"continuing at step {self.step}, {self.spent / 60:.1f} min spent", flush=True)
        self.train_mix = Mixer(a.task, "train", self.dev, a.seed + self.step)
        valid_mix = Mixer(a.task, "valid", self.dev, 1234)
        with torch.no_grad():
            self.valid = [Scene(valid_mix, self.chain, 8, self.delay, a.pace).to("cpu") for _ in range(4)]
        del valid_mix
        torch.cuda.empty_cache()
        self.measure = Resolutions(self.dev)
        self.groups, self.turn = [None] * GROUPS, 0
        (self.dir / "config.json").write_text(json.dumps({"task": a.task, "net": self.net.config, "live": a.live, "parameters": nets.count(self.net), "operations": nets.operations(self.net),
                                                          "arguments": vars(a), "data": self.train_mix.sources()}, indent=1))

    def scene(self):
        """The next piece in turn; a set of scenes that is read to its end is replaced."""
        g = self.turn
        self.turn = (g + 1) % GROUPS
        if self.groups[g] is not None and self.groups[g].at == ROUNDS and self.groups[g].again > 0:
            self.groups[g].again -= 1  # once more from the start: making a scene takes longer than learning from it
            self.groups[g].at, self.groups[g].state = 0, None
        if self.groups[g] is None or self.groups[g].at == ROUNDS:
            new = self.groups[g] is None
            self.groups[g] = None
            with torch.no_grad():
                self.groups[g] = Scene(self.train_mix, self.chain, self.a.batch, self.delay, self.a.pace)
            if new:
                self.groups[g].at = g  # so that they do not all end together
        return self.groups[g]

    def loss(self, net, scene, details=False):
        x, low, X, other, frames = scene.piece(self.before)
        front, delay = self.chain.front, self.delay
        first = WARM + delay if scene.at == 0 else 0
        s, whole, known = scene.sound()
        with torch.no_grad():
            here = slice((self.before - delay) * self.chain.every, (self.before - delay + FRAMES) * self.chain.every, self.chain.every)
            want, power, m = ideal(frames(scene.target)[:, here], X[:, here], front)
        with torch.autocast("cuda", torch.float16, enabled=self.dev.type == "cuda"):
            g, p, q, share, state = net(x, low, scene.state, True)
        scene.state = [[v.detach() for v in b] for b in state]
        scene.at += 1
        g, p, q = g.float(), p.float(), q.float()
        # Bands that carry nothing in either signal teach nothing.
        weight = (m[:, first:] > 1e-11).float() * (0.3 + 0.7 * torch.clamp(torch.log10(m[:, first:].clamp(min=1e-11) / 1e-11) / 5, 0, 1))
        d = g[:, first:].clamp(min=1e-4) ** 0.5 - want[:, first:].clamp(min=1e-4) ** 0.5
        bands = ((d ** 2 + 8 * d ** 4) * weight).sum() / weight.sum().clamp(min=1)
        y = self.chain.sound(self.chain.apply(X, g, q, self.before, delay, other, share.float()))[:, whole]
        if known is not None:
            y = unclipped(y, *known)
        spectrum, clear, error = self.measure(y, s, scene.scale, scene.usual)
        # Presence: a voice in this frame.
        if self.a.task == "mouth":  # a click in this frame, loud enough to matter
            defect = (X[:, here] - frames(scene.target)[:, here]).abs().pow(2)[:, :, 17:].sum(2) / (SIZE * SIZE)
            there = ((defect > scene.top[:, None] * 2e-6 * SIZE) & (defect > 1e-2 * frames(scene.target)[:, here].abs().pow(2)[:, :, 17:].sum(2) / (SIZE * SIZE))).float()[:, first:]
        else:
            there = (power.mean(2) > scene.top[:, None] * 1e-3).float()[:, first:]
        pr = p[:, first:, 0].clamp(1e-4, 1 - 1e-4)
        seen = -(there * pr.log() + (1 - there) * (1 - pr).log()).mean()
        total = 0.4 * bands + spectrum + self.a.clear * clear + self.a.ratio * error + 0.05 * seen
        return (total, bands, spectrum, clear, seen, 10 * error) if details else total

    @torch.no_grad()
    def check(self):
        """Mean over the pieces of the validation scenes after the first one."""
        out = torch.zeros(6, device=self.dev)
        self.mean.eval()
        for s in self.valid:
            s.to(self.dev)
            s.at, s.state = 0, None
            for i in range(ROUNDS):
                t = torch.stack([v if torch.is_tensor(v) else torch.tensor(v, device=self.dev) for v in self.loss(self.mean, s, True)])
                if i:
                    out += t / (len(self.valid) * (ROUNDS - 1))
            s.state = None
            s.to("cpu")
        self.mean.train()
        return out.tolist()

    def save(self, name="last.pt"):
        t = self.dir / (name + ".tmp")
        torch.save({"net": self.net.state_dict(), "mean": self.mean.state_dict(), "opt": self.opt.state_dict(), "scaler": self.scaler.state_dict(), "step": self.step, "spent": self.spent, "best": self.best, "history": self.history, "cool": self.cool, "config": self.net.config, "live": self.a.live}, t)
        t.replace(self.dir / name)

    def end(self):
        """Seconds at which this run is over."""
        limit = self.a.minutes * 60
        return limit if self.cool is None else min(limit, 1.5 * self.cool)

    def rate(self):
        """Warm-up, full rate, and half a cosine once the network has learnt what it can at that rate."""
        x = 0.0 if self.cool is None else min(1.0, (self.spent - self.cool) / max(1.0, self.end() - self.cool))
        return self.a.lr * min(1.0, (self.step + 1) / 300) * (0.02 + 0.98 * 0.5 * (1 + math.cos(math.pi * x)))

    def settle(self, value):
        """Decides after a validation whether the rate is to fall from now on. The logarithm of the error counts from its lowest
        possible value, -40 dB: the sum of all losses may come close to zero, and percentages of it mean nothing."""
        self.history.append((self.spent, value + 4 * self.a.ratio))
        if self.cool is not None:
            return
        late = self.spent >= self.a.minutes * 60 / 1.5
        if self.spent > self.a.minutes * 60 / 3:
            now = [v for t, v in self.history if t > 5 / 6 * self.spent]
            then = [v for t, v in self.history if 0.4 * self.spent < t <= 0.6 * self.spent]
            if len(now) > 2 and len(then) > 2:
                late = late or statistics.median(now) > 0.985 * statistics.median(then)
        if late:
            self.cool = self.spent
            print(f"trained at full rate for {self.spent / 60:.0f} min; the rate falls until {self.end() / 60:.0f} min", flush=True)

    def run(self):
        """True when the budget is spent, False when the run made room for the user."""
        a, name = self.a, self.dir.name
        print(f"{name}: {nets.count(self.net) / 1e6:.2f} M parameters, {nets.operations(self.net) / 1e6:.2f} M operations per step of {self.net.pace} frames, delay {self.delay}, at most {(a.minutes * 60 - self.spent) / 60:.1f} min", flush=True)
        log = open(self.dir / "log.txt", "a", encoding="utf-8")
        tick, saved = time.time(), time.time()
        start, first = self.spent, self.step
        total, count = torch.zeros((), device=self.dev), 0
        while self.spent < self.end() and self.step < a.steps:
            if guard.stopped() or (a.yield_ and guard.touched()):
                self.save()
                clock(name, self.spent)
                print(f"{time.strftime('%H:%M')} paused at step {self.step}, {self.spent / 60:.1f} min", flush=True)
                return False
            for g in self.opt.param_groups:
                g["lr"] = self.rate()
            l = self.loss(self.net, self.scene())
            self.opt.zero_grad(set_to_none=True)
            self.scaler.scale(l).backward()
            self.scaler.unscale_(self.opt)
            torch.nn.utils.clip_grad_norm_(self.net.parameters(), 1.0)
            self.scaler.step(self.opt)
            self.scaler.update()
            self.step += 1
            total += l.detach()
            count += 1
            keep = min(0.999, (1 + self.step) / (20 + self.step))
            with torch.no_grad():
                torch._foreach_lerp_(list(self.mean.parameters()), list(self.net.parameters()), 1 - keep)
            if self.step % 20 == 0:
                total.item()  # waits for the card, so that the clock is right
                self.spent += time.time() - tick
                tick = time.time()
                self.train_mix.renew()
            if self.step % a.every == 0 or self.step == a.steps or self.spent >= self.end():
                v = self.check()
                self.settle(v[0])
                line = f"step {self.step} {self.spent / 60:.1f} min lr {self.rate():.2e} train {float(total) / count:.4f} valid {v[0]:.4f} (bands {v[1]:.4f} spectrum {v[2]:.4f} clarity {v[3]:.4f} presence {v[4]:.3f} error {v[5]:.2f} dB) {(self.spent - start) / max(1, self.step - first) * 1000:.0f} ms/step"
                if self.dev.type == "cuda":
                    line += f" {torch.cuda.max_memory_allocated() / 2 ** 30:.1f} GB"
                if v[0] < self.best:
                    self.best = v[0]
                    self.save("best.pt")
                    line += " *"
                print(line, flush=True)
                log.write(line + "\n")
                log.flush()
                clock(name, self.spent)
                total, count = torch.zeros((), device=self.dev), 0
                if time.time() - saved > 120:
                    self.save()
                    saved = time.time()
                tick = time.time()  # validation is not training and does not count
        self.save()
        clock(name, self.spent)
        print(f"finished: {self.step} steps, {self.spent / 60:.1f} min, best {self.best:.4f}", flush=True)
        return True


def arguments():
    p = argparse.ArgumentParser()
    p.add_argument("task", choices=["noise", "reverb", "wind", "bleed", "clip", "mouth"])
    p.add_argument("--live", action="store_true")
    p.add_argument("--width", type=int, default=64)
    p.add_argument("--blocks", type=int, default=4)
    p.add_argument("--across", type=int, default=32)
    p.add_argument("--look", type=int, default=0)
    p.add_argument("--pace", type=int, default=1, help="frames per step of the network")
    p.add_argument("--minutes", type=float, default=9)
    p.add_argument("--steps", type=int, default=10 ** 9)
    p.add_argument("--batch", type=int, default=16)
    p.add_argument("--init", default="")
    p.add_argument("--lr", type=float, default=1.5e-3)
    p.add_argument("--every", type=int, default=500)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--ratio", type=float, default=0.08, help="weight of the logarithmic error")
    p.add_argument("--clear", type=float, default=0.25, help="weight of the loss of intelligibility")
    p.add_argument("--tag", default="")
    p.add_argument("--fresh", action="store_true")
    p.add_argument("--yield", dest="yield_", type=int, default=0, help="1: make room when the computer is used")
    return p


if __name__ == "__main__":
    sys.exit(0 if Trainer(arguments().parse_args()).run() else guard.PAUSED)
