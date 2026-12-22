#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralStage.h"

#include <vector>

namespace zygote::repair
{
/** Z-DEWIND: takes out the rumble of air turbulence at the microphone (docs/mathematics/dsp_formulation.md, section 7).

    Turbulence differs from everything else at low frequencies in three measurable ways: its spectrum falls along a
    straight line over log-frequency, it has no phase memory (the transform of one window says nothing about the next),
    and two capsules hear it independently. The module fits that line, frame by frame, to the part of the spectrum
    without phase memory and between the harmonics of the voice, and removes what the line explains. */
class DeWind final : public NetworkModule
{
public:
    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

private:
    static constexpr int kMaxLag = 16;
    struct Channel
    {
        std::vector<float> average;            // power over a few frames
        std::vector<float> memoryRe, memoryIm; // correlation with the frame one window earlier
        std::vector<float> pastPower, nowPower;
        std::vector<float> historyRe, historyIm; // kMaxLag frames
        std::vector<float> tonal, wind, gain, clean;
        float slope = 3.0f;                    // log2 power per octave, tracked
        float turbulent = 0.0f;                // share of the low frequencies without phase memory, over half a second
        float scene = 0.0f;                    // evidence of the last moments
        float presence = 0.0f;                 // 0..1, wind is there
        float level = 0.0f;                    // dB, of the modelled wind
        std::int64_t since = -1;               // start of the current gust
        float strongest = 0.0f;
    };
    void locateVoice (const VoiceFrame& voice) noexcept;
    void analyse (Channel& c, const float* re, const float* im, const SpectralFrame& frame) noexcept;
    void computeGain (Channel& c, const SpectralFrame& frame) noexcept;

    SpectralLayout layout;
    int maxBins = 0, bins = 0, top = 0; // bins below `top` are treated
    int lag = 4, historyAt = 0, seen = 0;
    double norm = 1.0, focus = -1.0;
    std::array<Channel, kMaxChannels> state;
    std::vector<float> weight, position, density, harmonic, possible, work, crossRe, crossIm, power0, power1;
    float talking = 0.0f, pitch = 0.0f, pause = 0.0f, heard = 0.0f; // a voice is heard; its last fundamental; nobody speaks for sure; the speech range is active
};

} // namespace zygote::repair
