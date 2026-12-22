#include "DSP/Modules/DePlosive.h"

#include "DSP/Core/Simd.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void DePlosive::prepare (double sampleRate, int)
{
    fs = sampleRate;
    stepSize = std::max (16, (int) std::lround (32.0 * fs / 48000.0));
    lineSize = (int) std::ceil (0.045 * fs) + 8;
    for (auto& c : channel)
        c.line.assign ((std::size_t) (2 * lineSize), 0.0f);
    taps.assign ((std::size_t) (2 * (int) std::ceil (0.015 * fs) + 1), 0.0f);
    reset();
}

void DePlosive::reset() noexcept
{
    for (auto& d : detector)
    {
        d = Detector {};
        d.past.fill (-90.0f);
    }
    for (auto& c : channel)
    {
        std::fill (c.line.begin(), c.line.end(), 0.0f);
        c.shelf1.reset();
        c.shelf2.reset();
        c.gainDb = 0.0;
    }
    fill = pos = 0;
    designed = activity = 0.0;
}

int DePlosive::configure (const ParamSet& p, Quality, int) noexcept
{
    reset();
    lookahead = std::clamp ((int) std::lround (p.get (Param::PlosiveLookahead) * 0.001 * fs), 0, lineSize - 4);
    // Linear phase needs at least 6 ms on each side to separate the low band.
    half = lookahead >= (int) (0.006 * fs) ? std::min (lookahead, (int) taps.size() / 2) : 0;
    return lookahead;
}

/** Linear-phase low-pass (Hann-windowed sinc, unit gain at 0 Hz). */
void DePlosive::design (double hz) noexcept
{
    designed = hz;
    double sum = 0.0;
    for (int i = 0; i <= 2 * half; ++i)
    {
        const double t = i - half, w = 0.5 + 0.5 * std::cos (kPi * t / (half + 1.0));
        const double s = std::abs (t) < 1.0e-9 ? 2.0 * hz / fs : std::sin (kTwoPi * hz * t / fs) / (kPi * t);
        taps[(std::size_t) i] = (float) (s * w);
        sum += s * w;
    }
    for (int i = 0; i <= 2 * half; ++i)
        taps[(std::size_t) i] = (float) (taps[(std::size_t) i] / sum);
}

/** One control step (0.7 ms) of the detection. */
void DePlosive::step (Detector& d, const ModuleContext& context, std::int64_t time, int index) noexcept
{
    const auto& p = *context.params;
    const double t = stepSize / fs;
    const auto smooth = [t] (double& state, double energy, double up, double down) {
        const double db = powerToDb (energy + 1.0e-11);
        state += (1.0 - std::exp (-t / (db > state ? up : down))) * (db - state);
    };
    smooth (d.lowDb, d.lowEnergy / stepSize, 0.0015, 0.012);
    smooth (d.midDb, d.midEnergy / stepSize, 0.0015, 0.012);
    d.lowEnergy = d.midEnergy = 0.0;

    const auto& v = context.voice->at (time);
    const int back = std::min ((int) std::lround (0.025 / t), (int) d.past.size() - 1);
    const double earlier = d.past[(std::size_t) ((d.pastPos + (int) d.past.size() - back) % (int) d.past.size())];
    d.past[(std::size_t) d.pastPos] = (float) d.lowDb;
    d.pastPos = (d.pastPos + 1) % (int) d.past.size();

    if (! d.known)
    {
        d.usualLow = v.speechLevelDb - 4.0;
        d.usualDifference = -2.0;
    }
    // Usual levels of the voice, learned in voiced passages outside the events.
    if (d.event == 0 && v.voicing > 0.6f && v.active > 0.5f)
    {
        const double k = 1.0 - std::exp (-t / (d.known ? 1.5 : 0.25));
        d.usualLow += k * (d.lowDb - d.usualLow);
        d.usualDifference += k * (d.lowDb - d.midDb - d.usualDifference);
        d.known = d.known || std::abs (d.usualLow - d.lowDb) < 3.0;
    }

    const double sensitivity = p.unit (Param::PlosiveSensitivity);
    const double margin = 16.0 - 16.0 * sensitivity + p.get (Param::PlosiveDetection);
    const double explained = std::max (d.usualLow, d.midDb + d.usualDifference);
    const double excess = d.lowDb - explained - margin;
    const double rise = d.lowDb - earlier;
    const int longest = std::max (4, (int) std::lround (p.get (Param::PlosiveDuration) * 0.001 / t));

    if (d.holdOff > 0)
        --d.holdOff;
    if (d.event == 0 && d.holdOff == 0 && excess > 0.0 && rise > ZR_TUNED (plosiveRise, 7.0) && d.lowDb > -62.0)
    {
        d.event = 1;
        d.before = earlier;
        d.strongest = d.lowDb;
    }
    d.depth = 0.0;
    if (d.event > 0)
    {
        ++d.event;
        d.strongest = std::max (d.strongest, d.lowDb);
        const bool over = d.lowDb < explained + 0.35 * margin && d.event > 6;
        if (over || d.event > longest)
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
            d.holdOff = d.event > longest ? (int) std::lround (0.25 / t) : (int) std::lround (0.02 / t);
            d.event = 0;
        }
        else
        {
            // Level to come back to: what was there before, or the voice when it speaks.
            const double rebuild = p.unit (Param::PlosiveRebuild), protect = p.unit (Param::PlosiveVoice);
            const double voice = explained - 24.0 * (1.0 - protect * v.voicing);
            const double goal = std::max (d.before, voice) - 18.0 * (1.0 - rebuild);
            d.depth = std::clamp (d.lowDb - goal, 0.0, p.get (Param::PlosiveReduction));
        }
    }
}

