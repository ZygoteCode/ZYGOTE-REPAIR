#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Core/OnePole.h"
#include "DSP/Zyda/Engine/ZSCE/SibilanceClassifier.h"

namespace zygote::dsp
{
/** The ZCFM vector C(t) (docs/architecture/consonant_preservation.md). Acoustic estimates in
    [0, 1] of what the high band currently contains; NOT measures of human comprehension.
      sib    share of sibilant frication (what de-essing is for)
      fric   share of non-sibilant frication (/f v th dh h/): must survive
      trans  share of transient energy (stop bursts, sharp onsets): must survive
      harm   harmonic energy in the high band (bright vowels, sung notes): must survive
      intell consonant-preservation estimate, filled in by the guard after the gain decision:
             1 when the sibilant stays at or above its natural level, falling to 0 at 12 dB below */
struct ConsonantVector
{
    double sib = 0.0, fric = 0.0, trans = 0.0, harm = 0.0, intell = 1.0;
};

/** ZCFM - Consonant Fidelity Matrix: maps class probabilities and descriptors to C(t), smoothed
    over 3 ms (transients: 1 ms attack, 15 ms release, so a burst keeps its protection for its
    whole decay). Runs at the control rate. */
class ConsonantFidelityMatrix
{
public:
    void prepare (double controlRateHz) noexcept
    {
        aSmooth = onePoleCoefficient (0.003, controlRateHz);
        transient.setTimes (0.001, 0.015, controlRateHz);
        reset();
    }

    void reset() noexcept
    {
        c = {};
        transient.reset();
    }

    const ConsonantVector& update (const ClassProbabilities& p, const SibilanceFeatures& f) noexcept
    {
        const double sustained = smoothstep (f.runMs, 10.0, 30.0);
        const double sharp = smoothstep (f.onsetDb, 8.0, 16.0) * (1.0 - sustained);
        const double trans = std::max (p[kClassPlosive], sharp);
        const double harm = p[kClassVoiced] * smoothstep (f.hfRatioDb, -22.0, -6.0) * smoothstep (f.periodicity, 0.4, 0.8);

        c.sib = p[kClassSibilant] + aSmooth * (c.sib - p[kClassSibilant]);
        c.fric = p[kClassNonSibilant] + aSmooth * (c.fric - p[kClassNonSibilant]);
        c.harm = harm + aSmooth * (c.harm - harm);
        c.trans = transient.process (trans);
        return c;
    }

    [[nodiscard]] const ConsonantVector& vector() const noexcept { return c; }

private:
    double aSmooth = 0.0;
    AttackRelease transient;
    ConsonantVector c;
};

} // namespace zygote::dsp
