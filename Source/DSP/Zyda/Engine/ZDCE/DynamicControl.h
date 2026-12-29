#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Engine/ZCFM/ConsonantFidelityMatrix.h"
#include "DSP/Zyda/Engine/ZIG/IntelligibilityGuard.h"
#include "DSP/Zyda/Engine/ZNSE/NeuralEstimator.h"
#include "DSP/Zyda/Engine/ZSCE/SibilanceClassifier.h"

#include <array>

namespace zygote::dsp
{
/** A sibilant that carries only a share of the power of a band (another voice, a chord, a room sound under it) and has to
    lose r dB: what the whole band may lose, so that together they end where the sibilant alone would have ended,

        10^(-R / 10) = share 10^(-r / 10) + (1 - share).

    r for a sibilant on its own, nothing where there is none of it. */
[[nodiscard]] inline double sharedReduction (double reductionDb, double share) noexcept
{
    if (reductionDb <= 0.0 || share >= 1.0)
        return std::max (0.0, reductionDb);
    const double s = clamp01 (share);
    return -powerToDb (s * dbToPower (-reductionDb) + 1.0 - s);
}

/** Soft-knee static curve in the form of Giannoulis, Massberg & Reiss (JAES 2012):
        GR(o) = 0                                   2o < -K
                (1 - 1/R) (o + K/2)^2 / (2K)        |2o| <= K
                (1 - 1/R) o                         2o > K
    with o = level - threshold (dB). Returns gain reduction in dB (>= 0). */
[[nodiscard]] inline double softKneeReduction (double overDb, double ratio, double kneeDb) noexcept
{
    const double slope = 1.0 - 1.0 / std::max (ratio, 1.0);
    if (kneeDb > 1.0e-9 && std::abs (2.0 * overDb) <= kneeDb)
    {
        const double t = overDb + 0.5 * kneeDb;
        return slope * t * t / (2.0 * kneeDb);
    }
    return 2.0 * overDb > kneeDb ? slope * overDb : 0.0;
}

/** Level requests of one analysis channel (dB, >= 0): what each region needs if the current frame
    is sibilance, already guarded by ZIG. The event confidence is applied by ZLPE, which can look
    ahead into the event (docs/architecture/lookahead_engine.md). */
struct RegionDemands
{
    double s = 0.0;           // high sibilant region (/s z/)
    double sh = 0.0;          // low sibilant region (/sh zh/)
    double stage2 = 0.0;      // residual refinement around the event peak
    double broadband = 0.0;   // for full-band processing
    double sRelDb = kFloorDb; // region levels re the voice (dB)
    double shRelDb = kFloorDb;
    double centreSHz = 0.0;   // energy centroid of each region (log frequency): where to cut
    double centreShHz = 0.0;
    double severity = 0.0;    // 0 at or below the typical sibilant of this voice, 1 at 6 dB above
    IntelligibilityGuard::Result guardS, guardSh, guardStage2;
    double requestS = 0.0, requestSh = 0.0; // requests before the guard (for the "Preserved" monitor)
};

/** ZDCE - Dynamic Control Engine: how much, in which region (docs/mathematics/dsp_formulation.md,
    section 6). Runs at the control rate on the features of one analysis channel. The event
    confidence and the temporal shaping (attack, release, hold, lookahead) are applied by ZLPE. */
class DynamicControl
{
public:
    struct Config
    {
        double thresholdDb = -12.0;   // relative: dB re voice level; absolute: dBFS
        bool relative = true;
        double ratio = 4.0;
        double kneeDb = 6.0;
        double rangeDb = 8.0;         // primary-stage limit
        double maxReductionDb = 18.0; // total limit (stage 1 + stage 2)
        double adaptiveReduction = 0.5;
        double focus = 0.0;           // -1 = /sh/ region, +1 = /s/ region
        double naturalDb = -14.0;     // natural sibilance level re voice
        double brightness = 0.5;      // vowel high-band protection
        IntelligibilityGuard::Weights weights {};
        bool stage2 = false;
        double stage2OffsetDb = 3.0;  // residual threshold above the main threshold
        double stage2RangeDb = 6.0;
        double splitHz = 4500.0;      // /sh/ | /s/ boundary
        double lowHz = 2000.0, highHz = 16000.0; // detection frequency range
    };

    void prepare (const AnalysisFilterbank& bank) noexcept { configureBands (bank, 2000.0, 4500.0, 16000.0); }

    void configureBands (const AnalysisFilterbank& bank, double lowHz, double splitHz, double highHz) noexcept
    {
        shFrom = bank.firstBandAtOrAbove (lowHz * 0.89);
        sFrom = std::max (shFrom + 1, bank.firstBandAtOrAbove (splitHz * 0.95));
        sTo = std::max (sFrom + 1, std::min (bank.size(), bank.firstBandAtOrAbove (highHz * 1.12)));
        for (int b = 0; b < bank.size() && b < (int) logCentre.size(); ++b)
            logCentre[(std::size_t) b] = std::log2 (bank.centreHz (b));
    }

