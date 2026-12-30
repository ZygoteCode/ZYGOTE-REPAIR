#pragma once

#include "DSP/Zyda/Core/DelayLine.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/OnePole.h"

namespace zygote::dsp
{
/** ZLPE - temporal shaping of one reduction request so that it is aligned with the audio delayed
    by the lookahead L (docs/architecture/lookahead_engine.md).

    The request is split into a LEVEL part l[n] (dB the region needs if the frame is sibilance,
    already guarded by ZIG) and an event CONFIDENCE c[n] in [0, 1] (ZTPE). With lookahead the two
    are combined so that the confidence known up to L - A samples later counts for the whole event
    from its first sample ("event anticipation"):

        p[n]   = (l[s] + g[s] max(0, l[s + W] - l[s])) * max_{0 <= i <= W} c[s + i]
                 s = n - W, W = L - A; g[s] = 1 if the event is active anywhere in [s, s + G], G = 2 ms
               (level anticipation, 0.5.0: inside an event a rising request takes, from the event's
               start, the level it reaches W samples later, so the soft first milliseconds of a
               sibilant are not reduced less than the rest; g keeps it off the sound before the event)
        ramp   HoldAverage over A + 1 samples (running max + moving average): for a request that
               appears at sample s0, the reduction is reached in full exactly when s0 reaches the
               output, after a linear ramp over the A samples before it, and released only after
        hold   running maximum over the hold time, before the ramp
        L = 0  p[n] = l[n] c[n] and a one-pole attack (causal; the onset is partly missed by design)
        release one-pole on falling requests, time scaled at control rate (adaptive release)

    A = min(L, attack), or an adaptive length in Auto mode (the reported latency stays L). Only
    samples already in the buffer are used: lookahead is a delay, not a prediction. O(1) per
    sample, no allocation after prepare(). (The first version shaped the product l * c and saw
    only A samples ahead: with the default 1 ms attack and 5 ms lookahead an event onset was
    reduced by about a third of the steady-state value.) */
/** What every shaper of one lane sees ahead in the same way: the highest event confidence of the next
    W = L - A samples and whether the event is active within G = 2 ms (level anticipation). The shapers
    of a lane share one (0.5.0: computed once per sample instead of once per shaper). */
class ShaperAnticipation
{
public:
    static constexpr double kEventGateMs = 2.0; // G: an event is recognised about 2 ms after it starts

    void prepare (double sampleRate, int maxLookaheadSamples)
    {
        fs = sampleRate;
        confidenceMax.prepare (std::max (1, maxLookaheadSamples));
        activeMax.prepare (std::max (1, maxLookaheadSamples));
        activeDelay.prepare (std::max (1, maxLookaheadSamples));
        reset();
    }

    void reset() noexcept
    {
        confidenceMax.reset();
        activeMax.reset();
        activeDelay.reset();
        confidenceNow = confidenceAhead = gate = 0.0;
    }

    void configure (int lookaheadSamples, int rampSamples) noexcept
    {
        lookahead = std::clamp (lookaheadSamples, 0, activeDelay.capacity());
        window = lookahead - std::clamp (rampSamples, 0, lookahead);
        confidenceMax.setWindow (window);
        gateLength = std::clamp ((int) std::lround (kEventGateMs * 1.0e-3 * fs), 0, window);
        activeMax.setWindow (gateLength);
    }

    /** One sample: confidence of the current sidechain sample, and 1 while ZTPE holds an event. */
    void process (double confidence, double eventActive) noexcept
    {
        confidenceNow = clamp01 (confidence);
        if (lookahead > 0)
        {
            confidenceAhead = confidenceMax.process (confidenceNow);
            activeDelay.push (activeMax.process (eventActive));
            gate = activeDelay.read (window - gateLength); // event active within G after s
        }
    }

    double confidenceNow = 0.0, confidenceAhead = 0.0, gate = 0.0;

private:
    double fs = 48000.0;
    SlidingMax confidenceMax, activeMax;
    DelayLine activeDelay;
    int lookahead = 0, window = 0, gateLength = 0;
};

class GainShaper
{
public:
    /** maxRampSamples: longest ramp (0: as long as the lookahead). The moving average of the ramp is summed anew once per turn of
        its memory, so its length decides the last bits of the result: it must not change with the longest lookahead.
        shares: it is only ever processed with the anticipation of its lane, and needs no memory for one of its own. (All of a lane is copied, on the audio thread, when two channels that were the
        same part for the first time.) */
    void prepare (double sampleRate, int maxLookaheadSamples, int maxHoldSamples, int maxRampSamples = 0, bool shares = false)
    {
        fs = sampleRate;
        hold.prepare (std::max (1, maxHoldSamples));
        ramp.prepare (std::max (1, maxRampSamples > 0 ? maxRampSamples : maxLookaheadSamples));
        levelDelay.prepare (std::max (1, maxLookaheadSamples));
        own.prepare (sampleRate, shares ? 1 : maxLookaheadSamples);
        reset();
    }

