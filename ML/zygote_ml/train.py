"""Trains one network within a fixed time.

    python -m zygote_ml.train noise --minutes 180                                 three hours at most
    python -m zygote_ml.train noise --live --minutes 90 --init noise-grid        starts from the weights of another run
    python -m zygote_ml.train noise --width 96 --blocks 8 --across 48 --pace 2 --look 1 --plain 4 --tag=-s --init noise-grid-b

A run takes exactly --minutes: a third of them at full rate, then the rate falls along half a cosine, which is where a network
gains its last part. The clock counts everything, loading and validation too, so that a run ends when it was promised to; it
continues with the state: after an interruption start the same command again.

A run lives in ML/runs/<task>-<net><tag>: configuration, log, last state and the best averaged weights by validation. A file
ML/runs/stop ends it at the next step, with everything saved; with --yield 1 it also makes room as soon as somebody uses the
computer (guard.py)."""
from __future__ import annotations

import argparse
import collections
import json
import math
import sys
import time

import numpy as np
import torch

from . import guard, nets
from .chain import LOW, Chain, Lines, cut_off, intact, reach, unclipped
from .critic import Critic
from .ear import Ear, score
from .features import HOP, SIZE, exponential
from .losses import Kept, Resolutions
from .mixer import Mixer
from .muon import Muon
from .steps import Steps

START = time.time()
RUNS = guard.RUNS
WARM = 94  # frames at the start of a recording that do not count: the trackers settle
WHOLE, GROUPS = 3072, 4  # frames of a scene, 16 s; four sets of scenes are in work at a time


def lowest(X, count, memory):
    """The lowest bins divided by their running level, real and imaginary part as channels."""
    L = X[:, :, :count]
    p = exponential((L.real ** 2 + L.imag ** 2), memory)
    L = L / torch.sqrt(p + 1e-6)
    return torch.stack([L.real, L.imag], 1)


def turned(X, count, memory):
    """What a spectrum says about phases that does not depend on when the recording began: how far every bin has turned since the frame
    before beyond the turn of its centre (the exact frequency of a partial), and against the bin below it beyond half a turn (where in the
    frame the energy lies). The best filter for a frame depends on nothing else: turn all of a bin's frames by the same angle, and it
    stays the same. The size is that of the bin against its running level, like in lowest()."""
    L = X[:, :, :count]
    p = exponential(L.real ** 2 + L.imag ** 2, memory) + 1e-6
    k = torch.arange(count, device=X.device)
    quarter = torch.tensor([1, -1j, -1, 1j], device=X.device)[k % 4]
    time = L * torch.nn.functional.pad(L, (0, 0, 1, 0))[:, :-1].conj() * quarter
    below = -L * torch.nn.functional.pad(L, (1, 0))[:, :, :-1].conj()
    small = lambda z: z / torch.sqrt(z.abs() * p + 1e-12)
    a, b = small(time), small(below).clone()
    return torch.stack([a.real, a.imag], 1), torch.stack([b.real, b.imag], 1).clamp(-8, 8)


def ideal(S, M, front):
    """Band gains that would leave the target, and the band powers."""
    n = SIZE * SIZE
    s = (S.real ** 2 + S.imag ** 2) @ front.gather.T / n
    m = (M.real ** 2 + M.imag ** 2) @ front.gather.T / n
    d = M - S
    v = (d.real ** 2 + d.imag ** 2) @ front.gather.T / n
    return torch.sqrt(s / (s + v + 1e-13)), s, m


def hear(front, *signals, heights=0, phases=0, pitch=0, fine=None, guide=0, beside=()):
    """What a network hears of some recordings: 120 measures per frame and the lowest bins (real, imaginary, level, with heights also how far
    above their floor); of every further signal of the same recordings the lowest bins, against the levels of the first. guide: also how loud two others are, beside: the side-chain, and what a filter took out."""
    X = front.stft(signals[0])
    f, _, level = front.features(X, LOW)
    if pitch:
        f = torch.cat([f, front.pitch(signals[0])], 2)
    if fine is not None:  # how many frames ago
        f = torch.cat([f, front.fine(X, front.loudness, fine)], 2)
    if phases:
        a, b = turned(X, LOW, front.memory)
        low = [a, level[:, None], b]
    else:
        low = [lowest(X, LOW, front.memory), level[:, None]]
    low += [front.heights[:, None]] if heights else []
    if len(signals) > 1:
        L = X[:, :, :LOW]
        p = torch.sqrt(exponential(L.real ** 2 + L.imag ** 2, front.memory) + 1e-6)
        for x in signals[1:]:
            E = front.stft(x)[:, :, :LOW]
            if phases:  # its phase, too, only means something against that of the recording
                E = E * L.conj() / L.abs().clamp(min=1e-9)
            low.append(torch.stack([E.real / p, E.imag / p], 1).clamp(-8, 8))
    if guide:
        low += [front.guide(front.stft(beside[0]), LOW)[:, None], front.taken(front.stft(beside[1]), LOW)[:, None]]
    return f, torch.cat(low, 1)


def wants(net):
    """What a network wants to hear beside the usual (hear)."""
    return dict(heights=net.heights, phases=net.phases, pitch=net.pitch, fine=net.delay - Lines.SIDE if net.fine else None, guide=net.guide)


def clock(name, seconds):
    """Seconds trained by every run."""
    path = RUNS / "clock.json"
    try:
        c = json.loads(path.read_text())
    except (OSError, ValueError):  # none yet, or one that a power cut left half written: no reason to end a training
        c = {}
    c[name] = round(seconds, 1)
    try:
        path.with_suffix(".tmp").write_text(json.dumps(c, indent=1))
        path.with_suffix(".tmp").replace(path)
    except OSError:
        pass


