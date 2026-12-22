#pragma once

#include "DSP/Core/Kernels.h"

#include <cmath>

namespace zygote::repair
{
/** One layer of the small networks whose weights are compiled in: y = tanh (W x + b), or without the tanh. The weights of
    one unit after the other, `inputs` each. */
inline void tinyLayer (const float* weights, const float* bias, int inputs, int units, const float* x, float* y, bool curve = true) noexcept
{
    const auto& k = kernels();
    k.multiply (weights, units, inputs, inputs, x, y);
    for (int u = 0; u < units; ++u)
        y[u] += bias[u];
    if (curve)
        k.tanh (y, units);
}
} // namespace zygote::repair
