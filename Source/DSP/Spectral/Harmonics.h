#pragma once

#include "DSP/Modules/Module.h"

namespace zygote::repair
{
/** Weight 0..1 of the voice harmonics in each bin, from the shared pitch analysis. Where the harmonics lie closer
    together than the transform can resolve, the weight is level between them. */
inline void harmonicWeights (const VoiceFrame& voice, const SpectralLayout& layout, float* weight, int bins) noexcept
{
    const float hz = (float) layout.binHz(), f0 = voice.f0;
    const float v = std::clamp ((voice.voicing - 0.35f) * 2.5f, 0.0f, 1.0f) * voice.active;
    if (f0 < 40.0f || v <= 0.0f)
    {
        std::fill (weight, weight + bins, 0.0f);
        return;
    }
    const float width = 1.5f * hz, inverse = 1.0f / f0;
    for (int k = 0; k < bins; ++k)
    {
        const float f = (float) k * hz, r = f * inverse;
        const float nearest = std::max (1.0f, std::floor (r + 0.5f)), distance = std::abs (r - nearest) * f0;
        weight[k] = r < 0.55f ? 0.0f : v * std::clamp (1.35f - distance / width, 0.0f, 1.0f);
    }
}

} // namespace zygote::repair