class Scene:
    """Sounds of 16 s, read piece by piece. In the plug-in a network runs for hours: with separate clips of 4 s it met its own
    memory, and the running loudness and floor of its input, only as they are in the first seconds, and got worse after those."""

    def __init__(self, mixer, chain, batch, delay, pace=1, frames=512, again=2, **inputs):
        """inputs: what the network hears beside the usual (hear)."""
        self.offset = pace - 1  # the first answer for a piece holds from its second frame on, when the network has heard two
        self.chain, self.delay, self.at, self.state, self.again = chain, delay, 0, None, again
        self.count, self.rounds = frames, WHOLE // frames
        n = WHOLE * HOP
        for _ in range(5):
            parts = [mixer.make(b, n) for b in ([batch] if batch < 16 else [batch // 2, batch - batch // 2])]
            signals = [torch.cat(v) for v in zip(*parts)]  # what is heard, the target, further signals of the same recordings
            if all(bool(torch.isfinite(v).all()) for v in signals):
                break
            print("a scene that is not a number was thrown away", flush=True)
        mix, target, more, beside = signals[0], signals[1], signals[2:], ()
        if mixer.task in mixer.GUIDED:
            more, beside = (), more
        front, f, low, top = chain.front, [], [], []
        for k in range(0, batch, 6):
            a, b = hear(front, mix[k: k + 6], *(m[k: k + 6] for m in more), beside=[m[k: k + 6] for m in beside], **inputs)
            f.append(a)
            low.append(b.half())
            S = front.stft(target[k: k + 6])
            top.append(((S.real ** 2 + S.imag ** 2) @ front.gather.T / SIZE ** 2).mean(2).amax(1))
        self.features, self.low, self.top = torch.cat(f), torch.cat(low), torch.cat(top)
        self.scale = 30.0 / mix.pow(2).mean(1, keepdim=True).sqrt().clamp(min=1e-5) * math.sqrt(0.75)
        self.usual = target.pow(2).mean(1).clamp(min=1e-10)
        self.loudest = (self.top[:, None] * 2 * SIZE * self.scale ** 2).clamp(min=1e-6)  # top on the scale on which the losses work (losses.py)
        short = lambda v: (v * 32767).round().clamp(-32767, 32767).to(torch.int16)
        self.mix, self.target, self.other = short(mix), short(target), short(more[0]) if more else None
        self.odd = None if mixer.odd is None or batch >= 16 else short(mixer.odd)
        self.cut = cut_off(self.mix.float(), self.other.float()) if mixer.task == "clip" else None  # where the plateaus are intact only these samples change
        self.whole = None if self.cut is None else intact(self.cut, self.other.float())

    def to(self, device):
        for k in ("features", "low", "top", "scale", "usual", "loudest", "mix", "target", "other", "odd", "cut", "whole"):
            if getattr(self, k) is not None:
                setattr(self, k, getattr(self, k).to(device))
        return self

    def piece(self, before):
        """Input of the network, and the frames its answers are for with `before` steps of context."""
        a, b = self.at * self.count, (self.at + 1) * self.count
        f = self.features[:, a:b]
        low = torch.nn.functional.pad(self.low, (0, 0, 1, 0))[:, :, a: b + 1].float()
        flag = torch.full_like(f[:, :, :1], 0.0 if self.chain.live else 1.0)
        frames = lambda x: self.chain.frames(x.float() / 32767, a + self.offset, self.count, before)
        return torch.cat([f, flag], 2), low, frames(self.mix), None if self.other is None else frames(self.other), frames

    def laughing(self, frames, here, first=0):
        """In which of the frames somebody laughs or coughs."""
        return None if self.odd is None else frames(self.odd)[:, here][:, first:, 0].abs() > 0.5 * self.chain.front.window.sum()

    def sound(self):
        """The target where the overlap-add of this piece is complete, the samples of the piece that is, and what is known already."""
        o = (self.at * self.count + self.offset + 1 - self.delay) * HOP - SIZE
        lo = SIZE if self.at else max(SIZE, (WARM + self.delay) * HOP)
        hi = min(self.count * HOP, self.target.shape[1] - o)
        cut = lambda v: v[:, o + lo: o + hi].float() / 32767
        return cut(self.target), slice(lo, hi), None if self.cut is None else (self.cut[:, o + lo: o + hi], cut(self.other), self.whole)


def begun(name, known):
    """True for a weight that came trained from another network: the ends of the network and its first `known` blocks. The others start at nothing."""
    kind, *rest = name.split(".")
    if kind in ("ahead", "lines", "lining"):
        return False
    return kind not in ("along", "after", "over", "join", "norms") or int(rest[0]) // (2 if kind == "norms" else 1) < known


def optimisers(net, a, device):
    """AdamW for everything; with --muon the matrices of the GRUs and of the layers between them take orthogonal steps (muon.py). With --known the
    weights that came trained learn at --calm times the rate: at the full one the networks of Studio lost in a thousand steps what those of
    Balanced had learned in four hours, and all of their time went into finding it again."""
    matrix = lambda n, p: a.muon and p.ndim == 2 and min(p.shape) >= 32 and n not in ("offset", "shift")
    out = []
    for old in ((True, False) if a.known else (None,)):
        mine = [(n, p) for n, p in net.named_parameters() if old is None or begun(n, a.known) == old]
        calm = a.calm if old else 1.0
        if some := [p for n, p in mine if not matrix(n, p)]:
            out.append(torch.optim.AdamW(some, a.lr, (0.9, 0.98), weight_decay=0.01, fused=device.type == "cuda"))
            out[-1].param_groups[0]["times"] = calm
        if some := [(n, p) for n, p in mine if matrix(n, p)]:
            out.append(Muon(some, a.lr * a.muon))
            out[-1].param_groups[0]["times"] = a.muon * calm
    return out


class Trainer:
    ENOUGH = 4000.0  # places heard (losses.Kept) that make a share worth believing: bargain()
    DEAREST = torch.tensor([8.0] * 4 + [3.0] * 4)  # highest price of every class

    def __init__(self, a):
        self.a = a
        self.dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
        torch.backends.cudnn.benchmark = True
        if self.dev.type == "cuda":  # what PyTorch keeps in reserve is missing elsewhere: where the memory of the card is full, everybody crawls
            # Nor more than is free: with the programs of a working day open that is 4.9 GB, and for the 0.4 GB that lay in the memory of the computer instead a step took four times as long.
            room = max(3.0, torch.cuda.mem_get_info()[0] / 2 ** 30 - 0.1)
            if room < a.memory:
                print(f"{room:.1f} GB of the card are free: no more than that is taken", flush=True)
            if room < 5.2 and a.batch >= 5:
                a.batch -= 2 if room < 4.4 and a.batch >= 7 else 1  # 1520 steps in eight minutes instead of 940: when the memory is just enough, it is cleared and asked for again all the time
                print(f"{a.batch} scenes at a time", flush=True)
            torch.cuda.set_per_process_memory_fraction(min(1.0, min(a.memory, room) * 2 ** 30 / torch.cuda.get_device_properties(0).total_memory))
        torch.set_num_threads(2)
        self.dir = RUNS / f"{a.task}-grid{'-live' if a.live else ''}{a.tag}"
        self.dir.mkdir(parents=True, exist_ok=True)
        torch.manual_seed(a.seed)
        self.chain = Chain(self.dev, a.live)
        extra = 2 * Mixer.MORE.get(a.task, 0)
        self.net = nets.Grid(a.width, a.blocks, a.across, a.look, extra=extra, still=0 if a.live else nets.AHEAD, pace=a.pace, plain=a.plain, heights=a.heights, tops=a.tops, phases=a.phases, rotor=a.rotor, pitch=a.pitch, add=a.add, untouched=a.untouched, law=a.law, fine=a.fine, guide=int(a.task in Mixer.GUIDED)).to(self.dev)
        self.inputs = wants(self.net)
        self.delay = self.net.delay
        self.before = reach(self.net)
        self.mean = nets.build(self.net.config).to(self.dev)
        if a.init:
            first = torch.load(RUNS / a.init / "best.pt", map_location=self.dev, weights_only=True)
            nets.adopt(self.net, nets.finished(first["mean"]), first["config"])
        self.mean.load_state_dict(self.net.state_dict())
        self.opts = optimisers(self.net, a, self.dev)
        self.steps = Steps(self.net.parameters(), self.opts, self.dev)
        self.step, self.spent, self.best = 0, 0.0, 1e9
        state = self.dir / "last.pt"
        if state.exists() and not a.fresh:
            s = torch.load(state, map_location=self.dev, weights_only=True)
            for k in ("net", "mean"):
                getattr(self, k).load_state_dict(s[k])
            self.steps.load(s["steps"])
            for o, v in zip(self.opts, s["opt"] if isinstance(s["opt"], list) else [s["opt"]]):
                o.load_state_dict(v)
            self.step, self.spent, self.best = (s[k] for k in ("step", "spent", "best"))
            if s.get("weights", [0.0, 0.25]) != self.weights():
                self.best = 1e9  # another sum: the old figure says nothing about it
            print(f"continuing at step {self.step}, {self.spent / 60:.1f} min spent", flush=True)
        self.train_mix = Mixer(a.task, "train", self.dev, a.seed + self.step, ahead=True, live=a.live)
        valid_mix = Mixer(a.task, "valid", self.dev, 1234, live=a.live)
        with torch.no_grad():
            self.valid = [Scene(valid_mix, self.chain, 8, self.delay, a.pace, **self.inputs).to("cpu") for _ in range(4)]  # in pieces of 512 frames, whatever the training reads
        del valid_mix
        torch.cuda.empty_cache()
        self.measure, self.ear = Resolutions(self.dev, a.keep, self.chain.front.gather), Ear(self.dev)
        self.groups, self.turn = [None] * GROUPS, 0
        self.critic, self.apart, self.heard = Critic(self.dev) if a.critic else None, torch.zeros(()), 0  # heard: steps of the critic
        if self.critic is not None and state.exists() and not a.fresh and "critic" in s:
            self.critic.load_state_dict(s["critic"][0])
            self.critic.step.load_state_dict(s["critic"][1])
            self.heard = s["critic"][2]
        self.kept, self.allowed, self.price = Kept(self.dev, self.chain.front.gather), None, torch.full((8,), 2.0, device=self.dev)
        self.held, self.limit = None, None  # what the validation loses, and may lose
        self.tally, self.running, self.quick = None, torch.zeros(3, 8, device=self.dev), torch.zeros(3, 8, device=self.dev)  # of the last piece; of the last two hundred; of the last forty
        self.push, self.settled = self.price.clone(), bool(state.exists() and not a.fresh and s.get("settled"))  # settled: the critic has come in altogether, and `best` is the best since then
        if a.hold:
            if state.exists() and not a.fresh and "hold" in s:
                self.allowed, self.limit, self.price, self.running = (v.to(self.dev) for v in s["hold"])
            else:
                self.allowed, self.limit = (self.fair(a.of * torch.stack([self.reference(r, split) for r in a.hold.split("+")]).amax(0) + a.slack / 100) for split in ("train", "valid"))
            print("voice that may be gone, %:", self.eight(100 * self.allowed), f"({f'{100 * a.of:.0f} % of ' if a.of != 1 else ''}{a.hold}{f' and {a.slack:g} % more' if a.slack else ''}); of voices never heard:", self.eight(100 * self.limit), flush=True)
        (self.dir / "config.json").write_text(json.dumps({"task": a.task, "net": self.net.config, "live": a.live, "parameters": nets.count(self.net), "operations": nets.operations(self.net),
                                                          "arguments": vars(a), "data": self.train_mix.sources()}, indent=1))

    @torch.no_grad()
    def reference(self, run, split="train"):
        """What a network that is there already loses of the voice, a share for each of the eight classes (losses.Kept): on scenes of the training, like the figure it is compared with (voices a network has never
        heard lose more, whichever network it is; split: `valid` says how much). It hears them in its own way. `input`: what is missing before any network, for one that has nobody before it."""
        mine, net = (self.delay, self.before, self.inputs), self.net
        if run != "input":
            q = torch.load(RUNS / run / "best.pt", map_location=self.dev, weights_only=True)
            net = nets.build(q["config"]).to(self.dev).eval()
            net.load_state_dict(nets.finished(q["mean"]))
            self.delay, self.before, self.inputs = net.delay, reach(net), wants(net)
        many, seed, batch = (24, 4321, 4) if split == "train" else (4, 1234, 8)  # of the validation exactly the scenes on which the new one is judged (check)
        mix, sums = Mixer(self.a.task, split, self.dev, seed, live=self.a.live), torch.zeros(3, 8, device=self.dev)
        for _ in range(many):
            scene = Scene(mix, self.chain, batch, self.delay, net.pace, **self.inputs)
            for i in range(scene.rounds):
                if run == "input":
                    _, _, X, other, frames = scene.piece(self.before)
                    here = slice((self.before - self.delay) * self.chain.every, (self.before - self.delay + scene.count) * self.chain.every, self.chain.every)
                    S = frames(scene.target)[:, here]
                    self.tally = torch.stack(self.kept(X[:, here], S, scene.top[:, None] * SIZE ** 2, (X if other is None else other)[:, here] - S, scene.laughing(frames, here)))
                    scene.at += 1
                else:
                    self.loss(net, scene, True)
                if i:
                    sums += self.tally
        self.delay, self.before, self.inputs = mine
        torch.cuda.empty_cache()
        return sums[2] / sums[1].clamp(min=1)

    @staticmethod
    def fair(v):
        """A limit that can be kept. Until 0.3 it was the share the reference had lost, and nothing beyond it: 0.22 % of the places above 2.5 kHz in De-Wind, where 0.12 and 0.29 % are the same thing twice. The
        price fought for that tenth of a percent all night long, against the critic and everything else; validation, at the beginning, at its best and at the end of the runs of 0.3: De-Reverb, where no
        limit was reached, 0.564, 0.508, 0.508; De-Wind 0.852, 0.827 (minute 4 of 30), 0.848; De-Noise 1.939, 1.912 (minute 40 of 60), 2.017. So 0.3 percent more may go of words. What is lost of
        laughs and coughs hangs on a handful of them (the same network 2.9 % on one set of scenes, 1.1 % on another): there none of the four regions is held to less than 1.2 times their mean,
        and one percent more may go. (De-Wind of 0.4 in Balanced still had half a percent, one and a half times, and two: it used all of it, and lost 2.9 % of what could be heard instead of 2.0, for votes
        of 3.02 instead of 2.52 at telephones outdoors.)"""
        v = v.clone()
        v[:4] += 0.003
        v[4:] = v[4:].clamp(min=1.2 * float(v[4:].mean())) + 0.01
        return v

    @staticmethod
    def eight(v):
        """Four regions of words and, where the scenes tell them apart, four of laughs and coughs."""
        t = [f"{x:.2f}" for x in v.tolist()]
        return " ".join(t[:4]) + (" | " + " ".join(t[4:]) if float(v[4:].abs().max()) > 0 else "")

    def bargain(self):
        """The price of the voice. A sum of losses with fixed weights says `so much voice for so much noise`, and every network found another bargain: in Live the voice that was
        lost went from 3.5 to 5.1 dB, in wind the lows of the voice from -1.7 to -4.0. Here the voice is no part of a bargain but a condition: the weight of every region rises as
        long as more of it is lost than the network of the release before loses, and falls when there is room (a dual ascent; Platt & Barr 1988). Scenes differ: over fifty pieces what
        is lost wavers by a third, and the price ran after that; over two hundred it follows the network. But a price alone comes too late: when the critic came in half way, more was
        lost than allowed until the end (27 December 2026: in wind 14 % instead of 10). So what the last forty pieces lose too much pushes at once, and the price remembers (a
        proportional part beside the integral one; Stooke, Achiam, Abbeel 2020). It rises faster than it falls: the condition is a limit, not a goal. The network answers after some hundred steps; with
        0.15 instead of 0.06 below the price swung between 1 and 8 every eight minutes, and the validation with it by 3 %. And it answers the less the lower the learning rate is: in the last ten minutes of
        De-Wind the price ran from 2 to 8 over a tenth of a percent while the network could hardly move any more, and only the haze came back. So the price moves with the learning rate.
        What counts is in how many places something was heard. Laughs and coughs are one place in fifty: a single long one that was lost sent their price to its end, 20, and there it
        stayed for the rest of the night (De-Noise of 0.3 stopped getting better at minute 40 of 60). So every class begins with ENOUGH places in which exactly as much was lost as is allowed: a few
        places say little against them. No price goes beyond 8, that of laughs and coughs not beyond 3: the losses know them as well."""
        if self.allowed is None:
            return
        limit = self.allowed.clamp(min=0.002)
        slow, quick = ((t[2] + n * limit) / (t[1] + n) / limit - 1 for t, n in ((self.running, self.ENOUGH), (self.quick, self.ENOUGH / 2)))
        gain = 0.06 * self.rate() / self.a.lr
        self.price = torch.minimum((self.price * torch.exp(gain * slow.clamp(-0.5, 1))).clamp(min=0.2), self.DEAREST.to(self.price))
        self.push = self.price * (1 + 2 * quick.clamp(0, 1))

    def weights(self):
        """What the figure of the validation is made of."""
        a = self.a
        return [a.ear, a.clear] + ([a.haze, a.holes, a.parts, a.keep, a.ratio, a.event, a.flutter] if a.haze or a.holes or a.parts or a.event or a.flutter else [])

    def scene(self):
        """The next piece in turn; a set of scenes that is read to its end is replaced."""
        g = self.turn
        self.turn = (g + 1) % GROUPS
        if self.groups[g] is not None and self.groups[g].at == self.groups[g].rounds and self.groups[g].again > 0:
            self.groups[g].again -= 1  # once more from the start: making a scene takes longer than learning from it
            self.groups[g].at, self.groups[g].state = 0, None
        if self.groups[g] is None or self.groups[g].at == self.groups[g].rounds:
            new = self.groups[g] is None
            self.groups[g] = None
            with torch.no_grad():
                self.groups[g] = Scene(self.train_mix, self.chain, self.a.batch, self.delay, self.a.pace, self.a.frames, self.a.again, **self.inputs)
            if new:
                self.groups[g].at = g * self.groups[g].rounds // GROUPS  # so that they do not all end together
        return self.groups[g]

    def loss(self, net, scene, details=False):
        x, low, X, other, frames = scene.piece(self.before)
        front, delay = self.chain.front, self.delay
        first = WARM + delay if scene.at == 0 else 0
        s, whole, known = scene.sound()
        with torch.no_grad():
            here = slice((self.before - delay) * self.chain.every, (self.before - delay + scene.count) * self.chain.every, self.chain.every)
            wanted = frames(scene.target)
            want, power, m = ideal(wanted[:, here], X[:, here], front)
        with torch.autocast("cuda", torch.float16, enabled=self.dev.type == "cuda"):
            g, p, q, share, rest, far, state = net(x, low, scene.state, True)
        scene.state = [[v.detach() for v in b] for b in state]
        scene.at += 1
        g, p, q, rest, far = (None if v is None else v.float() for v in (g, p, q, rest, far))
        # Bands that carry nothing in either signal teach nothing.
        weight = (m[:, first:] > 1e-11).float() * (0.3 + 0.7 * torch.clamp(torch.log10(m[:, first:].clamp(min=1e-11) / 1e-11) / 5, 0, 1))
        d = g[:, first:].clamp(min=1e-4) ** 0.5 - want[:, first:].clamp(min=1e-4) ** 0.5
        bands = ((d ** 2 + 8 * d ** 4) * weight).sum() / weight.sum().clamp(min=1)
        turn = self.chain.turns(X, scene.count, self.before, delay, net.ORDER) if net.rotor else 0
        Y = self.chain.apply(X, g, q, self.before, delay, other, share.float(), turn, net.add, rest, net.law, far)
        # What the filter does to the voice alone: where a second version of the recording comes in there is no such thing, and the whole answer stands for it.
        voice = self.chain.apply(wanted, g, q, self.before, delay, None, None, turn, 0, rest, net.law, far) if (self.a.parts or self.a.hold) and other is None and not net.add else None
        parts = self.parts(Y, voice, wanted[:, here.start: here.stop], scene, first) if self.a.parts and voice is not None else 0.0
        price = 0.0
        if self.a.hold:
            top = scene.top[:, None] * SIZE ** 2
            S = wanted[:, here][:, first:]
            self.tally = torch.stack(self.kept((Y if voice is None else voice)[:, first * self.chain.every:: self.chain.every], S, top, (X if other is None else other)[:, here][:, first:] - S, scene.laughing(frames, here, first)))
            price = (self.push * self.tally[0] / self.tally[1].clamp(min=1)).sum()
        y = self.chain.sound(Y)[:, whole]
        if known is not None:
            y = unclipped(y, *known)
        spectrum, clear, error, haze, holes, flutter = self.measure(y, s, scene.scale, scene.usual, scene.loudest)
        heard = (4.5 - score(*self.ear(y, s, 1 / scene.usual[:, None].sqrt()))).mean() if self.a.ear else torch.zeros((), device=self.dev)
        # Presence: a voice in this frame.
        event = torch.zeros((), device=self.dev)
        if self.a.task == "mouth":  # a click in this frame, loud enough to matter
            defect = (X[:, here] - wanted[:, here]).abs().pow(2)[:, :, 17:].sum(2) / (SIZE * SIZE)
            there = ((defect > scene.top[:, None] * 2e-6 * SIZE) & (defect > 1e-2 * wanted[:, here].abs().pow(2)[:, :, 17:].sum(2) / (SIZE * SIZE))).float()[:, first:]
            if self.a.event:
                # Clicks fill less than a hundredth of the time: in every mean over the time the best a network can do is next to nothing, and that is what the network
                # of 0.2 did (it took 2 dB off them; an ideal gain through the same window takes 7). Here every moment with a click counts the same, however quiet,
                # and what counts is the share of it that is left.
                left = (Y[:, ::self.chain.every] - wanted[:, here]).abs().pow(2)[:, first:, 17:].sum(2) / (SIZE * SIZE)
                share_ = (left + 1e-12) / (defect[:, first:] + 1e-12)
                event = ((torch.log10(share_.clamp(max=10) + 0.003) + 2.5) / 2.5 * there).sum() / there.sum().clamp(min=1)
        elif self.a.task == "clip":  # something was bent, in this frame; without that the module changes nothing but samples that were cut
            bent = (other[:, here] - wanted[:, here]).abs().pow(2).sum(2) / wanted[:, here].abs().pow(2).sum(2).clamp(min=1e-12)
            there = ((bent > 3e-4) & (power.mean(2) > scene.top[:, None] * 1e-3)).float()[:, first:]
        else:
            there = (power.mean(2) > scene.top[:, None] * 1e-3).float()[:, first:]
        pr = p[:, first:, 0].clamp(1e-4, 1 - 1e-4)
        seen = -(there * pr.log() + (1 - there) * (1 - pr).log()).mean()
        total = 0.4 * bands + spectrum + self.a.clear * clear + self.a.ratio * error + self.a.ear * heard + (0.2 if self.a.event or self.a.task == "clip" else 0.05) * seen + self.a.parts * parts + self.a.haze * haze + self.a.holes * holes + self.a.flutter * flutter + self.a.event * event + (0.0 if details else price)
        if self.a.hold and not details:
            self.running, self.quick = 0.995 * self.running + self.tally.detach(), 0.975 * self.quick + self.tally.detach()
        if self.critic is not None and not details and self.gone() >= self.a.since:
            total = total + self.criticised(y, s, scene, spectrum)
        lost = 100 * self.tally[2].sum() / self.tally[1].sum().clamp(min=1) if self.a.hold else 0.0
        return (total, bands, spectrum, clear, seen, 10 * error, heard, 10 * haze, 10 * holes, 10 * flutter, lost) if details else total

    def criticised(self, y, s, scene, spectrum):
        """The part of the loss that comes from the critic, from one second of every scene. It comes in at --since of the time, learns alone for --alone steps, and then its share grows over as many.
        That share is one of slopes, not of losses: at the finished sound the critic pulls with --critic times the strength of the comparison with the true voice."""
        n, a = 48000, self.a
        k = 1 / scene.usual[:, None].sqrt()
        at = torch.randint(0, max(1, y.shape[1] - n), (len(y), 1), device=y.device) + torch.arange(n, device=y.device)
        cut = lambda v: (torch.gather(v, 1, at) * k).clamp(-20, 20)
        real, answer = cut(s), cut(y)
        with torch.enable_grad():
            self.critic.learn(real, answer)
        self.heard += 1
        grown = min(1.0, max(0.0, (self.heard - a.alone) / max(1, a.alone)))
        if not grown:
            return y.new_zeros(())
        for p in self.critic.parameters():
            p.requires_grad_(False)
        against, apart = self.critic.judge(real, answer)
        for p in self.critic.parameters():
            p.requires_grad_(True)
        self.apart = apart.detach()
        g, = torch.autograd.grad(against + 2 * apart, y, retain_graph=True)
        r, = torch.autograd.grad(spectrum, y, retain_graph=True)
        size = lambda v: v.pow(2).sum(1, keepdim=True).sqrt()
        g = g * (size(r) / size(g).clamp(min=1e-20)).clamp(max=1e6)
        return (y * (g * a.critic * grown).detach()).sum()

    def parts(self, Y, voice, S, scene, first):
        """What the filter makes of the voice alone and of the defect alone (Xu, Elshamy, Zhao, Fingscheidt 2021): a filter is linear, so its answer
        is the sum of both. Compared as a sum, noise that got through can stand in for voice that did not."""
        k = (scene.scale / math.sqrt(SIZE / 2))[:, :, None]
        a, b, s = (((v * k)[:, first * self.chain.every:].abs() + 1e-6) ** 0.3 for v in (voice, Y - voice, S))
        even = self.measure.weights[1]
        return (((a - s) ** 2 + self.a.rest * b ** 2) @ even).mean() / len(even)

    @torch.no_grad()
    def check(self):
        """Mean over the pieces of the validation scenes after the first one."""
        out, held = torch.zeros(11, device=self.dev), torch.zeros(3, 8, device=self.dev)
        self.mean.eval()
        for s in self.valid:
            s.to(self.dev)
            s.at, s.state = 0, None
            for i in range(s.rounds):
                t = torch.stack([v if torch.is_tensor(v) else torch.tensor(v, device=self.dev) for v in self.loss(self.mean, s, True)])
                if i:
                    out += t / (len(self.valid) * (s.rounds - 1))
                    held += self.tally if self.a.hold else 0
            s.state = None
            s.to("cpu")
        self.mean.train()
        self.held = held[2] / held[1].clamp(min=1)
        return out.tolist()

    def save(self, name="last.pt"):
        t = self.dir / (name + ".tmp")
        torch.save({"net": self.net.state_dict(), "mean": self.mean.state_dict(), "opt": [o.state_dict() for o in self.opts], "steps": self.steps.state(), "step": self.step, "spent": self.spent, "best": self.best, "settled": self.settled, "weights": self.weights(), "config": self.net.config, "live": self.a.live, "generation": 4,
                    **({"hold": [self.allowed, self.limit, self.price, self.running]} if self.allowed is not None else {}), **({"critic": [self.critic.state_dict(), self.critic.step.state_dict(), self.heard]} if self.critic is not None and name == "last.pt" else {})}, t)
        for wait in (0.2, 1, 5, 20, 60, 0):  # somebody may be reading the old one: a virus scanner, a program that judges it
            try:
                t.replace(self.dir / name)
                return
            except PermissionError:
                if not wait:
                    raise
                time.sleep(wait)

    def gone(self):
        """How much of the training is over, 0 to 1."""
        return self.step / self.a.steps if self.a.steps < 10 ** 9 else self.spent / (self.a.minutes * 60)

    def rate(self):
        """Warm-up, full rate for a third of the time, then half a cosine. The clock decides; with --steps their number, which makes trials
        fair on a computer that is busy with other things."""
        x = min(1.0, max(0.0, (self.gone() - self.a.full) / (1 - self.a.full)))
        return self.a.lr * min(1.0, (self.step + 1) / 300) * (0.02 + 0.98 * 0.5 * (1 + math.cos(math.pi * x)))

    def run(self, begun=None):
        """True when the budget is spent, False when the run made room for the user. begun: since when the clock runs."""
        a, name = self.a, self.dir.name
        print(f"{name}: {nets.count(self.net) / 1e6:.2f} M parameters, {nets.operations(self.net) / 1e6:.2f} M operations per step of {self.net.pace} frames, delay {self.delay}, {(a.minutes * 60 - self.spent) / 60:.1f} min to go", flush=True)
        log = open(self.dir / "log.txt", "a", encoding="utf-8")
        since = saved = time.time()  # since: of the steps alone, for their speed
        tick, busy, first, short = begun or since, 0.0, self.step, 0
        total, count = torch.zeros((), device=self.dev), 0
        norms, cut, most, sizes = collections.deque(maxlen=2000), 0, 1.0, []  # sizes of the slopes, how many were cut down, to which size, and those still on the card
        if a.known and self.step == 0:  # what it can do before the first step: the training has to beat that, and otherwise that is what stays
            v = self.check()
            self.best = v[0]
            self.save("best.pt")
            line = f"step 0, as it came: valid {v[0]:.4f} (bands {v[1]:.4f} spectrum {v[2]:.4f} clarity {v[3]:.4f} presence {v[4]:.3f} error {v[5]:.2f} dB hearing {v[6]:.3f} haze {v[7]:.2f} holes {v[8]:.2f} flutter {v[9]:.2f} gone {v[10]:.2f} %)"
            print(line, flush=True)
            log.write(line + "\n")
            since = time.time()
        while self.spent < a.minutes * 60 and self.step < a.steps:
            if guard.stopped() or (a.yield_ and guard.touched()) or (a.until and self.spent >= a.until * 60):
                self.save()
                clock(name, self.spent)
                print(f"{time.strftime('%H:%M')} paused at step {self.step}, {self.spent / 60:.1f} min", flush=True)
                return False
            for o in self.opts:
                for g in o.param_groups:
                    g["lr"] = self.rate() * g.get("times", 1.0)
            l = None
            try:
                l = self.loss(self.net, self.scene())
                sizes.append(self.steps(l, most))
                short = 0
            except torch.OutOfMemoryError:  # for a moment somebody else needs the card: the figures of the network before this one, a window that opens
                l = None
                short += 1
                if short > 60:
                    raise
                if short % 3 == 0 and a.batch > 2:  # not for a moment, then: the critic has come in, or somebody has opened a program that stays
                    a.batch -= 1
                    print(f"{a.batch} scenes at a time from now on", flush=True)
            if l is None:  # out here the step that failed holds no memory any more; its scenes are given up
                for o in self.opts:
                    o.zero_grad(set_to_none=True)
                self.groups, self.tally = [None] * GROUPS, None  # the tally holds the whole step that did not fit, and the next one would find the card half full
                torch.cuda.empty_cache()
                print(f"{time.strftime('%H:%M:%S')} no memory at step {self.step}: a moment's rest", flush=True)
                time.sleep(5)
                continue
            self.step += 1
            total += l.detach()
            count += 1
            keep = min(0.999, (1 + self.step) / (20 + self.step))
            with torch.no_grad():
                torch._foreach_lerp_(list(self.mean.parameters()), list(self.net.parameters()), 1 - keep)
            if self.step % 20 == 0:
                past = [v for v in torch.stack(sizes).tolist() if math.isfinite(v)]  # waits for the card, so that the clock is right
                self.bargain()
                norms.extend(past)
                cut += sum(v > most for v in past)
                sizes.clear()
                most = float(np.percentile(norms, a.clip)) if a.clip and len(norms) > 50 else 1.0  # Seetharaman et al. 2020
                now = time.time()
                self.spent, busy = self.spent + now - tick, busy + now - since
                tick = since = now
                self.train_mix.renew()
            if self.step % a.every == 0 or self.step == a.steps or self.spent >= a.minutes * 60:
                v = self.check()
                line = f"step {self.step} {self.spent / 60:.1f} min lr {self.rate():.2e} train {float(total) / count:.4f} valid {v[0]:.4f} (bands {v[1]:.4f} spectrum {v[2]:.4f} clarity {v[3]:.4f} presence {v[4]:.3f} error {v[5]:.2f} dB hearing {v[6]:.3f} haze {v[7]:.2f} holes {v[8]:.2f} flutter {v[9]:.2f} gone {v[10]:.2f} %) {busy / max(1, (self.step - first) // 20 * 20) * 1000:.0f} ms/step"
                if self.dev.type == "cuda":
                    line += f" {torch.cuda.max_memory_allocated() / 2 ** 30:.1f} GB"
                line += f" gradient {np.median(norms) if norms else 0:.2f} ({100 * cut / count:.0f} % cut)"
                if self.critic is not None:
                    line += f" critic right in {100 * float(self.critic.wins):.0f} %, sees {float(self.apart):.2f}"
                cut = 0
                if self.allowed is not None:
                    now, over = 100 * self.running[2] / self.running[1].clamp(min=1e-3), self.held / self.limit.clamp(min=0.002) - 1
                    line += f" voice gone {self.eight(now)} of {self.eight(100 * self.allowed)} % at " + " ".join(f"{x:.1f}" for x in self.price.tolist()) + f", of voices never heard {self.eight(100 * self.held)} of {self.eight(100 * self.limit)}"
                # Neither what the critic adds nor the condition is in the figure of the validation. Before the critic has come in altogether the latest is the best; from then on the one
                # with the best figure among those that keep to the condition with voices they have never heard. What they lose too much is added: a tenth more voice gone costs a hundredth.
                figure = v[0] * (1 + 0.1 * float(over.clamp(0, 2).mean())) if self.allowed is not None else v[0]
                settled = self.critic is None or self.heard > 2 * a.alone
                if figure < self.best or not settled or not self.settled:
                    self.settled = settled
                    self.best = figure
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
                since = time.time()
        self.save()
        clock(name, self.spent)
        print(f"finished: {self.step} steps, {self.spent / 60:.1f} min, best {self.best:.4f}", flush=True)
        return True


def arguments():
    p = argparse.ArgumentParser()
    p.add_argument("task", choices=["noise", "reverb", "wind", "bleed", "clip", "mouth", "music"])
    p.add_argument("--live", action="store_true")
    p.add_argument("--width", type=int, default=64)
    p.add_argument("--blocks", type=int, default=4)
    p.add_argument("--across", type=int, default=32)
    p.add_argument("--look", type=int, default=0)
    p.add_argument("--plain", type=int, default=0, help="first blocks that do not look ahead")
    p.add_argument("--pace", type=int, default=1, help="frames per step of the network")
    p.add_argument("--tops", type=int, default=0, help="blocks that work on the parts above 6 kHz as well; 0: all")
    p.add_argument("--phases", type=int, default=0, help="1: the network hears how far every low bin turns, not its real and imaginary part")
    p.add_argument("--add", type=int, default=0, help="1: the network may add something of its own to every low bin")
    p.add_argument("--untouched", type=int, default=0, help="1: the network says of every band how much of it passes as it came")
    p.add_argument("--pitch", type=int, default=0, help="1: every part of the network hears a picture of the pitch")
    p.add_argument("--rotor", type=int, default=0, help="1: the filter turns with the voice")
    p.add_argument("--fine", type=int, default=0, help="1: below 750 Hz the network hears and filters through 107 ms; only with eight coming frames")
    p.add_argument("--law", type=int, default=0, help="1: small gains close altogether (chain.py)")
    p.add_argument("--haze", type=float, default=0.0, help="weight of what is heard and should not be there, in bels (losses.py)")
    p.add_argument("--event", type=float, default=0.0, help="weight of what is left of every moment with a defect (mouth)")
    p.add_argument("--holes", type=float, default=0.0, help="weight of what should be heard and is missing, in bels")
    p.add_argument("--flutter", type=float, default=0.0, help="weight of levels that jump where those of the voice do not, in bels")
    p.add_argument("--hold", default="", help="a run whose loss of voice must not be exceeded, in any of four regions of frequency; `input`: that of the recording as it came; run+run: what either of them loses")
    p.add_argument("--of", type=float, default=1.0, help="with --hold: the share of that loss that may be lost")
    p.add_argument("--slack", type=float, default=0.0, help="with --hold: %% of the voice that may be gone beyond that")
    p.add_argument("--heights", type=int, default=0, help="1: the network also hears how far every low bin stands above its own floor")
    p.add_argument("--minutes", type=float, default=9)
    p.add_argument("--until", type=float, default=0, help="pause after so many minutes of the schedule: to compare two ways of training")
    p.add_argument("--steps", type=int, default=10 ** 9)
    p.add_argument("--batch", type=int, default=16)
    p.add_argument("--frames", type=int, default=512, help="frames of a piece; twice as many scenes in pieces of half the length take the same memory and less time")
    p.add_argument("--again", type=int, default=2, help="how often a set of scenes is read once more")
    p.add_argument("--init", default="")
    p.add_argument("--lr", type=float, default=1.5e-3)
    p.add_argument("--known", type=int, default=0, help="so many blocks, and both ends of the network, came trained with --init: they learn at --calm times the rate")
    p.add_argument("--calm", type=float, default=0.1)
    p.add_argument("--muon", type=float, default=0, help="above 0: orthogonal steps for the matrices, at so many times the learning rate")
    p.add_argument("--every", type=int, default=500)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--ratio", type=float, default=0.08, help="weight of the logarithmic error")
    p.add_argument("--clip", type=float, default=0, help="cut gradients at this percentile of the past ones; 0: at a size of 1")
    p.add_argument("--full", type=float, default=1 / 3, help="share of the time at full rate")
    p.add_argument("--clear", type=float, default=0.25, help="weight of the loss of intelligibility")
    p.add_argument("--parts", type=float, default=0.0, help="weight of what the filter does to the voice alone and to the defect alone")
    p.add_argument("--rest", type=float, default=0.5, help="with --parts: how much the defect alone counts against the voice alone")
    p.add_argument("--keep", type=float, default=0.6, help="weight of the voice that is lost")
    p.add_argument("--ear", type=float, default=0.0, help="weight of the disturbance that is heard (ear.py)")
    p.add_argument("--critic", type=float, default=0.0, help="share of a critic (critic.py) in the slopes at the finished sound, against the comparison with the voice; 0: none")
    p.add_argument("--since", type=float, default=0.0, help="share of the time after which the critic comes in")
    p.add_argument("--alone", type=int, default=300, help="steps the critic learns before it counts, and over which its share grows")
    p.add_argument("--memory", type=float, default=4.6, help="GB of the graphics card at most")
    p.add_argument("--tag", default="")
    p.add_argument("--fresh", action="store_true")
    p.add_argument("--yield", dest="yield_", type=int, default=0, help="1: make room when the computer is used")
    return p


if __name__ == "__main__":
    sys.exit(0 if Trainer(arguments().parse_args()).run(START) else guard.PAUSED)
