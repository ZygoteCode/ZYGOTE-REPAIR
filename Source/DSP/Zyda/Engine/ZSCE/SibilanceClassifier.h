#pragma once

#include "DSP/Zyda/Analysis/SpectralFeatures.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Engine/ZSCE/ClassifierModel.h"

#include <array>

namespace zygote::dsp
{
/** Acoustic event classes of ZSCE (docs/architecture/zyda_architecture.md, section 4.2). The
    classes are acoustic categories useful to the DSP, not phonemes. */
enum EventClass : int
{
    kClassSibilant = 0,     // /s z sh zh/ and the frication of /ch dj/
    kClassNonSibilant,      // /f v th dh h/: diffuse, weak frication that must not be de-essed
    kClassVoiced,           // vowels and other harmonic sound
    kClassPlosive,          // stop bursts and aspiration
    kClassBreath,
    kClassSilence,          // background noise, pauses
    kNumEventClasses
};

using ClassProbabilities = std::array<double, kNumEventClasses>;

/** The classifier's input vector: 16 transformed descriptors (section 3.4 of the formulation), then
    the 8 ms and 30 ms averages of six of them. The same transform is used offline
    (Research/Python/zd/features.py) to fit the model. */
inline std::array<double, model::kNumFeatures> classifierInput (const SibilanceFeatures& f) noexcept
{
    static_assert (model::kNumFeatures == 16 + 2 * kNumAveraged);
    const auto& a = f.average8ms;
    const auto& b = f.average30ms;
    return { std::clamp (f.hfRatioDb, -60.0, 40.0),
             f.centroidHz * 1.0e-3,
             f.spreadHz * 1.0e-3,
             std::clamp (f.skewness, -6.0, 6.0),
             std::asinh (std::clamp (f.kurtosis, -10.0, 200.0)),
             f.flatness,
             f.peakHz * 1.0e-3,
             std::clamp (f.contrastDb, -10.0, 80.0),
             std::clamp (f.sRatioDb, -40.0, 40.0),
             std::log10 (1.0 + std::max (f.zcrHz, 0.0)),
             f.periodicity,
             std::clamp (f.onsetDb, 0.0, 30.0),
             std::clamp (f.relHfDb, -60.0, 20.0),
             std::clamp (f.snrHfDb, 0.0, 60.0),
             std::min (f.runMs, 200.0) * 0.01,
             std::clamp (f.preRunDb, -60.0, 20.0),
             a[0], a[1], a[2], a[3], a[4], a[5],
             b[0], b[1], b[2], b[3], b[4], b[5] };
}

/** ZSCE classification: P(class | features).

    Two deterministic implementations:
      - rules():   literature-derived rules (smoothstep confidences) on the cues of
                   docs/research/phonetic_acoustic_analysis.md: sibilants louder than non-sibilant
                   fricatives re the vowel (Jongman et al.), a compact spectral peak (sibilance
                   index, Koenig et al. 2013); burst duration (~20 ms) and breath level are
                   design values (gaps in the literature collected for this project). The two
                   level thresholds are calibrated on data.
      - learned(): softmax of a linear part plus a few tanh units, fitted offline on real speech
                   with phone labels, labelled synthetic voices and sung vowels
                   (Research/Python/fit_classifier.py) and frozen in ClassifierModel.h.
    classify() uses the learned model when one has been fitted, else the rules. Both are under a
    thousand operations at the control rate; no allocation. */
class SibilanceClassifier
{
public:
    enum class Method { Auto, Rules, Learned };

    void setMethod (Method m) noexcept { method = m; }

    [[nodiscard]] static bool hasLearnedModel() noexcept { return model::kTrained; }

    ClassProbabilities classify (const SibilanceFeatures& f) const noexcept
    {
        const bool useLearned = method == Method::Learned || (method == Method::Auto && model::kTrained);
        return useLearned && model::kTrained ? learned (f) : rules (f);
    }

