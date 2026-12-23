#pragma once

#include "DSP/Neural/NeuralStage.h"

#include <vector>

namespace zygote::repair
{
/** Z-DEPLOSIVE in the short-time spectrum (docs/mathematics/dsp_formulation.md, section 6).

    A burst of air on the microphone is low-passed turbulence: only its level and its corner change. Twelve such shapes run
    side by side while a burst lasts. Each one is scaled to the bins where no voice can be (below the pitch, or below some
    two hundred hertz in unvoiced sounds) and judged by how well it explains them; their weighted mean is the power of the
    burst at every frequency, also under the voice. The gain takes it out and knows where a voice may be: on the harmonics.

    With the network the power is not modelled; the network answers instead, during bursts only. Outside a burst the frame
    passes as it came. */
class SpectralDePlosive final : public NetworkModule
{
public:
    static constexpr int kCorners = 6, kSlopes = 2, kShapes = kCorners * kSlopes;

    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

private:
    static constexpr int kPast = 128; // frames

    void processNetwork (SpectralFrame& frame) noexcept;
    /** Is there a burst in this frame? */
    void detect (const SpectralFrame& frame) noexcept;
    void estimate (const VoiceFrame& voice) noexcept;
    void close (const SpectralFrame& frame, bool burst) noexcept;

    SpectralLayout layout;
    int maxBins = 0, top = 0;
    double norm = 1.0;
    // detection
    std::array<float, kPast> past {}; // low level, dB
    int at = 0, event = 0, holdOff = 0, quiet = 0;
    double low = -90, mid = -90, usualLow = -40, usualDifference = -2, before = -60, around = 0;
    bool known = false;
    float strongest = -120.0f, share = 0.0f;
    bool burstSeen = false; // the event at hand is loud enough to be told
    std::int64_t since = 0;
    // bank of shapes
    std::vector<float> shape; // [shape][bin]
    std::array<float, kShapes> level {}, score {};
    float talking = 0.0f, pitch = 0.0f, burstDb = -120.0f;
    std::vector<float> power, burst, gain, clean, alone; // alone: power below the pitch without what leaks from the pitch
    float leaked = -120.0f; // dB
};
} // namespace zygote::repair
