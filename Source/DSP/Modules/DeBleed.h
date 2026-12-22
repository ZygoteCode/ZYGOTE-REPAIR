#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Spectral/BandMap.h"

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
class DeBleed final : public SpectralModule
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
    static constexpr int kMaxUnknowns = 24, kTriangle = kMaxUnknowns * (kMaxUnknowns + 1) / 2, kGroups = 4;
    static constexpr int kMaxSpan = 4 * kMaxUnknowns + 1; // frames kept: taps up to 4 hops apart, plus the current one
    /** Rooms ring longer at low frequencies: 128 ms of path below 3 kHz, less above. */
    struct Group
    {
        int first = 0, last = 0, unknowns = 0;
    };
    struct Channel
    {
        std::vector<float> filterRe, filterIm;  // [bin][unknown]
        std::vector<float> crossRe, crossIm;    // weighted correlation of the reference with this channel
        std::vector<float> total;               // weighted power of this channel
        std::vector<float> evidence;            // F statistic of the path: 1 when only chance explains it
        std::vector<float> trust;               // 0..1, from the evidence of the neighbourhood
        std::vector<float> bleedPower, restPower, tail, ratioDb, gain, clean, bleed;
        std::array<float, (std::size_t) kBands> band {}, usual {}, envelope {};
        std::array<int, (std::size_t) kBands> hold {};
        float presence = 0.0f, spoke = 0.0f, fresh = 1.0f; // fresh: little of the wanted source has been heard yet
        int stay = 0;                           // frames the gate stays open after the voice
        int atom = 0;
        std::array<float, (std::size_t) kAtoms> fit {};
    };
    void reference (SpectralFrame& frame) noexcept;
    void solve (int bin, int unknowns, int channels) noexcept;
    void judge (Channel& c) noexcept;
    void learn (const float* band) noexcept;
    void profileBleed (Channel& c, const ParamSet& p) noexcept;
    void gate (Channel& c, const SpectralFrame& frame) noexcept;
    void suppress (Channel& c, const SpectralFrame& frame) noexcept;

    SpectralLayout layout;
    int maxBins = 0, bins = 0, spacing = 1, sources = 1;
    int historyAt = 0, slow = 0, solveAt = 0;
    std::array<Group, (std::size_t) kGroups> groups {};
    double norm = 1.0, weightCount = 0.0;
    float refDifference = 0.0f, refSum = 0.0f;
    bool learning = false;
    BandMap map;
    Profile learned;
    std::array<int, (std::size_t) kAtoms> members {};
    std::array<std::vector<float>, 2> pastRe, pastIm; // reference history: kMaxSpan frames
    std::vector<float> covarianceRe, covarianceIm;    // [bin][lower triangle]
    std::array<float, (std::size_t) kMaxUnknowns> loading {}; // grows with the delay
    std::vector<float> outputWeight;                  // smoothed power of the unexplained part, mean of the channels
    std::array<Channel, kMaxChannels> state;
    std::vector<float> power, harmonic, work, prefix;
};

} // namespace zygote::repair
