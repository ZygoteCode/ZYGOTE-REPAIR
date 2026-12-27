#include "DSP/Impulse/ImpulseRepair.h"

#include "DSP/Core/Simd.h"
#include "DSP/Core/Tune.h"

#include <cstring>

namespace zygote::repair
{
void ImpulseRepair::prepare (double sampleRate, int maxOrder, int maxWindow, int maxGap, int maxLatency, int maxHistory)
{
    fs = sampleRate;
    capacity = maxHistory + maxWindow + maxLatency + 64;
    const int localOrder = std::max (maxOrder, 128);
    for (auto& c : channel)
    {
        for (auto* v : { &c.x, &c.det, &c.e, &c.eb, &c.m })
            v->assign ((std::size_t) capacity, 0.0f);
        for (auto* v : { &c.input, &c.output, &c.listen })
            v->assign ((std::size_t) maxLatency, 0.0f);
    }
    model.prepare (maxOrder, capacity, maxGap * 2 + 64);
    for (auto& a : models)
        a.prepare (maxOrder, capacity, maxGap * 2 + 64);
    local.prepare (localOrder, capacity, maxGap * 2 + 64);
    stats.prepare (1024);
    solution.assign ((std::size_t) (maxGap * 2 + 64), 0.0);
    excitation.assign ((std::size_t) (maxGap * 2 + 64 + localOrder + 1), 0.0f);
    scratch.assign ((std::size_t) capacity, 0.0f);
    kept.assign (solution.size(), 0.0);
    observed.assign ((std::size_t) capacity, 0.0f);
    residue.assign ((std::size_t) capacity, 0.0f);
    energy.assign ((std::size_t) capacity + 1, 0.0);
    reset();
}

void ImpulseRepair::reset() noexcept
{
    for (auto& c : channel)
    {
        for (auto* v : { &c.x, &c.det, &c.e, &c.eb, &c.m, &c.input, &c.output, &c.listen })
            std::fill (v->begin(), v->end(), 0.0f);
        c.highPass.reset();
        c.lowPass.reset();
        c.lowPass2.reset();
        c.sigma = 0.0;
        c.repairedUntil = 0;
        c.budget = c.clicky = c.quietest = 0.0f;
        c.levelScale = 0.0;
        c.given = {};
    }
    fill = 0;
    received = 0;
    repaired = 0.0f;
}

void ImpulseRepair::configure (const ImpulseSettings& s) noexcept
{
    set = s;
    update (s);
    reset();
}

void ImpulseRepair::update (const ImpulseSettings& s) noexcept
{
    const int order = set.order, window = set.window, hop = set.hop, maxGap = set.maxGap, after = set.after, history = set.history, levelDelay = set.levelDelay;
    set = s;
    set.order = order;
    set.window = window;
    set.hop = hop;
    set.maxGap = maxGap;
    set.after = after;
    set.history = history;
    set.levelDelay = levelDelay;
    focus = set.lowHz > 25.0 || (set.highHz > 0.0 && set.highHz < 0.41 * fs);
    if (focus)
        for (auto& c : channel)
        {
            c.highPass.setParameters (std::max (set.lowHz, 5.0), kButterworthQ, fs);
            c.lowPass.setParameters (set.highHz > 0.0 ? std::min (set.highHz, 0.45 * fs) : 0.45 * fs, set.level ? 0.5412 : kButterworthQ, fs);
            c.lowPass2.setParameters (std::clamp (set.highHz, 20.0, 0.45 * fs), 1.3066, fs);
        }
}

/** Shifts the buffers by one hop and appends the new input. */
void ImpulseRepair::step (int channels) noexcept
{
    const int size = total(), hop = set.hop, keep = size - hop;
    received += hop;
    for (int k = 0; k < channels; ++k)
    {
        auto& c = channel[(std::size_t) k];
        for (auto* v : { &c.x, &c.det, &c.e })
            std::memmove (v->data(), v->data() + hop, sizeof (float) * (std::size_t) keep);
        std::copy (c.input.begin(), c.input.begin() + hop, c.x.begin() + keep);
        if (focus)
        {
            const bool low = set.highHz > 0.0 && set.highHz < 0.41 * fs;
            for (int i = 0; i < hop; ++i)
            {
                double v = c.highPass.process (c.input[(std::size_t) i]).hp;
                if (low)
                    v = c.lowPass.process (v).lp;
                if (set.level)
                    v = c.lowPass2.process (v).lp;
                c.det[(std::size_t) (keep + i)] = (float) v;
            }
        }
        else
            std::copy (c.input.begin(), c.input.begin() + hop, c.det.begin() + keep);
        c.repairedUntil = std::max (0, c.repairedUntil - hop);
    }
}

/** A burst alone in digital silence: after a gate, an edit, on a muted track. Every threshold is zero there, the event seems to be without end, and it used to stay: the one tick
    that everybody hears. Shorter than the longest event, and with nothing that moves on both sides for as long as the context of an event reaches, it is no voice. (Nothing that moves,
    not zeros: the engine takes the offset of a recording away, and what it takes glides on through the silence.) Returns the number of samples that were cleared. */
int ImpulseRepair::clearSilence (int k, int begin, int end) noexcept
{
    auto& c = channel[(std::size_t) k];
    const auto& x = c.x;
    const int size = total(), calm = set.lookahead() - set.maxGap - set.levelDelay;
    const auto moves = [&x] (int j) { return std::abs (x[(std::size_t) j] - x[(std::size_t) j - 1]) > 1.0e-6f; }; // -120 dBFS
    int cleared = 0;
    for (int i = std::max ({ begin, c.repairedUntil + 1, calm + 1 }); i < end && numEvents < kMaxEvents; ++i)
    {
        if (! moves (i))
            continue;
        int before = i - 1;
        while (before > i - calm && ! moves (before)) // in a recording that sounds this ends at once
            --before;
        if (before > i - calm)
            continue;
        int back = i; // the last sample that moved: there it is over
        for (int j = i + 1; j < size && j - back <= calm && back - i <= set.maxGap; ++j)
            back = moves (j) ? j : back;
        const float from = x[(std::size_t) i - 1], to = x[(std::size_t) back];
        if (back > i && back - i <= set.maxGap && back + calm < size && std::abs (to - from) < 1.0e-4f)
        {
            const int length = back - i;
            for (int j = 0; j < length; ++j)
                c.x[(std::size_t) (i + j)] = from + (to - from) * (float) (j + 1) / (float) (length + 1);
            std::fill (c.det.begin() + i, c.det.begin() + back + calm, 0.0f);
            events[(std::size_t) numEvents++] = { i - begin, length, k, 4.0f, 10.0f };
            cleared += length;
            c.repairedUntil = back;
        }
        i = back;
    }
    return cleared;
}

void ImpulseRepair::detectAndRepair (int channels, int period) noexcept
{
    const int size = total(), hop = set.hop, begin = set.history + set.window, end = begin + hop;
    int repairedSamples = 0;
    std::array<bool, 2> valid { false, false };

    for (int k = 0; k < channels; ++k)
    {
        auto& c = channel[(std::size_t) k];
        auto& a = models[(std::size_t) k];
        // Model over the most recent window (its older part is already repaired).
        valid[(std::size_t) k] = a.estimate (c.det.data() + size - set.window, set.window, set.order, 1.0e-7, set.level ? 0.0 : band);
        const int p = a.currentOrder();
        const int from = std::max (p, begin - hop);
        if (set.level)
        {
            // The envelope of the focus band is its own detector, aligned with the signal: one lobe per event whatever its
            // shape (the slope at the centre of the band stands for the quadrature part).
            const int d = set.levelDelay;
            const float slope = (float) (fs / (2.0 * kTwoPi * std::sqrt (std::max (set.lowHz, 10.0) * std::max (set.highHz, 20.0))));
            for (int j = 0; j < size; ++j)
            {
                const int at = j + d;
                float v = 0.0f;
                if (at + 1 < size)
                {
                    const float q = slope * (c.det[(std::size_t) at + 1] - c.det[(std::size_t) at - 1]);
                    v = std::sqrt (c.det[(std::size_t) at] * c.det[(std::size_t) at] + q * q);
                }
                c.e[(std::size_t) j] = c.eb[(std::size_t) j] = c.m[(std::size_t) j] = v;
            }
            // Its scale: half a second of memory, and never below a hundredth of the signal, so that the first sound
            // after silence is not an event by itself.
            stats.loadAbs (c.e.data(), size - d, std::max (1, (size - d) / 480));
            const double now = (double) stats.quantile (0.5) / 1.1774;
            const double hold = std::exp (-(double) hop / (0.5 * fs));
            double power = 0.0;
            for (int j = 0; j < size; ++j)
                power += (double) c.x[(std::size_t) j] * c.x[(std::size_t) j];
            c.levelScale = c.levelScale <= 0.0 ? now : hold * c.levelScale + (1.0 - hold) * now;
            c.sigma = std::max ({ c.levelScale, ZR_TUNED (levelFloor, 0.02) * std::sqrt (power / size), 1.0e-5 });
            continue;
        }
        a.residual (c.det.data() + from, size - from, c.e.data() + from);
        const int backEnd = size - p;
        a.backwardResidual (c.det.data() + from, backEnd - from, c.eb.data() + from);
        std::fill (c.eb.begin() + backEnd, c.eb.begin() + size, 0.0f);
        if (valid[(std::size_t) k])
        {
            stats.loadAbs (c.e.data() + p, size - p, std::max (1, (size - p) / 480));
            const double now = std::max ((double) stats.quantile (0.5) / 0.6745, 1.0e-9);
            const double hold = set.smoothing > 0.0f ? std::exp (-(double) hop / (0.25 * set.smoothing * fs)) : 0.0;
            c.sigma = c.sigma <= 0.0 ? now : std::max (now * 0.5, hold * c.sigma + (1.0 - hold) * now);
        }
        a.matchedFilter (c.e.data() + begin, size - begin, c.m.data() + begin);
    }

    const auto median = [this] (const std::vector<float>& v, int from, int to) {
        from = std::max (from, 0);
        if (to - from < 8)
            return 0.0f;
        stats.loadAbs (v.data() + from, to - from, std::max (1, (to - from) / 96));
        return stats.quantile (0.5) / 0.6745f;
    };

    // Leaky budget: no more than `density` of the samples over about 50 ms.
    const float refill = set.density * (float) hop;
    const float capacityOfBudget = (float) set.maxGap + set.density * (float) (0.05 * fs);
    for (int k = 0; k < channels; ++k)
    {
        auto& c = channel[(std::size_t) k];
        // A record that crackles has 6 to 50 ticks a second with four times the height that is asked for, a voice without any at most two. Where they come like that, the small ones
        // between them are ticks as well: 51 a second were found and 80 were there.
        const float crowded = set.crowd > 0.0f ? (float) smoothstep (c.clicky, ZR_TUNED (crowd0, 12.0), ZR_TUNED (crowd1, 48.0)) : 0.0f;
        c.budget = std::min (capacityOfBudget * (1.0f + 3.0f * crowded), c.budget + refill * (1.0f + 3.0f * crowded));
        c.clicky *= (float) std::exp (-hop / (4.0 * fs));
        if (set.silence)
            repairedSamples += clearSilence (k, begin, end);
        if (! valid[(std::size_t) k])
            continue;
        const auto& a = models[(std::size_t) k];
        const int p = a.currentOrder(), last = size - std::max (p, set.levelDelay); // end of the valid residuals
        // Candidates are found with the lower of the window scale and the scale around this step, and judged
        // with the scales on both sides of each event.
        const float global = (float) c.sigma;
        const float nearby = median (c.e, begin - 2 * hop, std::min (last, end + set.lookahead() / 2));
        const float sigma = std::max (set.level ? global : std::min (global, 1.15f * nearby), 1.0e-9f);
        loud = 1.0f; // against the quietest moment of the last seconds; what lies before the first sample of a recording is none
        if ((crowded > 0.0f || set.standOut > 0.0f) && received > 2 * size && sigma > 1.0e-7f)
        {
            c.quietest = c.quietest > 0.0f ? std::min (c.quietest * (float) std::exp (hop / (ZR_TUNED (crowdMemory, 8.0) * fs)), sigma) : sigma;
            loud = (float) smoothstep (std::log2 (sigma / c.quietest), ZR_TUNED (crowdNear, 0.5), ZR_TUNED (crowdFar, 1.5));
        }
        const float base = set.threshold * sigma * (1.0f - (set.crowd + loud * (set.crowdLoud - set.crowd)) * crowded);
        int i = std::max (begin, c.repairedUntil);
        while (i < end && numEvents < kMaxEvents)
        {
            float needed = base;
            if (set.link > 0.0f && channels == 2)
            {
                auto& other = channel[(std::size_t) (1 - k)];
                float peak = 0.0f;
                for (int j = std::max (begin, i - 4); j < std::min (last, i + 5); ++j)
                    peak = std::max (peak, std::abs (other.m[(std::size_t) j]));
                if (peak > set.threshold * (float) other.sigma)
                    needed *= 1.0f - 0.7f * set.link;
            }
            if (std::abs (c.m[(std::size_t) i]) <= needed)
            {
                ++i;
                continue;
            }
            // The matched filter answers up to p samples before the impulse: climb to its peak first.
            int peakAt = i;
            for (int j = i; j < std::min ({ last - 1, peakAt + p + 1, i + p + set.maxGap }); ++j)
                if (std::abs (c.m[(std::size_t) j]) > std::abs (c.m[(std::size_t) peakAt]))
                    peakAt = j;
            const float peak = std::abs (c.m[(std::size_t) peakAt]);

            // Extent and local scales: the forward residual marks the start against the scale before the event, the
            // backward residual marks the end against the scale after it. A region longer than the longest event
            // raises both thresholds until it fits: speech around a click is not click.
            int start = peakAt, stop = peakAt, length = 1;
            float scaleBefore = 0.0f, scaleAfter = 0.0f, raise = 1.0f;
            for (int pass = 0; pass < 9; ++pass)
            {
                const int span = std::max (set.after, (int) (ZR_TUNED (span, 3.0) * length));
                if (set.level)
                    scaleBefore = scaleAfter = sigma;
                else if (pass < 3)
                {
                    scaleBefore = median (c.e, start - span, start);
                    scaleAfter = median (c.eb, stop + 1, std::min (last, stop + 1 + span));
                }
                // The band-limited level rings around the event: only its main lobe counts, the region search does the rest.
                const float lobe = set.level ? (float) ZR_TUNED (lobe, 0.2) * peak : 0.0f;
                const float lowStart = std::max (lobe, raise * set.edge * std::max (scaleBefore, (float) ZR_TUNED (floor, 0.5) * sigma));
                const float lowStop = std::max (lobe, raise * set.edge * std::max (scaleAfter, (float) ZR_TUNED (floor, 0.5) * sigma));
                const int firstAllowed = std::max (peakAt - 2 * set.maxGap, std::max (c.repairedUntil, p + 1));
                const int lastAllowed = std::min (last - 2, peakAt + 2 * set.maxGap);
                start = stop = peakAt;
                for (int j = peakAt, quiet = 0; j >= firstAllowed && quiet <= set.mergeGap; --j)
                {
                    if (std::abs (c.e[(std::size_t) j]) > lowStart)
                    {
                        start = j;
                        quiet = 0;
                    }
                    else
                        ++quiet;
                }
                for (int j = peakAt, quiet = 0; j <= lastAllowed && quiet <= set.mergeGap; ++j)
                {
                    if (std::abs (c.eb[(std::size_t) j]) > lowStop)
                    {
                        stop = j;
                        quiet = 0;
                    }
                    else
                        ++quiet;
                }
                const int now = stop - start + 1;
                const bool same = now == length;
                length = now;
                if (length > set.maxGap)
                    raise *= 1.7f;
                else if (same || pass >= 2)
                    break;
            }
            if (set.level)
            {
                // The band is too narrow to show the length of the event: the region search starts from its centre.
                length = std::max (3, (int) (0.6 * set.maxGap));
                start = std::max (peakAt - length / 2, std::max (c.repairedUntil, p + 1));
                stop = start + length - 1;
            }
            if (start >= end)
                break; // belongs to the next step
            const bool tooLong = length > set.maxGap;

            // Judgement: between the calmer and the busier side, closer to the busier one as the transient protection
            // rises. An onset is followed by a high residual, a click is not.
            const float calm = std::min (scaleBefore, scaleAfter), busy = std::max (scaleBefore, scaleAfter);
            float multiplier = std::max (1.0f, (calm + (float) (ZR_TUNED (busy0, 0.35) + ZR_TUNED (busy1, 0.65) * std::min (set.transient, 1.0f)) * (busy - calm)) / sigma);
            if (set.transient > 0.0f && ! set.level)
            {
                const int span = std::max (8, std::min (stop + 1 + set.after, last) - stop - 1);
                double before = 1.0e-14, behind = 1.0e-14;
                for (int j = std::max (0, start - span); j < start; ++j)
                    before += (double) c.det[(std::size_t) j] * c.det[(std::size_t) j];
                for (int j = stop + 1; j < std::min (stop + 1 + span, size); ++j)
                    behind += (double) c.det[(std::size_t) j] * c.det[(std::size_t) j];
                const double rise = powerToDb (behind) - powerToDb (before);
                // The release of a P, T or K is a click by nature. It comes out of silence and something louder goes on
                // after it; the ring of a true click dies away. It lasts a millisecond or two, most clicks less. Medians: a tick nearby must not hide the silence.
                const float silence = median (c.det, std::max (0, start - span), start), later = median (c.det, stop + 1 + span / 2, std::min (stop + 1 + span, size));
                const double enough = ZR_TUNED (onset0, 18.0) - ZR_TUNED (onsetLong, 6.0) * clamp01 ((length / fs - 0.0006) / 0.0006);
                const double onset = ! set.consonants ? 0.0 : std::max (0.0, 20.0 * std::log10 ((later + 1.0e-7) / (silence + 1.0e-7)) - enough);
                multiplier *= 1.0f + set.transient * (float) (onset * ZR_TUNED (onset1, 1.0));
                multiplier *= 1.0f + set.transient * (float) (std::max (0.0, rise - ZR_TUNED (rise0, 5.0)) * ZR_TUNED (rise1, 0.22));
            }
            if (set.level)
            {
                // A thump stands alone. A low voice puts one lobe per period into the band: similar lobes shortly before
                // or after mean programme.
                const auto largest = [&c] (int from, int to) {
                    float v = 0.0f;
                    for (int j = std::max (from, 0); j < to; ++j)
                        v = std::max (v, std::abs (c.e[(std::size_t) j]));
                    return v;
                };
                const int near = std::max (1, (int) (0.012 * fs)), far = (int) (0.07 * fs);
                const float around = std::max (largest (peakAt - far, std::min (start, peakAt - near)), largest (std::max (stop, peakAt + near), last));
                multiplier *= 1.0f + 12.0f * std::max (set.transient, 0.1f) * (float) smoothstep (around / std::max (peak, 1.0e-9f), ZR_TUNED (alone0, 0.3), ZR_TUNED (alone1, 0.7));
            }
            // Pulses that repeat with the pitch period, or a dense series of similar peaks, are programme.
            if (set.periodic > 0.0f)
            {
                const auto largest = [&c] (int from, int to) {
                    float v = 0.0f;
                    for (int j = std::max (from, 0); j < to; ++j)
                        v = std::max (v, std::abs (c.e[(std::size_t) j]));
                    return v;
                };
                const float own = std::max (largest (start, stop + 1), 1.0e-12f);
                if (period > 0)
                {
                    const int slack = std::max (3, period / 8);
                    const float one = largest (start - period - slack, start - period + slack);
                    const float two = largest (start - 2 * period - slack, start - 2 * period + slack);
                    const float similar = std::max (std::min (one, two), 0.6f * one) / own;
                    multiplier *= 1.0f + set.periodic * (float) (ZR_TUNED (period1, 5.0) * smoothstep (similar, ZR_TUNED (period2, 0.15), ZR_TUNED (period3, 0.5)));
                }
                else
                {
                    // Four neighbouring segments of 5 ms: how many hold a similar peak.
                    const int seg = std::max (16, (int) (0.005 * fs));
                    int similar = 0;
                    for (int s = 1; s <= 4; ++s)
                        similar += largest (start - s * seg - 8, start - (s - 1) * seg - 8) > 0.45f * own ? 1 : 0;
                    multiplier *= 1.0f + set.periodic * (float) (ZR_TUNED (repeat, 0.5) * similar);
                }
            }
            if (tooLong || peak <= needed * multiplier || c.budget < (float) length)
            {
                i = std::max (i, std::min (peakAt, stop)) + 1;
                continue;
            }

            const int extend = (int) std::lround (set.widen * (2.0 + 0.5 * length));
            start = std::max (start - extend, std::max (c.repairedUntil, p + 1));
            stop = std::min (stop + extend, last - 2);
            length = std::min (stop - start + 1, set.maxGap + 2 * extend);
            standsOut = peak / std::max (needed, 1.0e-12f);
            const double evidence = length > 0 ? repair (c, start, length, std::max (sigma, 0.5f * (scaleBefore + scaleAfter)), ZR_TUNED (evidence, 0)) : -1.0;
            if (evidence > 0.0)
            {
                auto& ev = events[(std::size_t) numEvents++];
                ev = { start - begin, length, k, peak / std::max (needed, 1.0e-12f), (float) evidence };
                if (set.crowd > 0.0f && peak > 4.0f * set.threshold * sigma)
                    c.clicky += 1.0f;
                repairedSamples += length;
                c.budget -= (float) length;
                c.repairedUntil = start + length;
            }
            else
                length = 0;
            i = std::max ({ i + 1, start + length, length == 0 ? std::min (peakAt, stop) + 1 : 0 });
        }
    }

    // Output: the step that is now complete.
    for (int k = 0; k < channels; ++k)
    {
        auto& c = channel[(std::size_t) k];
        std::copy (c.x.begin() + begin, c.x.begin() + end, c.output.begin());
        for (int i = 0; i < hop; ++i)
            c.listen[(std::size_t) i] = c.e[(std::size_t) (begin + i)];
    }
    repaired = (float) repairedSamples / (float) (hop * std::max (1, channels));
}

/** The step with events that were given: no model of every step, no residuals, nothing to find. */
void ImpulseRepair::repairGiven (int channels) noexcept
{
    const int size = total(), hop = set.hop, begin = set.history + set.window, end = begin + hop;
    int repairedSamples = 0;
    for (int k = 0; k < channels; ++k)
    {
        auto& c = channel[(std::size_t) k];
        // The earliest one first: what is repaired is known ground for the next.
        for (;;)
        {
            Channel::Given* first = nullptr;
            for (auto& g : c.given)
                if (g.length > 0 && g.start - (received - size) < end + kLead && (first == nullptr || g.start < first->start))
                    first = &g;
            if (first == nullptr)
                break;
            const int at = (int) std::max<std::int64_t> (first->start - (received - size), 0);
            c.repairedUntil = std::max (c.repairedUntil, begin); // what is out is out
            int start = std::max (at, c.repairedUntil), length = std::min (at + first->length - start, set.maxGap);
            first->length = 0;
            if (length < 3 || numEvents >= kMaxEvents || start + length + 8 >= size)
                continue;
            if (! models[(std::size_t) k].estimate (c.x.data() + size - set.window, set.window, set.order, 1.0e-7))
                continue; // silence
            standsOut = 1.0e9f;
            if (const double evidence = repair (c, start, length, 0.0f, ZR_TUNED (givenEvidence, 0)); evidence > 0.0)
            {
                events[(std::size_t) numEvents++] = { start - begin, length, k, 1.0f, (float) evidence };
                repairedSamples += length;
                c.repairedUntil = std::max (c.repairedUntil, start + length);
            }
        }
        std::copy (c.x.begin() + begin, c.x.begin() + end, c.output.begin());
        for (int i = 0; i < hop; ++i)
            c.listen[(std::size_t) i] = 0.0f;
    }
    repaired = (float) repairedSamples / (float) (hop * std::max (1, channels));
}

/** Repairs the event found in x[start, start + length). The disturbance is modelled as additive noise of unknown power
    on top of an autoregressive signal, so every candidate region has an exact marginal likelihood: the region is
    moved to its maximum, and the same number says how much better a click explains the samples than no click.
    Returns that log-likelihood ratio, or a negative value when nothing was changed. */
double ImpulseRepair::repair (Channel& c, int& start, int& length, float scale, double needed) noexcept
{
    float* x = c.x.data();
    const int size = total();
    const int capacityOfGap = (int) solution.size() - 1;
    if (length > capacityOfGap)
        return -1.0;

    // Model of the surroundings with a generous region bridged, so that nothing of the event leaks into it.
    const int margin = set.level ? (set.maxGap - length) / 2 + 4 : std::min (6 + length / 2, set.maxGap / 2 + 4);
    const int low = std::max ({ start - margin, c.repairedUntil, 4 });
    const int high = std::min ({ start + length + margin, size - 4, low + capacityOfGap });
    ArModel& a = prepareModel (c, low, high - low, length);
    const int p = a.currentOrder();
    if (p < 1 || low <= p || start + length + p >= size)
        return fallback (c, start, length);

    // Power of what the model cannot predict in the signal itself.
    const int context = std::min (low - p, (int) (0.0125 * fs));
    a.residual (x + low - context, context, residue.data());
    double power = 0.0;
    for (int i = 0; i < context; ++i)
        power += (double) residue[(std::size_t) i] * residue[(std::size_t) i];
    power = std::max ({ power / std::max (1, context) * (excited ? unexplained : 1.0), (double) scale * scale * 0.25, 1.0e-14 });

    // Residual of the untouched samples (minus the expected excitation) and its running energy.
    const int span = std::min (high + p, size) - low;
    a.residual (x + low, span, observed.data());
    if (excited)
        for (int i = 0; i < span; ++i)
            observed[(std::size_t) i] -= excitation[(std::size_t) i];

    // Somebody else has found the event: what surprises most there belongs to it. Without this the search may leave out the spike at its beginning, take it for a part of the voice,
    // and what is laid behind it swings as far as the spike.
    int core = -1;
    if (set.given)
        for (int i = start; i < start + length; ++i)
            if (core < 0 || std::abs (observed[(std::size_t) (i - low)]) > std::abs (observed[(std::size_t) (core - low)]))
                core = i;

    const int effort = std::clamp (1400 / std::max (length, 1), 3, set.level ? 20 : 12);
    const int iterations = length <= 64 ? 5 : 3;
    const auto evaluate = [&] (int from, int count) {
        // Log-likelihood ratio of "a disturbance on [from, from + count)" against "no disturbance".
        if (from < low || from + count > high || count < 1 || from + count + p >= size || (core >= 0 && (core < from || core >= from + count)))
            return -1.0e30;
        const float* extra = excited ? excitation.data() + (from - low) : nullptr;
        if (! a.interpolate (x + from, count, solution.data(), extra))
            return -1.0e30;
        const double burst = a.estimateBurst (x + from, count, solution.data(), extra, power, 0.0, iterations);
        if (burst < 0.0)
            return -1.0e30;
        const double ratio = std::max (a.lastRatio(), 1.0e-12);
        // Energies over the samples the region influences.
        std::copy (x + from - p, x + from + count + p, scratch.begin());
        double moved = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double d = x[from + i] - solution[(std::size_t) i];
            moved += d * d;
            scratch[(std::size_t) (p + i)] = (float) solution[(std::size_t) i];
        }
        const int reach = std::min (count + p, low + span - from);
        a.residual (scratch.data() + p, reach, residue.data());
        double gain = 0.0;
        for (int i = 0; i < reach; ++i)
        {
            const double before = observed[(std::size_t) (from - low + i)];
            const double after = (double) residue[(std::size_t) i] - (extra != nullptr ? extra[i] : 0.0f);
            gain += before * before - after * after;
        }
        return 0.5 * (gain / power - moved * ratio / power + count * std::log (ratio) - a.lastLogDeterminant());
    };

