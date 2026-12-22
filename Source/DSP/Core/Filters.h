#pragma once

#include "DSP/Core/MathUtils.h"

#include <array>

namespace zygote::repair
{
/** Topology-preserving-transform state-variable filter (Zavalishin, "The Art of VA Filter Design",
    2012): stable under modulation, exact bilinear frequency warping. One instance gives the
    low-pass, band-pass and high-pass outputs of the same 2nd-order section. */
class Svf
{
public:
    struct Out
    {
        double lp, bp, hp;
    };

    void setParameters (double hz, double q, double fs) noexcept
    {
        const double f = std::clamp (hz, 1.0, 0.49 * fs);
        setRaw (std::tan (kPi * f / fs), 1.0 / std::max (q, 1.0e-3));
    }
    /** Warped frequency tan (pi f / fs) and damping 1 / Q. */
    void setRaw (double warped, double damping) noexcept
    {
        g = warped;
        k = damping;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    Out process (double x) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = flushTiny (2.0 * v1 - ic1);
        ic2 = flushTiny (2.0 * v2 - ic2);
        return { v2, v1, x - k * v1 - v2 };
    }

    /** Second-order all-pass (|H| = 1): x - 2 k bp. */
    double allPass (double x) noexcept
    {
        const auto o = process (x);
        return x - 2.0 * k * o.bp;
    }

    /** Band-pass normalised to unity gain at the centre frequency. */
    double bandPassNormalised (double x) noexcept { return k * process (x).bp; }

    void reset() noexcept { ic1 = ic2 = 0.0; }
    [[nodiscard]] double damping() const noexcept { return k; }

private:
    double g = 0.0, k = kSqrt2, a1 = 0.0, a2 = 0.0, a3 = 0.0;
    double ic1 = 0.0, ic2 = 0.0;
};

/** RBJ biquad ("Audio EQ Cookbook") in transposed direct form II: shelves and peaking bells. */
class Biquad
{
public:
    void setLowShelf (double hz, double gainDb, double fs, double slope = 1.0) noexcept { design (Type::LowShelf, hz, gainDb, fs, slope); }
    void setHighShelf (double hz, double gainDb, double fs, double slope = 1.0) noexcept { design (Type::HighShelf, hz, gainDb, fs, slope); }
    void setPeak (double hz, double gainDb, double q, double fs) noexcept { design (Type::Peak, hz, gainDb, fs, q); }
    void setIdentity() noexcept
    {
        b0 = 1.0;
        b1 = b2 = a1 = a2 = 0.0;
    }

    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = flushTiny (b1 * x - a1 * y + z2);
        z2 = flushTiny (b2 * x - a2 * y);
        return y;
    }
    void reset() noexcept { z1 = z2 = 0.0; }

private:
    enum class Type
    {
        LowShelf,
        HighShelf,
        Peak
    };

    void design (Type t, double hz, double gainDb, double fs, double shape) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = kTwoPi * std::clamp (hz, 1.0, 0.49 * fs) / fs;
        const double cw = std::cos (w0), sw = std::sin (w0);
        double nb0 = 1, nb1 = 0, nb2 = 0, na0 = 1, na1 = 0, na2 = 0;
        if (t == Type::Peak)
        {
            const double alpha = sw / (2.0 * std::max (shape, 1.0e-3));
            nb0 = 1 + alpha * A;
            nb1 = -2 * cw;
            nb2 = 1 - alpha * A;
            na0 = 1 + alpha / A;
            na1 = -2 * cw;
            na2 = 1 - alpha / A;
        }
        else
        {
            const double alpha = sw / 2.0 * std::sqrt ((A + 1.0 / A) * (1.0 / std::max (shape, 1.0e-3) - 1.0) + 2.0);
            const double tsa = 2.0 * std::sqrt (A) * alpha;
            if (t == Type::LowShelf)
            {
                nb0 = A * ((A + 1) - (A - 1) * cw + tsa);
                nb1 = 2 * A * ((A - 1) - (A + 1) * cw);
                nb2 = A * ((A + 1) - (A - 1) * cw - tsa);
                na0 = (A + 1) + (A - 1) * cw + tsa;
                na1 = -2 * ((A - 1) + (A + 1) * cw);
                na2 = (A + 1) + (A - 1) * cw - tsa;
            }
            else
            {
                nb0 = A * ((A + 1) + (A - 1) * cw + tsa);
                nb1 = -2 * A * ((A - 1) + (A + 1) * cw);
                nb2 = A * ((A + 1) + (A - 1) * cw - tsa);
                na0 = (A + 1) - (A - 1) * cw + tsa;
                na1 = 2 * ((A - 1) - (A + 1) * cw);
                na2 = (A + 1) - (A - 1) * cw - tsa;
            }
        }
        b0 = nb0 / na0;
        b1 = nb1 / na0;
        b2 = nb2 / na0;
        a1 = na1 / na0;
        a2 = na2 / na0;
    }

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
};

