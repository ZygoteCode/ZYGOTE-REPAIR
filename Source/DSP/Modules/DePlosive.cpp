#include "DSP/Modules/DePlosive.h"

#include "DSP/Core/Kernels.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
namespace
{
constexpr double kEdges[DePlosive::kBands] = { 0.4, 0.85, 1.7, 3.4 }; // of the focus frequency
constexpr double kUsual[DePlosive::kBands] = { -26.0, -10.0, -6.0, -5.0 }; // of an unknown voice, against its level
constexpr double kQ[2] = { 0.541, 1.307 };
} // namespace

void DePlosive::prepare (double sampleRate, int)
{
    fs = sampleRate;
    stepSize = std::max (16, (int) std::lround (32.0 * fs / 48000.0));
    lineSize = (int) std::ceil (0.045 * fs) + 8;
    for (auto& c : channel)
        c.line.assign ((std::size_t) (2 * lineSize), 0.0f);
    for (auto& t : taps)
        t.assign ((std::size_t) (2 * (int) std::ceil (0.015 * fs) + 1), 0.0f);
    reset();
}

void DePlosive::reset() noexcept
{
    for (auto& d : detector)
    {
        d = Detector {};
        d.focus.past.fill (-90.0f);
        for (auto& b : d.band)
            b.past.fill (-90.0f);
    }
    for (auto& c : channel)
    {
        std::fill (c.line.begin(), c.line.end(), 0.0f);
        for (auto& s : c.shelf)
            s.reset();
        c.gainDb.fill (0.0);
    }
    fill = pos = 0;
    designed = activity = 0.0;
}

int DePlosive::configure (const ParamSet& p, Quality, int) noexcept
{
    reset();
    lookahead = std::clamp ((int) std::lround (p.get (Param::PlosiveLookahead) * 0.001 * fs), 0, lineSize - 4);
    // Linear phase needs at least 6 ms on each side to separate the low bands.
    half = lookahead >= (int) (0.006 * fs) ? std::min (lookahead, (int) taps[0].size() / 2) : 0;
    return lookahead;
}

/** Linear-phase low-passes at the four edges (Hann-windowed sinc, unit gain at 0 Hz). Their differences are the bands. */
void DePlosive::design (double hz) noexcept
{
    designed = hz;
    for (int k = 0; k < kBands; ++k)
    {
        edge[(std::size_t) k] = kEdges[k] * hz;
        auto& t = taps[(std::size_t) k];
        double sum = 0.0;
        for (int i = 0; i <= 2 * half; ++i)
        {
            const double u = i - half, w = 0.5 + 0.5 * std::cos (kPi * u / (half + 1.0));
            const double s = std::abs (u) < 1.0e-9 ? 2.0 * edge[(std::size_t) k] / fs : std::sin (kTwoPi * edge[(std::size_t) k] * u / fs) / (kPi * u);
            t[(std::size_t) i] = (float) (s * w);
            sum += s * w;
        }
        for (int i = 0; i <= 2 * half; ++i)
            t[(std::size_t) i] = (float) (t[(std::size_t) i] / sum);
    }
}