    double best = evaluate (start, length);
    int from = start, count = length;
    if (set.level)
        for (const double share : { 0.3, 0.45, 0.95 })
        {
            const int other = std::max (3, (int) (share * set.maxGap)), at = start + (length - other) / 2;
            const double v = evaluate (at, other);
            if (v > best)
            {
                best = v;
                from = at;
                count = other;
            }
        }
    // Hill climbing on both ends with shrinking steps.
    int step = std::max (1, length / 3);
    for (int used = 1; used < effort && step >= 1;)
    {
        const int candidates[4][2] = { { from, count + step }, { from, count - step }, { from - step, count + step }, { from + step, count - step } };
        bool moved = false;
        for (const auto& k : candidates)
        {
            if (k[1] < 1 || k[1] > capacityOfGap)
                continue;
            const double v = evaluate (k[0], k[1]);
            ++used;
            if (v > best + 0.5)
            {
                best = v;
                from = k[0];
                count = k[1];
                moved = true;
                break;
            }
        }
        if (! moved)
            step = step > 1 ? step / 2 : 0;
    }
    if (best < needed)
        return -1.0;
    // The longer an event, the more it has to stand out. Three quarters of what was changed in voices without any click were long, weak events: rough
    // glottal pulses and the ends of plosives, one to three milliseconds and hardly above the threshold. True clicks are short or strong. With these figures 57 of 100 false
    // events stay in 64 voices, and in none of nine recordings with clicks less is taken out than without the rule; asking for more lost two clicks that everybody hears.
    // (Where a recording has no highs every click is long and weak: there this says nothing.)
    // A voice without any click and an old record are not the same place: where many have been seen that nobody could doubt, the weak ones are clicks as well.
    if (set.standOut > 0.0f && band == 0.0)
    {
        // Nor is a pause: there a weak one is heard, and nothing is there that could be taken for one.
        const double doubt = (1.0 - smoothstep (c.clicky, ZR_TUNED (clicky0, 2.0), ZR_TUNED (clicky1, 6.0))) * (ZR_TUNED (standQuiet, 1.0) > 0.5 ? loud : 1.0);
        const double asked = std::min (ZR_TUNED (standCap, 3.0), set.standOut * (ZR_TUNED (standBase, 1.25) + 1000.0 * count / fs / ZR_TUNED (standLength, 0.78)));
        if (standsOut >= std::exp2 (asked))
            c.clicky += 1.0f;
        else if (standsOut < std::exp2 (doubt * asked))
            return -1.0;
    }

