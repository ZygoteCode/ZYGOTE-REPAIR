#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/OnePole.h"
#include "DSP/Zyda/Engine/ZSCE/SibilanceClassifier.h"

namespace zygote::dsp
{
/** Phases of a sibilant event (docs/architecture/zyda_architecture.md, section 4.3). */
enum class EventPhase : int { Idle = 0, Onset, Buildup, Peak, Sustain, Decay, Transition };

/** Summary of a finished event, handed to the sibilance profile. */
struct EventSummary
{
    double durationMs = 0.0;
    double peakHz = 0.0;        // probability-weighted mean spectral peak
    double peakRelDb = 0.0;     // highest high-band level re the voice level
    double riseMs = 0.0;        // time from start to the level peak
    bool burstLike = false;     // ended before the minimum duration after a sharp onset
};

/** ZTPE - Temporal Phonetic Engine. Turns the frame-wise sibilant probability into events with
    hysteresis, persistence and phases, and gives the event-level confidence used by the gain:

        P~   = sibilant probability smoothed over 2 ms
        start: P~ > theta_on;     end: P~ < theta_off for longer than the persistence time
        conf = P~ * (c0 + (1 - c0) * S(age; 0, d_min))
               c0 = 0.6 - 0.5 * transient sensitivity

    The duration ramp is the causal answer to "burst or fricative?": stop bursts last 5-20 ms,
    sibilants 50-160 ms in the read speech measured for this project (about 150 ms in Jongman et
    al.), so a frame only gets full confidence once the event
    has lasted d_min. With lookahead, ZLPE applies to each sample the highest confidence reached
    in the next L - A samples (event anticipation), so the ramp disappears from the output when
    L - A >= d_min (e.g. 20 ms of lookahead with the default 15 ms) and is shortened otherwise.
    Runs at the control rate. */
class EventTracker
{
public:
    struct Config
    {
        double onThreshold = 0.5;          // "Confidence Threshold"
        double offThreshold = 0.3;
        double minDurationMs = 15.0;       // "Event Duration"
        double persistenceMs = 15.0;       // "Event Persistence"
        double transientSensitivity = 0.5; // 0..1
    };

    void prepare (double controlRateHz) noexcept
    {
        dtMs = 1000.0 / controlRateHz;
        aProb = onePoleCoefficient (0.002, controlRateHz);
        aPeak = onePoleCoefficient (0.005, controlRateHz);
        aSlope = onePoleCoefficient (0.003, controlRateHz);
        reset();
    }

    void reset() noexcept
    {
        smoothed = 0.0;
        active = false;
        phase = EventPhase::Idle;
        ageMs = belowMs = 0.0;
        levelDb = peakLevelDb = kFloorDb;
        slopeDbPerMs = 0.0;
        peakHz = 6000.0;
        conf = 0.0;
        finished = false;
        lastSummary = {};
        weightSum = weightedHz = 0.0;
        riseMs = 0.0;
        startOnset = 0.0;
    }

