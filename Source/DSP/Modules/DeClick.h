#pragma once

#include "DSP/Impulse/BandedRepair.h"
#include "DSP/Modules/Module.h"

namespace zygote::repair
{
/** Linear-phase resampler pair for the low-rate path of the De-Click module (integer factor). */
class LowRatePath
{
public:
    void prepare (double sampleRate, int factor, int maxBlock);
    void reset() noexcept;
    /** Group delay of the decimator plus interpolator, in full-rate samples. */
    [[nodiscard]] int latency() const noexcept { return (int) taps.size() - 1; }
    [[nodiscard]] int ratio() const noexcept { return factor; }

    /** Pushes one full-rate sample; returns true when a low-rate sample is ready in `low`. */
    bool push (float x, float& low) noexcept
    {
        history[(std::size_t) pos] = history[(std::size_t) (pos + length)] = x;
        pos = pos + 1 == length ? 0 : pos + 1;
        if (++phase < factor)
            return false;
        phase = 0;
        double s = 0.0;
        const float* h = history.data() + pos;
        for (int i = 0; i < length; ++i)
            s += (double) taps[(std::size_t) i] * h[i];
        low = (float) s;
        return true;
    }
    void feed (float low) noexcept
    {
        lowPos = lowPos + 1 == lowLength ? 0 : lowPos + 1;
        lowHistory[(std::size_t) lowPos] = low;
    }
    /** Interpolated value `offset` full-rate samples after the last feed() (0 .. factor - 1). */
    [[nodiscard]] float pull (int offset) const noexcept
    {
        double s = 0.0;
        int index = lowPos;
        for (int t = offset; t < length; t += factor)
        {
            s += (double) taps[(std::size_t) t] * lowHistory[(std::size_t) index];
            index = index == 0 ? lowLength - 1 : index - 1;
        }
        return (float) (s * factor);
    }

private:
    int factor = 8, length = 0, pos = 0, phase = 0, lowLength = 0, lowPos = 0;
    std::vector<float> taps, history, lowHistory;
};

/** Z-DECLICK: isolated clicks, digital glitches, vinyl ticks and low-frequency thumps. */
class DeClick final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

private:
    [[nodiscard]] static ImpulseSettings fastSettings (const ParamSet& p, Quality q, double rate) noexcept;
    [[nodiscard]] ImpulseSettings slowSettings (const ParamSet& p, Quality q) const noexcept;

    double fs = 48000.0;
    bool useFast = true, useSlow = false;
    int factor = 16, latency = 0, slowLatency = 0;
    BandedRepair fast;
    ImpulseRepair slow;
    std::array<LowRatePath, kMaxChannels> low;
    std::array<SampleDelay, kMaxChannels> align, slowAlign;
    std::array<SampleDelay, kMaxChannels> lowDry;
    int lowOffset = 0;
    double activity = 0.0;
};

/** Z-DECRACKLE: dense small impulses (vinyl surface, electrical crackle, thin mouth crackle). */
class DeCrackle final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

private:
    [[nodiscard]] static ImpulseSettings settings (const ParamSet& p, Quality q, double rate) noexcept;
    double fs = 48000.0;
    BandedRepair repair;
    double activity = 0.0;
    std::int64_t lastEvent = -1;
};

} // namespace zygote::repair
