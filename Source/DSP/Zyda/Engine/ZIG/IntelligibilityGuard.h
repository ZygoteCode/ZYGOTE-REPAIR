#pragma once

#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Engine/ZCFM/ConsonantFidelityMatrix.h"

namespace zygote::dsp
{
/** ZIG - ZYGOTE Intelligibility Guard (docs/architecture/consonant_preservation.md, section 3).

    The requested reduction E (dB) of a region is replaced by the minimiser of an intervention cost

        J(G) = (E - G)^2                       residual unwanted sibilance
             + l_s * max(0, G - E_nat)^2       D_s: pushing the sibilant below its natural level
             + l_f * C_fric  * G^2             D_f: altering non-sibilant fricatives
             + l_t * C_trans * G^2             D_t: altering transients
             + l_h * C_harm  * G^2             D_h: altering harmonic high-band content

    E_nat = max(0, L_region - (L_voice + N)) is how far the region may come down before it drops
    below the "natural sibilance" level N (dB re the voice). J is convex and piecewise quadratic,
    so the minimiser is closed form (Lambda = l_f C_fric + l_t C_trans + l_h C_harm):

        G* = E / (1 + Lambda)                          if E / (1 + Lambda) <= E_nat
        G* = (E + l_s E_nat) / (1 + l_s + Lambda)      otherwise

    G* <= E always; G* is continuous in E and in every weight; with all weights 0 it is E. The
    effect is a reduction that saturates near the natural level (lisping is the most reported
    de-essing complaint, docs/research/user_pain_points.md) and that yields when the high band
    holds things a de-esser should not touch. The weights are settings, not psychoacoustic
    constants: the cost is a design device validated by measurement, not an intelligibility score. */
class IntelligibilityGuard
{
public:
    struct Weights
    {
        double natural = 4.0;   // l_s
        double fricative = 1.0; // l_f
        double transient = 1.5; // l_t
        double harmonic = 1.5;  // l_h
    };

    struct Result
    {
        double reductionDb = 0.0; // G*
        double ds = 0.0, df = 0.0, dt = 0.0, dh = 0.0, cost = 0.0;
        double intelligibility = 1.0; // C_intell after the decision
    };

    /** Maps the user controls (0..1) to weights. guard = Intelligibility Guard (master),
        consonant = Consonant Protection, fricative / transient / harmonic = their protections. */
    static Weights weightsFromControls (double guard, double consonant, double fricative, double transient,
                                        double harmonic) noexcept
    {
        const double g = clamp01 (guard);
        const double cp = 2.0 * clamp01 (consonant);   // 50 % = neutral
        return { 8.0 * g,
                 8.0 * g * cp * clamp01 (fricative),
                 12.0 * g * cp * clamp01 (transient),
                 6.0 * g * clamp01 (harmonic) };
    }

    static Result solve (double requestDb, double naturalHeadroomDb, const ConsonantVector& c, const Weights& w) noexcept
    {
        Result r;
        const double e = std::max (0.0, requestDb);
        const double eNat = std::max (0.0, naturalHeadroomDb);
        const double lambda = w.fricative * c.fric + w.transient * c.trans + w.harmonic * c.harm;
        double g = e / (1.0 + lambda);
        if (g > eNat)
            g = (e + w.natural * eNat) / (1.0 + w.natural + lambda);
        g = std::clamp (g, 0.0, e);
        r.reductionDb = g;
        const double over = std::max (0.0, g - eNat);
        r.ds = over * over;
        r.df = c.fric * g * g;
        r.dt = c.trans * g * g;
        r.dh = c.harm * g * g;
        r.cost = (e - g) * (e - g) + w.natural * r.ds + w.fricative * r.df + w.transient * r.dt + w.harmonic * r.dh;
        r.intelligibility = 1.0 - smoothstep (over, 0.0, 12.0);
        return r;
    }
};

} // namespace zygote::dsp