    const float* extra = excited ? excitation.data() + (from - low) : nullptr;
    if (! a.interpolate (x + from, count, solution.data(), extra))
        return -1.0;
    if (set.replace < 1.0f)
        a.estimateBurst (x + from, count, solution.data(), extra, power, set.replace, 6);
    if (set.given)
    {
        // A click comes on top of the voice, and the two know nothing of each other: together they are as strong as both. What is laid there and what is taken away for it are each
        // other's mirror image where the model invents something: then nothing is touched.
        double was = 0.0, both = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double v = x[from + i], y = solution[(std::size_t) i];
            was += v * v;
            both += y * y + (v - y) * (v - y);
        }
        if (was < ZR_TUNED (givenOpposed, 0.5) * both)
            return -1.0;
    }
    if (set.texture > 0.0f && set.replace > 0.0f)
    {
        // A replaced region is smoother than the signal: give back a part of the unpredictable power.
        const float amount = (float) std::sqrt (power) * set.texture * set.replace;
        for (int i = 0; i < count; ++i)
        {
            float g = 0.0f;
            for (int j = 0; j < 4; ++j)
            {
                random = random * 1664525u + 1013904223u;
                g += (float) (random >> 8) * (1.0f / 16777216.0f) - 0.5f;
            }
            solution[(std::size_t) i] += g * 1.732f * amount * std::sqrt (a.interpolationVariance (i));
        }
    }
    start = from;
    length = count;
    apply (c, start, length);
    return best;
}

