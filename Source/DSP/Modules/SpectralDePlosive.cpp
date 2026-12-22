#include "DSP/Modules/SpectralDePlosive.h"

#include "DSP/Core/MathUtils.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void SpectralDePlosive::prepare (double, int maxBins)
{
    stage.prepare (maxBins);
    reset();
}

void SpectralDePlosive::configure (const ParamSet&, const SpectralLayout& l) noexcept
{
    stage.configure (l);
    layout = l;
    reset();
}

void SpectralDePlosive::reset() noexcept
{
    stage.reset();
    removed.fill (-120.0f);
    at = event = holdOff = 0;
    share = 0.0f;
    strongest = -120.0f;
}

void SpectralDePlosive::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const bool detector = frame.wantDetector;
    frame.wantDetector = false;
    stage.process (frame, (float) dbToGain (-p.get (Param::PlosiveReduction)));

    // What the network took out below four times the focus frequency, and what is left there.
    const int top = std::min (layout.bins, layout.bin (4.0 * p.get (Param::PlosiveFocus)) + 2);
    const double norm = 8.0 / (3.0 * (double) layout.size * layout.size) * 2.0;
    double gone = 1.0e-12, kept = 1.0e-12;
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
        for (int k = 1; k < top; ++k)
        {
            const float dr = xr[k] - frame.re[(std::size_t) c][k], di = xi[k] - frame.im[(std::size_t) c][k];
            gone += (dr * dr + di * di) * norm;
            kept += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * norm;
        }
    }
    const float now = (float) powerToDb (gone);
    const double step = layout.hopSeconds();
    // Quietest value of the 25 to 70 ms before: a burst has risen since then.
    float before = 1.0e9f;
    for (int j = (int) (0.025 / step); j <= std::min (kPast - 1, (int) (0.070 / step)); ++j)
        before = std::min (before, removed[(std::size_t) ((at + kPast - j) % kPast)]);
    removed[(std::size_t) at] = now;
    at = (at + 1) % kPast;

    const auto& voice = frame.context->voice->at (frame.time);
    const double margin = 6.0 - 12.0 * (p.unit (Param::PlosiveSensitivity) - 0.5) + p.get (Param::PlosiveDetection);
    const int longest = std::max (3, (int) std::lround (2.0 * p.get (Param::PlosiveDuration) * 0.001 / step));
    holdOff = std::max (0, holdOff - 1);
    if (event == 0 && holdOff == 0 && now - before > margin + 2.0 && now > voice.speechLevelDb - 24.0 && now > -62.0f)
    {
        event = 1;
        strongest = now;
        since = frame.time;
    }
    float goal = 0.0f;
    if (event > 0)
    {
        ++event;
        strongest = std::max (strongest, now);
        goal = 1.0f;
        const bool over = now < std::max (strongest - 26.0f, (float) voice.speechLevelDb - 34.0f);
        if (over || event > longest)
        {
            DefectEvent e;
            e.type = DefectType::Plosive;
            e.start = since - stage.lag() * layout.hop;
            e.length = (std::int32_t) (frame.time - since);
            e.severity = (float) clamp01 ((strongest - voice.speechLevelDb + 20.0) / 30.0);
            e.confidence = 0.8f;
            e.lowHz = 20.0f;
            e.highHz = (float) (4.0 * p.get (Param::PlosiveFocus));
            e.channel = 3;
            e.repaired = true;
            frame.context->events->add (e);
            holdOff = over ? 0 : (int) std::lround (0.25 / step); // it went on: not a burst
            event = 0;
        }
    }
    const float a = goal > share ? 0.0f : layout.coefficient (p.get (Param::PlosiveRelease) * 0.001);
    share = goal + a * (share - goal);
    if (share < 0.001f)
        share = 0.0f;

    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
        float* yr = frame.re[(std::size_t) c];
        float* yi = frame.im[(std::size_t) c];
        for (int k = 0; k < layout.bins; ++k)
        {
            // The network works on everything; only the low frequencies belong to a burst.
            const float w = share * std::clamp ((float) (2 * top - k) / (float) top, 0.0f, 1.0f);
            const float r = xr[k] + w * (yr[k] - xr[k]), i = xi[k] + w * (yi[k] - xi[k]);
            yr[k] = detector ? xr[k] - r : r;
            yi[k] = detector ? xi[k] - i : i;
        }
    }
    meter.reductionDb.store (share * (float) std::clamp (powerToDb ((gone + kept) / kept), 0.0, 60.0), std::memory_order_relaxed);
    meter.activity.store (share, std::memory_order_relaxed);
}
} // namespace zygote::repair