void DePlosive::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double focus = p.get (Param::PlosiveFocus);
    if (half > 0 && focus != designed)
        design (focus);
    for (int c = 0; c < channels; ++c)
    {
        auto& d = detector[(std::size_t) c];
        d.low1.setParameters (focus, 0.541, fs);
        d.low2.setParameters (focus, 1.307, fs);
        d.midHigh.setParameters (450.0, kButterworthQ, fs);
        d.midLow.setParameters (4000.0, kButterworthQ, fs);
    }
    const double attack = std::exp (-1.0 / (std::max (0.0002, p.get (Param::PlosiveAttack) * 0.001 / 2.3) * fs));
    const double release = std::exp (-1.0 / (p.get (Param::PlosiveRelease) * 0.001 / 2.3 * fs));
    double deepest = 0.0;
    int busy = 0;

    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            auto& d = detector[(std::size_t) c];
            const double in = x[c][i], low = d.low2.process (d.low1.process (in).lp).lp;
            const double mid = d.midLow.process (d.midHigh.process (in).hp).lp;
            d.lowEnergy += low * low;
            d.midEnergy += mid * mid;
            if (context.detector[(std::size_t) c] != nullptr)
                context.detector[(std::size_t) c][i] = d.event > 0 ? (float) low : 0.0f;
        }
        if (++fill >= stepSize)
        {
            fill = 0;
            for (int c = 0; c < channels; ++c)
                step (detector[(std::size_t) c], context, context.inputTime + i, c);
            if (channels == 2 && context.linked)
                detector[0].depth = detector[1].depth = std::max (detector[0].depth, detector[1].depth);
        }
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            ch.line[(std::size_t) pos] = ch.line[(std::size_t) (pos + lineSize)] = x[c][i];
            const float* newest = ch.line.data() + pos + lineSize;
            const double goal = -detector[(std::size_t) c].depth;
            const double a = goal < ch.gainDb ? attack : release;
            ch.gainDb = goal + a * (ch.gainDb - goal);
            if (goal == 0.0 && ch.gainDb > -0.01)
                ch.gainDb = 0.0;
            float y = newest[-lookahead];
            if (ch.gainDb < 0.0)
            {
                ++busy;
                deepest = std::max (deepest, -ch.gainDb);
                const double g = dbToGain (ch.gainDb);
                if (half > 0)
                    y -= (float) (1.0 - g) * dot (newest - lookahead - half, taps.data(), 2 * half + 1);
                else
                {
                    // Two dynamic low shelves (state-variable form), minimum phase.
                    const double A = std::pow (g, 0.25), w = std::tan (kPi * focus / fs) / std::sqrt (A);
                    double v = y;
                    for (auto* s : { &ch.shelf1, &ch.shelf2 })
                    {
                        s->setRaw (w, 1.0 / 0.707);
                        const auto o = s->process (v);
                        v += s->damping() * (A - 1.0) * o.bp + (A * A - 1.0) * o.lp;
                    }
                    y = (float) v;
                }
            }
            else if (half == 0)
            {
                ch.shelf1.reset();
                ch.shelf2.reset();
            }
            x[c][i] = y;
        }
        pos = pos + 1 == lineSize ? 0 : pos + 1;
    }
    activity = std::exp (-n / (0.5 * fs)) * activity + (1.0 - std::exp (-n / (0.5 * fs))) * ((double) busy / (n * channels));
    meter.reductionDb.store ((float) deepest, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

} // namespace zygote::repair
