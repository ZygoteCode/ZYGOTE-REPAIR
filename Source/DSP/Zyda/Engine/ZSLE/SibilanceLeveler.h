#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"
#include "DSP/Zyda/Core/DelayLine.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/OnePole.h"
#include "DSP/Zyda/Filtering/Svf.h"
#include "DSP/Zyda/Engine/ZTPE/EventTracker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace zygote::dsp
{
/** ZSLE - Sibilance Level Engine ("S Leveler", docs/architecture/sibilance_leveler.md).

    Instead of a threshold the user says how loud the sibilants should be against the voice; every
    sibilant is brought there with ONE gain, as an engineer does by hand with clip gain:

        gain = level - wanted,   wanted = target + (1 - evenness) (level - typical)

    clipped to [-lift, max reduction]. `level` is the mean high-band level of the whole sibilant
    against the voice, which is only known when the sound is over, so it is predicted while the
    sound grows, from what has been measured so far and from what this voice usually does:

        level(age) = w m + (1 - w) typical + b,    w(age) = 1 - 0.55 e^(-age / 21 ms)
        b(age) = -3.2 + 6.4 e^(-age / 27 ms),      m = highest 4 ms level so far

    (w and b fitted on 1096 sibilants of 14 real voices; error 3.0 dB after 10 ms, 1.9 dB after
    30 ms). `typical` is the median of the last 20 sibilants.

    The voice reference is this class's own: the mean POWER of the voiced frames over about one
    second. The dB average used by the threshold stage wanders by 5 dB (rms) around the level of
    the vowels next to a sibilant, the power average by 2.6 dB.

    Long lookahead (0.5.0, "Listen Ahead"): the processor delays the audio by D more, so each
    sibilant can be heard to its end before it leaves. The leveler then keeps a timeline of
    segments, one per sibilant, in input samples: the gain of a segment is the predicted one while
    the sibilant sounds, the exact one when it ends (level = mean high-band power of the whole
    sound), and until the segment starts to leave it is refined with the voice heard AFTER it:

        reference = power mean of the voice before and of the voiced frames after the sibilant

    so loud and soft sibilants are judged against the voice around them, as by ear. A segment is
    frozen when its first sample reaches the output ramp; the output stage only reads it.

    Runs at the control rate on the features of one analysis channel; no allocation. */
class SibilanceLeveler
{
public:
    struct Config
    {
        double targetDb = -12.0;        // "S Level": wanted level of the sibilants re the voice
        double evenness = 1.0;          // 1: every sibilant on the target; 0: only the typical one
        double liftDb = 3.0;            // most a soft sibilant may be raised
        double maxReductionDb = 18.0;
    };

    static constexpr double kTypicalPriorDb = -8.5; // median of real read speech, until three sibilants are heard
    static constexpr int kHistory = 20;
    static constexpr double kPauseMs = 300.0;

    void prepare (double controlRateHz) noexcept
    {
        dtMs = 1000.0 / controlRateHz;
        aVoice = onePoleCoefficient (1.0, controlRateHz);
        aShort = onePoleCoefficient (0.004, controlRateHz);
        reset();
    }

    void reset() noexcept
    {
        segmentCount = segmentHead = 0;
        nextSegmentId = 1;
        moments.fill ({});
        momentCount = studioLast = 0;
        studioOpen = false;
        studioPower = studioMs = studioProbability = studioLoss = 0.0;
        startedStep = finishedStep = finishedValid = sibilantStep = false;
        voicedStepPower = quietMs = 0.0;
        voicePower = shortPower = 0.0;
        voiceValid = inEvent = false;
        historyCount = historyWrite = 0;
        ageMs = top = latch = energy = energyMs = 0.0;
        referenceDb = plateau = kFloorDb;
        typical = kTypicalPriorDb;
        gain = excess = gateValue = level = 0.0;
        finished = 0;
        lastLevel = lastGain = 0.0;
    }

    /** Follows the voice level; call once per control step, before update(). pauseDb: when nothing louder than this has sounded
        for kPauseMs it is a pause, and what is heard in it is nobody's voice (Neural engine: the hum of a room is periodic too,
        and in a long break it would become the reference). */
    void trackVoice (const SibilanceFeatures& f, double pauseDb = -1.0e9) noexcept
    {
        quietMs = f.levelDb > pauseDb ? 0.0 : quietMs + dtMs;
        const double hf = dbToPower (f.hfDb);
        shortPower = hf + aShort * (shortPower - hf);
        voicedStepPower = 0.0;
        if (f.periodicity > 0.6 && f.levelDb > f.hfFloorDb + 10.0 && quietMs < kPauseMs)
        {
            const double p = dbToPower (f.levelDb);
            voicedStepPower = p;
            voicePower = voiceValid ? p + aVoice * (voicePower - p) : p;
            voiceValid = true;
        }
    }

    [[nodiscard]] bool hasVoice() const noexcept { return voiceValid; }
    [[nodiscard]] double voicePowerMean() const noexcept { return voicePower; }

    /** One control step. voiceMeanPower: this channel's voicePowerMean(), or one shared by linked
        channels; plosive: probability that the frame is a stop burst. Before any voice has been
        heard there is nothing to compare with: no gain. */
    void update (const SibilanceFeatures& f, const EventTracker& t, double voiceMeanPower, const Config& c, double plosive = 0.0) noexcept
    {
        startedStep = finishedStep = sibilantStep = false;
        if (! t.isActive() || ! voiceValid)
        {
            if (inEvent)
                finish();
            gateValue = 0.0; // the gain stays, the gate closes
            return;
        }
        if (! inEvent)
        {
            inEvent = true;
            startedStep = true;
            ageMs = top = latch = energy = energyMs = 0.0;
            referenceDb = powerToDb (voiceMeanPower);
            typical = typicalLevel();
        }
        ageMs += dtMs;
        top = std::max (top, shortPower);
        plateau = powerToDb (top);
        latch = std::max (latch, std::min (1.0, t.confidence() / 0.75));
        const double p = t.smoothedProbability();
        lastProbability = p;
        if (p > 0.4)
        {
            energy += dbToPower (f.hfDb) * dtMs;
            energyMs += dtMs;
            sibilantStep = true;
        }

        const double w = 1.0 - 0.55 * std::exp (-ageMs / 21.0);
        level = w * (plateau - referenceDb) + (1.0 - w) * typical - 3.2 + 6.4 * std::exp (-ageMs / 27.0);
        const double wanted = c.targetDb + (1.0 - clamp01 (c.evenness)) * (level - typical);
        excess = level - wanted;
        gain = limited (excess, c);
        // full for the whole sound, closed as soon as it ends, or while a stop burst sounds (/st/, /ts/)
        gateValue = latch * smoothstep (p, 0.15, 0.4) * (1.0 - smoothstep (plosive, 0.15, 0.35));
    }

    /** Gain for the current sibilant (dB): > 0 reduces, < 0 raises. Holds after the event. */
    [[nodiscard]] double gainDb() const noexcept { return gain; }
    /** The same before the limits: how far the sibilant is from the wanted level. */
    [[nodiscard]] double excessDb() const noexcept { return excess; }
    [[nodiscard]] static double limited (double excessDb, const Config& c) noexcept
    {
        return std::clamp (excessDb, -std::max (0.0, c.liftDb), std::max (0.0, c.maxReductionDb));
    }
    /** 0..1: how much of it applies now. */
    [[nodiscard]] double gate() const noexcept { return gateValue; }
    /** High-band level reached by the current sibilant (dB, absolute). */
    [[nodiscard]] double plateauDb() const noexcept { return plateau; }
    /** Predicted level of the current (or last) sibilant re the voice. */
    [[nodiscard]] double levelDb() const noexcept { return level; }
    /** Median level of this voice's sibilants re the voice. */
    [[nodiscard]] double typicalLevel() const noexcept
    {
        if (historyCount < 3)
            return kTypicalPriorDb;
        std::array<double, kHistory> sorted = history;
        const auto end = sorted.begin() + historyCount;
        const auto middle = sorted.begin() + historyCount / 2;
        std::nth_element (sorted.begin(), middle, end);
        return *middle;
    }

    //==============================================================================================
    // Long lookahead timeline

    struct Segment
    {
        std::int64_t id = 0, start = 0, end = 0, freezeAt = 0; // input samples, end inclusive
        double sDb = kFloorDb;          // mean high-band level of the whole sibilant (absolute); floor until it ends
        double referenceDb = kFloorDb;  // voice before the sibilant
        double afterPower = 0.0, afterMs = 0.0; // voiced power heard after it
        double excessDb = 0.0, gainDb = 0.0, plateauDb = kFloorDb, shelfHz = 3000.0;
        double probabilitySum = 0.0;    // smoothed sibilant probability over the event: how sure it is a sibilant
        int probabilitySteps = 0;
        [[nodiscard]] double certainty() const noexcept
        {
            const double p = probabilitySteps > 0 ? probabilitySum / probabilitySteps : 0.0;
            return smoothstep (p, 0.45, 0.65);
        }
        double liftable = 1.0;          // Neural: 0 for a sound too short to be a sibilant worth raising (a long /t/)
        double lossSum = 0.0;           // De-Whistle: what its cuts took from this sibilant (dB, summed per step)
        int lossSteps = 0;
        bool open = true, frozen = false;
        [[nodiscard]] double lossDb() const noexcept { return lossSteps > 0 ? lossSum / lossSteps : 0.0; }
    };
    static constexpr int kSegments = 16;
    static constexpr double kBeforeWeightMs = 500.0; // weight of the voice before a sibilant against the one after it

    /** on: keep the timeline; delay: input samples between the analysis and the output ramp of the
        segments (lane latency + leveler delay); preRoll / postRoll: margins of a segment. */
    void setTimeline (bool on, std::int64_t delaySamples, int preRollSamples, int postRollSamples, int rampInSamples) noexcept
    {
        if (! on)
            segmentCount = segmentHead = 0;
        timeline = on;
        timelineDelay = std::max<std::int64_t> (0, delaySamples);
        preRoll = std::max (0, preRollSamples);
        postRoll = std::max (0, postRollSamples);
        rampIn = std::max (0, rampInSamples);
    }

    /** One control step of the timeline, after update(); now: input sample of this step. */
    void stepTimeline (std::int64_t now, double shelfHz, const Config& c) noexcept
    {
        if (! timeline)
            return;
        if (startedStep)
        {
            if (segmentCount == kSegments) // full (cannot happen at 300 ms): the oldest goes
            {
                segmentHead = (segmentHead + 1) % kSegments;
                --segmentCount;
            }
            Segment& g = segmentsRing[(std::size_t) ((segmentHead + segmentCount) % kSegments)];
            g = {};
            g.id = nextSegmentId++;
            g.start = now - preRoll;
            g.end = now + postRoll;
            g.freezeAt = g.start - rampIn + timelineDelay;
            g.referenceDb = referenceDb;
            ++segmentCount;
        }
        Segment* current = segmentCount > 0 ? &segmentsRing[(std::size_t) ((segmentHead + segmentCount - 1) % kSegments)] : nullptr;
        if (current != nullptr && current->open)
        {
            if (inEvent)
            {
                current->probabilitySum += lastProbability;
                ++current->probabilitySteps;
                current->gainDb = sure (*current, limited (excess - current->lossDb(), c));
                current->excessDb = excess;
                current->plateauDb = plateau;
                current->shelfHz = shelfHz;
                if (sibilantStep)
                    current->end = std::max (current->end, now + postRoll);
            }
            if (finishedStep)
            {
                current->open = false;
                if (finishedValid)
                {
                    current->sDb = finishedLevelDb;
                    refine (*current, c);
                    lastGain = current->gainDb; // shown by the editor: the exact one, not the prediction
                }
                else
                {
                    current->gainDb = current->excessDb = 0.0; // too short to be a sibilant
                }
            }
        }
        for (int i = 0; i < segmentCount; ++i)
        {
            Segment& g = segmentsRing[(std::size_t) ((segmentHead + i) % kSegments)];
            if (g.frozen)
                continue;
            if (! g.open && g.sDb > kFloorDb && voicedStepPower > 0.0 && now > g.end)
            {
                g.afterPower += voicedStepPower * dtMs;
                g.afterMs += dtMs;
                refine (g, c);
            }
            if (now >= g.freezeAt && ! g.open)
                g.frozen = true; // a sibilant longer than D keeps following its estimate while it leaves
        }
        dropFinished (now);
    }

    //==============================================================================================
    // Neural engine (0.6.0)

    /** How far a sibilant of this level (dB, absolute) is from the wanted one, against the voice before it. */
    [[nodiscard]] double excessOf (double levelAbsoluteDb, double voiceMeanPower, const Config& c) const noexcept
    {
        const double lvl = levelAbsoluteDb - powerToDb (voiceMeanPower);
        return lvl - (c.targetDb + (1.0 - clamp01 (c.evenness)) * (lvl - typicalLevel()));
    }

    /** What the leveler hears in one millisecond, kept until the studio network has spoken about it. */
    struct Moment
    {
        double highPower = 0.0;   // above 2 kHz
        double voicedPower = 0.0; // of the voice, 0 when it is not voiced
        double voiceMean = 0.0;   // voicePowerMean() then
        double lossDb = 0.0;      // what De-Whistle takes
        double probability = 0.0;
    };
    static constexpr int kMoments = 512;

    /** One millisecond of the timeline when the studio network finds the sibilants. now: last input sample of the newest
        millisecond, `hop` samples long; p, expectedDb: what the network says about the millisecond `delay` before it. A
        segment starts and ends where the network says, to the millisecond, and its level is the mean power between the two:
        exact as soon as its end has been heard, the network's expectation until then. */
    void stepStudio (std::int64_t now, int hop, int delay, const Moment& newest, double p, double expectedDb, double shelfHz, const Config& c) noexcept
    {
        if (! timeline)
            return;
        ++momentCount;
        moment (momentCount) = newest;
        const Segment* closed = nullptr;
        const std::int64_t j = momentCount - delay;
        if (j >= 1 && voiceValid)
        {
            Moment& m = moment (j);
            m.probability = p;
            if (! studioOpen && p > kStudioOn)
            {
                // Back to where it began to be likely.
                std::int64_t first = j;
                while (first - 1 > std::max<std::int64_t> (studioLast, j - 12) && first > 1 && moment (first - 1).probability > kStudioOff)
                    --first;
                openSegment (now, hop, first, m);
                for (std::int64_t i = first; i < j; ++i)
                    hear (moment (i));
            }
            if (studioOpen)
            {
                hear (m);
                if (p > kStudioOff)
                    studioLast = j;
                Segment& g = segmentsRing[(std::size_t) ((segmentHead + segmentCount - 1) % kSegments)];
                g.end = now - (momentCount - studioLast) * hop;
                if (p > kStudioOn)
                {
                    g.shelfHz = shelfHz;
                    g.sDb = g.plateauDb = expectedDb;
                }
                if (j - studioLast > 4)
                {
                    // Over. The milliseconds after its end were heard by mistake.
                    for (std::int64_t i = studioLast + 1; i <= j; ++i)
                        forget (moment (i));
                    g.open = false;
                    studioOpen = false;
                    g.liftable = smoothstep (studioMs, 30.0, 50.0);
                    if (studioMs >= 10.0)
                        g.sDb = g.plateauDb = powerToDb (studioPower / studioMs);
                    else
                        g.sDb = kFloorDb; // too short to be one
                    // The voice after it, as far as it has been heard already.
                    for (std::int64_t i = std::max (studioLast + 4, momentCount - kMoments + 1); i <= momentCount; ++i)
                        if (moment (i).voicedPower > 0.0)
                        {
                            g.afterPower += moment (i).voicedPower;
                            g.afterMs += 1.0;
                        }
                    closed = &g;
                }
                g.probabilitySum = studioProbability;
                g.probabilitySteps = std::max (1, (int) studioMs);
                g.lossSum = studioLoss;
                g.lossSteps = g.probabilitySteps;
            }
        }
        for (int i = 0; i < segmentCount; ++i)
        {
            Segment& g = segmentsRing[(std::size_t) ((segmentHead + i) % kSegments)];
            if (g.frozen)
                continue;
            if (! g.open && &g != closed && newest.voicedPower > 0.0)
            {
                g.afterPower += newest.voicedPower;
                g.afterMs += 1.0;
            }
            if (g.sDb <= kFloorDb)
                g.gainDb = g.excessDb = 0.0;
            else
                refine (g, c);
            if (now >= g.freezeAt && ! g.open)
                g.frozen = true;
        }
        dropFinished (now);
    }

    /** De-Whistle on: what its cuts remove from the sibilant being heard, so that it is not counted twice. */
    void addWhistleLoss (double lossDb) noexcept
    {
        if (! timeline || segmentCount == 0)
            return;
        Segment& g = segmentsRing[(std::size_t) ((segmentHead + segmentCount - 1) % kSegments)];
        if (! g.open || g.frozen)
            return;
        g.lossSum += std::max (0.0, lossDb);
        ++g.lossSteps;
    }

    [[nodiscard]] int segments() const noexcept { return segmentCount; }
    [[nodiscard]] const Segment& segment (int i) const noexcept { return segmentsRing[(std::size_t) ((segmentHead + i) % kSegments)]; }

    /** Signed gain (dB) of the timeline at input sample q, with linear ramps of rampIn before a segment
        and rampOut after it; plateauDb: that segment's high-band plateau (floor when none). */
    [[nodiscard]] double gainAt (std::int64_t q, int rampOut, double& plateauDb, double& shelfHz) const noexcept
    {
        double best = 0.0;
        plateauDb = kFloorDb;
        for (int i = 0; i < segmentCount; ++i)
        {
            const Segment& g = segment (i);
            if (q < g.start - rampIn || q > g.end + rampOut)
                continue;
            double w = 1.0;
            if (q < g.start)
                w = rampIn > 0 ? (double) (q - (g.start - rampIn)) / (double) rampIn : 1.0;
            else if (q > g.end)
                w = rampOut > 0 ? 1.0 - (double) (q - g.end) / (double) rampOut : 0.0;
            const double v = g.gainDb * std::clamp (w, 0.0, 1.0);
            if (std::abs (v) > std::abs (best))
            {
                best = v;
                plateauDb = g.plateauDb;
                shelfHz = g.shelfHz;
            }
        }
        return best;
    }

    /** Voiced power of the last control step (0 when it was not voiced). */
    [[nodiscard]] double voicedPowerNow() const noexcept { return voicedStepPower; }

    /** Finished sibilants so far, and the last one: its level re the voice and the gain it got. */
    [[nodiscard]] int finishedEvents() const noexcept { return finished; }
    [[nodiscard]] double lastLevelDb() const noexcept { return lastLevel; }
    [[nodiscard]] double lastGainDb() const noexcept { return lastGain; }

private:
    static double dbToPower (double db) noexcept { return std::pow (10.0, 0.1 * db); }

    /** Segments that have left the output (with a margin for the release ramp) are dropped. */
    void dropFinished (std::int64_t now) noexcept
    {
        while (segmentCount > 0 && segmentsRing[(std::size_t) segmentHead].end + 4 * postRoll + rampIn < now - timelineDelay)
        {
            segmentHead = (segmentHead + 1) % kSegments;
            --segmentCount;
        }
    }

    // Studio timeline
    static constexpr double kStudioOn = 0.5, kStudioOff = 0.3;
    [[nodiscard]] Moment& moment (std::int64_t i) noexcept { return moments[(std::size_t) (i & (kMoments - 1))]; }

    void openSegment (std::int64_t now, int hop, std::int64_t first, const Moment& m) noexcept
    {
        if (segmentCount == kSegments)
        {
            segmentHead = (segmentHead + 1) % kSegments;
            --segmentCount;
        }
        Segment& g = segmentsRing[(std::size_t) ((segmentHead + segmentCount) % kSegments)];
        g = {};
        g.id = nextSegmentId++;
        g.start = now - (momentCount - first + 1) * hop + 1;
        g.end = g.start;
        g.freezeAt = g.start - rampIn + timelineDelay;
        g.referenceDb = powerToDb (m.voiceMean);
        ++segmentCount;
        studioOpen = true;
        studioPower = studioMs = studioProbability = studioLoss = 0.0;
        studioLast = first;
    }

    void hear (const Moment& m) noexcept
    {
        studioPower += m.highPower;
        studioProbability += m.probability;
        studioLoss += m.lossDb;
        studioMs += 1.0;
    }

    void forget (const Moment& m) noexcept
    {
        studioPower = std::max (0.0, studioPower - m.highPower);
        studioProbability -= m.probability;
        studioLoss -= m.lossDb;
        studioMs -= 1.0;
    }

    std::array<Moment, kMoments> moments {};
    std::int64_t momentCount = 0, studioLast = 0;
    bool studioOpen = false;
    double studioPower = 0.0, studioMs = 0.0, studioProbability = 0.0, studioLoss = 0.0;

    void finish() noexcept
    {
        inEvent = false;
        finishedStep = true;
        finishedValid = energyMs >= 15.0;
        if (! finishedValid)
            return; // too short to be a sibilant: not part of this voice's statistics
        finishedLevelDb = powerToDb (energy / energyMs);
        lastLevel = finishedLevelDb - referenceDb;
        lastGain = gain;
        history[(std::size_t) historyWrite] = lastLevel;
        historyWrite = (historyWrite + 1) % kHistory;
        historyCount = std::min (historyCount + 1, kHistory);
        ++finished;
    }

    /** Gain of a segment from the whole sibilant, against the voice before it and, once heard, after it. */
    void refine (Segment& g, const Config& c) const noexcept
    {
        double reference = g.referenceDb;
        if (g.afterMs >= 20.0) // the second before it is a long average, the voice after it 100 ms or so: weighted by time
            reference = powerToDb ((kBeforeWeightMs * dbToPower (g.referenceDb) + g.afterPower) / (kBeforeWeightMs + g.afterMs));
        const double lvl = g.sDb - reference;
        const double wanted = c.targetDb + (1.0 - clamp01 (c.evenness)) * (lvl - typicalLevel());
        g.excessDb = lvl - wanted;
        g.gainDb = sure (g, limited (g.excessDb - g.lossDb(), c));
    }

    /** Raising needs certainty: an uncertain event (an /h/, a breath) is never lifted; reductions stay whole. */
    static double sure (const Segment& g, double gainDb) noexcept
    {
        return gainDb >= 0.0 ? gainDb : gainDb * g.certainty() * g.liftable;
    }

    std::array<Segment, kSegments> segmentsRing {};
    int segmentCount = 0, segmentHead = 0;
    std::int64_t nextSegmentId = 1, timelineDelay = 0;
    int preRoll = 0, postRoll = 0, rampIn = 0;
    bool timeline = false, startedStep = false, finishedStep = false, finishedValid = false, sibilantStep = false;
    double voicedStepPower = 0.0, finishedLevelDb = kFloorDb, lastProbability = 0.0;

    double dtMs = 0.25, aVoice = 0.0, aShort = 0.0;
    double voicePower = 0.0, shortPower = 0.0, quietMs = 0.0;
    bool voiceValid = false, inEvent = false;
    std::array<double, kHistory> history {};
    int historyCount = 0, historyWrite = 0;
    double ageMs = 0.0, top = 0.0, latch = 0.0, energy = 0.0, energyMs = 0.0;
    double referenceDb = kFloorDb, plateau = kFloorDb, typical = kTypicalPriorDb;
    double gain = 0.0, excess = 0.0, gateValue = 0.0, level = 0.0;
    int finished = 0;
    double lastLevel = 0.0, lastGain = 0.0;
};

/** Timing of the leveler gain for one lane (signed, dB). With lookahead L the gate known up to
    L - A samples later opens for the audio that is leaving the delay now, together with the most
    recent (best) level estimate of that sibilant. `presence` says whether that audio is at the
    level of the sibilant (its high band within 8 - 18 dB of the plateau), so that the vowel before
    and after it is left alone. One-pole attack and release; exact 0 when idle. */
class LevelShaper
{
public:
    void prepare (double sampleRate, int maxLookaheadSamples)
    {
        fs = sampleRate;
        gateMax.prepare (std::max (1, maxLookaheadSamples));
        reset();
    }

    void reset() noexcept
    {
        gateMax.reset();
        state = 0.0;
    }

    void configure (int lookaheadSamples, int rampSamples, double attackSeconds, double releaseSeconds) noexcept
    {
        lookahead = std::max (0, lookaheadSamples);
        gateMax.setWindow (std::max (0, lookahead - rampSamples));
        aAttack = onePoleCoefficient (std::clamp (lookahead > 0 ? 0.5 * rampSamples / fs : attackSeconds, 0.0003, 0.02), fs);
        aRelease = onePoleCoefficient (std::clamp (releaseSeconds, 0.002, 0.2), fs);
    }

    double process (double gainDb, double gate, double presence) noexcept
    {
        const double open = lookahead > 0 ? gateMax.process (clamp01 (gate)) : clamp01 (gate);
        const double v = gainDb * open * presence;
        const bool growing = v * state < 0.0 || std::abs (v) >= std::abs (state);
        state = v + (growing ? aAttack : aRelease) * (state - v);
        if (v == 0.0 && std::abs (state) < 1.0e-4)
            state = 0.0;
        return state;
    }

    [[nodiscard]] bool idle() const noexcept { return state == 0.0; }

private:
    double fs = 48000.0;
    SlidingMax gateMax;
    int lookahead = 0;
    double aAttack = 0.0, aRelease = 0.0, state = 0.0;
};

/** The leveler's filter: a high shelf below the sibilant, so that all of it moves by the same amount
    and its colour stays, while the body of a voiced /z/ is not touched. Unlike DynamicSplit it can
    also raise. At 0 dB the output equals the input exactly. */
class LevelShelf
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        cutoff = 2500.0;
        currentDb = 0.0;
        shelf.setParameters (cutoff, 0.70710678, 0.0, fs);
        shelf.reset();
    }

    void reset() noexcept { shelf.reset(); }

    void setFrequency (double hz) noexcept
    {
        const double f = std::clamp (hz, 500.0, 0.45 * fs);
        if (std::abs (f - cutoff) > 0.002 * cutoff)
        {
            cutoff = f;
            shelf.setParameters (cutoff, 0.70710678, currentDb, fs);
        }
    }

    /** reductionDb > 0 attenuates above the corner, < 0 raises. */
    double process (double x, double reductionDb) noexcept
    {
        const double db = -reductionDb;
        if (std::abs (db - currentDb) > 0.01 || (db == 0.0 && currentDb != 0.0))
        {
            currentDb = db;
            shelf.setParameters (cutoff, 0.70710678, currentDb, fs);
        }
        return shelf.process (x);
    }

    [[nodiscard]] double frequency() const noexcept { return cutoff; }

private:
    double fs = 48000.0, cutoff = 2500.0, currentDb = 0.0;
    HighShelf shelf;
};

} // namespace zygote::dsp