/** Bridge without a model (start-up, silence before the event). */
double ImpulseRepair::fallback (Channel& c, int start, int length) noexcept
{
    bridge (c.x.data(), start, length, solution.data());
    apply (c, start, length);
    return 1.0;
}

void ImpulseRepair::apply (Channel& c, int start, int length) noexcept
{
    float* x = c.x.data();
    // A long gap in a signal the model hardly knows can come back many times too loud. What was under a disturbance was not much
    // louder than its surroundings, and never louder than both together.
    float around = 0.0f;
    const int span = length + 64;
    for (int i = std::max (0, start - span); i < start; ++i)
        around = std::max (around, std::abs (x[i]));
    for (int i = start + length; i < std::min (total(), start + length + span); ++i)
        around = std::max (around, std::abs (x[i]));
    for (int i = 0; i < length; ++i)
    {
        const double most = std::max (4.0 * around, (double) std::abs (x[start + i])), target = std::clamp (solution[(std::size_t) i], -most, most);
        if (! std::isfinite (target))
            continue;
        const float change = set.reduction * (float) (target - x[start + i]);
        x[start + i] += change;
        c.det[(std::size_t) (start + i)] += focus ? 0.0f : change;
    }
}

/** Cubic Hermite bridge over x[start, start + length). */
void ImpulseRepair::bridge (const float* x, int start, int length, double* out) const noexcept
{
    const int size = total();
    const float a0 = x[start - 1], b0 = x[std::min (size - 1, start + length)];
    const float sa = 0.5f * (x[start - 1] - x[std::max (0, start - 3)]);
    const float sb = 0.5f * (x[std::min (size - 1, start + length + 2)] - b0);
    const float span = (float) (length + 1);
    for (int i = 0; i < length; ++i)
    {
        const float t = (float) (i + 1) / span, t2 = t * t, t3 = t2 * t;
        out[i] = (2 * t3 - 3 * t2 + 1) * a0 + (t3 - 2 * t2 + t) * sa * span + (-2 * t3 + 3 * t2) * b0 + (t3 - t2) * sb * span;
    }
}

