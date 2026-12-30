#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralStage.h"
#include "DSP/Spectral/BandMap.h"
#include "DSP/Spectral/FramePredictor.h"

#include <vector>

namespace zygote::repair
{
/** Z-DEBLEED: lowers another source that leaks into this microphone (docs/mathematics/dsp_formulation.md, section 8).

    - Reference: the side-chain carries the leaking source. Its path to this microphone is identified per bin with
      several past frames, by least squares weighted with the inverse power of what the path does not explain; so the
      frames in which the wanted source is silent decide, without a detector for them. The estimate is subtracted with
      its phase, the rest of the leakage is lowered by a gain.
    - Learned Profile: up to twelve spectra of the bleed are learned while only the bleed is heard; later the one that
      fits below the current spectrum tells how much of it is bleed.
    - Blind Gate: every band remembers how loud the wanted source usually is there and goes down when it is far below
      that while the source is not heard. */
class DeBleed final : public NetworkModule
{
public:
    static constexpr int kAtoms = 12, kBands = BandMap::kBands;

    void prepare (double sampleRate, int maxBins) override;
    void configure (const ParamSet& p, const SpectralLayout& layout) noexcept override;
    void reset() noexcept override;
    void processFrame (SpectralFrame& frame) noexcept override;

    /** Learned spectra (mean power per band, each normalised to a sum of one). */
    struct Profile
    {
        std::array<std::array<float, (std::size_t) kBands>, (std::size_t) kAtoms> atom {};
        int count = 0;
    };
    [[nodiscard]] const Profile& profile() const noexcept { return learned; }
    void importProfile (const Profile& p) noexcept { learned = p; }

private:
    struct Channel
    {
        std::vector<float> bleedPower, restPower, tail, ratioDb, gain, clean, bleed;
        std::array<float, (std::size_t) kBands> band {}, usual {}, envelope {};
        float presence = 0.0f, spoke = 0.0f, fresh = 1.0f; // fresh: little of the wanted source has been heard yet
        int stay = 0;                           // frames the gate stays open after the voice
        int atom = 0;
        std::array<float, (std::size_t) kAtoms> fit {};
    };
    void reference (SpectralFrame& frame) noexcept;
    void learn (const float* band) noexcept;
    void profileBleed (Channel& c, const ParamSet& p) noexcept;
    void gate (Channel& c, const SpectralFrame& frame) noexcept;
    void suppress (Channel& c, const SpectralFrame& frame) noexcept;
    void weigh (const SpectralFrame& frame, std::array<float, (std::size_t) kBands>& level) noexcept;
    void answerWhereItLeaks (SpectralFrame& frame, double reductionDb) noexcept;
    /** How far the network is believed in every bin: as far as the filter took something out of it. Into `weight`, from asCame and asLeft. */
    void trustWhereItLeaks (const SpectralFrame& frame) noexcept;
    /** Since version 0.4: the network works on what the filter behind the side-chain left, without gains between them, and hears how loud the side-chain is and what the filter took. */
    void together (SpectralFrame& frame, double reductionDb, bool filter) noexcept;

    SpectralLayout layout;
    int maxBins = 0, bins = 0;
    double norm = 1.0;
    FramePredictor path;
    float refDifference = 0.0f, refSum = 0.0f;
    /** What somebody has done to one channel of the recording. Two microphones in one file are cut and gated apart. */
    struct Edits
    {
        int cut = 0, mute = 0, closed = 0; // frames behind a silence that say nothing yet; in a row: silent ones, and ones with far less in them than the path predicts
        float loudest = 0.0f;              // frame of late
        bool begun = false;                // it has not been silent all the time
        Beginning beginning { 1.0e-6f };   // -60 dBFS: a take may begin with the faint tone of its own room, and bleed that is weaker than that is not missed
    };
    std::array<Edits, kMaxChannels> edits;
    int still = 0;        // frames in a row in which the side-chain pauses
    float loudest = 0.0f; // its loudest frame of late
    bool learning = false;
    BandMap map;
    Profile learned;
    std::array<int, (std::size_t) kAtoms> members {};
    // Reference + Neural: share of every band that came from the other source, from the frames before and after the filter.
    std::array<float, (std::size_t) kBands> asCame {}, asLeft {}, leak {};
    std::vector<float> outputWeight;                  // smoothed power of the unexplained part, mean of the channels
    std::array<Channel, kMaxChannels> state;
    std::vector<float> power, harmonic, work, prefix, weight;
    std::array<std::vector<float>, kMaxChannels> estimateRe, estimateIm;
    std::array<std::vector<float>, kMaxChannels> cameRe, cameIm; // the last frames of the microphone
    int cameAt = 0;
    std::array<float, (std::size_t) NetworkModel::kLow> sidePower {}; // of the side-chain in the lowest bins
};

} // namespace zygote::repair
