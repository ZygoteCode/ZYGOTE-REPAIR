#pragma once

#include "DSP/Modules/Module.h"

#include <array>
#include <vector>

namespace zygote::repair
{
/** Prediction of short-time spectra from past frames by weighted recursive least squares
    (docs/mathematics/dsp_formulation.md, section 8). Used to cancel a source known from a side-chain and to cancel the
    part of a reverberant signal that follows from its own past.

    Every bin has its own filter over up to 24 past frames of one or two inputs. The normal equations are averaged with an
    exponential memory; the caller weights every frame with the inverse power of the signal it wants to keep, so the
    moments in which that signal is weak decide. An F test pooled over neighbouring bins tells a real path from chance and
    scales the prediction. prepare() allocates, nothing else does. */
class FramePredictor
{
public:
    static constexpr int kMaxUnknowns = 24, kGroups = 4, kMaxInputs = 2;

    struct Settings
    {
        int spacing = 1;                    // frames between two taps
        int delay = 0;                      // first tap, in taps
        int dense = 24;                     // taps at that distance; later ones lie twice as far apart
        double memory = 10.0;               // seconds
        double loading = 3.0e-5;            // constraint relative to the mean input power ...
        double growth = 0.08;               // ... and its growth per tap, decades
        double chance = 0.6;                // how much explained variance is put down to chance
        double patience = 0.0;              // nobody trusts a filter of n unknowns before n (1 + this) independent frames: with fewer it explains everything, whatever it hears; 0 = as until version 0.3
        std::array<double, (std::size_t) kGroups> edges { 3000.0, 8000.0, 20000.0, 1.0e9 }; // upper frequencies, Hz
        std::array<int, (std::size_t) kGroups> unknowns { 24, 14, 8, 2 };                   // filter length below them
    };

    void prepare (int maxBins, int maxFrames);
    void configure (const SpectralLayout& layout, const Settings& settings) noexcept;
    void reset() noexcept;
    /** Forgets what was learned, not the last frames. */
    void forget() noexcept { clearStatistics(); }
    /** One or two inputs; a change clears the statistics. The unknowns are shared between them. */
    void setInputs (int count) noexcept;
    [[nodiscard]] int inputs() const noexcept { return sources; }

    /** Where the caller writes the current frame of an input. */
    [[nodiscard]] float* inputRe (int input) noexcept { return row (historyRe, input, historyAt); }
    [[nodiscard]] float* inputIm (int input) noexcept { return row (historyIm, input, historyAt); }
    /** Prediction of one output for the current frame. */
    void predict (int output, float* re, float* im) const noexcept;
    /** True when the current frame is one that update() uses (every `spacing` frames). */
    [[nodiscard]] bool updates() const noexcept { return phase == 0; }
    /** Adapts to the current frame of the outputs; weight: per bin, 1 / power of the wanted signal. absent: outputs of which this frame says nothing (they were cut, or a gate has closed). The outputs
        share what is known about the inputs, which goes on; so such an output is told what its filter expects, and the filter stays as it is. */
    void update (const float* const* re, const float* const* im, int outputs, const float* weight, float scale, const std::array<bool, kMaxChannels>& absent = {}) noexcept;
    /** Ends the frame. */
    void advance() noexcept;

    [[nodiscard]] const float* trust (int output) const noexcept { return state[(std::size_t) output].trust.data(); }

private:
    static constexpr int kTriangle = kMaxUnknowns * (kMaxUnknowns + 1) / 2;
    struct Group
    {
        int first = 0, last = 0, unknowns = 0;
    };
    struct Output
    {
        std::vector<float> filterRe, filterIm; // [bin][unknown]
        std::vector<float> crossRe, crossIm;   // weighted correlation of the inputs with this output
        std::vector<float> total;              // weighted power of this output
        std::vector<float> evidence;           // F statistic: 1 when only chance explains it
        std::vector<float> share;              // of its power that the filter explains
        std::vector<float> trust;              // 0..1, from the evidence of the neighbourhood
    };
    /** Delay of a tap in units of the spacing. */
    [[nodiscard]] int position (int tap) const noexcept { return settings.delay + tap + std::max (0, tap - settings.dense); }
    [[nodiscard]] float* row (std::array<std::vector<float>, kMaxInputs>& h, int input, int frame) noexcept
    {
        return h[(std::size_t) input].data() + (std::ptrdiff_t) frame * maxBins;
    }
    void gatherRows (const float** re, const float** im, int unknowns) const noexcept;
    void solve (int bin, int unknowns, int outputs) noexcept;
    void judge (Output& o) noexcept;
    void clearStatistics() noexcept;

    SpectralLayout layout;
    Settings settings;
    int maxBins = 0, maxFrames = 1, bins = 0, span = 1, sources = 1;
    int historyAt = 0, phase = 0, solveAt = 0;
    double count = 0.0;
    std::array<Group, (std::size_t) kGroups> groups {};
    std::array<std::vector<float>, kMaxInputs> historyRe, historyIm;
    std::vector<float> covarianceRe, covarianceIm; // [bin][lower triangle]
    std::array<float, (std::size_t) kMaxUnknowns> loading {};
    std::array<Output, kMaxChannels> state;
    std::vector<float> prefix;
};

} // namespace zygote::repair
