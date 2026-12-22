#pragma once

#include "DSP/Zyda/Core/Fft.h"
#include "DSP/Zyda/Core/MathUtils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace zygote::dsp
{
/** ZWSE - Whistle Suppression Engine ("De-Whistle", docs/architecture/whistle_suppressor.md).

    Nearly half of the long sibilants of real voices carry a narrow resonance that sticks out by
    about 11 dB: the whistle. A de-esser that lowers the whole band leaves it sticking out as much
    as before. This class finds up to two such peaks inside a sibilant and follows them; the lane
    puts a narrow cut on each one, only while the sibilant lasts.

    Every hop of a short Hann frame (N = 512 at 44.1 / 48 kHz, hop N/4) the power spectrum is
    averaged over about 10 ms of the current sibilant; the prominence of a bin is its level above the
    mean level (dB) of the bins within a third of an octave on each side, leaving out +-160 Hz.
    A local maximum between 2.5 and 12 kHz is a whistle when its prominence exceeds

        8.5 dB + 4 dB e^(-age / 20 ms)        (single frames of plain noise reach 8 dB by chance)

    and 2.5 dB less where a cut is already working (hysteresis). The cut is as deep as the
    prominence, less 1 dB, at most 15 dB, scaled by the amount and by how unvoiced the sound is:
    in a voiced /z/ the narrow peaks may be harmonics of the voice.

    push() costs one store; analyse() one FFT, only when a frame is due during a sibilant. No
    allocation after prepare(). */
class WhistleTracker
{
public:
    static constexpr int kNotches = 2;
    static constexpr double kNotchQ = 12.0;

    struct Notch
    {
        double hz = 6000.0;
        double depthDb = 0.0;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        int scale = 1;
        while (fs / (48000.0 * scale) > 1.5 && scale < 8)
            scale *= 2; // the frame stays about 10.7 ms at every sample rate
        fft.prepare (512 * scale);
        n = fft.size();
        hop = n / 4;
        const int bins = n / 2 + 1;
        const double width = fs / n;
        window.resize ((std::size_t) n);
        for (int i = 0; i < n; ++i)
            window[(std::size_t) i] = 0.5 * (1.0 - std::cos (2.0 * kPi * i / n));
        ring.assign ((std::size_t) n, 0.0);
        frame.assign ((std::size_t) n, {});
        average.assign ((std::size_t) bins, 0.0);
        levelDb.assign ((std::size_t) bins, 0.0);
        prefix.assign ((std::size_t) bins + 1, 0.0);
        prominence.assign ((std::size_t) bins, 0.0);
        from.assign ((std::size_t) bins, 0);
        to.assign ((std::size_t) bins, 0);
        firstHigh = std::min (bins - 1, (int) std::ceil (2000.0 / width));
        first = std::max (2, (int) std::ceil (2500.0 / width));
        last = std::min (bins - 3, (int) std::floor (std::min (12000.0, 0.42 * fs) / width));
        guard = std::max (2, (int) std::lround (160.0 / width));
        const double third = std::pow (2.0, 1.0 / 3.0);
        for (int k = first; k <= last; ++k)
        {
            from[(std::size_t) k] = std::max (1, (int) std::ceil (k / third));
            to[(std::size_t) k] = std::min (bins - 1, (int) std::floor (k * third));
        }
        aAverage = std::exp (-(double) hop / (0.010 * fs));
        reset();
    }

    void reset() noexcept
    {
        std::fill (ring.begin(), ring.end(), 0.0);
        write = sinceFrame = 0;
        averaging = false;
        loss = 0.0;
        notches.fill ({});
    }

    /** Stores one sample of the audio to be cleaned. */
    void push (double x) noexcept
    {
        ring[(std::size_t) write] = x;
        write = write + 1 == n ? 0 : write + 1;
        ++sinceFrame;
    }

    [[nodiscard]] bool due() const noexcept { return sinceFrame >= hop; }

    /** Call when due(). candidate: the sound now looks like a sibilant; active: it is a confirmed
        event of age ageMs; strength: amount times unvoiced-ness, 0..1. */
    void analyse (bool candidate, bool active, double ageMs, double strength) noexcept
    {
        sinceFrame = 0;
        if (! candidate)
        {
            averaging = false;
            for (auto& w : notches)
                w.depthDb = 0.0;
            return;
        }
        updateSpectrum();

        const double limit = 8.5 + 4.0 * std::exp (-std::max (0.0, ageMs) / 20.0);
        std::array<Notch, kNotches> found {};
        int count = 0;
        while (active && count < kNotches)
        {
            int best = -1;
            for (int k = first; k <= last; ++k)
            {
                const double p = prominence[(std::size_t) k];
                if (p <= prominence[(std::size_t) k - 1] || p < prominence[(std::size_t) k + 1])
                    continue;
                if (p <= limit - (working (k) ? 2.5 : 0.0) || (best >= 0 && p <= prominence[(std::size_t) best]))
                    continue;
                if (count > 0 && std::abs (std::log2 (k * fs / n / found[0].hz)) < 0.15)
                    continue; // the skirt of the first one
                best = k;
            }
            if (best < 0)
                break;
            const double a = prominence[(std::size_t) best - 1], b = prominence[(std::size_t) best], d = prominence[(std::size_t) best + 1];
            const double curve = a - 2.0 * b + d;
            const double shift = curve < -1.0e-9 ? std::clamp (0.5 * (a - d) / curve, -0.5, 0.5) : 0.0;
            found[(std::size_t) count++] = { (best + shift) * fs / n, std::clamp (b - 1.0, 0.0, 15.0) * clamp01 (strength) };
        }
        assign (found, count);
        updateLoss();
    }

    /** Wanted centre and depth of each cut (the lane smooths them). */
    [[nodiscard]] const std::array<Notch, kNotches>& targets() const noexcept { return notches; }
    [[nodiscard]] double totalDepthDb() const noexcept
    {
        double sum = 0.0;
        for (const auto& w : notches)
            sum += w.depthDb;
        return sum;
    }
    /** What the cuts take away from the sound above 2 kHz (dB, >= 0); holds after the sound. A whistle
        carries much of the energy of its sibilant: the S Leveler, which measures before the cuts,
        allows for it. */
    [[nodiscard]] double lossDb() const noexcept { return loss; }

private:
    void updateSpectrum() noexcept
    {
        for (int i = 0; i < n; ++i)
            frame[(std::size_t) i] = { ring[(std::size_t) ((write + i) % n)] * window[(std::size_t) i], 0.0 };
        fft.forward (frame.data());
        const int bins = n / 2 + 1;
        prefix[0] = 0.0;
        for (int k = 0; k < bins; ++k)
        {
            const double p = std::norm (frame[(std::size_t) k]);
            auto& avg = average[(std::size_t) k];
            avg = averaging ? p + aAverage * (avg - p) : p;
            levelDb[(std::size_t) k] = powerToDb (avg + 1.0e-20);
            prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + levelDb[(std::size_t) k];
        }
        averaging = true;
        const auto sum = [this] (int a, int b) { return b >= a ? prefix[(std::size_t) b + 1] - prefix[(std::size_t) a] : 0.0; };
        for (int k = first; k <= last; ++k)
        {
            const int lo = from[(std::size_t) k], hi = to[(std::size_t) k];
            const int innerLo = std::max (lo, k - guard), innerHi = std::min (hi, k + guard);
            const int count = (hi - lo + 1) - (innerHi - innerLo + 1);
            const double around = count > 0 ? (sum (lo, hi) - sum (innerLo, innerHi)) / count : levelDb[(std::size_t) k];
            prominence[(std::size_t) k] = levelDb[(std::size_t) k] - around;
        }
        prominence[(std::size_t) first - 1] = prominence[(std::size_t) last + 1] = 0.0;
    }

    void updateLoss() noexcept
    {
        loss = 0.0;
        if (totalDepthDb() <= 0.0)
            return;
        double total = 1.0e-20, kept = 1.0e-20;
        std::array<double, kNotches> floor {};
        for (std::size_t j = 0; j < floor.size(); ++j)
            floor[j] = std::pow (10.0, -0.1 * notches[j].depthDb);
        for (int k = firstHigh; k <= n / 2; ++k)
        {
            double g = 1.0;
            for (std::size_t j = 0; j < floor.size(); ++j)
            {
                const double r = k * fs / n / notches[j].hz, x = kNotchQ * (r - 1.0 / r);
                g *= (floor[j] + x * x) / (1.0 + x * x); // |H|^2 of DynamicBandCut
            }
            total += average[(std::size_t) k];
            kept += average[(std::size_t) k] * g;
        }
        loss = powerToDb (total / kept);
    }

    /** A cut is already open near bin k. */
    [[nodiscard]] bool working (int k) const noexcept
    {
        for (const auto& w : notches)
            if (w.depthDb > 0.5 && std::abs (std::log2 (k * fs / n / w.hz)) < 0.1)
                return true;
        return false;
    }

    /** Gives each found peak to the cut that is already closest to it, so that cuts do not jump. */
    void assign (const std::array<Notch, kNotches>& found, int count) noexcept
    {
        std::array<bool, kNotches> taken {};
        std::array<Notch, kNotches> next = notches;
        for (auto& w : next)
            w.depthDb = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const auto& peak = found[(std::size_t) i];
            int slot = -1;
            double nearest = 0.2;
            for (int j = 0; j < kNotches; ++j)
            {
                const auto& w = notches[(std::size_t) j];
                const double distance = std::abs (std::log2 (peak.hz / w.hz));
                if (! taken[(std::size_t) j] && w.depthDb > 0.0 && distance < nearest)
                {
                    nearest = distance;
                    slot = j;
                }
            }
            for (int j = 0; j < kNotches && slot < 0; ++j)
                if (! taken[(std::size_t) j] && notches[(std::size_t) j].depthDb <= 0.0)
                    slot = j; // a cut that was closed
            if (slot < 0)
                continue; // both cuts are busy elsewhere: this one waits for the next frame
            taken[(std::size_t) slot] = true;
            next[(std::size_t) slot] = peak;
        }
        notches = next;
    }

    double fs = 48000.0;
    Fft fft;
    int n = 512, hop = 128, firstHigh = 22, first = 27, last = 128, guard = 2;
    int write = 0, sinceFrame = 0;
    bool averaging = false;
    double aAverage = 0.0, loss = 0.0;
    std::vector<double> window, ring, average, levelDb, prefix, prominence;
    std::vector<int> from, to;
    std::vector<std::complex<double>> frame;
    std::array<Notch, kNotches> notches {};
};

} // namespace zygote::dsp
