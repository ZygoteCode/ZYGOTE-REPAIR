"""A second network that learns to tell the answers of the first from real voices, and what the first learns from it.

A loss that compares with the one true voice is made small by the mean of all voices that would fit: weak harmonics and highs come out weaker than they were, because
the network cannot know their phase. No real voice sounds like that mean, and that is what a critic sees (Goodfellow et al. 2014; for enhancement Su et al. 2020,
Babaev et al. 2024). What it cannot do is take noise away: it judges what sounds like a voice, and a voice with a little noise does. The losses that compare stay, and
the share of the critic is fixed where both meet: at the sound itself (Defossez et al. 2022). Only the training needs it; nothing of it is in the plug-in.

Three pictures of the sound (windows of 43, 21 and 11 ms), compressed like hearing, real and imaginary part; every critic looks at small pieces of its picture and
judges each of them. Real and answer always come from the same moment of the same scene, and what counts is which of the two is the more real one (Jolicoeur-Martineau 2019)."""
from __future__ import annotations

import torch
import torch.nn.functional as F
from torch import nn
from torch.nn.utils.parametrizations import weight_norm

SIZES, HERTZ = (2048, 1024, 512), 48000


class Picture(nn.Module):
    def __init__(self, size, wide=24):
        super().__init__()
        self.size = size
        self.register_buffer("window", torch.hann_window(size), persistent=False)
        conv = lambda a, b, stride=1, far=1: weight_norm(nn.Conv2d(a, b, (3, 9), (1, stride), (far, 4), (far, 1)))
        self.layers = nn.ModuleList([conv(3, wide), conv(wide, wide, 2), conv(wide, 2 * wide, 2, 2), conv(2 * wide, 2 * wide, 2, 4), conv(2 * wide, 2 * wide, 2)])
        self.last = weight_norm(nn.Conv2d(2 * wide, 1, 3, 1, 1))
        # Where on the frequency axis a piece lies: hiss is right at 8 kHz and wrong at 500 Hz, and a convolution does not know where it is.
        self.register_buffer("place", torch.linspace(-1, 1, size // 2 + 1)[None, None, None], persistent=False)

    def forward(self, x):
        """x: batch x samples, voices at an RMS of about one -> (judgements, what every layer saw)"""
        X = torch.fft.rfft(x.unfold(1, self.size, self.size // 4) * self.window) / (self.size * 0.375) ** 0.5
        a = X.abs().clamp(min=1e-4)
        X = X * a ** -0.6
        h, seen = torch.cat([X.real[:, None], X.imag[:, None], self.place.expand(len(x), 1, X.shape[1], -1)], 1), []
        for l in self.layers:
            h = F.leaky_relu(l(h), 0.2)
            seen.append(h)
        return self.last(h), seen


class Critic(nn.Module):
    def __init__(self, device, rate=2e-4, wide=24):
        super().__init__()
        self.views = nn.ModuleList(Picture(n, wide) for n in SIZES)
        self.to(device)
        self.step = torch.optim.AdamW(self.parameters(), rate, (0.5, 0.9), weight_decay=0.0, fused=device.type == "cuda")
        self.rate, self.wins = rate, 0.5  # wins: how often it is right, slowly forgotten

    def learn(self, real, answer, share=1.0):
        """One step of the critic. real, answer: batch x samples, the same moments. share: of its learning rate."""
        for g in self.step.param_groups:
            g["lr"] = self.rate * share
        self.step.zero_grad(set_to_none=True)
        total, right = 0.0, 0.0
        for v in self.views:  # one picture after the other: all three at once took 3 GB
            true = v(real)[0]
            d = true - v(answer.detach())[0]
            right += float((d.detach() > 0).float().mean()) / len(self.views)
            # A critic whose judgement jumps at the smallest change of a real voice teaches nothing: its slope there is held down, measured by a small step.
            loss = F.softplus(-d).mean() + 2.0 * ((v(real + torch.randn_like(real) * 0.02)[0] - true) ** 2).mean() / 0.02
            loss.backward()
            total += float(loss.detach())
        torch.nn.utils.clip_grad_norm_(self.parameters(), 5.0)
        self.step.step()
        self.wins += 0.02 * (right - self.wins)
        return total

    def judge(self, real, answer):
        """(how much the answer looks like an answer, how far what the critic sees in it is from what it sees in the voice)"""
        against, apart = 0.0, 0.0
        for v in self.views:
            with torch.no_grad():
                a, seen = v(real)
            b, saw = v(answer)
            against = against + F.softplus(-(b - a)).mean() / len(self.views)
            for s, t in zip(seen, saw):
                apart = apart + (s - t).abs().mean() / s.abs().mean().clamp(min=1e-3) / (len(seen) * len(self.views))
        return against, apart
