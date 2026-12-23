#include "DSP/Modules/DeClip.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
namespace
{
    constexpr int kEnough = 8; // one long plateau, or two short ones at the same level
}

// ---- clipping level ---------------------------------------------------------------------------------------

/** v: sample times polarity. */
void DeClip::Level::push (float v, int shortest, int longest) noexcept
{
    if (v > value * 1.01f && evidence > 0)
    {
        // The signal passes the level: it was not (or is no longer) the limit.
        evidence = 0;
        value = 0.0f;
    }
    const float tolerance = 0.0015f * runStart + 1.0e-5f;
    if (run > 0 && std::abs (v - runStart) <= tolerance)
    {
        inside = std::max (inside, std::abs (v - last));
        lowest = std::min (lowest, v);
        ++run;
    }
    else
    {
        if (run >= shortest)
            close (v, shortest, longest);
        before = last;
        slope = last - previous;
        runStart = lowest = v;
        inside = 0.0f;
        run = 1;
    }
    previous = last;
    last = v;
}

void DeClip::Level::close (float after, int, int longest) noexcept
{
    if (runStart < 0.0005f || run > longest)
        return;
    const float in = runStart - before, out = last - after, flat = 6.0f * inside + 1.0e-4f * runStart;
    // A plateau on top of a peak, entered and left with a corner. The top of a slow sine has no corners.
    if (in < 0.0f || out < 0.0f || (in < flat && out < flat) || in + out < std::max (0.002f * runStart, 1.0e-4f))
        return;
    // It was on its way up when it was cut. In a coarsely quantised signal every step is a plateau after a plateau.
    if (slope <= 0.0f)
        return;
    if (value > 0.0f && std::abs (lowest - value) <= 0.004f * value)
    {
        evidence = std::min (evidence + run + 3, 100000);
        value = std::min (value, lowest);
        quiet = 0;
    }
    else if (lowest > value || ++quiet > 3)
    {
        value = lowest;
        evidence = run;
        quiet = 0;
    }
}

int DeClip::clipped (const Channel& c, float x) const noexcept
{
    if (! automatic)
        return x >= manual ? 1 : (x <= -manual ? -1 : 0);
    const auto& l = c.level[x >= 0.0f ? 0 : 1];
    if (l.evidence < kEnough || std::abs (x) < l.value * (1.0f - margin))
        return 0;
    return x >= 0.0f ? 1 : -1;
}

// ---- set-up -----------------------------------------------------------------------------------------------

void DeClip::prepare (double sampleRate, int)
{
    fs = sampleRate;
    const double rate = std::max (1.0, fs / 48000.0);
    longestRun = (int) std::lround (0.005 * fs);
    const int maxReach = (int) std::lround (1024 * rate) + 64, maxHop = (int) std::lround (256 * rate) + 8;
    const int maxFrame = 4096 * (rate > 1.5 ? (rate > 3.0 ? 4 : 2) : 1);
    lineSize = 2 * maxFrame + maxReach + maxHop + (int) std::lround (2200 * rate) + 8192;
    ar.prepare (160, (int) std::lround (2100 * rate) + maxReach + maxHop, 4);
    solver.prepare (maxReach + maxHop, 160);
    unknown.assign ((std::size_t) (maxReach + maxHop), 0);
    sign.assign ((std::size_t) (maxReach + maxHop), 0);
    limit.assign ((std::size_t) (maxReach + maxHop), 0.0f);
    rhs.assign ((std::size_t) (maxReach + maxHop), 0.0);
    residual.assign ((std::size_t) (maxReach + maxHop + 170), 0.0);
    truncated.assign (170, 0.0);
    for (auto& c : channel)
    {
        c.in.assign ((std::size_t) (2 * lineSize), 0.0f);
        c.out.assign ((std::size_t) (2 * lineSize), 0.0f);
        c.sparse.assign ((std::size_t) lineSize, 0.0f);
        c.fused.assign ((std::size_t) lineSize, 0.0f);
        c.frame.assign ((std::size_t) maxFrame, 0.0f);
        c.target.assign ((std::size_t) maxFrame, 0.0f);
        c.kind.assign ((std::size_t) maxFrame, 0);
        c.uRe.assign ((std::size_t) maxFrame + 1, 0.0f);
        c.uIm.assign ((std::size_t) maxFrame + 1, 0.0f);
        c.aRe.assign ((std::size_t) maxFrame + 1, 0.0f);
        c.aIm.assign ((std::size_t) maxFrame + 1, 0.0f);
    }
    for (auto* v : { &wRe, &wIm, &wMag, &zRe, &zIm })
        v->assign ((std::size_t) maxFrame + 1, 0.0f);
    wTime.assign ((std::size_t) (2 * maxFrame), 0.0f);
    frameWindow.assign ((std::size_t) maxFrame, 0.0f);
    for (int i = 0; i < 3; ++i)
        fft[(std::size_t) i].prepare (2 * (maxFrame >> (2 - i)));
    frameSize = 0;
    fusionSize = 2048 * (rate > 1.5 ? (rate > 3.0 ? 4 : 2) : 1);
    fusionHop = fusionSize / 4;
    fusionFft.prepare (fusionSize);
    fusionWindow.resize ((std::size_t) fusionSize);
    for (int i = 0; i < fusionSize; ++i)
        fusionWindow[(std::size_t) i] = (float) std::sin (kPi * (i + 0.5) / fusionSize);
    for (auto* v : { &firstRe, &firstIm, &secondRe, &secondIm })
        v->assign ((std::size_t) fusionSize / 2 + 1, 0.0f);
    disagreement.assign ((std::size_t) fusionSize / 2 + 2, 0.0f);
    reset();
}