/** Model of the signal around x[low, low + count) with that region bridged; also the expected excitation. */
ArModel& ImpulseRepair::prepareModel (Channel& c, int low, int count, int eventLength) noexcept
{
    ArModel& detection = models[&c == &channel[0] ? 0 : 1];
    excited = false;
    if (! set.refine)
        return detection;
    float* x = c.x.data();
    const int size = total(), span = std::min (size, set.window + set.lookahead());
    // No more coefficients than the window supports and than there are samples after the region.
    const int known = std::min (size - low - count - 4, low - 4);
    const int order = std::max (2, std::min ({ std::max (2 * eventLength + 16, set.order), 128, set.window / 6, known }));
    bridge (x, low, count, kept.data());
    for (int i = 0; i < count; ++i)
        std::swap (x[low + i], scratch[(std::size_t) i] = (float) kept[(std::size_t) i]);
    const bool ok = local.estimate (x + size - span, span, order, 1.0e-8, set.level ? 0.0 : band);
    if (ok && set.history > 0 && eventLength >= 4)
        excited = periodicExcitation (x, low, count, local);
    for (int i = 0; i < count; ++i)
        x[low + i] = scratch[(std::size_t) i];
    return ok ? local : detection;
}

/** Expected excitation inside a gap: the model residual one pitch period earlier, through three fitted taps. The lag
    is the best match of the waveform on both sides of the gap, so no extra look-ahead is needed. Returns false when
    the signal does not repeat. */
