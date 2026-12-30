#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralStage.h"
#include "DSP/Spectral/BandMap.h"
#include "DSP/Spectral/FramePredictor.h"

#include <vector>

namespace zygote::repair
{
/** Z-DEREVERB: lowers the room behind a recording (docs/mathematics/dsp_formulation.md, section 9).

    1. Prediction: the part of the signal that follows linearly from its own past, 20 ms and more ago, is subtracted
       with its phase (FramePredictor on the signal itself).
    2. A bank of rooms: 42 decay models (seven reverberation times, six ratios of reverberant to direct energy) run side
       by side in 40 bands. Each predicts the power of the late reverberation; how well the prediction meets the moments
       in which only reverberation is heard gives the model its weight. The power used is the weighted mean of all.
    3. A spectral gain against that power, and against what the two channels do not share. */
class DeReverb final : public NetworkModule
{
public:
    static constexpr int kBands = BandMap::kBands, kTimes = 7, kRatios = 6, kRooms = kTimes * kRatios;

    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

    /** Reverberation time in seconds per band of the first channel, as the bank sees it. */
    [[nodiscard]] float decayTime (int band) const noexcept { return state[0].time[(std::size_t) band]; }

private:
    /** The DSP. */
    /** predictedOnly: takes out what follows from the past, and leaves the rest of the tail to the network. */
    void repair (SpectralFrame& frame, bool predictedOnly = false) noexcept;
    static constexpr int kMaxDelay = 16;  // steps of 5.3 ms
    static constexpr int kMinima = 8;
    struct Channel
    {
        // bank of rooms
        std::array<std::array<float, (std::size_t) kRooms>, (std::size_t) kBands> energy {}, score {};
        std::array<float, (std::size_t) kRooms> evidence {}; // for the decay that is shown, see listen()
        std::array<std::array<std::array<float, (std::size_t) kRooms>, (std::size_t) kBands>, (std::size_t) kMaxDelay> past {};
        std::array<float, (std::size_t) kBands> logDecay {}, logRatio {}, time {}, band {}, slow {}, lowest {};
        std::array<std::array<float, (std::size_t) kBands>, (std::size_t) kMinima> minima {};
        // per bin
        std::vector<float> average, sum, tail, late, clean, gain;
        std::vector<float> history; // [step][bin]
    };
    void listen (Channel& c) noexcept;
    [[nodiscard]] float decayTime (const Channel& c) const noexcept;
    void predictLate (Channel& c) noexcept;
    void computeGain (Channel& c, const SpectralFrame& frame) noexcept;

    SpectralLayout layout;
    int maxBins = 0, bins = 0, spacing = 1, delay = 10;
    int phase = 0, step = 0, steps = 0, minimumCount = 0, minimumAt = 0;
    double norm = 1.0, stepSeconds = 0.00533;
    bool linear = true;
    int configuredMode = -1;
    BandMap map;
    Beginning beginning; // of the recording: what the tail's predictor learned before it does not count
    FramePredictor self;
    std::array<float, (std::size_t) kRooms> decay {}, ratio {}, delayed {}, logDecayOf {}, logRatioOf {}, prior {};
    std::array<float, (std::size_t) kBands> spreadDb {};
    std::array<Channel, kMaxChannels> state;
    std::vector<float> power, harmonic, work, prefix, weight, calm, usual, decayBin, ratioBin, delayedBin, shape, crossRe, crossIm, power0, power1, diffuse;
    std::array<std::vector<float>, kMaxChannels> estimateRe, estimateIm;
    float midPower = 0.0f, sidePower = 0.0f;
    std::array<float, 2> recent {}; // power of the two channels
    /** The room was part of the loudness: without it a voice two metres from the microphone comes out some 5 dB quieter. The gain that gives it back follows what went in and what comes out
        while somebody speaks, over the last seconds; it never lowers anything and never goes beyond 9 dB. One gain for both channels, so that the image stays; two microphones in one file (Dual Mono)
        have one each. before: spokenPower() of the recording at the time of the frame. */
    void keepLevel (SpectralFrame& frame, std::array<double, kMaxChannels> before) noexcept;
    [[nodiscard]] std::array<double, kMaxChannels> spokenPower (const SpectralFrame& frame) const noexcept;
    [[nodiscard]] double spokenPower (const float* re, const float* im) const noexcept;
    struct Level
    {
        double in = 0.0, out = 0.0, loudest = 0.0, makeup = 1.0;
        int spoken = 0; // frames with a voice so far
    };
    std::array<Level, kMaxChannels> levels;
    void linearStage (SpectralFrame& frame) noexcept;
    void together (SpectralFrame& frame, double reductionDb, bool predict) noexcept;
    std::array<std::vector<float>, kMaxChannels> cameRe, cameIm; // the recording as it came, while the network waits for the frames it answers
    int cameAt = 0;
    ParamSet neutral; // settings of the statistical stage while it works for the network
    std::int64_t reported = 0; // time of the last entry in the defect graph
    double heardLate = 0.0, heardAll = 0.0;
};

} // namespace zygote::repair
