#pragma once

#include "DSP/Core/Filters.h"
#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-DEPLOSIVE: air bursts of p, b, t on the microphone (docs/mathematics/dsp_formulation.md, section 6).

    Finding them: the level that the voice can explain below the focus frequency is its usual level there, or its present
    level in the middle range minus the usual difference. What rises quickly above both is a burst, for as long as the set
    event duration: a longer rise is wind or music and is left alone.

    Taking them away: the range up to 3.4 times the focus frequency is split into four bands. In each one the voice has a
    usual level of its own, and what exceeds the level that the middle range announces now belongs to the burst. The bands
    are linear-phase when the look-ahead allows it. Outside a burst the output is the delayed input, bit for bit. */
class DePlosive final : public TimeModule
{
public:
    static constexpr int kBands = 4;

    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

private:
    /** Level of one range: filtered signal, energy of the step, smoothed level. */
    struct Range
    {
        std::array<Svf, 2> high, low;
        double energy = 0, db = -90;
        std::array<float, 64> past {}; // level of the last steps, dB
        double usual = -40, difference = -2; // of the voice: level, and level against the middle range
        double before = -60;           // level before the event
        double depth = 0;              // wanted reduction, dB
    };
    struct Detector
    {
        Range focus, mid;              // below the focus frequency; 700 Hz .. 4 kHz
        std::array<Range, kBands> band;
        int pastPos = 0;
        bool known = false;
        int event = 0, holdOff = 0;    // steps
        bool ending = false;           // the burst is over below the focus frequency, bands may still ring
        double strongest = 0;
    };
    struct Channel
    {
        std::vector<float> line; // written twice: always contiguous
        std::array<Svf, kBands> shelf;
        std::array<double, kBands> gainDb {}; // current reduction (<= 0)
    };
    void step (Detector& d, const ModuleContext& context, std::int64_t time, int channel) noexcept;
    void design (double hz) noexcept;

    double fs = 48000.0;
    int stepSize = 32, fill = 0, lookahead = 0, half = 0, lineSize = 0, pos = 0;
    double designed = 0.0;
    std::array<double, kBands> edge {};
    std::array<Detector, kMaxChannels> detector;
    std::array<Channel, kMaxChannels> channel;
    std::array<std::vector<float>, kBands> taps;
    double activity = 0.0;
};

} // namespace zygote::repair