    /** Voice level used when no voiced frame has been seen yet (same fallback as the features). */
    static double voiceReference (const SibilanceFeatures& f, double voiceDb) noexcept
    {
        return voiceDb > kFloorDb + 1.0 ? voiceDb : f.levelDb;
    }

    /** voiceDb: the voice level the relative threshold and the natural level refer to (the
        channel's own, or a level shared by linked channels). typicalRelDb: median event peak of
        the high band re the voice (sibilance profile). */
    RegionDemands compute (const SibilanceFeatures& f, const ClassProbabilities& p, double eventPeakHz,
                           const ConsonantVector& c, const AnalysisFilterbank& bank, double typicalRelDb,
                           double voiceDb, const Config& cfg) const noexcept
    {
        RegionDemands d;
        double s = 0.0, sh = 0.0, momentS = 0.0, momentSh = 0.0;
        for (int b = shFrom; b < sFrom; ++b)
        {
            sh += bank.bandPower (b);
            momentSh += bank.bandPower (b) * logCentre[(std::size_t) b];
        }
        for (int b = sFrom; b < sTo; ++b)
        {
            s += bank.bandPower (b);
            momentS += bank.bandPower (b) * logCentre[(std::size_t) b];
        }
        d.centreSHz = std::exp2 (s > kMinPower ? momentS / s : logCentre[(std::size_t) sFrom]);
        d.centreShHz = std::exp2 (sh > kMinPower ? momentSh / sh : logCentre[(std::size_t) shFrom]);

        const double voice = voiceReference (f, voiceDb);
        const double reference = cfg.relative ? voice : 0.0;
        d.sRelDb = powerToDb (s) - voice;
        d.shRelDb = powerToDb (sh) - voice;
        const double sLevel = powerToDb (s) - reference;
        const double shLevel = powerToDb (sh) - reference;

        // Detection Focus moves the two thresholds in opposite directions (+-4 dB).
        const double tS = cfg.thresholdDb - 4.0 * cfg.focus;
        const double tSh = cfg.thresholdDb + 4.0 * cfg.focus;
        double grS = softKneeReduction (sLevel - tS, cfg.ratio, cfg.kneeDb);
        double grSh = softKneeReduction (shLevel - tSh, cfg.ratio, cfg.kneeDb);

        // Adaptive Reduction: typical sibilants of this voice are spared, outliers are not. The
        // high-band level re the voice is the same measure as the profile's event peaks.
        d.severity = smoothstep ((f.hfDb - voice) - typicalRelDb, 0.0, 6.0);
        const double adapt = 1.0 - clamp01 (cfg.adaptiveReduction) * (1.0 - d.severity);
        grS *= adapt;
        grSh *= adapt;

        // How much of the sibilant lives in each region: full request down to 3 dB below the stronger
        // one, a quarter from 12 dB below. Real /s/ are broad (3.5-10 kHz) and carry energy in both
        // regions, while their spectral peak jumps across the split from frame to frame.
        const double balance = powerToDb (s) - powerToDb (sh);
        d.requestS = grS * (0.25 + 0.75 * smoothstep (balance, -12.0, -3.0));
        d.requestSh = grSh * (0.25 + 0.75 * smoothstep (-balance, -12.0, -3.0));

        // ZIG: guarded reductions; the natural headroom is measured on the region itself.
        d.guardS = IntelligibilityGuard::solve (d.requestS, d.sRelDb - cfg.naturalDb, c, cfg.weights);
        d.guardSh = IntelligibilityGuard::solve (d.requestSh, d.shRelDb - cfg.naturalDb, c, cfg.weights);

        // Vocal Brightness: voiced, non-sibilant frames keep their high band.
        const double vowelGuard = 1.0 - clamp01 (cfg.brightness) * p[kClassVoiced] * (1.0 - p[kClassSibilant]);
        d.s = std::min (d.guardS.reductionDb * vowelGuard, cfg.rangeDb);
        d.sh = std::min (d.guardSh.reductionDb * vowelGuard, cfg.rangeDb);

        if (cfg.stage2)
        {
            // Residual, after stage 1, of the region where the event peak is (stage 2 cuts there),
            // against a threshold above the main one; guarded like stage 1 (natural headroom of
            // what is left).
            const bool sDominant = eventPeakHz >= cfg.splitHz;
            const double residual = (sDominant ? sLevel - d.s : shLevel - d.sh);
            const double over = residual - ((sDominant ? tS : tSh) + cfg.stage2OffsetDb);
            const double request = softKneeReduction (over, 8.0, 3.0) * vowelGuard;
            const double headroom = (sDominant ? d.sRelDb - d.s : d.shRelDb - d.sh) - cfg.naturalDb;
            d.guardStage2 = IntelligibilityGuard::solve (request, headroom, c, cfg.weights);
            const double primary = std::max (d.s, d.sh);
            d.stage2 = std::clamp (std::min (d.guardStage2.reductionDb, cfg.maxReductionDb - primary), 0.0, cfg.stage2RangeDb);
        }
        d.broadband = std::min (std::max (d.s, d.sh), cfg.rangeDb);
        return d;
    }