    /** One control step. `p` are the class probabilities, `f` the features of the same frame. */
    void update (const ClassProbabilities& p, const SibilanceFeatures& f, const Config& cfg) noexcept
    {
        finished = false;
        const double ps = p[kClassSibilant];
        smoothed = ps + aProb * (smoothed - ps);

        const double previousLevel = levelDb;
        levelDb = f.hfDb;
        const double slope = (levelDb - previousLevel) / dtMs;
        slopeDbPerMs = slope + aSlope * (slopeDbPerMs - slope);

        if (! active)
        {
            if (smoothed > cfg.onThreshold)
            {
                active = true;
                ageMs = belowMs = riseMs = 0.0;
                peakLevelDb = levelDb;
                phase = EventPhase::Onset;
                weightSum = weightedHz = 0.0;
                startOnset = f.onsetDb;
            }
        }
        else
        {
            ageMs += dtMs;
            if (levelDb > peakLevelDb)
            {
                peakLevelDb = levelDb;
                riseMs = ageMs;
            }
            belowMs = smoothed < cfg.offThreshold ? belowMs + dtMs : 0.0;
            if (belowMs > cfg.persistenceMs)
                finish (f, cfg);
        }

        if (active)
        {
            if (ps > 0.4)
            {
                weightSum += ps;
                weightedHz += ps * f.peakHz;
                peakHz = f.peakHz + aPeak * (peakHz - f.peakHz);
            }
            phase = classifyPhase (f);
        }

        const double c0 = std::clamp (0.6 - 0.5 * cfg.transientSensitivity, 0.05, 0.6);
        double durationConfidence = active ? c0 + (1.0 - c0) * smoothstep (ageMs, 0.0, cfg.minDurationMs) : c0;
        // Clear evidence does not wait for the duration ramp: a sibilant is told from a stop burst
        // in its first milliseconds (real voices: P(sibilant) 0.87 and P(plosive) 0.05 against 0.69
        // and 0.24 for /t/). The ramp stays for what is ambiguous.
        if (active)
            durationConfidence = std::max (durationConfidence, smoothstep (smoothed, 0.55, 0.75) * (1.0 - smoothstep (p[kClassPlosive], 0.05, 0.15)));
        conf = clamp01 (smoothed * durationConfidence);
    }

    [[nodiscard]] bool isActive() const noexcept { return active; }
    [[nodiscard]] EventPhase currentPhase() const noexcept { return phase; }
    [[nodiscard]] double ageMilliseconds() const noexcept { return ageMs; }
    [[nodiscard]] double confidence() const noexcept { return conf; }
    [[nodiscard]] double smoothedProbability() const noexcept { return smoothed; }
    /** Spectral peak of the current (or last) event, smoothed over 5 ms. */
    [[nodiscard]] double eventPeakHz() const noexcept { return peakHz; }
    [[nodiscard]] double levelSlope() const noexcept { return slopeDbPerMs; }
    /** Highest high-band level of the current (or last) event, dB. */
    [[nodiscard]] double peakLevel() const noexcept { return peakLevelDb; }
    /** True for exactly one control step after an event ended; then summary() describes it. */
    [[nodiscard]] bool justFinished() const noexcept { return finished; }
    [[nodiscard]] const EventSummary& summary() const noexcept { return lastSummary; }

private:
    EventPhase classifyPhase (const SibilanceFeatures& f) const noexcept
    {
        if (ageMs < 5.0)
            return EventPhase::Onset;
        if (f.periodicity > 0.5 && slopeDbPerMs < -0.05)
            return EventPhase::Transition;
        if (slopeDbPerMs > 0.15)
            return EventPhase::Buildup;
        if (slopeDbPerMs < -0.15)
            return EventPhase::Decay;
        if (levelDb > peakLevelDb - 1.5)
            return EventPhase::Peak;
        return EventPhase::Sustain;
    }

    void finish (const SibilanceFeatures& f, const Config& cfg) noexcept
    {
        active = false;
        phase = EventPhase::Idle;
        finished = true;
        lastSummary.durationMs = std::max (0.0, ageMs - belowMs);
        lastSummary.peakHz = weightSum > 0.0 ? weightedHz / weightSum : peakHz;
        lastSummary.peakRelDb = peakLevelDb - (f.voiceDb > kFloorDb + 1.0 ? f.voiceDb : peakLevelDb);
        lastSummary.riseMs = riseMs;
        lastSummary.burstLike = lastSummary.durationMs < cfg.minDurationMs && startOnset > 8.0;
    }

    double dtMs = 0.25, aProb = 0.0, aPeak = 0.0, aSlope = 0.0;
    double smoothed = 0.0;
    bool active = false, finished = false;
    EventPhase phase = EventPhase::Idle;
    double ageMs = 0.0, belowMs = 0.0, riseMs = 0.0;
    double levelDb = kFloorDb, peakLevelDb = kFloorDb, slopeDbPerMs = 0.0;
    double peakHz = 6000.0, weightSum = 0.0, weightedHz = 0.0;
    double conf = 0.0, startOnset = 0.0;
    EventSummary lastSummary;
};

} // namespace zygote::dsp
