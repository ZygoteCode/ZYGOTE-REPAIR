#pragma once

#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Filtering/Svf.h"

namespace zygote::dsp
{
/** ZSSE method A (adaptive spectral separation, IIR, zero latency): a dynamic band cut
        y = x - (1 - g) * BP_norm(x; fc, Q)
    BP_norm has unity gain and zero phase at fc, so the cut depth at fc is exactly g, and with
    g = 1 the output is bit-identical to the input (exact complementary identity of the TPT SVF).
    The centre follows the sibilant peak of the event at the control rate (the TPT structure is
    modulation-safe). Returns y; band() is the band component (for monitoring). */
class DynamicBandCut
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        setBand (6000.0, 1.0);
        reset();
    }

    void reset() noexcept
    {
        svf.reset();
        lastBand = 0.0;
    }

    void setBand (double centreHz, double q) noexcept
    {
        centre = std::clamp (centreHz, 200.0, 0.45 * fs);
        quality = std::clamp (q, 0.2, 12.0);
        svf.setParameters (centre, quality, fs);
    }

    double process (double x, double gain) noexcept
    {
        lastBand = svf.process (x).bpNormalised;
        return x - (1.0 - gain) * lastBand;
    }

    [[nodiscard]] double band() const noexcept { return lastBand; }
    [[nodiscard]] double centreHz() const noexcept { return centre; }
    [[nodiscard]] double q() const noexcept { return quality; }

private:
    double fs = 48000.0, centre = 6000.0, quality = 1.0;
    Svf svf;
    double lastBand = 0.0;
};

/** Split-band attenuation as a dynamic high shelf (TPT SVF shelf, Q = 1/sqrt(2)): unity below the
    split frequency, gain g above it, monotonic in between, so it never boosts. With g = 1 the
    output equals the input exactly. (The first version subtracted a 4th-order high-pass,
    y = x - (1 - g) HP4(x); the high-pass is 180 degrees out of phase at its cutoff, so the
    subtraction boosted the split region: +2.6 dB at the split for a -6 dB request. Found while
    documenting the code.) Coefficients are recomputed when the gain moves by more than 0.01 dB. */
class DynamicSplit
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        cutoff = 4000.0;
        currentDb = 0.0;
        shelf.setParameters (cutoff, 0.70710678, 0.0, fs);
        reset();
    }

    void reset() noexcept
    {
        shelf.reset();
        lastHigh = 0.0;
    }

    void setFrequency (double hz) noexcept
    {
        const double f = std::clamp (hz, 500.0, 0.45 * fs);
        if (std::abs (f - cutoff) > 0.002 * cutoff)
        {
            cutoff = f;
            shelf.setParameters (cutoff, 0.70710678, currentDb, fs);
        }
    }

    double process (double x, double gain) noexcept
    {
        const double db = gain >= 1.0 ? 0.0 : 20.0 * std::log10 (std::max (gain, 1.0e-6));
        if (std::abs (db - currentDb) > 0.01 || (db == 0.0 && currentDb != 0.0))
        {
            currentDb = db;
            shelf.setParameters (cutoff, 0.70710678, currentDb, fs);
        }
        const double y = shelf.process (x);
        lastHigh = x - y;
        return y;
    }

    /** Removed component of the last sample (x - y). */
    [[nodiscard]] double high() const noexcept { return lastHigh; }
    [[nodiscard]] double frequency() const noexcept { return cutoff; }

private:
    double fs = 48000.0, cutoff = 4000.0, currentDb = 0.0;
    HighShelf shelf;
    double lastHigh = 0.0;
};

} // namespace zygote::dsp