    /** The same decision from what a ZNSE network expects of the whole sibilant (0.6.0): its level, with how sure the
        network is of it, instead of the level of this instant. One reduction per sibilant, from its first sample; the doubt
        widens the knee (expectedExcess). The result still has to be multiplied by the probability of a sibilant. */
    RegionDemands computeExpected (const SibilanceEstimate& e, double pSibilant, double pVoiced, double eventPeakHz, const ConsonantVector& c,
                                   double typicalRelDb, double voiceDb, double levelNowDb, const Config& cfg) const noexcept
    {
        RegionDemands d;
        constexpr int kFirst = NeuralFrontEnd::kFirstHigh;
        double s = 0.0, sh = 0.0, momentS = 0.0, momentSh = 0.0, whole = 0.0, allS = 0.0, allSh = 0.0;
        for (int b = 0; b < SibilanceEstimate::kBands; ++b)
        {
            const double p = dbToPower (e.bandDb[(std::size_t) b]);
            const double all = p / std::max (0.02, e.share[(std::size_t) b]); // with what sounds under the sibilant
            const int band = kFirst + b;
            whole += p;
            if (band >= shFrom && band < sFrom)
            {
                sh += p;
                allSh += all;
                momentSh += p * logCentre[(std::size_t) band];
            }
            else if (band >= sFrom && band < sTo)
            {
                s += p;
                allS += all;
                momentS += p * logCentre[(std::size_t) band];
            }
        }
        const double shareS = s / std::max (allS, 1.0e-30), shareSh = sh / std::max (allSh, 1.0e-30);
        d.centreSHz = std::exp2 (s > kMinPower ? momentS / s : logCentre[(std::size_t) sFrom]);
        d.centreShHz = std::exp2 (sh > kMinPower ? momentSh / sh : logCentre[(std::size_t) shFrom]);

        const double voice = voiceDb > kFloorDb + 1.0 ? voiceDb : levelNowDb;
        const double reference = cfg.relative ? voice : 0.0;
        d.sRelDb = powerToDb (s) - voice;
        d.shRelDb = powerToDb (sh) - voice;
        const double sLevel = powerToDb (s) - reference, shLevel = powerToDb (sh) - reference;
        const double slope = 1.0 - 1.0 / std::max (cfg.ratio, 1.0);
        const double tS = cfg.thresholdDb - 4.0 * cfg.focus, tSh = cfg.thresholdDb + 4.0 * cfg.focus;
        double grS = slope * expectedExcess (sLevel - tS, e.scaleDb, cfg.kneeDb);
        double grSh = slope * expectedExcess (shLevel - tSh, e.scaleDb, cfg.kneeDb);

        d.severity = smoothstep (powerToDb (whole) - voice - typicalRelDb, 0.0, 6.0);
        const double adapt = 1.0 - clamp01 (cfg.adaptiveReduction) * (1.0 - d.severity);
        grS *= adapt;
        grSh *= adapt;
        const double balance = powerToDb (s) - powerToDb (sh);
        d.requestS = grS * (0.25 + 0.75 * smoothstep (balance, -12.0, -3.0));
        d.requestSh = grSh * (0.25 + 0.75 * smoothstep (-balance, -12.0, -3.0));
        d.guardS = IntelligibilityGuard::solve (d.requestS, d.sRelDb - cfg.naturalDb, c, cfg.weights);
        d.guardSh = IntelligibilityGuard::solve (d.requestSh, d.shRelDb - cfg.naturalDb, c, cfg.weights);
        const double vowelGuard = 1.0 - clamp01 (cfg.brightness) * pVoiced * (1.0 - pSibilant);
        d.s = sharedReduction (std::min (d.guardS.reductionDb * vowelGuard, cfg.rangeDb), shareS);
        d.sh = sharedReduction (std::min (d.guardSh.reductionDb * vowelGuard, cfg.rangeDb), shareSh);
        if (cfg.stage2)
        {
            const bool sDominant = eventPeakHz >= cfg.splitHz;
            const double over = (sDominant ? sLevel - d.s : shLevel - d.sh) - ((sDominant ? tS : tSh) + cfg.stage2OffsetDb);
            const double request = (1.0 - 1.0 / 8.0) * expectedExcess (over, e.scaleDb, 3.0) * vowelGuard;
            const double headroom = (sDominant ? d.sRelDb - d.s : d.shRelDb - d.sh) - cfg.naturalDb;
            d.guardStage2 = IntelligibilityGuard::solve (request, headroom, c, cfg.weights);
            d.stage2 = std::clamp (std::min (d.guardStage2.reductionDb, cfg.maxReductionDb - std::max (d.s, d.sh)), 0.0, cfg.stage2RangeDb);
        }
        d.broadband = std::min (std::max (d.s, d.sh), cfg.rangeDb);
        return d;
    }

private:
    int shFrom = 0, sFrom = 1, sTo = 2;
    std::array<double, 32> logCentre {};
};

} // namespace zygote::dsp