    void reset() noexcept
    {
        hold.reset();
        ramp.reset();
        levelDelay.reset();
        own.reset();
        state = 0.0;
    }

    /** lookahead L and ramp A in samples (A <= L), hold in samples, times in seconds. */
    void configure (int lookaheadSamples, int rampSamples, int holdSamples, double attackSeconds, double releaseSeconds) noexcept
    {
        lookahead = std::clamp (lookaheadSamples, 0, levelDelay.capacity());
        rampLength = std::clamp (rampSamples, 0, lookahead);
        hold.setWindow (std::max (0, holdSamples));
        ramp.setWindow (rampLength);
        own.configure (lookahead, rampLength);
        baseAttack = std::max (attackSeconds, 0.0);
        aAttack = onePoleCoefficient (baseAttack * attackScale, fs);
        baseRelease = std::max (releaseSeconds, 0.0005);
        aRelease = std::exp (-1.0 / (baseRelease * releaseScale * fs));
        aOver = std::exp (-1.0 / ((rampLength > 0 ? 0.0004 : 0.0010) * fs));
    }

    /** Adaptive release: scales the release time; call at control rate. True if it changed (one exp). */
    bool setReleaseScale (double scale) noexcept
    {
        const double s = std::clamp (scale, 0.05, 8.0);
        if (s == releaseScale)
            return false;
        releaseScale = s;
        aRelease = std::exp (-1.0 / (baseRelease * releaseScale * fs));
        return true;
    }

    /** Adaptive attack (no-lookahead path only): scales the attack time; call at control rate. True if it changed. */
    bool setAttackScale (double scale) noexcept
    {
        const double s = std::clamp (scale, 0.05, 4.0);
        if (s == attackScale)
            return false;
        attackScale = s;
        aAttack = onePoleCoefficient (baseAttack * attackScale, fs);
        return true;
    }

    /** The shapers of a lane are configured alike: one computes, the others copy. */
    void copyRelease (const GainShaper& other) noexcept
    {
        releaseScale = other.releaseScale;
        aRelease = other.aRelease;
    }

    void copyAttack (const GainShaper& other) noexcept
    {
        attackScale = other.attackScale;
        aAttack = other.aAttack;
    }

    [[nodiscard]] int lookaheadSamples() const noexcept { return lookahead; }

    /** levelDb: guarded request of the current sidechain sample if it were sibilance;
        confidence: event confidence of that sample; eventActive: 1 while ZTPE holds an event (0 = no
        level anticipation). Returns the reduction for the output sample (dB). */
    double process (double levelDb, double confidence, double eventActive = 0.0) noexcept
    {
        own.process (confidence, eventActive);
        return process (levelDb, own);
    }

    /** The same with the anticipation shared by the shapers of a lane (configured like this one, and
        processed once for the current sample before the shapers). */
    double process (double levelDb, const ShaperAnticipation& a) noexcept
    {
        double v;
        if (lookahead > 0)
        {
            const double level = std::max (0.0, levelDb);
            levelDelay.push (level);
            const double now = levelDelay.read (lookahead - rampLength);
            v = (now + a.gate * std::max (0.0, level - now)) * a.confidenceAhead;
            v = ramp.process (hold.process (v));
            if (v > state)
                state = v; // the ramp is the attack
        }
        else
        {
            v = hold.process (std::max (0.0, levelDb) * a.confidenceNow);
            if (v > state)
                state = v + aAttack * (state - v);
        }
        if (v < state)
            state = v + aRelease * (state - v);
        // A release decays for ever: below 1e-6 dB (-138 dB of difference) it is zero, so that the
        // gain is exactly 1 and the engine stops computing it (reductionToGain).
        if (v == 0.0 && state < 1.0e-6)
            state = 0.0;
        return state;
    }

    /** Neural engine (0.6.0): the reduction already belongs to the sample that leaves the plug-in rampLength samples from
        now, nothing is left to anticipate. The ramp reaches it in full on that sample; without lookahead, the attack.
        over: the sibilant has ended, the sound after it is not to be touched; only the ramp is left of the release. */
    double processAligned (double reductionDb, bool over) noexcept
    {
        double v = hold.process (std::max (0.0, reductionDb));
        if (rampLength > 0)
            v = ramp.process (v);
        if (v > state)
            state = rampLength > 0 ? v : v + aAttack * (state - v);
        else
            state = v + (over ? aOver : aRelease) * (state - v);
        if (v < 1.0e-6 && state < 1.0e-6)
            state = 0.0;
        return state;
    }

    [[nodiscard]] double value() const noexcept { return state; }

private:
    double fs = 48000.0;
    SlidingMax hold;
    ShaperAnticipation own; // for a shaper used on its own
    HoldAverage ramp;
    DelayLine levelDelay;
    int lookahead = 0, rampLength = 0;
    double aAttack = 0.0, baseAttack = 0.001, baseRelease = 0.04, attackScale = 1.0;
    double aRelease = 0.0, releaseScale = 1.0, aOver = 0.0;
    double state = 0.0;
};

} // namespace zygote::dsp