void DeClip::reset() noexcept
{
    for (auto& c : channel)
    {
        for (auto* v : { &c.in, &c.out, &c.sparse, &c.fused })
            std::fill (v->begin(), v->end(), 0.0f);
        c.level = {};
        c.done = lineSize;
        c.busy = false;
        c.iteration = 0;
    }
    curve = {};
    clock = lineSize; // times are positive
    fill = frameFill = fusionFill = 0;
    activity = overshoot = 0.0;
    event = {};
}

int DeClip::configure (const ParamSet& p, Quality, int) noexcept
{
    const double rate = std::max (1.0, fs / 48000.0);
    rounded = p.choice (Param::ClipShape) == 1;
    if (rounded)
    {
        latency = 0;
        reset();
        return 0;
    }
    method = p.choice (Param::ClipMethod);
    const int length = p.choice (Param::ClipLookahead);
    if (method == 0)
    {
        reach = (int) std::lround ((64 << length) * rate);
        hop = (int) std::lround (32 * rate);
    }
    else
    {
        // Hybrid waits for the sparse frames anyway: the autoregressive solution may look twice as far ahead.
        reach = (int) std::lround (((method == 3 ? 256 : 128) << length) * rate);
        hop = (int) std::lround ((length == 0 ? 64 : 128) * (method == 3 ? 2 : 1) * rate);
    }
    latency = reach + hop;
    if (method >= 2)
    {
        plan = length;
        const int size = fft[(std::size_t) plan].size() / 2;
        if (size != frameSize)
        {
            frameSize = size;
            for (int i = 0; i < size; ++i)
                frameWindow[(std::size_t) i] = (float) std::sin (kPi * (i + 0.5) / size);
        }
        frameHop = frameSize / 2;
        latency = std::max (latency, frameSize + frameHop);
        solved = latency;
        if (method == 3)
            latency += fusionSize;
    }
    reset();
    return latency;
}

// ---- cubic ------------------------------------------------------------------------------------------------

