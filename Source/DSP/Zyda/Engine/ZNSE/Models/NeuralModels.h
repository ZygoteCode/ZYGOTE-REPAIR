#pragma once

#include "DSP/Zyda/Engine/ZNSE/TemporalNet.h"

#include <cstddef>
#include <cstdint>

namespace zygote::dsp::models
{
// The networks of ZYGOTE DEESS, trained by this project (Research/Python/zn). Two files of numbers, no other dependency.
extern const std::size_t kLiveNetWords, kStudioNetWords;
extern const std::uint32_t kLiveNet[], kStudioNet[];

/** The weights, read at the first call (prepare(), never the audio thread) and shared by every instance. */
const TemporalWeights& liveWeights();
const TemporalWeights& studioWeights();
} // namespace zygote::dsp::models
