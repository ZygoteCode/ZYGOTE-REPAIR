#pragma once

#include "DSP/Neural/Lows.h"
#include "DSP/Neural/PitchPicture.h"
#include "DSP/Modules/Module.h"
#include "DSP/Spectral/BandMap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace zygote::repair
{
/** Input of the networks, step for step the same as ML/zygote_ml/features.py (the parity test compares both). One step is
    256 samples at 48 kHz in every layout. Per band: level against the running loudness, height above the running floor,
    and how much keeps its phase from one window to the next. */
class NetworkFeatures
{
public:
    static constexpr int kBands = BandMap::kBands, kCount = 3 * kBands + 1, kMaxLag = 8, kLow = 128;

    void prepare (int maxBinsIn)
    {
        maxBins = maxBinsIn;
        const auto n = (std::size_t) maxBins;
        map.prepare (maxBins);
        for (auto* v : { &crossRe, &crossIm, &now, &before, &power, &work })
            v->assign (n, 0.0f);
        for (auto* v : { &pastRe, &pastIm })
            v->assign (n * kMaxLag, 0.0f);
        picture.prepare();
        lines.prepare();
    }

    /** today: for a network since version 0.2. What lies above 24 kHz none has ever heard; those of 0.1 get it, for sessions that have to sound as
        they did. */
    void configure (const SpectralLayout& l, bool today = false) noexcept
    {
        const bool changed = l.size != layout.size || l.hop != layout.hop;
        layout = l;
        spacing = std::max (1, (int) std::lround (0.0053333 / l.hopSeconds()));
        // 960 samples at 44.1 kHz stand for 1024 at 48 kHz (transformSize): bins 2 % closer together, steps 2 % longer. To the network that is
        // the same voice a third of a semitone higher, as long as its bands keep the bins they were trained with. Bands at the exact
        // frequencies would cut the partials of a low voice elsewhere.
        const bool stands = (l.size & (l.size - 1)) != 0;
        const double width = stands ? 46.875 * std::exp2 (std::round (std::log2 (l.binHz() / 46.875))) : l.binHz();
        const double rate = stands ? width * l.size : l.sampleRate;
        stepSeconds = spacing * (l.hop / rate);
        lag = std::clamp (l.size / (l.hop * spacing), 1, kMaxLag);
        map.configure (width, l.bins, today ? (int) std::lround (24000.0 / width) + 1 : 0);
        reference = (float) (l.size * 48000.0 / (1024.0 * rate)); // power per 46.9 Hz, whatever the window
        if (changed)
            reset();
    }

    void reset() noexcept
    {
        beginning.reset();
        begun = false;
        phase = 0;
        clear();
    }

    /** The recording has begun with the last frame. What was before it, the faint noise of a silent track, is forgotten here, and a network should forget it, too. */
    [[nodiscard]] bool begins() const noexcept { return begun; }

    /** Feeds one frame of the group transform; true when a step is complete and values() is new. A cut or a gate is no floor and
        nothing to learn from: there is no step while it lasts, and what was known before it is known after it. */
    bool push (const float* re, const float* im) noexcept
    {
        begun = false;
        if (++phase < spacing)
            return false;
        phase = 0;
        const int bins = layout.bins;
        if (careful && beginning.waiting())
        {
            for (int k = 0; k < bins; ++k)
                power[(std::size_t) k] = re[k] * re[k] + im[k] * im[k];
            std::array<float, (std::size_t) kBands> e {};
            map.gather (power.data(), e.data());
            begun = beginning.push (std::accumulate (e.begin(), e.end(), 0.0f) * reference / ((float) layout.size * (float) layout.size * (float) kBands));
            if (begun)
                clear();
        }
        const float norm = 1.0f / ((float) layout.size * (float) layout.size), a = std::exp (-(float) stepSeconds / 0.050f), b = 1.0f - a;
        float* pr = pastRe.data() + (std::ptrdiff_t) at * maxBins;
        float* pi = pastIm.data() + (std::ptrdiff_t) at * maxBins;
        for (int k = 0; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            const float x = re[k], y = im[k], u = pr[k], v = pi[k], p = (x * x + y * y) * norm;
            crossRe[i] = a * crossRe[i] + b * (x * u + y * v) * norm;
            crossIm[i] = a * crossIm[i] + b * (y * u - x * v) * norm;
            now[i] = a * now[i] + b * p;
            before[i] = a * before[i] + b * (u * u + v * v) * norm;
            power[i] = p;
            work[i] = (crossRe[i] * crossRe[i] + crossIm[i] * crossIm[i]) / (now[i] * before[i] + 1.0e-24f) * p;
            pr[k] = x;
            pi[k] = y;
        }
        at = (at + 1) % lag;
        const auto beforeRe = lastRe, beforeIm = lastIm;
        if (turns)
        {
            std::copy (re, re + kLow, lastRe.begin());
            std::copy (im, im + kLow, lastIm.begin());
        }

        std::array<float, (std::size_t) kBands> e {}, c {};
        map.gather (power.data(), e.data());
        map.gather (work.data(), c.data());
        float sum = 0.0f;
        std::array<float, (std::size_t) kBands> level {};
        for (int i = 0; i < kBands; ++i)
        {
            const auto n = (std::size_t) i;
            level[n] = std::log10 (e[n] * reference + 1.0e-12f);
            sum += e[n] * reference + 1.0e-12f;
        }
        const bool cut = *std::max_element (e.begin(), e.end()) * reference < 1.0e-14f; // below -107 dBFS
        // A gate, unless it lasts. Where a level cannot show what is left any more (-87 dBFS of white noise) it is one for as long as it lasts, since version 0.4.
        if (cut || (below (level) && (gone * stepSeconds < 3.0 || (careful && sum < 2.0e-12f * (float) kBands))))
        {
            // The window had been sliding into it for some steps: the floor from before them is the true one.
            if (gone++ == 0 && kept > 0)
            {
                const auto then = (std::size_t) ((kept - 1 - std::min (kept - 1, kEdge)) % (kEdge + 1));
                floor = snapshots[then];
                calm = lowSnapshots[then][0];
                lowFloor = lowSnapshots[then][1];
            }
            kept = 0;
            since = 0;
            return false;
        }
        gone = 0;
        if (pitch)
        {
            picture.push (re, im, bins);
            picture.compute (pitches.data());
        }
        const bool edge = steps > 0 && since < kEdge; // it still reaches into it
        since = std::min (since + 1, kEdge);

        // Loudness: a short average that falls by no more than 2.5 dB per second.
        const float s = std::exp (-(float) stepSeconds / 0.150f);
        average = s * average + (1.0f - s) * sum / (float) kBands;
        const float loud = std::log10 (average + 1.0e-12f);
        loudness = steps == 0 ? loud : std::max (loud, loudness - 0.25f * (float) stepSeconds);
        if (lows)
            lines.push (re, im, norm * reference, loudness);
        if (steps == 0)
            floor = level;
        const float drift = (float) stepSeconds * (0.15f + 1.5f * std::exp (-(float) (steps * stepSeconds) / 0.7f));
        for (int i = 0; i < kBands; ++i)
        {
            const auto n = (std::size_t) i;
            floor[n] = steps == 0 ? level[n] : (edge ? floor[n] : std::min (level[n], floor[n] + drift));
            values[n] = (level[n] - loudness) / 1.5f;
            values[n + kBands] = std::clamp ((level[n] - floor[n]) / 1.5f, 0.0f, 4.0f);
            values[n + 2 * kBands] = 2.0f * std::clamp (c[n] / (e[n] + 1.0e-16f), 0.0f, 1.0f) - 1.0f;
        }

        // The lowest bins divided by their running level (for the larger networks).
        for (int k = 0; k < kLow; ++k)
        {
            const auto i = (std::size_t) k;
            lowPower[i] = a * lowPower[i] + b * (re[k] * re[k] + im[k] * im[k]);
            const float g = root[i] = 1.0f / std::sqrt (lowPower[i] + 1.0e-6f);
            lowest[i] = re[k] * g;
            lowest[i + kLow] = im[k] * g;
            lowest[i + 2 * kLow] = (std::log10 (power[i] * reference + 1.0e-12f) - loudness) / 1.5f;
        }
        // Or what does not depend on when the recording began: how far a bin has turned since the step before beyond the quarter turns of its
        // centre (the exact frequency of a partial), and against the bin below it beyond half a turn (where in the frame the energy lies).
        if (turns)
            for (int k = 0; k < kLow; ++k)
            {
                const auto i = (std::size_t) k;
                const float p = lowPower[i] + 1.0e-6f, x = re[k], y = im[k];
                float a1 = x * beforeRe[i] + y * beforeIm[i], b1 = y * beforeRe[i] - x * beforeIm[i];
                for (int q = 0; q < k % 4; ++q) // times -i
                {
                    const float t = a1;
                    a1 = b1;
                    b1 = -t;
                }
                const float u = k > 0 ? re[k - 1] : 0.0f, v = k > 0 ? im[k - 1] : 0.0f, a2 = -(x * u + y * v), b2 = -(y * u - x * v);
                const float g1 = 1.0f / std::sqrt (std::sqrt (a1 * a1 + b1 * b1) * p + 1.0e-12f), g2 = 1.0f / std::sqrt (std::sqrt (a2 * a2 + b2 * b2) * p + 1.0e-12f);
                lowest[i] = a1 * g1;
                lowest[i + kLow] = b1 * g1;
                lowest[i + 3 * (std::size_t) kLow] = std::clamp (a2 * g2, -8.0f, 8.0f);
                lowest[i + 4 * (std::size_t) kLow] = std::clamp (b2 * g2, -8.0f, 8.0f);
                const float size = 1.0f / std::max (std::sqrt (x * x + y * y), 1.0e-9f);
                unitRe[i] = x * size;
                unitIm[i] = y * size;
            }
        // How far every one of them stands above its own floor: between two harmonics a band of the ear hears the voice, a single bin the
        // noise. Averages over 50 ms, counted from the first step on, then the tracker of the bands.
        if (heights)
        {
            if (! edge)
                unsettled *= a;
            const float whole = reference / (1.0f - unsettled);
            for (std::size_t i = 0; i < (std::size_t) kLow; ++i)
            {
                if (! edge)
                    calm[i] = a * calm[i] + b * power[i];
                const float l = std::log10 (calm[i] * whole + 1.0e-12f);
                lowFloor[i] = steps == 0 ? l : (edge ? lowFloor[i] : std::min (l, lowFloor[i] + drift));
                lowest[i + (std::size_t) (own() - 1) * (std::size_t) kLow] = std::clamp ((l - lowFloor[i]) / 1.5f, 0.0f, 4.0f);
            }
            lowSnapshots[(std::size_t) (kept % (kEdge + 1))] = { calm, lowFloor };
        }
        snapshots[(std::size_t) (kept % (kEdge + 1))] = floor;
        kept = kept < 1 << 20 ? kept + 1 : kEdge + 1 + (kept + 1) % (kEdge + 1);
        steps = std::min (steps + 1, 1 << 20);
        return true;
    }

    /** The last value tells the network whether its output belongs to the newest frame (0) or to the one two steps before (1). */
    void setAhead (bool yes) noexcept { values[(std::size_t) kCount - 1] = yes ? 1.0f : 0.0f; }
    [[nodiscard]] const float* get() const noexcept { return values.data(); }
    /** What is far too quiet to be a recording is no floor (since version 0.4). The dither of a silent track had been taken for the room of the take behind it: everything in that take then stood far above
        its floor, for the 40 s that a floor takes to rise, and wind and noise were taken for voices. */
    void setCareful (bool yes) noexcept { careful = yes; }
    /** The network hears the height of the lowest bins above their floors as well. Before reset(). */
    void setHeights (bool yes) noexcept { heights = yes; }
    /** It hears how far the lowest bins turn instead of their real and imaginary parts. Before reset(). */
    void setTurns (bool yes) noexcept { turns = yes; }
    /** The network hears a picture of the pitch as well. Before reset(). */
    void setPitch (bool yes) noexcept { pitch = yes; }
    /** The network hears the lines of the lows as well, as they were so many steps ago. Before reset(). */
    void setLows (bool yes, int late) noexcept
    {
        lows = yes;
        lines.setLate (late);
    }
    /** 64 values (Lows.h), null if nobody wants them. */
    [[nodiscard]] const float* linesOfLows() const noexcept { return lows ? lines.get() : nullptr; }
    /** 64 values (PitchPicture.h), null if nobody wants them. */
    [[nodiscard]] const float* pitchPicture() const noexcept { return pitch ? pitches.data() : nullptr; }
    /** Channels of the recording itself in low(). */
    [[nodiscard]] int own() const noexcept { return 3 + (turns ? 2 : 0) + (heights ? 1 : 0); }
    /** 128 values each: real part, imaginary part, level (with turns: the turn since the step before, the level, the turn against the bin
        below), with heights the height, and the two parts of every further signal. */
    [[nodiscard]] const float* low() const noexcept { return lowest.data(); }
    /** The same frame of another signal that belongs to the recording, against the levels of the recording. After push(). */
    void addFurther (int index, const float* re, const float* im) noexcept
    {
        float* o = lowest.data() + (own() + 2 * index) * kLow;
        for (int k = 0; k < kLow; ++k)
        {
            if (turns) // its phase, too, only means something against that of the recording
            {
                const auto i = (std::size_t) k;
                o[k] = std::clamp ((re[k] * unitRe[i] + im[k] * unitIm[i]) * root[i], -8.0f, 8.0f);
                o[k + kLow] = std::clamp ((im[k] * unitRe[i] - re[k] * unitIm[i]) * root[i], -8.0f, 8.0f);
                continue;
            }
            o[k] = std::clamp (re[k] * root[(std::size_t) k], -8.0f, 8.0f);
            o[k + kLow] = std::clamp (im[k] * root[(std::size_t) k], -8.0f, 8.0f);
        }
    }
    /** How loud two other signals are in the lowest bins (features.py, guide and taken). side: the side-chain, no part of the recording, which tells where the unwanted source sounds: against
        its own running loudness, since nobody knows how loud it comes in. taken: what a filter has taken out before, on the scale of the recording. Both as the power of 128 bins of the same
        transform. After push(). */
    void addGuides (const float* side, const float* taken) noexcept
    {
        const float norm = reference / ((float) layout.size * (float) layout.size);
        float sum = 0.0f;
        for (int k = 0; k < kLow; ++k)
            sum += side[k];
        const float s = std::exp (-(float) stepSeconds / 0.150f);
        guideAverage = s * guideAverage + (1.0f - s) * sum * norm / (float) kLow;
        const float loud = std::log10 (guideAverage + 1.0e-12f);
        guideLoudness = guided ? std::max (loud, guideLoudness - 0.25f * (float) stepSeconds) : loud;
        guided = true;
        const float top = std::max (guideLoudness, -8.0f); // of a side-chain that is silent nothing stands out
        float* o = lowest.data() + own() * kLow;
        for (int k = 0; k < kLow; ++k)
        {
            o[k] = std::clamp ((std::log10 (side[k] * norm + 1.0e-12f) - top) / 1.5f, -4.0f, 2.0f);
            o[k + kLow] = std::max ((std::log10 (taken[k] * norm + 1.0e-12f) - loudness) / 1.5f, -6.0f);
        }
    }
    [[nodiscard]] const BandMap& bands() const noexcept { return map; }

private:
    static constexpr int kEdge = 3; // steps whose window is partly silent, before and after a cut

    void clear() noexcept
    {
        for (auto* v : { &crossRe, &crossIm, &now, &before, &pastRe, &pastIm })
            std::fill (v->begin(), v->end(), 0.0f);
        std::fill (values.begin(), values.end() - 1, 0.0f);
        lowest.fill (0.0f);
        picture.reset();
        lines.reset();
        pitches.fill (0.0f);
        lowPower.fill (0.0f);
        root.fill (0.0f);
        calm.fill (0.0f);
        lowFloor.fill (0.0f);
        for (auto* v : { &lastRe, &lastIm, &unitRe, &unitIm })
            v->fill (0.0f);
        unsettled = 1.0f;
        steps = at = kept = gone = 0;
        since = kEdge;
        loudness = average = 0.0f;
        guideAverage = guideLoudness = 0.0f;
        guided = false;
    }

    /** 25 dB below the known floor, over all bands that carry sound. */
    [[nodiscard]] bool below (const std::array<float, (std::size_t) kBands>& level) const noexcept
    {
        float drop = 0.0f, count = 0.0f;
        if (steps > 0)
            for (std::size_t n = 0; n < level.size(); ++n)
                if (floor[n] > -11.0f)
                {
                    drop += floor[n] - level[n];
                    count += 1.0f;
                }
        return drop > 2.5f * count;
    }

    SpectralLayout layout;
    BandMap map;
    int maxBins = 0, spacing = 1, lag = 4, phase = 0, at = 0, steps = 0;
    int kept = 0, gone = 0, since = kEdge; // snapshots of the floor since the last cut; steps of the cut; steps after it
    double stepSeconds = 0.00533;
    float reference = 1.0f, loudness = 0.0f, average = 0.0f, guideAverage = 0.0f, guideLoudness = 0.0f;
    bool guided = false; // the guide has been heard once
    Beginning beginning { 2.0e-11f }; // power per bin of 46.9 Hz, mean of the bands: -74 dBFS of white noise
    bool begun = false;
    std::vector<float> crossRe, crossIm, now, before, power, work, pastRe, pastIm;
    std::array<float, (std::size_t) kBands> floor {};
    std::array<std::array<float, (std::size_t) kBands>, (std::size_t) (kEdge + 1)> snapshots {};
    std::array<float, (std::size_t) kCount> values {};
    std::array<float, (std::size_t) (9 * kLow)> lowest {};
    using Low = std::array<float, (std::size_t) kLow>;
    Low lowPower {}, root {}, calm {}, lowFloor {}, lastRe {}, lastIm {}, unitRe {}, unitIm {};
    std::array<std::array<Low, 2>, (std::size_t) (kEdge + 1)> lowSnapshots {};
    float unsettled = 1.0f;
    bool heights = false, turns = false, pitch = false, lows = false, careful = false;
    PitchPicture picture;
    LowsView lines;
    std::array<float, (std::size_t) PitchPicture::kValues> pitches {};
};
} // namespace zygote::repair