void DeClip::smooth (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept
{
    const float* x = at (c.in, from);
    const int n = (int) (until - from), all = (int) (end - from);
    for (int i = 0; i < n;)
    {
        const int s = clipped (c, x[i]);
        if (s == 0)
        {
            ++i;
            continue;
        }
        int e = i;
        while (e < all && clipped (c, x[e]) == s)
            ++e;
        if (e + 1 < all && e - i <= longestRun)
        {
            const double span = e - i + 1, y0 = x[i - 1], y1 = x[e], d0 = (x[i - 1] - x[i - 2]) * span, d1 = (x[e + 1] - x[e]) * span;
            for (int k = i; k < e; ++k)
            {
                const double t = (k - i + 1) / span, t2 = t * t, t3 = t2 * t;
                const double h = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * d0 + (3 * t2 - 2 * t3) * y1 + (t3 - t2) * d1;
                store (c.out, from + k, (float) (s > 0 ? std::max (h, (double) x[k]) : std::min (h, (double) x[k])));
            }
        }
        i = e;
    }
}

// ---- autoregressive ---------------------------------------------------------------------------------------

/** Solves every clipped sample of [from, end); [from, until) becomes final. */
void DeClip::autoregressive (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept
{
    const float* x = at (c.in, from);
    const int span = (int) (end - from);
    int count = 0, firstUnknown = -1;
    for (int i = 0; i < span; ++i)
    {
        const int s = clipped (c, x[i]);
        if (s == 0)
            continue;
        if (firstUnknown < 0)
        {
            if (i >= (int) (until - from))
                return; // nothing to finish now
            firstUnknown = i;
        }
        unknown[(std::size_t) count] = i;
        sign[(std::size_t) count] = (signed char) s;
        limit[(std::size_t) count] = std::abs (x[i]);
        ++count;
    }
    if (count == 0)
        return;
    const int past = std::min (memory, lineSize - span - 8);
    const float* y = at (c.out, from);
    if (! ar.estimate (y - past, past + span, order, 1.0e-6))
        return;
    const int p = ar.currentOrder();
    const double* a = ar.coefficients();

    int free = count;
    for (int round = 0; round < 4 && free > 0; ++round)
    {
        // Prediction error with the free samples at zero, for times first .. span - 1.
        const int t0 = unknown[0];
        for (int k = 0; k < free; ++k)
            store (c.out, from + unknown[(std::size_t) k], 0.0f);
        y = at (c.out, from);
        for (int i = t0; i < span; ++i)
        {
            double s = 0.0;
            for (int j = 0; j <= p; ++j)
                s += a[j] * y[i - j];
            residual[(std::size_t) (i - t0)] = s;
        }
        // Normal equations; near the end the sums stop where the signal stops.
        for (int k = 0; k < free; ++k)
        {
            const int t = unknown[(std::size_t) k], top = std::min (p, span - 1 - t);
            double g = 0.0;
            for (int j = 0; j <= top; ++j)
                g += a[j] * residual[(std::size_t) (t + j - t0)];
            rhs[(std::size_t) k] = -g;
            int first = k;
            while (first > 0 && t - unknown[(std::size_t) first - 1] <= p)
                --first;
            solver.setFirst (k, first);
        }
        std::fill (truncated.begin(), truncated.end(), 0.0);
        int covered = -1;
        for (int k = free - 1; k >= 0; --k)
        {
            const int t = unknown[(std::size_t) k], top = std::min (p, span - 1 - t);
            while (covered < top)
            {
                ++covered;
                for (int lag = 0; covered + lag <= p; ++lag)
                    truncated[(std::size_t) lag] += a[covered] * a[covered + lag];
            }
            for (int j = solver.firstOf (k); j <= k; ++j)
                solver.at (k, j) = truncated[(std::size_t) (t - unknown[(std::size_t) j])];
            solver.at (k, k) *= 1.0 + 1.0e-9;
        }
        const bool good = solver.solve (free, rhs.data());
        // Whatever falls below the clipping level goes there and counts as known in the next round.
        int left = 0;
        for (int k = 0; k < free; ++k)
        {
            const int t = unknown[(std::size_t) k];
            const float l = limit[(std::size_t) k];
            const int s = sign[(std::size_t) k];
            const float v = good ? (float) rhs[(std::size_t) k] * (float) s : l;
            if (v < l)
                store (c.out, from + t, l * (float) s);
            else
            {
                store (c.out, from + t, std::min (v, 5.0f * l) * (float) s);
                unknown[(std::size_t) left] = t;
                limit[(std::size_t) left] = l;
                sign[(std::size_t) left] = (signed char) s;
                ++left;
            }
        }
        if (left == free || ! good)
            break;
        free = left;
    }
}

// ---- sparse -----------------------------------------------------------------------------------------------

void DeClip::analyse (Channel& c) noexcept
{
    std::copy (c.frame.begin(), c.frame.begin() + frameSize, wTime.begin());
    std::fill (wTime.begin() + frameSize, wTime.begin() + 2 * frameSize, 0.0f);
    fft[(std::size_t) plan].forward (wTime.data(), c.aRe.data(), c.aIm.data());
}

void DeClip::beginFrame (Channel& c, std::int64_t start) noexcept
{
    c.busy = false;
    c.frameStart = start;
    const float* x = at (c.in, start);
    const float* y = at (method == 3 ? c.out : c.in, start); // the hybrid begins at the autoregressive solution
    int count = 0;
    for (int i = 0; i < frameSize; ++i)
    {
        const auto k = (std::size_t) i;
        const int s = clipped (c, x[i]);
        c.kind[k] = (signed char) s;
        count += s != 0;
        c.target[k] = x[i] * frameWindow[k];
        c.frame[k] = s != 0 ? y[i] * frameWindow[k] : c.target[k];
    }
    if (count == 0)
        return;
    c.busy = true;
    c.iteration = 0;
    std::fill (c.uRe.begin(), c.uRe.begin() + frameSize + 1, 0.0f);
    std::fill (c.uIm.begin(), c.uIm.begin() + frameSize + 1, 0.0f);
    analyse (c);
}

/** One iteration: keep the strongest coefficients, then project on what is known about the samples. The number of kept
    coefficients grows with the iterations until they explain the frame. (a: transform of the frame, u: scaled dual
    variable, z: kept coefficients.) */
void DeClip::iterate (Channel& c) noexcept
{
    const int bins = frameSize + 1;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        zRe[i] = c.aRe[i] + c.uRe[i];
        zIm[i] = c.aIm[i] + c.uIm[i];
        wMag[i] = zRe[i] * zRe[i] + zIm[i] * zIm[i];
    }
    // A good start needs no sparse first guesses; from the clipped signal they are what finds the way (measured).
    const double steps = c.iteration + 1 + (method == 3 ? 20.0 : 0.0);
    const int keep = std::min (bins - 1, std::max (1, (int) std::lround (steps * 4.0 * frameSize / 2048.0)));
    std::copy (wMag.begin(), wMag.begin() + bins, wTime.begin());
    std::nth_element (wTime.begin(), wTime.begin() + (bins - keep), wTime.begin() + bins);
    const float threshold = wTime[(std::size_t) (bins - keep)];
    double kept = 0.0, dropped = 0.0;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        if (wMag[i] >= threshold)
            kept += wMag[i];
        else
        {
            dropped += wMag[i];
            zRe[i] = zIm[i] = 0.0f;
        }
        wRe[i] = zRe[i] - c.uRe[i];
        wIm[i] = zIm[i] - c.uIm[i];
    }
    fft[(std::size_t) plan].inverse (wRe.data(), wIm.data(), wTime.data());
    for (int i = 0; i < frameSize; ++i)
    {
        const auto k = (std::size_t) i;
        const float t = c.target[k], v = wTime[k];
        c.frame[k] = c.kind[k] == 0 ? t : (c.kind[k] > 0 ? std::max (v, t) : std::min (v, t));
    }
    analyse (c);
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        c.uRe[i] += c.aRe[i] - zRe[i];
        c.uIm[i] += c.aIm[i] - zIm[i];
    }
    ++c.iteration;
    if (dropped < 1.0e-4 * kept)
        c.iteration = iterations;
}