/** One control step (0.7 ms) of the detection. */
void DePlosive::step (Detector& d, const ModuleContext& context, std::int64_t time, int index) noexcept
{
    const auto& p = *context.params;
    const double t = stepSize / fs;
    const double up = 1.0 - std::exp (-t / 0.0015), down = 1.0 - std::exp (-t / 0.012);
    const int size = (int) d.focus.past.size(), back = std::min ((int) std::lround (0.025 / t), size - 1), old = (d.pastPos + size - back) % size;
    const auto level = [&] (Range& r) {
        const double db = powerToDb (r.energy / stepSize + 1.0e-11);
        r.db += (db > r.db ? up : down) * (db - r.db);
        r.energy = 0.0;
        const double earlier = r.past[(std::size_t) old];
        r.past[(std::size_t) d.pastPos] = (float) r.db;
        return earlier;
    };
    (void) level (d.mid);
    const double earlier = level (d.focus);
    std::array<double, kBands> bandEarlier;
    for (int b = 0; b < kBands; ++b)
        bandEarlier[(std::size_t) b] = level (d.band[(std::size_t) b]);
    d.pastPos = (d.pastPos + 1) % size;

    const auto& v = context.voice->at (time);
    if (! d.known)
    {
        d.focus.usual = v.speechLevelDb - 4.0;
        d.focus.difference = -2.0;
        for (int b = 0; b < kBands; ++b)
        {
            d.band[(std::size_t) b].usual = v.speechLevelDb + kUsual[b];
            d.band[(std::size_t) b].difference = kUsual[b] + 6.0;
        }
    }
    // Usual levels of the voice, learned in voiced passages outside the events.
    if (d.event == 0 && v.voicing > 0.6f && v.active > 0.5f)
    {
        const double k = 1.0 - std::exp (-t / (d.known ? 1.5 : 0.25));
        const auto learn = [&] (Range& r) {
            r.usual += k * (r.db - r.usual);
            r.difference += k * (r.db - d.mid.db - r.difference);
        };
        learn (d.focus);
        for (auto& b : d.band)
            learn (b);
        d.known = d.known || std::abs (d.focus.usual - d.focus.db) < 3.0;
    }

    const double sensitivity = p.unit (Param::PlosiveSensitivity);
    const double margin = 16.0 - 16.0 * sensitivity + p.get (Param::PlosiveDetection);
    const double explained = std::max (d.focus.usual, d.mid.db + d.focus.difference);
    const double excess = d.focus.db - explained - margin;
    const double rise = d.focus.db - earlier;
    const int longest = std::max (4, (int) std::lround (p.get (Param::PlosiveDuration) * 0.001 / t));

    if (d.holdOff > 0)
        --d.holdOff;
    if ((d.event == 0 || d.ending) && d.holdOff == 0 && excess > 0.0 && rise > ZR_TUNED (plosiveRise, 7.0) && d.focus.db > -62.0)
    {
        if (d.event == 0)
            for (int b = 0; b < kBands; ++b)
                d.band[(std::size_t) b].before = bandEarlier[(std::size_t) b];
        d.event = 1;
        d.ending = false;
        d.strongest = d.focus.db;
    }
    for (auto& b : d.band)
        b.depth = 0.0;
    if (d.event == 0)
        return;

    ++d.event;
    d.strongest = std::max (d.strongest, d.focus.db);
    if (! d.ending && ((d.focus.db < explained + 0.35 * margin && d.event > 6) || d.event > longest))
    {
        DefectEvent e;
        e.type = DefectType::Plosive;
        e.length = (std::int32_t) (d.event * stepSize);
        e.start = time - e.length;
        e.severity = (float) clamp01 ((d.strongest - explained) / 24.0);
        e.confidence = (float) clamp01 (0.5 + 0.05 * (d.strongest - explained));
        e.lowHz = 20.0f;
        e.highHz = (float) p.get (Param::PlosiveFocus);
        e.channel = (std::uint8_t) (1 << index);
        e.repaired = true;
        context.events->add (e);
        if (d.event > longest)
        {
            d.holdOff = (int) std::lround (0.25 / t); // a long rise is not a burst
            d.event = 0;
            return;
        }
        d.ending = true;
    }

    // What the voice can have in each band now: its usual difference to the middle range, at most its usual level.
    const double rebuild = p.unit (Param::PlosiveRebuild), protect = p.unit (Param::PlosiveVoice), most = p.get (Param::PlosiveReduction);
    double deepest = 0.0;
    std::array<double, 2> blast {};
    for (int b = 0; b < 2; ++b)
    {
        auto& r = d.band[(std::size_t) b];
        const double voice = std::min (r.usual + ZR_TUNED (plUsual, 2.4), d.mid.db + r.difference + ZR_TUNED (plDiff, -0.3404)) - ZR_TUNED (plUnvoiced, 13.73) * (1.0 - protect * v.voicing);
        const double expected = std::max (r.before, voice), over = r.db - expected + 18.0 * (1.0 - rebuild) - (d.ending ? ZR_TUNED (plEnd, 11.09) : 0.0);
        r.depth = r.db > expected ? std::clamp (over, 0.0, most) : 0.0;
        blast[(std::size_t) b] = std::max (0.0, dbToPower (r.db) - dbToPower (expected));
        deepest = std::max (deepest, r.depth);
    }
    // The two upper bands carry the first formant, whose level follows the vowel. There the burst is known from below: it
    // is low-passed turbulence and loses 12 dB per octave above a corner that shows in the balance of the lower bands.
    const double tilt = std::clamp (powerToDb (blast[0] + 1.0e-20) - powerToDb (blast[1] + 1.0e-20), 0.0, 14.0);
    for (int b = 2; b < kBands; ++b)
    {
        auto& r = d.band[(std::size_t) b];
        const double fall = (b == 2 ? ZR_TUNED (plFall2, 0.0) + 0.65 * tilt : ZR_TUNED (plFall3, 6.502) + 0.8 * tilt);
        const double left = 1.0 - blast[1] * dbToPower (-fall) / dbToPower (r.db);
        r.depth = std::clamp (-powerToDb (std::max (left, 1.0e-6)), 0.0, most);
        deepest = std::max (deepest, r.depth);
    }
    // The tail of the burst rings on in the lowest bands while the voice has already begun.
    if (d.ending && (deepest <= 0.0 || d.event > (int) (ZR_TUNED (plTail, 1.695) * longest)))
    {
        d.event = 0;
        d.ending = false;
        d.holdOff = (int) std::lround (0.02 / t);
        for (auto& r : d.band)
            r.depth = 0.0;
    }
}