bool ImpulseRepair::periodicExcitation (const float* x, int start, int length, const ArModel& a) noexcept
{
    const double r = fs / 48000.0;
    const int size = total(), p = a.currentOrder();
    const int before = (int) (480 * r), after = std::clamp (size - start - length, 0, (int) (170 * r));
    const int minLag = std::max ((int) (120 * r), length + 20), maxLag = std::min ((int) (1000 * r), start - before - p - 3);
    if (maxLag < minLag + 16)
        return false;

    const int first = start - before - maxLag, stop = start + length;
    energy[0] = 0.0;
    for (int i = 0; i < stop + after - first; ++i)
        energy[(std::size_t) i + 1] = energy[(std::size_t) i] + (double) x[first + i] * x[first + i];
    const auto power = [&] (int from, int to) { return energy[(std::size_t) (to - first)] - energy[(std::size_t) (from - first)]; };
    const double own = power (start - before, start) + power (stop, stop + after);
    if (own < 1.0e-12)
        return false;
    const auto match = [&] (int lag) {
        const double e = power (start - before - lag, start - lag) + power (stop - lag, stop + after - lag);
        const double c = dot (x + start - before, x + start - before - lag, before) + dot (x + stop, x + stop - lag, after);
        return c / std::sqrt (own * e + 1.0e-18) - 5.0e-5 * lag / r;
    };
    const int stride = std::max (1, (int) (3 * r));
    int lag = minLag;
    double best = -2.0;
    for (int l = minLag; l <= maxLag; l += stride)
        if (const double m = match (l); m > best)
        {
            best = m;
            lag = l;
        }
    for (int l = std::max (minLag, lag - stride + 1), top = std::min (maxLag, lag + stride - 1); l <= top; ++l)
        if (const double m = match (l); m > best)
        {
            best = m;
            lag = l;
        }
    if (best < 0.4)
        return false;

    // Residual from one lag before the matching window up to the last known sample.
    const int low = start - before - lag - 2;
    a.residual (x + low, stop + after - low, residue.data());
    const auto e = [&] (int n) { return (double) residue[(std::size_t) (n - low)]; };
    double g[3][4] = {};
    const auto accumulate = [&] (int from, int to) {
        for (int n = from; n < to; ++n)
        {
            const double v[4] = { e (n - lag - 1), e (n - lag), e (n - lag + 1), e (n) };
            for (int i = 0; i < 3; ++i)
                for (int j = i; j < 4; ++j)
                    g[i][j] += v[i] * v[j];
        }
    };
    accumulate (start - before, start);
    accumulate (stop + p, stop + after);
    double whole = 1.0e-16;
    for (int n = start - before; n < start; ++n)
        whole += e (n) * e (n);
    for (int n = stop + p; n < stop + after; ++n)
        whole += e (n) * e (n);
    const double projection[3] = { g[0][3], g[1][3], g[2][3] };
    for (int i = 0; i < 3; ++i)
        g[i][i] = g[i][i] * 1.02 + 1.0e-16;
    g[1][0] = g[0][1];
    g[2][0] = g[0][2];
    g[2][1] = g[1][2];
    for (int i = 0; i < 3; ++i) // elimination: diagonally loaded, positive definite
        for (int k = i + 1; k < 3; ++k)
        {
            const double f = g[k][i] / g[i][i];
            for (int j = i; j < 4; ++j)
                g[k][j] -= f * g[i][j];
        }
    double tap[3];
    for (int i = 2; i >= 0; --i)
    {
        tap[i] = g[i][3];
        for (int j = i + 1; j < 3; ++j)
            tap[i] -= g[i][j] * tap[j];
        tap[i] /= g[i][i];
    }
    unexplained = std::clamp (1.0 - (tap[0] * projection[0] + tap[1] * projection[1] + tap[2] * projection[2]) / whole, 0.05, 1.0);
    for (int i = 0; i < length + p; ++i)
    {
        const int n = start + i - lag;
        excitation[(std::size_t) i] = (float) (tap[0] * e (n - 1) + tap[1] * e (n) + tap[2] * e (n + 1));
    }
    return true;
}

} // namespace zygote::repair
