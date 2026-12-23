#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralStage.h"

#include <vector>

namespace zygote::repair
{
/** Z-DENOISE: statistical noise reduction in the short-time spectrum (docs/mathematics/dsp_formulation.md,
    section 4). Noise power: speech-presence-weighted recursion (Gerkmann & Hendriks 2012) held near the
    minimum of a finite-memory average, a learned profile, or the learned shape with a tracked level. Gain: log-spectral
    amplitude with decision-directed prior and presence weighting, limited by simultaneous masking and by
    the chosen reduction, then smoothed over frequency only where the signal-to-noise ratio is low. */
class DeNoise final : public NetworkModule
{
public:
    static constexpr int kProfilePoints = 1025; // stored profile: power density on a fixed 0 .. 24 kHz grid

    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

    /** Learned profile (power per bin of a unit-power-normalised transform, fixed grid). Not for the audio
        thread; the engine exchanges it while the processing is suspended. */
    struct Profile
    {
        std::array<std::array<float, kProfilePoints>, kMaxChannels> power {};
        bool valid = false;
    };
    void exportProfile (Profile& out) const noexcept;
    void importProfile (const Profile& in) noexcept;
    [[nodiscard]] bool hasProfile() const noexcept { return learnedValid; }

    /** Noise estimate and last gain of the first channel (for the display). */
    [[nodiscard]] const std::vector<float>& noisePower() const noexcept { return state[0].lambda; }
    [[nodiscard]] const std::vector<float>& lastGain() const noexcept { return state[0].gain; }

private:
    /** The DSP. */
    void repair (SpectralFrame& frame) noexcept;
    struct Channel
    {
        std::vector<float> lambda, blockSum, smoothPower, currentMin, floorMin, cleanPrev, gain, learnSum, learned, lasting; // lasting: how long a peak of the estimate has been standing, 0..1
        // Phase memory over half a second: spectra of the last steps, averaged direction of the products with the oldest one.
        std::vector<float> pastRe, pastIm, crossRe, crossIm, standing; // standing: 0..1, a tone of a machine
        // Music: spectra one window ago, and the averages of a short coherence.
        std::vector<float> lagRe, lagIm, coRe, coIm, coNow, coThen;
        int lagAt = 0;
        std::vector<std::vector<float>> subMin;
        std::array<std::vector<float>, 4> block;
        float level = 1.0f; // tracked level of the learned shape
        float previousFrame = 0.0f;
    };
    void track (Channel& c, const float* power, const ParamSet& p, float speech) noexcept;
    void findStandingTones (Channel& c, const float* re, const float* im) noexcept;
    void removeTones (Channel& c, const float* re, const float* im) noexcept;
    static constexpr int kToneSteps = 24, kLagFrames = 16;
    void computeGain (Channel& c, const float* power, const SpectralFrame& frame) noexcept;

    SpectralLayout layout;
    double fs = 48000.0, normalise = 1.0;
    int maxBins = 0, bins = 0;
    std::array<Channel, kMaxChannels> state;
    std::vector<float> power, loose, noise, work, work2, rangeWeight, spread, decayAbove, decayBelow, prefix;
    int subIndex = 0, subCount = 0, subLength = 13, tracked = 0, settle = 0;
    int blockFrames = 3, blockFill = 0, blockCount = 0;
    float speaking = 0.0f;
    float heard = 1.0f; // presence of a voice in the active frames according to the network, slow
    float gated = 0.0f; // 1 after digital silence, fades within seconds
    int toneSpacing = 4, toneCount = 0, toneAt = 0, toneSeen = 0; // frames per step; steps
    int voicedFrames = 0, subFrames = 0; // of the running sub-window of the minimum search
    std::vector<float> midRe, midIm;
    int learnFrames = 0;
    bool learning = false, learnedValid = false, resting = true;
    double reductionSmooth = 0.0;
};

} // namespace zygote::repair
