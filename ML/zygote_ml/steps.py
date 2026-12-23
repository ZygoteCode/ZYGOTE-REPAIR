"""One step of a training in 16-bit floats. The processor never waits for the card here: it prepares the next step while the card computes.

Small slopes would vanish in 16 bits, so the loss is multiplied by a large number and the slopes divided by it again (Micikevicius et al. 2018); if
one of them overflows, the step must not count, and the number is halved. The scaler of PyTorch lets every optimiser look for overflows in its own
slopes. With two optimisers that is not enough: the slopes are cut to a common size, and that size is not a number as soon as one of them is
none, so an overflow on one side was written into the weights of the other. Here a step that overflowed anywhere changes nothing anywhere. If the
loss itself is not a number, that is the fault of the scene and not of the scale, which then stays."""
from __future__ import annotations

import torch


class Steps:
    def __init__(self, parameters, optimisers, device):
        self.parameters, self.optimisers, self.half = list(parameters), optimisers, device.type == "cuda"
        self.scale = torch.full((), 65536.0 if self.half else 1.0, device=device)
        self.good = torch.zeros((), device=device)  # steps since the last change of the scale

    def __call__(self, loss, most=1.0):
        """Slopes of the loss, cut to the size `most`, and a step of every optimiser. Returns their size before the cut, still on the card."""
        for o in self.optimisers:
            o.zero_grad(set_to_none=True)
        (loss * self.scale).backward()
        with torch.no_grad():
            slopes = [p.grad for p in self.parameters if p.grad is not None]
            torch._foreach_mul_(slopes, 1 / self.scale)
            size = torch.stack(torch._foreach_norm(slopes)).norm()
            fine = torch.isfinite(size)
            torch._foreach_mul_(slopes, (most / (size + 1e-6)).clamp(max=1.0))
            for o in self.optimisers:
                if self.half:
                    o.found_inf = (~fine).float()  # both leave everything as it is then
                o.step()
                if self.half:
                    del o.found_inf
            if self.half:
                grown = self.good >= 1999
                self.scale = torch.where(fine, torch.where(grown, self.scale * 2, self.scale), torch.where(torch.isfinite(loss.detach()), self.scale / 2, self.scale))
                self.good = torch.where(fine & ~grown, self.good + 1, torch.zeros_like(self.good))
        return size

    def state(self):
        return {"scale": self.scale, "good": self.good}

    def load(self, state):
        self.scale, self.good = state["scale"].to(self.scale.device), state["good"].to(self.good.device)
