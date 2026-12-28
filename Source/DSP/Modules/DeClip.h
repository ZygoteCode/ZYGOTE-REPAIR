#pragma once

#include "DSP/Core/Ar.h"
#include "DSP/Core/BandedSolver.h"
#include "DSP/Core/Fft.h"
#include "DSP/Modules/Module.h"
#include "DSP/Neural/NeuralLane.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Z-DECLIP: rebuilds the peaks that a converter or a gain stage cut off (docs/mathematics/dsp_formulation.md,
    section 1). Only samples at the clipping level change, and they only grow: that is all that is known about them.

    - Smooth: cubic through the neighbours.
    - Autoregressive: least-squares interpolation with a linear model under the condition |y| >= level. The samples to
      the left have already been repaired, those to the right are solved together with the current ones and solved
      again with every new piece of signal; so a few milliseconds of look-ahead are enough.
    - Sparse: consistent sparse decomposition (analysis SPADE) of overlapping frames, worked off in small steps.
    - Neural: a network hears the autoregressive solution and the clipped recording, and says what the voice was like. Where the plateaus are intact
      only the clipped samples take it, and they stay beyond the level: everything else is known. But hardly any recording comes like that. A high-pass
      in the interface, another rate, an encoder, a preamplifier that bends before it cuts: no sample tells any more that it is wrong, and a method that may only change
      those that do can change nothing. Since 0.3 every sample then takes the answer of the network, which has learned such chains and how to leave a good recording alone.
      And where the plateaus are intact network and linear model make one estimate together (settle): the network knows how high the peak was, the model how the voice runs through it.
      Taken as it was, the answer of the network met the samples beside a gap with a step, hundreds of times a second.
    - Hybrid: the sparse solver begins at the autoregressive solution; both are then compared in the spectrum, and what
      they disagree on is taken out of their mean.

    Rounded peaks (tape, tubes, soft limiters) have no edge to find. There the curve itself is undone, sample by sample and
    without latency; see Curve. */
class DeClip final : public TimeModule
{
public:
    void prepare (double sampleRate, int maxBlock) override;
    void reset() noexcept override;
    int configure (const ParamSet& p, Quality q, int freeLookahead) noexcept override;
    void process (float* const* x, int channels, int n, const ModuleContext& context) noexcept override;
    void setNetworks (const NetworkSet& set) override { lane.setModels (set); }
    /** In Live the network has its own frames and costs 5.3 ms; without one that was made for them the autoregressive solution stays alone. */
    [[nodiscard]] bool hasNetwork (Quality q, bool music) const noexcept override { return lane.has (q, music); }

private:
    /** Finds the level at which one polarity is cut off: plateaus with sharp corners at the same height. */
    struct Level
    {
        float value = 0.0f;       // clipping level, linear; 0 = unknown
        int evidence = 0;         // samples seen on plateaus at this level
        float runStart = 0.0f, before = 0.0f, slope = 0.0f, inside = 0.0f, lowest = 0.0f, last = 0.0f, previous = 0.0f;
        int run = 0;
        int quiet = 0;            // plateaus at another level since the last agreement
        float reference = 0.0f;   // last value believed near the top of the signal
        float near = 0.0f, over = 0.0f; // samples from 0.3 dB below the reference, and those more than 0.05 dB above (slowly forgotten)
        /** The plateaus are intact: nothing is larger than they are. Whatever a filter does to them, some of their edges overshoot. */
        [[nodiscard]] bool passed() const noexcept { return over > 0.002f * near; }
        void push (float v, int shortest, int longest) noexcept;
        void close (float after, int shortest, int longest) noexcept;
    };
    /** The same for a recording that was filtered after it had been clipped: resampled, encoded, equalised. No two samples of a
        plateau are equal any more, but the density of the amplitudes still has a narrow bump at the old level, and the half waves
        that end there are flat. Both together never happened in 90 voices, clean, compressed and limited. */
    struct Blur
    {
        static constexpr int kBins = 640, kLobes = 256, kSteps = 28, kLongest = 1024;
        static constexpr float kPerDb = 8.0f; // bins per dB, from -68 dBFS up
        struct Lobe
        {
            float topDb = -200.0f;
            std::array<std::uint16_t, kSteps> above {}; // samples within k quarters of a dB below its top
        };
        std::array<float, kBins> density {};
        std::array<Lobe, kLobes> lobes {};
        std::array<float, kLongest> wave {};
        int length = 0, next = 0, fresh = 0, missing = 0, longest = 240;
        float peak = 0.0f, level = 0.0f; // linear; level 0 = none
        void push (float v) noexcept;
        void finish() noexcept;
        void judge (float forget, float decay) noexcept;
    };
    struct Channel
    {
        std::vector<float> in, out;    // written twice: always contiguous
        std::vector<float> sparse;     // ring: overlap-add of the sparse estimate (difference to the input)
        std::vector<float> fused;      // ring: overlap-add of what both reconstructions agree on
        std::vector<float> settled;    // written twice: the common estimate of network and model, behind it the first solution
        std::array<Level, 2> level;    // positive, negative
        std::array<Blur, 2> blur;
        std::array<float, 2> soft {};  // blurred level in use for each polarity, 0 = the exact one
        std::array<float, 2> hard {};  // exact level that has been seen often, 0 = none
        bool intact = false;           // the plateaus were never exceeded
        float recent = 0.0f;           // largest sample of the last second or so
        float free = 0.0f;             // how far every sample takes the answer of the network, not only those at the level
        std::int64_t done = 0;         // samples before this time are final
        // sparse solver, one frame at a time
        bool busy = false;
        int iteration = 0;
        std::int64_t frameStart = 0;
        std::vector<float> frame, target, uRe, uIm, aRe, aIm;
        std::vector<signed char> kind; // 0 reliable, +1 / -1 clipped
    };
    /** Undoes a saturation y = T tanh (x / T) of unknown height T. The loudest samples of a voice always spread in much the same
        way: between the level that one sample in 2000 exceeds and the level that one in 50 exceeds lie 5 to 8 dB. A
        saturation squeezes them together; T is the height at which its inverse gives them their usual distance back. */
    struct Curve
    {
        static constexpr int kBins = 400;
        static constexpr float kPerDb = 5.0f; // bins per dB, from +20 dBFS down
        std::array<float, kBins> histogram {};
        int count = 0;
        float spread = 0.0f;               // dB, as measured
        float height = 0.0f, inverse = 0.0f; // 1 / T: wanted, and in use
        void push (float v) noexcept;
        void solve (double forget, double least, double wantedDb) noexcept;
    };
    void straighten (float* const* x, int channels, int n, const ModuleContext& context) noexcept;

