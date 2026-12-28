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
    constexpr int kNeural = 4; // Param::ClipMethod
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
    if (reference > 0.0f && v > 0.966f * reference)
        (v > 1.006f * reference ? over : near) += 1.0f;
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

/** v: sample times polarity. */
void DeClip::Blur::push (float v) noexcept
{
    if (v > 0.0f)
    {
        if (length < kLongest)
            wave[(std::size_t) length] = v;
        ++length;
    }
    else if (length > 0)
        finish();
}

/** A half wave is over. */
void DeClip::Blur::finish() noexcept
{
    const int n = length;
    length = 0;
    if (n > kLongest || n < 3)
        return;
    float top = 0.0f;
    for (int i = 0; i < n; ++i)
        top = std::max (top, wave[(std::size_t) i]);
    peak = std::max (peak, top);
    if (top < 0.316f * peak || top < 0.0005f)
        return; // more than 10 dB below the loudest
    int flat = 0;
    for (int i = 0; i < n; ++i)
        flat += wave[(std::size_t) i] > 0.944f * top ? 1 : 0;
    if (flat > longest)
        return; // a rectangular wave, not a voice
    const float topDb = 6.0205999f * fastLog2 (top), least = 0.316f * peak;
    Lobe lobe;
    lobe.topDb = topDb;
    for (int i = 0; i < n; ++i)
        if (const float v = wave[(std::size_t) i]; v > least)
        {
            const float db = 6.0205999f * fastLog2 (v);
            density[(std::size_t) std::clamp ((int) ((db + 68.0f) * kPerDb), 0, kBins - 1)] += 1.0f;
            const int step = std::max (0, (int) ((topDb - db) * 4.0f));
            if (step < kSteps)
                ++lobe.above[(std::size_t) step];
        }
    for (int k = 1; k < kSteps; ++k)
        lobe.above[(std::size_t) k] = (std::uint16_t) (lobe.above[(std::size_t) k] + lobe.above[(std::size_t) k - 1]);
    lobes[(std::size_t) next] = lobe;
    next = (next + 1) % kLobes;
    ++fresh;
}

void DeClip::Blur::judge (float forget, float decay) noexcept
{
    peak *= decay;
    if (fresh == 0)
        return; // a pause says nothing
    fresh = 0;
    int last = kBins - 1;
    while (last > 0 && density[(std::size_t) last] < 0.3f)
        --last;
    float best = 0.0f, bestDb = 0.0f, above = 0.0f;
    // Half a decibel against the two decibels below it, from the top down to 7 dB below it.
    for (int k = last - 3; k > std::max (20, last - 56); --k)
    {
        float here = 0.0f, below = 0.0f;
        for (int i = k; i < k + 4 && i < kBins; ++i)
            here += density[(std::size_t) i];
        for (int i = k - 18; i < k - 2; ++i)
            below += 0.25f * density[(std::size_t) i];
        above = 0.0f;
        for (int i = k + 6; i <= last; ++i)
            above += density[(std::size_t) i];
        if (here < 30.0f || above > 0.6f * here)
            continue;
        if (const float bump = here / (below + 3.0f); bump > best)
        {
            best = bump;
            bestDb = ((float) k + 2.0f) / kPerDb - 68.0f;
        }
    }
    bool found = false;
    if (best > (float) ZR_TUNED (clipBump, 2.0))
    {
        // How flat are the half waves that end there? Time above -0.5 dB over time above -3 dB: 0.43 for a sine, less for a voice.
        int near = 0, wide = 0, count = 0;
        for (const auto& l : lobes)
        {
            const float over = l.topDb - bestDb;
            if (over < -0.27f || over > 1.6f)
                continue;
            near += l.above[(std::size_t) std::clamp ((int) ((over + 0.5f) * 4.0f) - 1, 0, kSteps - 1)];
            wide += l.above[(std::size_t) std::clamp ((int) ((over + 3.0f) * 4.0f) - 1, 0, kSteps - 1)];
            ++count;
        }
        found = count > 5 && (float) near > (float) ZR_TUNED (clipFlat, 0.55) * (float) wide;
    }
    if (found)
    {
        const float now = std::pow (10.0f, bestDb / 20.0f);
        level = level > 0.0f && std::abs (now / level - 1.0f) < 0.03f ? level + 0.3f * (now - level) : now;
        missing = 0;
    }
    else if (level > 0.0f && ++missing > 20)
        level = 0.0f;
    for (auto& d : density)
        d *= forget;
}

