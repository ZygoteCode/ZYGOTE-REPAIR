#pragma once

#include "DSP/Core/Ar.h"
#include "DSP/Core/BandedSolver.h"
#include "DSP/Core/Fft.h"
#include "DSP/Modules/Module.h"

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

private:
    /** Finds the level at which one polarity is cut off: plateaus with sharp corners at the same height. */
    struct Level
    {
        float value = 0.0f;       // clipping level, linear; 0 = unknown
        int evidence = 0;         // samples seen on plateaus at this level
        float runStart = 0.0f, before = 0.0f, slope = 0.0f, inside = 0.0f, lowest = 0.0f, last = 0.0f, previous = 0.0f;
        int run = 0;
        int quiet = 0;            // plateaus at another level since the last agreement
        void push (float v, int shortest, int longest) noexcept;
        void close (float after, int shortest, int longest) noexcept;
    };
    struct Channel
    {
        std::vector<float> in, out;    // written twice: always contiguous
        std::vector<float> sparse;     // ring: overlap-add of the sparse estimate (difference to the input)
        std::vector<float> fused;      // ring: overlap-add of what both reconstructions agree on
        std::array<Level, 2> level;    // positive, negative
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
    void autoregressive (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept;
    void smooth (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept;
    void beginFrame (Channel& c, std::int64_t start) noexcept;
    void iterate (Channel& c) noexcept;
    void finishFrame (Channel& c) noexcept;
    void fuse (Channel& c, std::int64_t end) noexcept;
    void analyse (Channel& c) noexcept;
    void note (const ModuleContext& context, std::int64_t from, std::int64_t until, std::int64_t toInput) noexcept;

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
    std::vector<signed char> sign;
    std::vector<double> rhs, residual, truncated;
    std::vector<float> limit, frameWindow, wRe, wIm, wMag, wTime, zRe, zIm;
    std::array<RealFft, 3> fft; // one per look-ahead: configure() must not allocate
    int plan = 1;
    // Hybrid: the two reconstructions checked against each other
    RealFft fusionFft;
    int fusionSize = 2048, fusionHop = 512, fusionFill = 0;
    std::vector<float> fusionWindow, firstRe, firstIm, secondRe, secondIm, disagreement;
    std::array<Channel, kMaxChannels> channel;
    bool rounded = false;
    std::array<Curve, kMaxChannels> curve;
    double activity = 0.0;
    double overshoot = 0.0;
    int repairedSamples = 0;
    struct
    {
        std::int64_t start = -1, end = 0; // internal time of the event being collected
        float peak = 1.0f;
        int channels = 0;
    } event;
};

} // namespace zygote::repair
