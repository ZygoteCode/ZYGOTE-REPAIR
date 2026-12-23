#pragma once

#include "DSP/Core/SlidingQuantile.h"
#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralStage.h"

#include <vector>

namespace zygote::repair
{
/** Z-DEWIND: takes out the rumble of air turbulence at the microphone (docs/mathematics/dsp_formulation.md, section 7).

    Is it wind? Turbulence differs from everything else at low frequencies in three measurable ways: its spectrum falls along
    a straight line over log-frequency, it has no phase memory (the transform of one window says nothing about the next), and
    two capsules hear it independently.

    How much of it? A gust changes the level of the wind from moment to moment, hardly the shape of its spectrum. Below 60 Hz
    there is no voice, so the level is heard there at any time; in the ratio of every bin to that range the gusts cancel, and
    a low quantile of the ratio is the shape. Level times shape is the wind.

    Where can the voice be? On the harmonics of its pitch, not between them; in unvoiced sounds not below some hundred hertz.
    That is the prior probability of the gain. */
class DeWind final : public NetworkModule
{
public:
    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

private:
    /** The DSP. */
    void repair (SpectralFrame& frame) noexcept;
    static constexpr int kMaxLag = 16;
    struct Channel
    {
        std::vector<float> average;            // power over a few frames
        std::vector<float> memoryRe, memoryIm; // correlation with the frame one window earlier
        std::vector<float> pastPower, nowPower;
        std::vector<float> historyRe, historyIm; // kMaxLag frames
        std::vector<float> tonal, wind, gain, clean;
        SlidingQuantile ratio;                 // log2 of every bin against the level below 60 Hz, over the last seconds
        std::vector<float> now;                // power of the frame
        float low = 0.0f, usual = 0.0f;        // power below 60 Hz, now and in the last seconds
        float slope = 3.0f;                    // log2 power per octave, tracked
        float turbulent = 0.0f;                // share of the low frequencies without phase memory, over half a second
        float scene = 0.0f;                    // evidence of the last moments
        float presence = 0.0f;                 // 0..1, wind is there
        float level = 0.0f;                    // dB, of the modelled wind
        std::int64_t since = -1;               // start of the current gust
        float strongest = 0.0f;
    };
    void locateVoice (const VoiceFrame& voice) noexcept;
    void expectVoice (const ParamSet& p) noexcept;
    void analyse (Channel& c, const float* re, const float* im, const SpectralFrame& frame) noexcept;
    void computeGain (Channel& c, const SpectralFrame& frame) noexcept;

    SpectralLayout layout;
    int maxBins = 0, bins = 0, top = 0; // bins below `top` are treated
    int lag = 4, historyAt = 0, seen = 0;
    int every = 2, waited = 0; // frames between two values of the ratio
    double norm = 1.0, focus = -1.0;
    std::array<Channel, kMaxChannels> state;
    std::vector<float> weight, position, density, harmonic, possible, chance, prefix, work, crossRe, crossIm, power0, power1;
    std::array<float, 2> level {}; // recent power of the two channels
    float talking = 0.0f, pitch = 0.0f, pause = 0.0f, heard = 0.0f; // a voice is heard; its last fundamental; nobody speaks for sure; the speech range is active
};

} // namespace zygote::repair
