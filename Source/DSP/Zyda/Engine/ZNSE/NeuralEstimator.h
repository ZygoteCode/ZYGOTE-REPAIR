#pragma once

#include "DSP/Zyda/Core/Experiments.h"
#include "DSP/Zyda/Core/MathUtils.h"
#include "DSP/Zyda/Filtering/AnalysisFilterbank.h"
#include "DSP/Zyda/Engine/ZNSE/NeuralFrontEnd.h"
#include "DSP/Zyda/Engine/ZNSE/TemporalNet.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace zygote::dsp
{
/** What a ZNSE network says about one instant (docs/mathematics/neural_formulation.md, section 3). Levels are absolute (dB). */
struct SibilanceEstimate
{
    static constexpr int kBands = NeuralFrontEnd::kHigh; // third octaves from 2 to 16 kHz
    static constexpr int kKinds = 5;                     // soft fricative, voice, stop burst, breath, silence

    double logit = -8.0;                     // of the probability that a sibilant sounds
    double levelDb = kFloorDb;               // level above 2 kHz of the whole sibilant the instant belongs to: a logistic
    double scaleDb = 2.0;                    //   distribution with this centre and this scale
    double plainDb = kFloorDb;               // aligned(): the same centre before the rule for the start of a sibilant
    std::array<double, kBands> bandDb {};    // its mean spectrum
    std::array<double, kKinds> kind {};      // what sounds if it is not a sibilant (probabilities, sum 1)
    std::array<double, kBands> share {};     // how much of the power of each band is the sibilant's

    [[nodiscard]] double probability (double shift = 0.0) const noexcept { return 1.0 / (1.0 + std::exp (-(logit + shift))); }

    /** Share of the full reduction to apply when a sibilant is only probable. If an error of e dB costs |e|^q, the best
        answer to "g dB with probability p, else 0" is g / (1 + ((1 - p) / p)^(1 / (q - 1))): the logit divided by q - 1.
        shift: the logarithm of the ratio between the cost of leaving a sibilant and that of dulling something else.
        q = 4/3 (an error twice as large counts 2.5 times) and the ratio e^kCaution (Sensitivity moves it) are chosen on ten
        voices no network is trained on (Research/Python/zn/judge.py --tune). The logits are calibrated when the weights are
        written: they are the log-odds of a sibilant in ordinary recordings, so one caution serves every lag and network. */
    static constexpr double kCostExponent = 4.0 / 3.0;
    static constexpr double kCaution = -2.4;
    [[nodiscard]] double presence (double shift = 0.0) const noexcept { return 1.0 / (1.0 + std::exp (-(logit + shift) / (kCostExponent - 1.0))); }
};

/** E[max(0, L - T)] for a level L with a logistic distribution (centre, scale): the reduction that a threshold T asks for
    when the level is known only so well,

        s ln (1 + exp ((centre - T) / s)).

    A soft knee is the same thing: the quadratic knee of width K is E[max(0, L + U - T)] with U uniform over K dB, whose
    variance K^2 / 12 a logistic distribution has at the scale K / (2 pi). Independent uncertainties add their variances, so
    the knee of the user and the doubt of the network become one scale. */
[[nodiscard]] inline double expectedExcess (double overDb, double scaleDb, double kneeDb) noexcept
{
    const double k = kneeDb / (2.0 * kPi);
    const double s = std::sqrt (scaleDb * scaleDb + k * k);
    if (s < 1.0e-6)
        return std::max (0.0, overDb);
    const double z = overDb / s;
    return z > 30.0 ? overDb : s * std::log1p (std::exp (z));
}

/** Reads the head `lag` of a network; voiceDb: the level of the voice its input was compared with at that instant. */
inline void interpret (TemporalNet& net, int lag, double voiceDb, SibilanceEstimate& e) noexcept
{
    std::array<float, 32> o {};
    net.read (lag, o.data());
    e.logit = std::clamp ((double) o[0], -16.0, 16.0);
    e.levelDb = 10.0 * o[1] - 10.0 + voiceDb;
    e.scaleDb = 0.35 + 3.0 * std::log1p (std::exp (std::min ((double) o[2], 30.0)));
    double total = 0.0;
    for (int b = 0; b < SibilanceEstimate::kBands; ++b)
    {
        e.bandDb[(std::size_t) b] = 20.0 * o[(std::size_t) (3 + b)] - 25.0 + voiceDb;
        total += dbToPower (e.bandDb[(std::size_t) b]);
        e.share[(std::size_t) b] = 1.0 / (1.0 + std::exp (-(double) o[(std::size_t) (18 + b)]));
    }
    // One level, one spectrum: the bands are moved so that together they have the level.
    const double shift = e.levelDb - powerToDb (total);
    for (auto& v : e.bandDb)
        v += shift;
    double top = -1.0e30, sum = 0.0;
    for (int k = 0; k < SibilanceEstimate::kKinds; ++k)
        top = std::max (top, (double) o[(std::size_t) (13 + k)]);
    for (int k = 0; k < SibilanceEstimate::kKinds; ++k)
        sum += e.kind[(std::size_t) k] = std::exp (o[(std::size_t) (13 + k)] - top);
    for (auto& v : e.kind)
        v /= sum;
}

#if defined(ZYGOTE_EXPERIMENTS) && ZYGOTE_EXPERIMENTS
/** Development only: the truth in place of the network (ZD_ORACLE = a file of float32 rows, one per millisecond: logit, level,
    scale, 10 bands, dB absolute). What the engine does with it is the ceiling no training can raise. */
struct Oracle
{
    static constexpr int kColumns = 13;
    std::vector<float> rows;
    Oracle()
    {
        char* path = nullptr;
        std::size_t length = 0;
        if (_dupenv_s (&path, &length, "ZD_ORACLE") != 0 || path == nullptr)
            return;
        std::FILE* f = nullptr;
        if (fopen_s (&f, path, "rb") == 0 && f != nullptr)
        {
            float v[kColumns];
            while (std::fread (v, sizeof (float), kColumns, f) == kColumns)
                rows.insert (rows.end(), v, v + kColumns);
            std::fclose (f);
        }
        std::free (path);
    }
    static const Oracle& get()
    {
        static const Oracle o;
        return o;
    }
    void answer (long long instant, SibilanceEstimate& e) const noexcept
    {
        const long long n = (long long) rows.size() / kColumns;
        if (n == 0)
            return;
        const float* r = rows.data() + std::clamp (instant, 0ll, n - 1) * kColumns;
        e.logit = r[0];
        e.levelDb = r[1];
        e.scaleDb = r[2];
        for (int b = 0; b < SibilanceEstimate::kBands; ++b)
        {
            e.bandDb[(std::size_t) b] = r[3 + b];
            e.share[(std::size_t) b] = 1.0;
        }
    }
};
#endif

/** ZNSE - Zygote Neural Sibilance Estimator: front end + network of one detector channel. Every millisecond it hears the
    band energies of the filterbank the engine already runs, and answers for two instants: `now` (events, display) and
    `aligned`, the instant whose audio is about to leave the plug-in. Real-time safe after prepare(). */
class NeuralEstimator
{
public:
    void prepare (double sampleRate, const AnalysisFilterbank& bank, const TemporalWeights& weights)
    {
        front.prepare (sampleRate, bank);
        net.prepare (weights);
        nowLag = findLag (0);
        alignedLag = nowLag;
        reset();
    }

    void reset() noexcept
    {
        front.reset();
        net.reset();
        current = {};
        ahead = {};
        usual.reset (kUsualPriorDb);
        soundingMs = 0.0;
        silentMs = 1.0e6;
    }

    /** Index of the lag k (milliseconds) or the nearest smaller one the network has. */
    [[nodiscard]] int findLag (int k) const noexcept
    {
        int best = 0;
        const auto& lags = net.model().lags;
        for (int i = 0; i < (int) lags.size(); ++i)
            if (lags[(std::size_t) i] <= k)
                best = i;
        return best;
    }
    [[nodiscard]] int lagMilliseconds (int index) const noexcept { return net.model().lags[(std::size_t) index]; }
    void setAlignedLag (int index) noexcept
    {
        alignedLag = index;
        externalMs = -1;
    }
    /** Studio engine: what sounded `milliseconds` ago is said by the studio network, through adopt(). */
    void setExternal (int milliseconds) noexcept { externalMs = milliseconds; }
    void adopt (const SibilanceEstimate& e) noexcept
    {
        ahead = e;
#if defined(ZYGOTE_EXPERIMENTS) && ZYGOTE_EXPERIMENTS
        Oracle::get().answer (heard - 1 - externalMs, ahead);
#endif
        settleLevel();
    }
    /** How many milliseconds before the newest one aligned() is about. */
    [[nodiscard]] int alignedMilliseconds() const noexcept { return externalMs >= 0 ? externalMs : lagMilliseconds (alignedLag); }
    /** How loud the sibilants of this voice usually are, dB against NeuralFrontEnd::voicePowerDb(). */
    [[nodiscard]] double usualLevel() const noexcept { return usual.value; }

    /** After every AnalysisFilterbank::process(); true when the estimates are new. */
    bool process (const AnalysisFilterbank& bank) noexcept
    {
        if (! front.process (bank))
            return false;
        net.advance (front.inputVector().data());
        interpret (net, nowLag, front.voiceDb(), current);
#if defined(ZYGOTE_EXPERIMENTS) && ZYGOTE_EXPERIMENTS
        ++heard;
        Oracle::get().answer (heard - 1 - lagMilliseconds (nowLag), current);
#endif
        if (externalMs >= 0)
            return true;
        if (alignedLag == nowLag)
            ahead = current;
        else
            interpret (net, alignedLag, front.voiceDb(), ahead);
#if defined(ZYGOTE_EXPERIMENTS) && ZYGOTE_EXPERIMENTS
        Oracle::get().answer (heard - 1 - lagMilliseconds (alignedLag), ahead);
#endif
        settleLevel();
        return true;
    }

    [[nodiscard]] const SibilanceEstimate& now() const noexcept { return current; }
    [[nodiscard]] const SibilanceEstimate& aligned() const noexcept { return ahead; }
    [[nodiscard]] const NeuralFrontEnd& frontEnd() const noexcept { return front; }
    [[nodiscard]] int frameSamples() const noexcept { return front.frameSamples(); }

private:
    /** A sibilant that has only just begun counts as a usual one of this voice at least, until it has been heard for some 30 ms, and
        as one kStartMarginDb louder: while its presence is still a little in doubt, less than the whole reduction arrives. More than
        some dB would crush the starts of soft sibilants: Research/Python/neural_tune.py chooses it sibilant by sibilant, not by the
        mean of the first 10 ms. Only for the threshold: the S Leveler wants the best guess, plainDb.
        (The trial networks were timid, and stretching their guesses away from the usual level made the sibilants more even. The
        trained ones are 2.7 dB wrong after 10 ms and 1.9 dB after 30; stretched they were 4.2 and 3.1 dB wrong.) */
    void settleLevel() noexcept
    {
        const double p = ahead.probability(), voice = front.voicePowerDb();
        if (p > 0.5)
        {
            soundingMs = silentMs > 4.0 ? alignedMilliseconds() + 1.0 : soundingMs + 1.0;
            silentMs = 0.0;
        }
        else
        {
            soundingMs += 1.0;
            silentMs += 1.0;
        }
        const double relative = ahead.levelDb - voice;
        if (p > 0.7)
            usual.add (relative, 1.0, 60.0, ZD_KNOB ("ZD_USUAL", 600.0));
        const double early = silentMs <= 4.0 ? 1.0 - smoothstep (soundingMs, ZD_KNOB ("ZD_FROM", 12.0), ZD_KNOB ("ZD_TO", 30.0)) : 0.0;
        const double shift = early * clamp01 ((p - 0.6) / 0.35) * std::max (0.0, usual.value + ZD_KNOB ("ZD_START", kStartMarginDb) - relative);
        ahead.plainDb = ahead.levelDb;
        ahead.levelDb += shift;
        for (auto& v : ahead.bandDb)
            v += shift;
    }

#if defined(ZYGOTE_EXPERIMENTS) && ZYGOTE_EXPERIMENTS
    long long heard = 0;
#endif
    static constexpr double kUsualPriorDb = -8.0, kStartMarginDb = 2.0;
    BayesianMean usual;
    double soundingMs = 0.0, silentMs = 1.0e6;
    NeuralFrontEnd front;
    TemporalNet net;
    int nowLag = 0, alignedLag = 0, externalMs = -1;
    SibilanceEstimate current, ahead;
};

/** The studio network: the same input as the live one, heard delay() milliseconds on both sides of the instant it speaks
    about. For the Studio engine and Listen Ahead, whose audio waits long enough. */
class StudioEstimator
{
public:
    /** The answers of the last milliseconds stay available: a gain may want to start moving later than the network answers. */
    static constexpr int kKept = 16;

    void prepare (const TemporalWeights& weights)
    {
        net.prepare (weights);
        voice.assign ((std::size_t) net.delay() + 1, kFloorDb);
        reset();
    }

    void reset() noexcept
    {
        net.reset();
        std::fill (voice.begin(), voice.end(), kFloorDb);
        at = heard = 0;
        newest = 0;
        kept.fill ({});
    }

    /** One millisecond, after NeuralEstimator::process() returned true. */
    void process (const NeuralFrontEnd& front) noexcept
    {
        net.advance (front.inputVector().data());
        voice[at] = front.voiceDb();
        at = at + 1 == voice.size() ? 0 : at + 1; // now the oldest: delay() milliseconds ago
        newest = newest + 1 == kKept ? 0 : newest + 1;
        SibilanceEstimate& current = kept[(std::size_t) newest];
        interpret (net, 0, voice[at], current);
        if (heard <= voice.size())
            ++heard;
        if (heard < voice.size())
            current.logit = -16.0; // about a time before the start
    }

    /** The answer given `wait` milliseconds ago (0 .. kKept - 1), about the instant delay() + wait before the newest one. */
    [[nodiscard]] const SibilanceEstimate& estimate (int wait = 0) const noexcept
    {
        return kept[(std::size_t) ((newest - std::clamp (wait, 0, kKept - 1) + kKept) % kKept)];
    }
    [[nodiscard]] int delay() const noexcept { return net.delay(); }

private:
    TemporalNet net;
    std::vector<double> voice;
    std::size_t at = 0, heard = 0;
    std::array<SibilanceEstimate, kKept> kept {};
    int newest = 0;
};

} // namespace zygote::dsp
