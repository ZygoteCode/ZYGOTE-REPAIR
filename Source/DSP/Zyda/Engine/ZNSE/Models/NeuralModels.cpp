#include "DSP/Zyda/Engine/ZNSE/Models/NeuralModels.h"

namespace zygote::dsp::models
{
namespace
{
TemporalWeights decoded (const std::uint32_t* data, std::size_t words)
{
    TemporalWeights w;
    w.read (data, words);
    return w;
}
} // namespace

const TemporalWeights& liveWeights()
{
    static const TemporalWeights w = decoded (kLiveNet, kLiveNetWords);
    return w;
}

const TemporalWeights& studioWeights()
{
    static const TemporalWeights w = decoded (kStudioNet, kStudioNetWords);
    return w;
}
} // namespace zygote::dsp::models
