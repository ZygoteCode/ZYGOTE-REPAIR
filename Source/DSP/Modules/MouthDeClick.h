#pragma once

#include "DSP/Core/Buffers.h"
#include "DSP/Core/Fft.h"
#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralLane.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-MOUTH DECLICK: lip smacks, saliva and tongue clicks (docs/mathematics/dsp_formulation.md, section 10).

    A mouth click is a burst of a few milliseconds above 1 kHz that takes back all of its rise: after it the sound is
    what it was before. That is the test: in 2.7 ms frames the level of eleven bands is compared with the upper
    quartile of both sides at two distances (clicks and longer smacks), next to a voice also with the frames one pitch
    period away. A consonant rises and stays up, a glottal pulse returns every period, so both fail the test. The
    excess, and only the excess, is taken out band by band; without a click the output is the delayed input, bit for
    bit.

    Neural Repair: a network says what the voice was like without the click, also where a room has drawn it out, and how sure it is that there
    was one. Only the difference is taken out, and only where it is sure: elsewhere the output is again the delayed input. */
class MouthDeClick final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;
    void setNetworks (const NetworkSet& set) override { lane.setModels (set); }
    [[nodiscard]] bool hasNetwork (Quality q, bool music) const noexcept override { return lane.has (q, music); }

private:
    static constexpr int kBands = 11, kFrames = 256; // frames kept, power of two (170 ms)

    struct Channel
    {
        SlidingWindow input;
        std::vector<float> fix;       // removed signal, ring of the size of the delay line
        std::vector<float> re, im;    // kFrames spectra
        std::vector<float> band;      // kFrames x (kBands + 1) levels in dB, the last one is 250 Hz .. 1 kHz
        std::vector<float> score;     // kFrames
        double usual = 0.0;           // how high the score usually gets
        std::int64_t eventStart = -1;
        std::int64_t eventEnd = -1;
        float eventPeak = 0.0f;
    };
    void rebuild (float* const* x, int channels, int n, const ModuleContext& context) noexcept;
    void analyse (Channel& c) noexcept;
    float judge (const Channel& c, std::int64_t frame, const VoiceFrame& v) const noexcept;
    /** Z-MouthNet: log-odds that the frame belongs to a click, from the level of every band now, before and after. */
    float ask (const Channel& c, std::int64_t frame, const VoiceFrame& v, double time) const noexcept;
    void repair (Channel& c, std::int64_t frame, const std::array<float, kBands>& gainDb) noexcept;
    [[nodiscard]] const float* levels (const Channel& c, std::int64_t frame) const noexcept
    {
        return c.band.data() + (std::size_t) (frame & (kFrames - 1)) * (kBands + 1);
    }

    double fs = 48000.0;
    int size = 128, hop = 32, bins = 65, latency = 0, ahead = 8, behind = 27, fill = 0, ringSize = 0;
    std::int64_t frames = 0, clock = 0;
    double thresholdClick = 8, thresholdMouth = 8, consonant = 0.6, breathing = 0.5;
    bool network = true;
    RealFft fft;
    std::vector<float> window, scratch, workRe, workIm, gainCurve;
    std::array<int, kBands + 1> edges {};
    int bodyLow = 1, bodyHigh = 3;
    std::array<Channel, kMaxChannels> channel;
    double activity = 0.0;
    NeuralLane lane;
    bool rebuilding = false;
    float sure = 0.0f; // how open the gate of the last frame was
};

} // namespace zygote::repair
