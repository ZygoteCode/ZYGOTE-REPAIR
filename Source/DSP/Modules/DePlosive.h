#pragma once

#include "DSP/Core/Filters.h"
#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-DEPLOSIVE: air bursts of p, b, t on the microphone (docs/mathematics/dsp_formulation.md, section 6).

    The level that the voice can explain below the focus frequency is its usual level there, or its present level in
    the middle range minus the usual difference. What rises quickly above both is a burst, for as long as the set
    event duration: a longer rise is wind or music and is left alone. The low band is taken down only then, with a
    linear-phase filter when the look-ahead allows it; at any other time the output is the delayed input, bit for bit. */
class DePlosive final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

private:
    struct Detector
    {
        Svf low1, low2, midHigh, midLow;
        double lowEnergy = 0, midEnergy = 0; // of the current step
        double lowDb = -90, midDb = -90;     // smoothed levels
        std::array<float, 64> past {};       // low level of the last steps, dB
        int pastPos = 0;
        double usualLow = -40, usualDifference = -2;
        bool known = false;
        double before = -60;                 // low level before the event
        int event = 0, holdOff = 0;          // steps
        double depth = 0;                    // wanted reduction, dB
        double strongest = 0;
    };
    struct Channel
    {
        std::vector<float> line; // written twice: always contiguous
        Svf shelf1, shelf2;
        double gainDb = 0;       // current reduction (<= 0)
    };
    void step (Detector& d, const ModuleContext& context, std::int64_t time, int channel) noexcept;
    void design (double hz) noexcept;

    double fs = 48000.0;
    int stepSize = 32, fill = 0, lookahead = 0, half = 0, lineSize = 0, pos = 0;
    double designed = 0.0;
    std::array<Detector, kMaxChannels> detector;
    std::array<Channel, kMaxChannels> channel;
    std::vector<float> taps;
    double activity = 0.0;
};

} // namespace zygote::repair