/** Adds the solved frame to the estimate (windowed twice, the squares sum to one). */
void DeClip::finishFrame (Channel& c) noexcept
{
    if (! c.busy)
        return;
    while (c.iteration < iterations)
        iterate (c);
    for (int i = 0; i < frameSize; ++i)
        if (c.kind[(std::size_t) i] != 0)
            c.sparse[(std::size_t) ((c.frameStart + i) % lineSize)] += (c.frame[(std::size_t) i] - c.target[(std::size_t) i]) * frameWindow[(std::size_t) i];
    c.busy = false;
}

/** Hybrid. Two reconstructions with nothing in common but the known samples: where they agree they are probably right, and
    their difference D shows how wrong they are, bin by bin, without knowing the original. With independent errors the mean
    Z of both carries the error power w (1 - w) |D|^2, which a Wiener gain takes out. Above 1.5 kHz the autoregressive one
    has more say: there the sparse one is rough. Works on the segment that ends at `end`; only clipped samples use it. */
void DeClip::fuse (Channel& c, std::int64_t end) noexcept
{
    const std::int64_t start = end - fusionSize;
    const float* in = at (c.in, start);
    const float* out = at (c.out, start);
    int count = 0;
    for (int i = 0; i < fusionSize; ++i)
        count += out[i] != in[i] || c.sparse[(std::size_t) ((start + i) % lineSize)] != 0.0f;
    if (count == 0)
        return;
    for (int i = 0; i < fusionSize; ++i)
        wTime[(std::size_t) i] = out[i] * fusionWindow[(std::size_t) i];
    fusionFft.forward (wTime.data(), firstRe.data(), firstIm.data());
    for (int i = 0; i < fusionSize; ++i)
        wTime[(std::size_t) i] = (in[i] + c.sparse[(std::size_t) ((start + i) % lineSize)]) * fusionWindow[(std::size_t) i];
    fusionFft.forward (wTime.data(), secondRe.data(), secondIm.data());
    const int bins = fusionSize / 2 + 1;
    disagreement[0] = 0.0f;
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float dr = firstRe[i] - secondRe[i], di = firstIm[i] - secondIm[i];
        disagreement[i + 1] = disagreement[i] + dr * dr + di * di;
    }
    const float hz = (float) (fs / fusionSize), low = (float) ZR_TUNED (clipLow, 0.55), high = (float) ZR_TUNED (clipHigh, 0.78), turn = (float) ZR_TUNED (clipTurn, 1500.0);
    const float trust = (float) ZR_TUNED (clipTrust, 1.0);
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        const float w = low + (high - low) * std::clamp (fastLog2 (std::max (1.0f, (float) k * hz) / turn) + 0.5f, 0.0f, 1.0f);
        const float re = w * firstRe[i] + (1.0f - w) * secondRe[i], im = w * firstIm[i] + (1.0f - w) * secondIm[i];
        const int a = std::max (0, k - 2), b = std::min (bins, k + 3);
        const float error = trust * w * (1.0f - w) * (disagreement[(std::size_t) b] - disagreement[(std::size_t) a]) / (float) (b - a);
        const float g = std::max (0.02f, 1.0f - error / (re * re + im * im + 1.0e-20f));
        firstRe[i] = re * g;
        firstIm[i] = im * g;
    }
    fusionFft.inverse (firstRe.data(), firstIm.data(), wTime.data());
    // The squares of four overlapping windows sum to two.
    for (int i = 0; i < fusionSize; ++i)
        c.fused[(std::size_t) ((start + i) % lineSize)] += 0.5f * wTime[(std::size_t) i] * fusionWindow[(std::size_t) i];
}