/** First-order all-pass section y = -c x + x[n-1] + c y[n-1] (|H| = 1, coefficient c in (-1, 1)). */
class AllPass1
{
public:
    void setCoefficient (double c) noexcept { coef = std::clamp (c, -0.999, 0.999); }
    /** Coefficient that puts the 90-degree phase point at hz. */
    static double coefficientFor (double hz, double fs) noexcept
    {
        const double t = std::tan (kPi * std::clamp (hz, 1.0, 0.49 * fs) / fs);
        return (t - 1.0) / (t + 1.0);
    }
    double process (double x) noexcept
    {
        const double y = coef * x + xz - coef * yz;
        xz = x;
        yz = flushTiny (y);
        return y;
    }
    void reset() noexcept { xz = yz = 0.0; }

private:
    double coef = 0.0, xz = 0.0, yz = 0.0;
};

/** Linkwitz-Riley 4th-order split (two cascaded Butterworth sections per output). low + high is a
    2nd-order all-pass at the crossover frequency (Q = 1/sqrt 2): magnitude-flat recombination. */
class LinkwitzRiley4
{
public:
    void setFrequency (double hz, double fs) noexcept
    {
        for (auto* f : { &lp1, &lp2, &hp1, &hp2, &ap })
            f->setParameters (hz, kButterworthQ, fs);
    }
    void split (double x, double& low, double& high) noexcept
    {
        low = lp2.process (lp1.process (x).lp).lp;
        high = hp2.process (hp1.process (x).hp).hp;
    }
    /** The all-pass that low + high equals: used to phase-align bands that bypass this split. */
    double allPass (double x) noexcept { return ap.allPass (x); }
    void reset() noexcept
    {
        for (auto* f : { &lp1, &lp2, &hp1, &hp2, &ap })
            f->reset();
    }

private:
    Svf lp1, lp2, hp1, hp2, ap;
};

/** N-band (1-8) Linkwitz-Riley crossover tree with all-pass phase compensation: the bands sum to an
    all-pass of the input (flat magnitude). Split j separates band j from the rest at f_j (rising);
    band j is then passed through the all-passes of every later split, so all bands share one phase. */
class Crossover
{
public:
    static constexpr int kMaxBands = 8;

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }
    /** frequencies: numBands - 1 ascending crossover frequencies. */
    void setBands (int bands, const double* frequencies) noexcept
    {
        numBands = std::clamp (bands, 1, kMaxBands);
        for (int j = 0; j < numBands - 1; ++j)
        {
            if (frequencies[j] != freq[(std::size_t) j])
            {
                freq[(std::size_t) j] = frequencies[j];
                splits[(std::size_t) j].setFrequency (frequencies[j], fs);
                for (int b = 0; b < kMaxBands; ++b)
                    comp[(std::size_t) b][(std::size_t) j].setFrequency (frequencies[j], fs);
            }
        }
    }
    [[nodiscard]] int bands() const noexcept { return numBands; }

    /** Splits x into numBands outputs. */
    void process (double x, double* out) noexcept
    {
        double rest = x;
        for (int j = 0; j < numBands - 1; ++j)
        {
            double low, high;
            splits[(std::size_t) j].split (rest, low, high);
            out[j] = low;
            rest = high;
        }
        out[numBands - 1] = rest;
        for (int b = 0; b < numBands - 2; ++b)
            for (int j = b + 1; j < numBands - 1; ++j)
                out[b] = comp[(std::size_t) b][(std::size_t) j].allPass (out[b]);
    }

    void reset() noexcept
    {
        for (auto& s : splits)
            s.reset();
        for (auto& row : comp)
            for (auto& c : row)
                c.reset();
    }

private:
    double fs = 48000.0;
    int numBands = 1;
    std::array<double, kMaxBands - 1> freq {};
    std::array<LinkwitzRiley4, kMaxBands - 1> splits {};
    std::array<std::array<LinkwitzRiley4, kMaxBands - 1>, kMaxBands> comp {};
};

} // namespace zygote::repair