    static ClassProbabilities learned (const SibilanceFeatures& f) noexcept
    {
        const auto x = classifierInput (f);
        std::array<double, model::kNumFeatures> z {};
        for (int i = 0; i < model::kNumFeatures; ++i)
            z[(std::size_t) i] = (x[(std::size_t) i] - model::kMean[i]) / model::kScale[i];

        // Four units at a time: independent sums, each in the order i = 0, 1, 2... as before.
        std::array<double, model::kNumHidden> hidden {};
        int unit = 0;
        for (; unit + 3 < model::kNumHidden; unit += 4)
        {
            double s0 = model::kHiddenBias[unit], s1 = model::kHiddenBias[unit + 1], s2 = model::kHiddenBias[unit + 2], s3 = model::kHiddenBias[unit + 3];
            for (int i = 0; i < model::kNumFeatures; ++i)
            {
                const double v = z[(std::size_t) i];
                s0 += model::kHiddenWeights[unit][i] * v;
                s1 += model::kHiddenWeights[unit + 1][i] * v;
                s2 += model::kHiddenWeights[unit + 2][i] * v;
                s3 += model::kHiddenWeights[unit + 3][i] * v;
            }
            hidden[(std::size_t) unit] = std::tanh (s0);
            hidden[(std::size_t) unit + 1] = std::tanh (s1);
            hidden[(std::size_t) unit + 2] = std::tanh (s2);
            hidden[(std::size_t) unit + 3] = std::tanh (s3);
        }
        for (; unit < model::kNumHidden; ++unit)
        {
            double s = model::kHiddenBias[unit];
            for (int i = 0; i < model::kNumFeatures; ++i)
                s += model::kHiddenWeights[unit][i] * z[(std::size_t) i];
            hidden[(std::size_t) unit] = std::tanh (s);
        }

        ClassProbabilities logit {};
        double maxLogit = -1.0e300;
        for (int c = 0; c < kNumEventClasses; ++c)
        {
            double s = model::kBias[c];
            for (int i = 0; i < model::kNumFeatures; ++i)
                s += model::kWeights[c][i] * z[(std::size_t) i];
            for (int h = 0; h < model::kNumHidden; ++h)
                s += model::kOutputWeights[c][h] * hidden[(std::size_t) h];
            logit[(std::size_t) c] = s;
            maxLogit = std::max (maxLogit, s);
        }
        double sum = 0.0;
        for (auto& v : logit)
        {
            v = std::exp (v - maxLogit);
            sum += v;
        }
        for (auto& v : logit)
            v /= sum;
        return logit;
    }

    static ClassProbabilities rules (const SibilanceFeatures& f) noexcept
    {
        const double voiced = smoothstep (f.periodicity, 0.5, 0.8);
        const double hfPresent = smoothstep (f.snrHfDb, 6.0, 15.0);
        const double hfDominant = smoothstep (f.hfRatioDb, -6.0, 6.0);
        // Calibrated on the training corpus (fit_classifier.py, grid search on sibilant F1): the
        // literature values (-10 vs -17 dB re vowel; sibilance index 20-45 dB) are measured on FFT
        // spectra and do not transfer directly to the third-octave measure used here.
        const double intense = smoothstep (f.relHfDb, -28.0, -20.0);
        const double compact = smoothstep (f.contrastDb, 14.0, 20.0);      // sibilance index
        const double sustained = smoothstep (f.runMs, 10.0, 25.0);         // bursts < ~20 ms
        const double sharpOnset = smoothstep (f.onsetDb, 6.0, 14.0);
        const double quiet = smoothstep (-f.relHfDb, 16.0, 26.0);          // breath level: design value
        const double lowCentroid = 1.0 - smoothstep (f.centroidHz, 2500.0, 4000.0);

        ClassProbabilities s {};
        s[kClassSibilant] = hfPresent * hfDominant * intense * compact * (0.35 + 0.65 * sustained);
        s[kClassNonSibilant] = hfPresent * hfDominant * (1.0 - intense * compact) * (0.35 + 0.65 * sustained);
        s[kClassPlosive] = hfPresent * sharpOnset * (1.0 - sustained) * (0.5 + 0.5 * hfDominant);
        s[kClassBreath] = hfPresent * (1.0 - voiced) * quiet * lowCentroid * (1.0 - hfDominant * compact);
        s[kClassVoiced] = voiced * (1.0 - hfDominant) + 0.25 * voiced;
        s[kClassSilence] = 1.0 - hfPresent * (1.0 - 0.5 * voiced) - 0.5 * voiced;
        double sum = 0.0;
        for (auto& v : s)
        {
            v = std::max (v, 1.0e-4);
            sum += v;
        }
        for (auto& v : s)
            v /= sum;
        return s;
    }

private:
    Method method = Method::Auto;
};

} // namespace zygote::dsp