// ---- rounded peaks ----------------------------------------------------------------------------------------

void DeClip::Curve::push (float v) noexcept
{
    const float a = std::abs (v);
    if (a > 1.0e-5f)
        histogram[(std::size_t) std::clamp ((int) ((20.0f - 6.0205999f * fastLog2 (a)) * kPerDb), 0, kBins - 1)] += 1.0f;
}

void DeClip::Curve::solve (double forget, double least, double wantedDb) noexcept
{
    double above = 0.0;
    int top = 0;
    while (top < kBins && (above += histogram[(std::size_t) top]) < 2.0)
        ++top;
    double active = 0.0;
    for (int i = top; i < std::min (kBins, top + (int) (60.0f * kPerDb)); ++i)
        active += histogram[(std::size_t) i];
    // Level that a share of the active samples exceeds, in dB; linear inside a bin.
    const auto level = [&] (double share) {
        double sum = 0.0;
        for (int i = 0; i < kBins; ++i)
        {
            const double h = histogram[(std::size_t) i];
            if (sum + h >= share * active)
                return 20.0 - (i + (h > 0.0 ? (share * active - sum) / h : 0.0)) / kPerDb;
            sum += h;
        }
        return -60.0;
    };
    height = 0.0f;
    if (active > least)
    {
        const double high = level (0.0005), usual = level (0.02), ratio = dbToGain (wantedDb);
        spread = (float) (high - usual);
        const double y1 = dbToGain (high), y2 = dbToGain (usual);
        if (y1 < ratio * y2)
        {
            // f falls from infinity to y1 / y2 while T rises.
            const auto f = [&] (double t) { return std::atanh (y1 / t) / std::atanh (y2 / t); };
            double lo = y1 * 1.0005, hi = y1 * 50.0;
            if (f (lo) > ratio)
                for (int i = 0; i < 40; ++i)
                {
                    const double m = std::sqrt (lo * hi);
                    (f (m) > ratio ? lo : hi) = m;
                }
            else
                hi = lo;
            height = (float) (1.0 / hi);
        }
    }
    for (auto& h : histogram)
        h *= (float) forget;
}

