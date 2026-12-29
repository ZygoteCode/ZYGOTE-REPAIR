"""What has to be true before a network is trained for hours.

    python -m zygote_ml.preflight noise --width 96 --across 48 --pace 2          the arguments are those of train.py

Every line is a check that has failed once, or that others have paid for: the scenes (finite, no overload, target and recording in
step, no rumble in the target, some of them without a defect), the same answer for a scene in one piece and in several, 16 bits against
32, one set of scenes learned by heart, and the same network after a stop. It takes about two minutes on the graphics card and leaves
nothing behind. The exit code is the number of checks that failed."""
from __future__ import annotations

import math
import shutil
import sys
import time

import torch

from .chain import unclipped
from .features import HOP, SIZE
from .mixer import FS, Mixer
from .train import Scene, Trainer, arguments

failed = 0


def check(name, good, text=""):
    global failed
    failed += not good
    print(f"{'ok    ' if good else 'FAILED'} {name}: {text}", flush=True)


def db(p):
    return 10 * math.log10(float(p) + 1e-12)


@torch.no_grad()
def scenes(task, device, live=False):
    m = Mixer(task, "train", device, 11, live=live)
    n = 16 * FS
    signals = [torch.cat(v) for v in zip(*(m.make(8, n) for _ in range(4)))]
    x, s = signals[0], signals[1]
    names = ("recording", "target", "second version")
    most = 1.0 if len(signals) == 2 else 1.1  # stored scenes are played at other speeds, and a peak may then lie between two samples
    for name, v in zip(names, signals[:2] if task in Mixer.GUIDED else signals):
        check(f"{name} is sound", bool(torch.isfinite(v).all()) and float(v.abs().max()) <= most and bool((v.pow(2).mean(1) > 1e-9).all()),
              f"peak {float(v.abs().max()):.2f}, level {db(v.pow(2).mean(1).min()):.0f} to {db(v.pow(2).mean(1).max()):.0f} dB")
    # In step: the cross-correlation of recording and target has its top at 0.
    N = 1 << math.ceil(math.log2(2 * n))
    at = []
    # Without the edges of the cut: where a recording has no highs they stand out, and the end of one was found in the beginning of the other.
    soft = (torch.arange(n, device=device) / (0.25 * FS)).clamp(max=1) * ((n - 1 - torch.arange(n, device=device)) / (0.25 * FS)).clamp(max=1)
    for a, b in zip((x * soft ** 2).split(2), (s * soft ** 2).split(2)):
        c = torch.fft.rfft(a, N) * torch.fft.rfft(b, N).conj()
        at.append(torch.fft.irfft(c / c.abs().clamp(min=1e-9), N).argmax(1))
    at = torch.cat(at)
    at = torch.where(at > N // 2, at - N, at)
    ratio = 10 * torch.log10(s.pow(2).sum(1) / (x - s).pow(2).sum(1).clamp(min=1e-9))
    seen = ratio > -3
    check("target and recording in step", bool((at[seen].abs() <= 1).float().mean() > 0.95), f"{int((at[seen] == 0).sum())} of {int(seen.sum())} scenes at 0 samples, the others {sorted(set(at[seen][at[seen] != 0].tolist()))[:6]}")
    # Counted on many short ones, and where the signal processing has been before on what it was given.
    came = lambda v: v[0] + v[-1] if task in Mixer.GUIDED else v[-1 if len(v) > 2 else 0]
    q = torch.cat([10 * torch.log10(v[1].pow(2).sum(1) / (came(v) - v[1]).pow(2).sum(1).clamp(min=1e-9)) for v in (m.make(16, 2 * FS) for _ in range(12))])
    few = float((q > 30).float().mean())
    check("some scenes hold next to no defect", few > 0.03, f"{100 * few:.0f} %; ratio of target to defect {', '.join('%.0f' % v for v in torch.quantile(ratio, torch.tensor([0.1, 0.5, 0.9], device=device)).tolist())} dB (10, 50, 90 %)")
    if task in ("noise", "wind", "reverb"):
        P = torch.cat([torch.stft(v, 4096, 2048, window=torch.hann_window(4096, device=device), return_complex=True).abs().pow(2).sum(2) for v in s.split(4)])
        low = 10 * torch.log10(P[:, : round(47 * 4096 / FS)].sum(1) / P.sum(1))
        check("no rumble in the target", float(low.median()) < -35, f"below 47 Hz {float(low.median()):.0f} dB in the median, {float(low.max()):.0f} at most")
    del m
    torch.cuda.empty_cache()


@torch.no_grad()
def perfect(t):
    """If the network said exactly what is wanted, would the result be right? Against clipping it was not: a fifth of the samples was out of its
    reach, and no training could have told."""
    scene = Scene(t.train_mix, t.chain, t.a.batch, t.delay, t.a.pace, t.a.frames, 0, **t.inputs)
    errors = []
    for scene.at in range(scene.rounds):
        *_, frames = scene.piece(t.before)
        s, whole, known = scene.sound()
        here = slice((t.before - t.delay) * t.chain.every, (t.before - t.delay + scene.count) * t.chain.every)
        y = t.chain.sound(frames(scene.target)[:, here])[:, whole]
        if known is not None:
            y = unclipped(y, *known)
        errors.append(10 * torch.log10((y - s).pow(2).sum(1) / torch.maximum(s.pow(2).sum(1), 0.1 * scene.usual * s.shape[1])))
    e = torch.stack(errors)[1:]  # the first piece begins in the middle of a window
    check("a perfect answer gives a perfect result", float(e.quantile(0.9)) < -35, f"error {float(e.median()):.0f} dB in the median, {float(e.max()):.0f} dB at worst")


def learned(t, steps=60):
    """One set of scenes again and again: whoever cannot learn that by heart has a fault in the loss or in the slopes."""
    scene = Scene(t.train_mix, t.chain, t.a.batch, t.delay, t.a.pace, t.a.frames, 0, **t.inputs)
    if t.steps.half:
        before, scale = [p.detach().clone() for p in t.net.parameters()], t.steps.scale
        t.steps.scale = torch.full_like(scale, 1e38)
        size = float(t.steps(t.loss(t.net, scene)))
        same = all(torch.equal(a, b) for a, b in zip(before, t.net.parameters()))
        check("an overflow changes nothing", same and not math.isfinite(size) and float(t.steps.scale) < 0.9e38, f"size of the slopes {size}")
        t.steps.scale = scale
    values, since = [], 0.0
    for k in range(steps):
        since = time.time() if k == steps // 2 else since
        scene.at, scene.state = 0, None
        for o in t.opts:
            for g in o.param_groups:
                g["lr"] = 1.5e-3 * min(1.0, (k + 1) / 10)
            o.zero_grad(set_to_none=True)
        l = t.loss(t.net, scene)
        size = float(t.steps(l))
        values.append(float(l))
    still = [n for n, p in t.net.named_parameters() if p.grad is None]
    check("learns one set of scenes by heart", values[-1] < 0.75 * values[0] and math.isfinite(size), f"loss {values[0]:.3f} -> {values[steps // 2]:.3f} -> {values[-1]:.3f}, {1000 * (time.time() - since) / (steps - steps // 2):.0f} ms per step")
    check("every weight gets a slope", not still, ", ".join(still[:4]) or "all of them")


def held(t):
    """The condition on the voice: the shares that the network of the release before loses have to be sensible numbers, and where more is lost the price has to rise, where less is lost to fall."""
    allowed = [100 * float(v) for v in t.allowed]
    good = all(math.isfinite(v) and 0 <= v < 60 for v in allowed)
    before = t.price, t.push, t.running, t.quick
    price, sign = t.price.clone(), torch.tensor([2.0, 2.0, 0.5, 0.5] * (len(allowed) // 4), device=t.dev)
    places = torch.full_like(t.allowed, 100 * t.ENOUGH)
    t.running = t.quick = torch.stack([torch.zeros_like(places), places, places * t.allowed.clamp(min=0.002) * sign])
    t.bargain()
    moves = (t.price > price).tolist() == (sign > 1).tolist() and bool((t.push >= t.price).all()) and float(t.price.max()) <= 8
    t.price, t.push, t.running, t.quick = before
    check("the voice has a price", good and moves, f"allowed to be lost: {t.eight(100 * t.allowed)} %")


def criticised(t):
    """The critic comes in after more than half of the time: what does not fit into the card then ends a night in the middle of it."""
    kept, steps, begun = (t.a.since, t.a.alone), 12, 0.0
    t.a.since, t.a.alone, values = 0.0, 2, []
    while len(values) < steps:
        try:
            if not values:
                scene = Scene(t.train_mix, t.chain, t.a.batch, t.delay, t.a.pace, t.a.frames, 0, **t.inputs)
                torch.cuda.reset_peak_memory_stats()
            begun = time.time() if len(values) == steps // 2 else begun
            scene.at, scene.state = len(values) % scene.rounds, None
            l = t.loss(t.net, scene)
            size = float(t.steps(l))
            values.append(float(l))
            continue
        except torch.OutOfMemoryError:  # the training does the same (train.py, run)
            if t.a.batch <= 2:
                raise
        t.a.batch, values, l, scene, t.tally = t.a.batch - 1, [], None, None, None
        for o in t.opts:
            o.zero_grad(set_to_none=True)
        torch.cuda.empty_cache()
    (t.a.since, t.a.alone), t.heard, since = kept, 0, begun
    check("the critic fits in and gives slopes", all(map(math.isfinite, values)) and math.isfinite(size) and float(t.apart) > 0,
          f"{t.a.batch} scenes, loss {values[0]:.3f} -> {values[-1]:.3f}, sees a difference of {float(t.apart):.2f}, {1000 * (time.time() - since) / (steps - steps // 2):.0f} ms per step, {torch.cuda.max_memory_allocated() / 2 ** 30:.1f} GB "
          f"({torch.cuda.max_memory_reserved() / 2 ** 30:.1f} held)")


@torch.no_grad()
def pieces(t):
    """A network that answers a scene in pieces has to say what it says to the whole of it."""
    net = t.net.eval()
    scene = Scene(t.train_mix, t.chain, 2, t.delay, t.a.pace, 1024, 0, **t.inputs)
    x = torch.cat([scene.features, torch.full_like(scene.features[:, :, :1], 0.0 if t.a.live else 1.0)], 2)
    low = torch.nn.functional.pad(scene.low, (0, 0, 1, 0)).float()
    whole = net(x, low)
    for frames in (512, 1536):
        state, out = None, []
        for a in range(0, x.shape[1], frames):
            *o, state = net(x[:, a: a + frames], low[:, :, a: a + frames + 1], state, True)
            out.append(o)
        g, q = torch.cat([o[0] for o in out], 1), torch.cat([o[2] for o in out], 3)
        e = max(float((g - whole[0]).abs().max()), float((q - whole[2]).abs().max()))
        if net.untouched:
            e = max(e, float((torch.cat([o[4] for o in out], 1) - whole[4]).abs().max()))
        if net.fine:
            e = max(e, float((torch.cat([o[5] for o in out], 1) - whole[5]).abs().max()))
        check(f"pieces of {frames} frames answer like the whole", e < 2e-3, f"largest difference {e:.1e}")
    with torch.autocast("cuda", torch.float16, enabled=t.dev.type == "cuda"):
        half = net(x, low)
    e, p = (half[2].float() - whole[2]).pow(2).mean(), whole[2].pow(2).mean()
    check("16 bits are enough", db(e / p) < -35, f"coefficients {db(e / p):.0f} dB below their size, gains differ by {float((half[0].float() - whole[0]).abs().max()):.4f} at most")
    t.net.train()


def stopped(t):
    """After a stop the run has to go on with the same weights, the same memory of the slopes and the same clock."""
    t.step, t.spent = 60, 12.0
    t.save()
    a = arguments().parse_args(sys.argv[1:])
    a.tag, a.fresh = t.a.tag, False
    u = Trainer(a)
    same = all(torch.equal(p, q) for p, q in zip(t.net.state_dict().values(), u.net.state_dict().values()))
    first = lambda v: next(iter(v.opts[0].state.values()))["exp_avg"]
    check("goes on after a stop", same and torch.equal(first(t), first(u)) and (u.step, u.spent) == (60, 12.0), f"step {u.step}, {u.spent:.0f} s")


def main():
    a = arguments().parse_args()
    a.tag, a.fresh = "-preflight", True
    device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    print(f"{a.task}{' live' if a.live else ''}: width {a.width}, blocks {a.blocks}, across {a.across}, pace {a.pace}, look {a.look}", flush=True)
    scenes(a.task, device, a.live)
    t = Trainer(a)
    late = t.delay * HOP + (HOP if a.live else SIZE)
    check("latency", late <= 5120, f"answers for the frame {t.delay} before the newest one, {late} samples at 48 kHz, {late / 48:.1f} ms")
    perfect(t)
    pieces(t)
    if a.hold:
        held(t)
    learned(t)
    if a.critic:
        criticised(t)
    stopped(t)
    folder = t.dir
    del t
    shutil.rmtree(folder, ignore_errors=True)
    print(f"{failed} checks failed" if failed else "ready", flush=True)
    sys.exit(failed)


if __name__ == "__main__":
    main()
