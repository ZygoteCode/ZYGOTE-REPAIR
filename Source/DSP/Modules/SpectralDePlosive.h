#pragma once

#include "DSP/Neural/NeuralStage.h"

#include <vector>

namespace zygote::repair
{
/** Z-DEPLOSIVE with the network for turbulence. The network takes out every kind of moving air; this module lets it act only
    where the low frequencies have just risen and what it takes out has risen with them: during a burst, not under wind or
    under a bass that lasts. At any other time the frame passes as it came. */
class SpectralDePlosive final : public NetworkModule
{
public:
    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

private:
    static constexpr int kPast = 64; // frames
    SpectralLayout layout;
    int at = 0, event = 0, holdOff = 0;
    std::array<float, kPast> removed {}; // low-frequency power taken out by the network, dB
    float share = 0.0f, strongest = -120.0f;
    std::int64_t since = 0;
};
} // namespace zygote::repair