void DeClip::straighten (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const float strength = (float) p.unit (Param::ClipStrength), gain = (float) dbToGain (p.get (Param::ClipOutput));
    const double wanted = ZR_TUNED (clipSpread, 5.7) + 3.0 * (p.unit (Param::ClipSeverity) - 0.5);
    constexpr int kStep = 256;
    const float move = (float) (1.0 - std::exp (-1.0 / (0.05 * fs)));
    const int curves = context.linked ? 1 : channels;
    double top = 0.0;
    int bent = 0;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            auto& k = curve[(std::size_t) (curves == 1 ? 0 : c)];
            const float y = x[c][i];
            k.push (y);
            float d = 0.0f;
            const float u = std::min (std::abs (y) * k.inverse, 0.995f);
            if (u > 0.05f)
            {
                d = y * (0.5f * std::log ((1.0f + u) / (1.0f - u)) / u - 1.0f);
                bent += u > 0.6f;
                top = std::max (top, (double) std::abs (d / y));
            }
            else if (u > 0.0f)
                d = y * u * u * (1.0f / 3.0f);
            x[c][i] = (y + strength * d) * gain;
            if (context.detector[(std::size_t) c] != nullptr)
                context.detector[(std::size_t) c][i] = d;
            if (u > 0.6f)
            {
                // The part of a peak that was bent by more than a decibel and a half.
                const std::int64_t t = context.inputTime + i;
                if (event.start < 0)
                    event.start = t;
                event.end = t + 1;
                event.peak = std::max (event.peak, 1.0f + std::abs (d / y));
                event.channels |= 1 << c;
            }
        }
        for (int c = 0; c < curves; ++c)
        {
            auto& k = curve[(std::size_t) c];
            k.inverse += move * (k.height - k.inverse);
            if (++k.count >= kStep)
            {
                k.count = 0;
                const double inputs = curves == 1 ? channels : 1;
                k.solve (std::exp (-kStep / (ZR_TUNED (clipMemory, 12.0) * fs)), 0.4 * fs * inputs, wanted);
            }
        }
    }
    note (context, context.inputTime, context.inputTime + n, 0);
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * std::min (1.0, 4.0 * bent / (n * channels));
    overshoot = std::max (overshoot * a, 20.0 * std::log10 (1.0 + top));
    meter.reductionDb.store ((float) overshoot, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
    meter.value.store (curve[0].inverse > 1.0e-4f ? (float) -20.0f * std::log10 (curve[0].inverse) : -120.0f, std::memory_order_relaxed);
}

// ---- processing -------------------------------------------------------------------------------------------

/** Collects repaired samples into events of the defect graph: a gap of 20 ms or a length of 0.3 s closes one. */
void DeClip::note (const ModuleContext& context, std::int64_t from, std::int64_t until, std::int64_t toInput) noexcept
{
    if (event.start < 0 || (until - event.end < (std::int64_t) (0.02 * fs) && from - event.start < (std::int64_t) (0.3 * fs)))
        return;
    DefectEvent e;
    e.type = DefectType::Clip;
    e.start = event.start + toInput;
    e.length = (std::int32_t) (event.end - event.start);
    e.severity = (float) clamp01 (20.0 * std::log10 (std::max (1.0f, event.peak)) / 9.0);
    e.confidence = automatic ? 0.95f : 0.7f;
    e.lowHz = 20.0f;
    e.highHz = (float) (0.5 * fs);
    e.channel = (std::uint8_t) event.channels;
    e.repaired = true;
    context.events->add (e);
    event = {};
}