    /** Pointer to a stored sample; everything from there to the newest sample follows contiguously. */
    [[nodiscard]] float* at (std::vector<float>& line, std::int64_t time) const noexcept
    {
        return line.data() + ((clock - 1) % lineSize) + lineSize - (clock - 1 - time);
    }
    void store (std::vector<float>& line, std::int64_t time, float v) const noexcept
    {
        const auto i = (std::size_t) (time % lineSize);
        line[i] = line[i + (std::size_t) lineSize] = v;
    }
    [[nodiscard]] int clipped (const Channel& c, float x) const noexcept;
    void choose (const Channel& c, const float* x, int n) noexcept;
    void findBlurred (Channel& c, float forget, float decay) noexcept;
    void autoregressive (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept;
    /** Samples unknown[0 .. count) of line, times from `from` on, so that the model `ar` finds the whole as predictable as it can be, none below its limit. pulled: each of them is
        also drawn to aimed[k] with the weight pull[k], against that of a prediction error. */
    void solve (std::vector<float>& line, std::int64_t from, int span, int count, bool pulled) noexcept;
    void settle (Channel& c, std::int64_t from, std::int64_t until, std::int64_t known) noexcept;
    void smooth (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept;
    void beginFrame (Channel& c, std::int64_t start) noexcept;
    void iterate (Channel& c) noexcept;
    void finishFrame (Channel& c) noexcept;
    void fuse (Channel& c, std::int64_t end) noexcept;
    void analyse (Channel& c) noexcept;
    void refine (int channels, std::int64_t end, const ModuleContext& context) noexcept;
    void note (const ModuleContext& context, std::int64_t from, std::int64_t until, std::int64_t shift) noexcept;

    double fs = 48000.0;
    int lineSize = 0, reach = 256, hop = 128, latency = 0, solved = 0, method = 1, fill = 0, longestRun = 240;
    int frameSize = 2048, frameHop = 1024, iterations = 40, frameFill = 0;
    std::int64_t clock = 0;
    // settings of the current block
    bool automatic = true;
    float manual = 1.0f, margin = 0.02f;
    int order = 64, memory = 1024;
    ArModel ar;
    BandedSolver solver;
    std::vector<int> unknown;
    std::vector<signed char> sign, mark;
    static constexpr int kGrow = 24;
    int grow = 0;            // samples beside a blurred plateau that are rebuilt with it
    double blurMargin = 0.6; // dB below a blurred level from where on samples count as cut off
    std::vector<double> rhs, residual, truncated, aimed, pull;
    bool settling = false; // network and model answer together (not in sessions of earlier versions)
    std::vector<float> limit, frameWindow, wRe, wIm, wMag, wTime, zRe, zIm;
    std::array<RealFft, 3> fft; // one per look-ahead: configure() must not allocate
    int plan = 1;
    // Hybrid: the two reconstructions checked against each other
    RealFft fusionFft;
    int fusionSize = 2048, fusionHop = 512, fusionFill = 0;
    std::vector<float> fusionWindow, firstRe, firstIm, secondRe, secondIm, disagreement;
    NeuralLane lane;
    int laneFill = 0;
    float suspicion = 0.0f;     // how sure the network was in the last seconds that something had been cut or bent
    std::int64_t openUntil = 0; // from this time on the answers of the network say nothing new
    std::int64_t toInput = 0;   // from the clock of this module to the clock of the shared analysis
    std::array<Channel, kMaxChannels> channel;
    bool rounded = false;
    std::array<Curve, kMaxChannels> curve;
    double activity = 0.0;
    double overshoot = 0.0;
    int repairedSamples = 0, unjudged = 0;
    struct
    {
        std::int64_t start = -1, end = 0; // internal time of the event being collected
        float peak = 1.0f;
        int channels = 0;
    } event;
};

} // namespace zygote::repair