int DeClip::clipped (const Channel& c, float x) const noexcept
{
    if (! automatic)
        return x >= manual ? 1 : (x <= -manual ? -1 : 0);
    if (const float soft = c.soft[x >= 0.0f ? 0 : 1]; soft > 0.0f)
        return std::abs (x) < soft ? 0 : (x >= 0.0f ? 1 : -1);
    const auto& l = c.level[x >= 0.0f ? 0 : 1];
    const float level = std::max (l.evidence >= kEnough ? l.value : 0.0f, c.hard[x >= 0.0f ? 0 : 1]);
    if (level == 0.0f || std::abs (x) < level * (1.0f - margin))
        return 0;
    return x >= 0.0f ? 1 : -1;
}

void DeClip::findBlurred (Channel& c, float forget, float decay) noexcept
{
    for (auto& b : c.blur)
        b.judge (forget, decay);
    for (std::size_t s = 0; s < 2; ++s)
        if (auto& l = c.level[s]; l.evidence >= kEnough && l.value > 0.8f * c.blur[s].peak && std::abs (l.value - l.reference) > 0.003f * l.reference)
        {
            l.reference = l.value;
            l.near = l.over = 0.0f;
        }
    // Where the plateaus are intact nothing has to be guessed: something was cut there, and nothing is larger.
    const auto intact = [&c] (std::size_t s) {
        const auto& l = c.level[s];
        const float bump = c.blur[s].level;
        return l.reference > 0.0f && ! l.passed() && (bump == 0.0f || std::abs (l.reference / bump - 1.0f) < 0.04f);
    };
    c.intact = ! c.level[0].passed() && ! c.level[1].passed() && (intact (0) || intact (1));
    for (std::size_t s = 0; s < 2; ++s)
    {
        c.level[s].near *= forget;
        c.level[s].over *= forget;
        float found = c.blur[s].level;
        // The inside of a long plateau tells the level sooner than the density does.
        if (found == 0.0f && c.level[s].evidence >= kEnough && c.level[s].passed())
            found = c.level[s].value;
        // Both sides are cut at the same height, unless one never gets there.
        if (const float other = c.blur[1 - s].level; found == 0.0f && other > 0.0f && c.blur[s].peak > 0.97f * other && c.blur[s].peak < 1.2f * other)
            found = other;
        // Known for long: quiet passages with small plateaus of their own do not make it forgotten.
        c.hard[s] = c.intact && c.level[s].near > 100.0f ? c.level[s].reference : 0.0f;
        c.soft[s] = c.intact ? 0.0f : found * (float) dbToGain (-blurMargin);
    }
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
    mark.assign ((std::size_t) std::max (maxReach + maxHop, maxFrame) + 8, 0);
    unknown.assign ((std::size_t) (maxReach + maxHop), 0);
    sign.assign ((std::size_t) (maxReach + maxHop), 0);
    limit.assign ((std::size_t) (maxReach + maxHop), 0.0f);
    for (auto* v : { &rhs, &aimed, &pull })
        v->assign ((std::size_t) (maxReach + maxHop), 0.0);
    residual.assign ((std::size_t) (maxReach + maxHop + 170), 0.0);
    truncated.assign (170, 0.0);
    for (auto& c : channel)
    {
        c.in.assign ((std::size_t) (2 * lineSize), 0.0f);
        c.out.assign ((std::size_t) (2 * lineSize), 0.0f);
        c.settled.assign ((std::size_t) (2 * lineSize), 0.0f);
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

    lane.prepare (fs, true);
    reset();
}

void DeClip::reset() noexcept
{
    for (auto& c : channel)
    {
        for (auto* v : { &c.in, &c.out, &c.sparse, &c.fused, &c.settled })
            std::fill (v->begin(), v->end(), 0.0f);
        c.level = {};
        c.soft = {};
        c.hard = {};
        c.intact = false;
        c.free = 0.0f;
        c.recent = 0.0f;
        for (auto& b : c.blur)
        {
            b = {};
            b.longest = longestRun;
        }
        c.done = lineSize;
        c.busy = false;
        c.iteration = 0;
    }
    curve = {};
    clock = lineSize; // times are positive
    suspicion = 0.0f;
    openUntil = 0;
    fill = frameFill = fusionFill = laneFill = unjudged = grow = 0;
    lane.reset();
    activity = overshoot = 0.0;
    event = {};
}

int DeClip::configure (const ParamSet& p, Quality q, int) noexcept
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
    if (method == kNeural && ! hasNetwork (q, p.choice (Param::Content) != 0))
        method = 1;
    const int length = p.choice (Param::ClipLookahead);
    if (method == 0)
    {
        reach = (int) std::lround ((64 << length) * rate);
        hop = (int) std::lround (32 * rate);
    }
    else
    {
        // Hybrid waits for the sparse frames anyway, and Neural for the network: the autoregressive solution may look twice as far ahead.
        // The network makes more of a better solution (+0.4 dB, +0.02 PESQ), although it has learned from the shorter one.
        // In Live every millisecond counts: there the network gets the short one it has learned from.
        reach = (int) std::lround (((method == 3 || (method == kNeural && q != Quality::Live) ? 256 : 128) << length) * rate);
        hop = (int) std::lround ((length == 0 ? 64 : 128) * (method == 3 ? 2 : 1) * rate);
    }
    latency = solved = reach + hop;
    if (method == kNeural)
    {
        lane.configure (q, p.choice (Param::Content) != 0);
        latency += lane.latency();
    }
    else if (method >= 2)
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

/** The samples to rebuild among x[0 .. n), in `mark`; x[-kGrow] must exist. A later filter has smeared the corners of the plateaus:
    then the samples beside a plateau are wrong as well. */
void DeClip::choose (const Channel& c, const float* x, int n) noexcept
{
    const int g = automatic && c.soft[0] + c.soft[1] > 0.0f ? grow : 0;
    int since = kGrow + 1, side = 0; // samples since the last one of a plateau
    for (int i = -g; i < 0; ++i)
    {
        const int s = clipped (c, x[i]);
        since = s != 0 ? 0 : since + 1;
        side = s != 0 ? s : side;
    }
    for (int i = 0; i < n; ++i)
    {
        const int s = clipped (c, x[i]);
        auto& m = mark[(std::size_t) i];
        m = (signed char) s;
        if (s != 0)
        {
            for (int k = 1; k <= g && i - k >= 0 && mark[(std::size_t) (i - k)] == 0 && x[i - k] * (float) s > 0.0f; ++k)
                mark[(std::size_t) (i - k)] = (signed char) s;
            since = 0;
            side = s;
        }
        else if (++since <= g && x[i] * (float) side > 0.0f)
            m = (signed char) side;
        else
            since = kGrow + 1;
    }
}

// ---- cubic ------------------------------------------------------------------------------------------------

void DeClip::smooth (Channel& c, std::int64_t from, std::int64_t until, std::int64_t end) noexcept
{
    const float* x = at (c.in, from);
    const int n = (int) (until - from), all = (int) (end - from);
    choose (c, x, all);
    for (int i = 0; i < n;)
    {
        const int s = mark[(std::size_t) i];
        if (s == 0)
        {
            ++i;
            continue;
        }
        int e = i;
        while (e < all && mark[(std::size_t) e] == s)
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
    choose (c, x, span);
    // A network may change everything that was cut off, also where the solution here does not reach the level and leaves the sample at it: in
    // heavily clipped recordings that is a sixth to a third of what is missing.
    if (method == kNeural)
        for (int i = 0; i < (int) (until - from); ++i)
            c.sparse[(std::size_t) ((from + i) % lineSize)] = (float) mark[(std::size_t) i];
    for (int i = 0; i < span; ++i)
    {
        const int s = mark[(std::size_t) i];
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
    if (ar.estimate (y - past, past + span, order, 1.0e-6))
        solve (c.out, from, span, count, false);
}

void DeClip::solve (std::vector<float>& line, std::int64_t from, int span, int count, bool pulled) noexcept
{
    const int p = ar.currentOrder();
    const double* a = ar.coefficients();

    int free = count;
    for (int round = 0; round < 4 && free > 0; ++round)
    {
        // Prediction error with the free samples at zero, for times first .. span - 1.
        const int t0 = unknown[0];
        for (int k = 0; k < free; ++k)
            store (line, from + unknown[(std::size_t) k], 0.0f);
        const float* y = at (line, from);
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
            rhs[(std::size_t) k] = pulled ? pull[(std::size_t) k] * aimed[(std::size_t) k] - g : -g;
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
            if (pulled)
                solver.at (k, k) += pull[(std::size_t) k];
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
                store (line, from + t, l * (float) s);
            else
            {
                store (line, from + t, std::min (v, 5.0f * l) * (float) s);
                aimed[(std::size_t) left] = aimed[(std::size_t) k];
                pull[(std::size_t) left] = pull[(std::size_t) k];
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

/** Network and linear model as one estimate. The model says that the voice s has a small prediction error, A s, with the variance v; the network says s = y, and how far it may be
    trusted is seen where the samples are known: there it is wrong by r on the average, inside a gap by many times that. The most likely voice minimises

        |A s|^2 / v + |s - y|^2 / (kappa r)

    over the samples that were cut off, none below its level. That is the system the module solves already, with v / (kappa r) added to its diagonal. The network alone met the known
    samples beside a gap with a step; the model alone has to guess the height of a long peak. (Six voices with a sixth of their energy in the cut, estimated votes from 1 to 5: network
    3.3, model 3.7, both 4.3, the voice itself 4.3.) from .. until: the block that leaves next, for which the answer of the network is complete; what comes behind it is known as it
    came, and where it was cut, up to `known`, as the first solution says. */
void DeClip::settle (Channel& c, std::int64_t from, std::int64_t until, std::int64_t known) noexcept
{
    const double rate = std::max (1.0, fs / 48000.0);
    const int block = (int) (until - from), span = block + (int) std::lround (128 * rate), further = std::max (span, (int) std::min<std::int64_t> (known - from, (std::int64_t) std::lround (640 * rate)));
    const float* x = at (c.in, from);
    const float* first = at (c.out, from);
    int count = 0;
    bool any = false;
    for (int i = 0; i < span; ++i)
    {
        const int s = (int) c.sparse[(std::size_t) ((from + i) % lineSize)];
        if (s == 0)
            continue;
        any = any || i < block;
        unknown[(std::size_t) count] = i;
        sign[(std::size_t) count] = (signed char) s;
        limit[(std::size_t) count] = std::abs (x[i]);
        ++count;
    }
    for (int i = 0; i < further; ++i)
        store (c.settled, from + i, first[i]);
    if (! any)
        return;
    // How far the network is off where everybody can see it.
    const int back = (int) std::lround (1024 * rate);
    double error = 0.0;
    int seen = 0;
    for (int i = -back; i < block; ++i)
    {
        const auto t = (std::size_t) ((from + i) % lineSize);
        if (c.sparse[t] != 0.0f)
            continue;
        const double e = (double) x[i] - c.fused[t];
        error += e * e;
        ++seen;
    }
    const int past = std::min (memory, lineSize - further - 8);
    const float* y = at (c.settled, from);
    if (! ar.estimate (y - past, past + further, order, 1.0e-6))
        return;
    const double weight = ar.residualVariance() / (ZR_TUNED (clipTrust, 24.0) * error / std::max (1, seen) + 1.0e-14);
    for (int k = 0; k < count; ++k)
    {
        const int i = unknown[(std::size_t) k];
        aimed[(std::size_t) k] = c.fused[(std::size_t) ((from + i) % lineSize)];
        pull[(std::size_t) k] = i < block ? weight : 0.0;
    }
    solve (c.settled, from, span, count, true);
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
    choose (c, x, frameSize);
    for (int i = 0; i < frameSize; ++i)
    {
        const auto k = (std::size_t) i;
        const int s = mark[k];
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

/** Neural. The segment that ends at `end` as the autoregressive solution left it and as it came; the answer belongs to a segment
    some steps before it and is added up there. The network works on every channel for itself: each was clipped for itself. */
void DeClip::refine (int channels, std::int64_t end, const ModuleContext& context) noexcept
{
    const std::int64_t start = end - lane.size();
    std::array<const float*, kMaxChannels> rebuilt {}, came {};
    for (int c = 0; c < channels; ++c)
    {
        rebuilt[(std::size_t) c] = at (channel[(std::size_t) c].out, start);
        came[(std::size_t) c] = at (channel[(std::size_t) c].in, start);
    }
    // Since 0.3 it may change every sample. So it also has to say that there is something to repair: a recording it does not call bent leaves with the samples that were
    // cut off rebuilt, and nothing else. (What is loud and rough and was never clipped, a crowd, a machine, a drum, is where such a network can do harm.)
    const auto gate = [&] (SpectralFrame& f, const NeuralStage& stage) {
        if (stage.generation() < 3)
            return;
        // Only what has a pitch may raise the suspicion. Of clean voices the network calls less than 1 in 100 voiced steps bent, of clipped ones 3 in 4; in breaths, noise and the
        // silence before the first word it guesses (5 to 11 in 100, clipped or not), and one breath was enough to open the first two seconds of a good recording.
        const std::int64_t middle = end - stage.lag() * lane.hop() - lane.size() / 2 + toInput, near = (std::int64_t) (0.01 * fs);
        const float voicing = std::max ({ context.voice->at (middle - near).voicing, context.voice->at (middle).voicing, context.voice->at (middle + near).voicing });
        const float now = stage.presence() * (float) smoothstep (voicing, 0.3, 0.6);
        const double step = lane.hop() / fs;
        suspicion += (now - suspicion) * (float) (1.0 - std::exp (-step / (now > suspicion ? 0.03 : 2.0)));
        const float open = (float) smoothstep (suspicion, ZR_TUNED (clipOpen0, 0.4), ZR_TUNED (clipOpen1, 0.7));
        if (open > 0.0f)
            openUntil = end - stage.lag() * lane.hop();
        if (open >= 1.0f)
            return;
        for (int c = 0; c < f.channels; ++c)
        {
            float* re = f.re[(std::size_t) c];
            float* im = f.im[(std::size_t) c];
            const float* xr = stage.originalRe (c);
            const float* xi = stage.originalIm (c);
            for (int k = 0; k <= lane.size() / 2; ++k)
            {
                re[k] = xr[k] + open * (re[k] - xr[k]);
                im[k] = xi[k] + open * (im[k] - xi[k]);
            }
        }
    };
    lane.run (rebuilt, &came, channels, false, context, gate, [&] (int c, const float* v, int back) {
        for (int k = 0; k < lane.size(); ++k)
            channel[(std::size_t) c].fused[(std::size_t) ((start - back + k) % lineSize)] += v[k];
    });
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
void DeClip::note (const ModuleContext& context, std::int64_t from, std::int64_t until, std::int64_t shift) noexcept
{
    if (event.start < 0 || (until - event.end < (std::int64_t) (0.02 * fs) && from - event.start < (std::int64_t) (0.3 * fs)))
        return;
    DefectEvent e;
    e.type = DefectType::Clip;
    e.start = event.start + shift;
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
    settling = method == kNeural && p.choice (Param::Networks) == 0 && ZR_TUNED (clipSettle, 1.0) > 0.5;
    automatic = p.on (Param::ClipAuto);
    manual = (float) dbToGain (p.get (Param::ClipThreshold));
    const double severity = p.unit (Param::ClipSeverity);
    // How far below the level a sample may lie and still count as cut off. The exact level is known only where plateaus are flat to a hundredth of a
    // decibel: a wide margin gives good samples away there (0.3 dB of error, whatever the method; the older ones keep it as it was).
    margin = (float) (1.0 - dbToGain (-(0.02 + (method == kNeural ? ZR_TUNED (clipNear, 0.3) : 1.5) * severity * severity * severity)));
    const double rate = std::max (1.0, fs / 48000.0);
    order = (int) std::lround ((24.0 + 80.0 * p.unit (Param::ClipHarmonic)) * std::min (1.5, rate));
    memory = (int) std::lround ((2048.0 - 1792.0 * p.unit (Param::ClipTransient)) * rate);
    const float strength = (float) p.unit (Param::ClipStrength), gain = (float) dbToGain (p.get (Param::ClipOutput));
    const int shortest = std::max (3, (int) std::lround (3.0 * fs / 48000.0));
    iterations = method == 3 ? 20 : 40;
    repairedSamples = 0;
    double top = 0.0;
    toInput = context.inputTime - clock;

    int done = 0;
    while (done < n)
    {
        const int m = std::min ({ n - done, hop - fill, method == 2 || method == 3 ? frameHop - frameFill : hop, fusionHop - fusionFill, lane.hop() - laneFill });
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
                ch.blur[0].push (v);
                ch.blur[1].push (-v);
            }
        }
        unjudged += m;
        if (automatic && unjudged > (int) (0.1 * fs))
        {
            // The narrower the band, the further the filter has smeared the plateaus (measured from 22 down to 4 kHz).
            const double edge = context.voice->bandwidth() > 0.0f ? context.voice->bandwidth() : 24000.0;
            grow = edge < 9500.0 ? std::clamp ((int) std::lround (fs / 48000.0), 1, kGrow) : 0;
            blurMargin = edge < 8000.0 ? 2.1 + 0.9 * (8000.0 - std::max (edge, 4000.0)) / 4000.0 : (edge < 11500.0 ? 2.1 - 0.3 * (edge - 8000.0) / 3500.0 : (edge < 13000.0 ? 1.8 : (edge < 17000.0 ? 1.8 - 0.3 * (edge - 13000.0) / 1000.0 : 0.6)));
            const double t = unjudged / fs;
            unjudged = 0;
            for (int c = 0; c < channels; ++c)
                findBlurred (channel[(std::size_t) c], (float) std::exp (-t / 8.0), (float) std::exp (-t / 20.0));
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
        if (method == 2 || method == 3)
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
        laneFill += m;
        if (laneFill == lane.hop())
        {
            laneFill = 0;
            if (method == kNeural)
                refine (channels, clock - solved, context);
            if (settling)
                for (int c = 0; c < channels; ++c)
                    settle (channel[(std::size_t) c], clock - latency, clock - latency + lane.hop(), clock - reach);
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
            const float* common = at (ch.settled, first);
            // Plateaus as they were cut, or a threshold somebody has set: then it is known which samples are wrong.
            const bool everywhere = method == kNeural && lane.generation() >= 3 && automatic;
            const float ease = (float) (1.0 - std::exp (-1.0 / (0.005 * fs)));
            for (int i = 0; i < m; ++i)
            {
                float d = out[i] - in[i];
                bool cut = d != 0.0f; // one of the samples that are known to be wrong
                if (method >= 2)
                {
                    const float s = ch.sparse[(std::size_t) ((first + i) % lineSize)];
                    cut = cut || s != 0.0f;
                    if (method == 2)
                        d = s;
                    else if (cut)
                    {
                        // A clipped sample was at least as large as what is left of it.
                        const float v = settling ? common[i] : ch.fused[(std::size_t) ((first + i) % lineSize)];
                        d = (in[i] >= 0.0f ? std::max (v, in[i]) : std::min (v, in[i])) - in[i];
                    }
                    if (everywhere)
                    {
                        const bool wanted = ! ch.intact && first + i < openUntil;
                        ch.free += ease * ((wanted ? 1.0f : 0.0f) - ch.free);
                        if (! wanted && ch.free < 1.0e-4f)
                            ch.free = 0.0f; // nothing was bent: bit for bit what came in
                        d += ch.free * (ch.fused[(std::size_t) ((first + i) % lineSize)] - in[i] - d);
                    }
                }
                float y = in[i];
                if (d != 0.0f)
                {
                    y += strength * d;
                    const bool whole = everywhere && (ch.free > 0.5f || ! cut);
                    if (whole)
                        ch.recent = std::max (std::abs (in[i]), ch.recent * 0.99998f);
                    const float ratio = whole ? 1.0f + std::max (0.0f, std::abs (in[i] + d) - std::abs (in[i])) / std::max ({ std::abs (in[i]), 0.25f * ch.recent, 1.0e-4f })
                                              : std::abs (in[i] + d) / std::max (1.0e-6f, std::abs (in[i]));
                    if (whole)
                    {
                        // Every sample changes a little. What is worth telling is a peak that came back by more than half a decibel.
                        x[c][done + i] = gain == 1.0f ? y : y * gain;
                        if (context.detector[(std::size_t) c] != nullptr)
                            context.detector[(std::size_t) c][done + i] = d;
                        if (ratio < 1.06f)
                            continue;
                    }
                    ++repairedSamples;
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
    const float blurred = std::max (channel[0].soft[0], channel[0].soft[1]);
    const float level = automatic && blurred > 0.0f ? blurred : automatic ? std::max (channel[0].level[0].evidence >= kEnough ? channel[0].level[0].value : 0.0f, channel[0].level[1].evidence >= kEnough ? channel[0].level[1].value : 0.0f) : manual;
    meter.value.store ((float) powerToDb (level * level + 1.0e-12), std::memory_order_relaxed);
}

} // namespace zygote::repair