void DeClip::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    if (rounded)
        return straighten (x, channels, n, context);
    automatic = p.on (Param::ClipAuto);
    manual = (float) dbToGain (p.get (Param::ClipThreshold));
    const double severity = p.unit (Param::ClipSeverity);
    margin = (float) (1.0 - dbToGain (-(0.02 + 1.5 * severity * severity * severity)));
    const double rate = std::max (1.0, fs / 48000.0);
    order = (int) std::lround ((24.0 + 80.0 * p.unit (Param::ClipHarmonic)) * std::min (1.5, rate));
    memory = (int) std::lround ((2048.0 - 1792.0 * p.unit (Param::ClipTransient)) * rate);
    const float strength = (float) p.unit (Param::ClipStrength), gain = (float) dbToGain (p.get (Param::ClipOutput));
    const int shortest = std::max (3, (int) std::lround (3.0 * fs / 48000.0));
    iterations = method == 3 ? 20 : 40;
    repairedSamples = 0;
    double top = 0.0;
    const std::int64_t toInput = context.inputTime - clock;

    int done = 0;
    while (done < n)
    {
        const int m = std::min ({ n - done, hop - fill, method >= 2 ? frameHop - frameFill : hop, fusionHop - fusionFill });
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            for (int i = 0; i < m; ++i)
            {
                const float v = x[c][done + i];
                store (ch.in, clock + i, v);
                store (ch.out, clock + i, v);
                ch.sparse[(std::size_t) ((clock + i) % lineSize)] = 0.0f;
                ch.fused[(std::size_t) ((clock + i) % lineSize)] = 0.0f;
                ch.level[0].push (v, shortest, longestRun);
                ch.level[1].push (-v, shortest, longestRun);
            }
        }
        clock += m;
        fill += m;
        if (fill == hop)
        {
            fill = 0;
            for (int c = 0; c < channels; ++c)
            {
                auto& ch = channel[(std::size_t) c];
                // Everything older than the reach becomes final; a run that crosses the border is finished as a whole.
                std::int64_t until = clock - reach;
                const float* q = at (ch.in, until);
                int over = 0;
                while (over < reach && clipped (ch, q[over - 1]) != 0 && clipped (ch, q[over]) != 0)
                    ++over;
                until += over < reach ? over : 0;
                if (until > ch.done)
                {
                    if (method == 0)
                        smooth (ch, ch.done, until, clock);
                    else if (method != 2)
                        autoregressive (ch, ch.done, until, clock);
                    ch.done = until;
                }
            }
        }
        if (method >= 2)
        {
            // The iterations of a frame are spread over the following hop.
            frameFill += m;
            const int due = iterations * frameFill / frameHop;
            for (int c = 0; c < channels; ++c)
            {
                auto& ch = channel[(std::size_t) c];
                while (ch.busy && ch.iteration < due)
                    iterate (ch);
                if (frameFill == frameHop)
                {
                    finishFrame (ch);
                    beginFrame (ch, clock - frameSize);
                }
            }
            frameFill = frameFill == frameHop ? 0 : frameFill;
        }
        fusionFill += m;
        if (fusionFill == fusionHop)
        {
            fusionFill = 0;
            if (method == 3)
                for (int c = 0; c < channels; ++c)
                    fuse (channel[(std::size_t) c], clock - solved);
        }
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const std::int64_t first = clock - m - latency;
            const float* in = at (ch.in, first);
            const float* out = at (ch.out, first);
            for (int i = 0; i < m; ++i)
            {
                float d = out[i] - in[i];
                if (method >= 2)
                {
                    const float s = ch.sparse[(std::size_t) ((first + i) % lineSize)];
                    if (method == 2)
                        d = s;
                    else if (d != 0.0f || s != 0.0f)
                    {
                        // A clipped sample was at least as large as what is left of it.
                        const float v = ch.fused[(std::size_t) ((first + i) % lineSize)];
                        d = (in[i] >= 0.0f ? std::max (v, in[i]) : std::min (v, in[i])) - in[i];
                    }
                }
                float y = in[i];
                if (d != 0.0f)
                {
                    ++repairedSamples;
                    y += strength * d;
                    const float ratio = std::abs (in[i] + d) / std::max (1.0e-6f, std::abs (in[i]));
                    top = std::max (top, (double) ratio);
                    if (event.start < 0)
                        event.start = first + i;
                    event.end = std::max (event.end, first + i + 1);
                    event.peak = std::max (event.peak, ratio);
                    event.channels |= 1 << c;
                }
                x[c][done + i] = gain == 1.0f ? y : y * gain;
                if (context.detector[(std::size_t) c] != nullptr)
                    context.detector[(std::size_t) c][done + i] = d;
            }
        }
        note (context, clock - m - latency, clock - latency, toInput);
        done += m;
    }
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * ((double) repairedSamples / (n * channels));
    overshoot = std::max (overshoot * a, top > 1.0 ? 20.0 * std::log10 (top) : 0.0);
    meter.reductionDb.store ((float) overshoot, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
    const float level = automatic ? std::max (channel[0].level[0].evidence >= kEnough ? channel[0].level[0].value : 0.0f, channel[0].level[1].evidence >= kEnough ? channel[0].level[1].value : 0.0f) : manual;
    meter.value.store ((float) powerToDb (level * level + 1.0e-12), std::memory_order_relaxed);
}

} // namespace zygote::repair