void DePlosive::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double focus = p.get (Param::PlosiveFocus);
    if (focus != designed)
    {
        design (focus);
        for (auto& d : detector)
        {
            const auto set = [&] (Range& r, double low, double high) {
                for (std::size_t i = 0; i < 2; ++i)
                {
                    r.high[i].setParameters (std::max (low, 5.0), kQ[i], fs);
                    r.low[i].setParameters (std::min (high, 0.45 * fs), kQ[i], fs);
                }
            };
            set (d.focus, 0.0, focus);
            set (d.mid, 700.0, 4000.0);
            for (int b = 0; b < kBands; ++b)
                set (d.band[(std::size_t) b], b == 0 ? 0.0 : edge[(std::size_t) b - 1], edge[(std::size_t) b]);
        }
    }
    const double attack = std::exp (-1.0 / (std::max (0.0002, p.get (Param::PlosiveAttack) * 0.001 / 2.3) * fs));
    const double release = std::exp (-1.0 / (p.get (Param::PlosiveRelease) * 0.001 / 2.3 * fs));
    const auto& fast = kernels();
    double deepest = 0.0;
    int busy = 0;

    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            auto& d = detector[(std::size_t) c];
            const double in = x[c][i];
            const auto feed = [in] (Range& r) {
                const double y = r.low[1].process (r.low[0].process (r.high[1].process (r.high[0].process (in).hp).hp).lp).lp;
                r.energy += y * y;
                return y;
            };
            const double low = d.focus.low[1].process (d.focus.low[0].process (in).lp).lp;
            d.focus.energy += low * low;
            (void) feed (d.mid);
            for (auto& b : d.band)
                (void) feed (b);
            if (context.detector[(std::size_t) c] != nullptr)
                context.detector[(std::size_t) c][i] = d.event > 0 ? (float) low : 0.0f;
        }
        if (++fill >= stepSize)
        {
            fill = 0;
            for (int c = 0; c < channels; ++c)
                step (detector[(std::size_t) c], context, context.inputTime + i, c);
            if (channels == 2 && context.linked)
                for (std::size_t b = 0; b < kBands; ++b)
                    detector[0].band[b].depth = detector[1].band[b].depth = std::max (detector[0].band[b].depth, detector[1].band[b].depth);
        }
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            ch.line[(std::size_t) pos] = ch.line[(std::size_t) (pos + lineSize)] = x[c][i];
            const float* newest = ch.line.data() + pos + lineSize;
            double most = 0.0;
            for (std::size_t b = 0; b < kBands; ++b)
            {
                const double goal = -detector[(std::size_t) c].band[b].depth;
                auto& g = ch.gainDb[b];
                if (goal == 0.0 && g == 0.0)
                    continue;
                g = goal + (goal < g ? attack : release) * (g - goal);
                if (goal == 0.0 && g > -0.01)
                    g = 0.0;
                most = std::max (most, -g);
            }
            float y = newest[-lookahead];
            if (most > 0.0)
            {
                ++busy;
                deepest = std::max (deepest, most);
                std::array<double, kBands + 1> g;
                for (std::size_t b = 0; b < kBands; ++b)
                    g[b] = dbToGain (ch.gainDb[b]);
                g[kBands] = 1.0;
                if (half > 0)
                {
                    // x - sum (1 - g) band = x - sum (g of the next band - g of this one) low-pass
                    for (std::size_t b = 0; b < kBands; ++b)
                        if (const double k = g[b + 1] - g[b]; k != 0.0)
                            y -= (float) k * fast.dot (newest - lookahead - half, taps[b].data(), 2 * half + 1);
                }
                else
                {
                    // A staircase of dynamic low shelves (state-variable form), minimum phase.
                    double v = y;
                    for (std::size_t b = 0; b < kBands; ++b)
                    {
                        const double A = std::sqrt (g[b] / g[b + 1]), w = std::tan (kPi * edge[b] / fs) / std::sqrt (A);
                        auto& s = ch.shelf[b];
                        s.setRaw (w, 1.0 / 0.707);
                        const auto o = s.process (v);
                        v += s.damping() * (A - 1.0) * o.bp + (A * A - 1.0) * o.lp;
                    }
                    y = (float) v;
                }
            }
            else if (half == 0)
                for (auto& s : ch.shelf)
                    s.reset();
            x[c][i] = y;
        }
        pos = pos + 1 == lineSize ? 0 : pos + 1;
    }
    activity = std::exp (-n / (0.5 * fs)) * activity + (1.0 - std::exp (-n / (0.5 * fs))) * ((double) busy / (n * channels));
    meter.reductionDb.store ((float) deepest, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

} // namespace zygote::repair
