#pragma once

#include "DSP/Core/Filters.h"
#include "DSP/Modules/Module.h"

#include <array>
#include <memory>
#include <vector>

namespace zygote::dsp
{
class ZydaProcessor;
}

namespace zygote::repair
{
/** Static curve shared by both versions of Z-DEESS. Whether a sound is a sibilant follows from the high band against
    the body of the voice at the same moment; whether it is too strong follows from the high band against the vowels
    around it, whose peaks are held for about a second. Both are ratios: the level of the recording does not matter. */
struct EssCurve
{
    /** Held level of the recent vowels. */
    struct Vowels
    {
        double db = -90.0;
        bool known = false;
        void update (double bodyDb, bool voiced, double seconds) noexcept;
    };
    double threshold = -12, slope = 0.75, range = 9, guard = 0.5, gate = 0;

    void set (const ParamSet& p) noexcept;
    /** highDb, bodyDb: levels now; noiseDb: floor of the high band; age: seconds since the high band took over. */
    [[nodiscard]] double reduction (double highDb, double bodyDb, double noiseDb, const Vowels& vowels, double age) const noexcept;
    [[nodiscard]] bool sibilant (double highDb, double bodyDb) const noexcept { return highDb - bodyDb > gate - 3.0; }
};

/** Z-DEESS on the time signal. Leveler and Adaptive run the sibilance engine of ZYGOTE DEESS (Zyda/): a network
    trained on real speech tells sibilants from f, t, breaths and vowels and, since version 0.4, says within milliseconds how loud the whole
    sibilant will be; the leveler then gives every sibilant one gain. Wide and Split: look-ahead gain or dynamic shelf / bell. Between two sibilants the output is the delayed
    input, bit for bit. */
class DeEss final : public TimeModule
{
public:
    DeEss();
    ~DeEss() override;
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;

private:
    void processZyda (float* const* x, int channels, int n, const ModuleContext& context) noexcept;

    struct Channel
    {
        Svf high1, high2, bodyHigh, bodyLow, shelf, bell, air;
        double highEnergy = 0, bodyEnergy = 0, highDb = -90, bodyDb = -90, age = 0;
        double wanted = 0, reduction = 0; // dB
        EssCurve::Vowels vowels;
        std::vector<float> line;
        int pos = 0;
    };

    double fs = 48000.0;
    int stepSize = 16, fill = 0, lookahead = 0;
    std::array<Channel, kMaxChannels> channel;
    double activity = 0.0;
    std::unique_ptr<zygote::dsp::ZydaProcessor> zyda;
    std::vector<float> twin;
    bool useZyda = false;
};

/** Z-DEESS, Spectral and Hybrid: the same curve decides how much, the short-time spectrum decides where. */
class SpectralDeEss final : public SpectralModule
{
public:
    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

private:
    struct Channel
    {
        double reduction = 0, age = 0;
        EssCurve::Vowels vowels;
        std::vector<float> gainDb;
    };
    SpectralLayout layout;
    std::array<Channel, kMaxChannels> channel;
    std::vector<float> power, smooth, prefix;
    double activity = 0.0;
};

} // namespace zygote::repair
