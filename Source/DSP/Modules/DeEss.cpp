#include "DSP/Modules/DeEss.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Zyda/Engine/ZSCI/ZydaProcessor.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void EssCurve::set (const ParamSet& p) noexcept
{
    threshold = p.get (Param::EssThreshold);
    slope = 1.0 - 1.0 / p.get (Param::EssRatio);
    range = p.get (Param::EssRange);
    guard = p.unit (Param::EssGuard);
    gate = 8.0 - 16.0 * p.unit (Param::EssSensitivity);
}

void EssCurve::Vowels::update (double bodyDb, bool voiced, double seconds) noexcept
{
    // Up within 15 ms while the voice sounds, down by 6 dB per second.
    if (voiced && bodyDb > db)
    {
        db += (1.0 - std::exp (-seconds / 0.015)) * (bodyDb - db);
        known = known || bodyDb - db < 3.0;
    }
    else
        db -= 6.0 * seconds;
}

double EssCurve::reduction (double highDb, double bodyDb, double noiseDb, const Vowels& vowels, double age) const noexcept
{
    const double over = highDb - vowels.db - threshold;
    if (over <= -3.0 || ! vowels.known)
        return 0.0;
    // Knee of 6 dB around the threshold.
    const double bent = over >= 3.0 ? over : (over + 3.0) * (over + 3.0) / 12.0;
    double r = std::min (range, slope * bent);
    r *= smoothstep (highDb - bodyDb, gate - 3.0, gate + 3.0);
    r *= smoothstep (highDb, std::max (noiseDb + 6.0, -66.0), std::max (noiseDb + 14.0, -58.0));
    // The short burst of a t or k carries meaning and does not hurt.
    return r * (1.0 - guard * (1.0 - smoothstep (age, 0.0, 0.020)));
}

// ---- time domain ------------------------------------------------------------------------------------------

namespace
{
/** Settings of the sibilance engine that belong to the controls of this plug-in. */
dsp::ZydaParameters zydaSettings (const ParamSet& p, Quality q, bool linked, double whisper = 0.0) noexcept
{
    dsp::ZydaParameters z;
    const bool leveler = p.choice (Param::EssMode) == 0;
    z.leveler = leveler;
    // A whisper has weak vowels and strong consonants by nature: against them every S would be too loud.
    z.levelerTargetDb = std::min (0.0, p.get (Param::EssTarget) + 9.0 * whisper);
    z.levelerEvenness = p.get (Param::EssEvenness);
    z.levelerLiftDb = p.get (Param::EssLift);
    z.levelerLookahead = p.choice (Param::EssAhead) == 1 ? dsp::LevelerLookahead::Ms300 : dsp::LevelerLookahead::Off;
    z.whistle = p.get (Param::EssWhistle) > 0.0;
    z.whistleAmount = p.get (Param::EssWhistle);
    z.lookahead = dsp::LookaheadChoice::Custom;
    z.lookaheadCustomMs = p.get (Param::EssLookahead);
    z.thresholdDb = p.get (Param::EssThreshold);
    z.ratio = p.get (Param::EssRatio);
    z.rangeDb = z.maxReductionDb = p.get (Param::EssRange) * (1.0 - 0.6 * whisper);
    z.attackMs = p.get (Param::EssAttack);
    z.releaseMs = p.get (Param::EssRelease);
    z.sensitivity = p.get (Param::EssSensitivity);
    z.vocalBrightness = p.get (Param::EssBrightness);
    z.intelligibilityGuard = z.consonantProtection = z.fricativeProtection = z.transientProtection = p.get (Param::EssGuard);
    // Adaptive: the version on the short-time spectrum (11 ms) unless the quality asks for the lowest latency.
    z.performance = leveler || q == Quality::Live ? dsp::PerformanceMode::Balanced : dsp::PerformanceMode::HighQuality;
    z.stereo = linked ? dsp::StereoMode::Linked : dsp::StereoMode::DualMono;
    z.stereoLink = p.get (Param::EssLink);
    // Until version 0.4 there was only the classifier of ZYGOTE DEESS 0.5.0.
    constexpr dsp::DetectorEngine kEngines[] { dsp::DetectorEngine::Neural, dsp::DetectorEngine::Studio, dsp::DetectorEngine::Classic };
    z.engine = p.version() < 4 ? dsp::DetectorEngine::Classic : kEngines[std::clamp (p.choice (Param::EssEngine), 0, 2)];
    return z;
}
} // namespace

DeEss::DeEss() : zyda (std::make_unique<dsp::ZydaProcessor>()) {}
DeEss::~DeEss() = default;

void DeEss::prepare (double sampleRate, int maxBlock)
{
    zyda->prepare (sampleRate, maxBlock, kMaxChannels);
    twin.assign ((std::size_t) std::max (1, maxBlock), 0.0f);
    fs = sampleRate;
    stepSize = std::max (8, (int) std::lround (16.0 * fs / 48000.0));
    for (auto& c : channel)
        c.line.assign ((std::size_t) std::ceil (0.0105 * fs) + 2, 0.0f);
    reset();
}

void DeEss::reset() noexcept
{
    for (auto& c : channel)
    {
        for (auto* f : { &c.high1, &c.high2, &c.bodyHigh, &c.bodyLow, &c.shelf, &c.bell, &c.air })
            f->reset();
        c.highEnergy = c.bodyEnergy = c.age = c.wanted = c.reduction = 0.0;
        c.vowels = {};
        c.highDb = c.bodyDb = -90.0;
        std::fill (c.line.begin(), c.line.end(), 0.0f);
        c.pos = 0;
    }
    fill = 0;
    activity = 0.0;
}

int DeEss::configure (const ParamSet& p, Quality q, int) noexcept
{
    reset();
    useZyda = p.choice (Param::EssMode) <= 1;
    if (useZyda)
    {
        const auto z = zydaSettings (p, q, true);
        zyda->setParameters (z);
        zyda->restart();
        return dsp::ZydaProcessor::latencyFor (z, fs);
    }
    lookahead = std::clamp ((int) std::lround (p.get (Param::EssLookahead) * 0.001 * fs), 0, (int) channel[0].line.size() - 1);
    return lookahead;
}

void DeEss::processZyda (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double f = 0.72 * std::min (p.get (Param::EssFrequency), 0.42 * fs);
    for (int c = 0; c < channels; ++c)
        if (float* d = context.detector[(std::size_t) c])
        {
            auto& ch = channel[(std::size_t) c];
            ch.high1.setParameters (f, 0.541, fs);
            ch.high2.setParameters (f, 1.307, fs);
            for (int i = 0; i < n; ++i)
                d[i] = (float) ch.high2.process (ch.high1.process (x[c][i]).hp).hp;
        }
    zyda->setParameters (zydaSettings (p, context.quality, context.linked, context.voice->at (context.inputTime).whisper));
    // The engine is ready for two channels. A single one is given twice: equal channels cost it no more than one.
    if (channels == 1)
        std::copy (x[0], x[0] + n, twin.begin());
    float* both[kMaxChannels] { x[0], channels > 1 ? x[1] : twin.data() };
    zyda->process (both, kMaxChannels, n);
    const auto& m = zyda->meters();
    const double now = std::max ({ 0.0, (double) m.grTotalDb, (double) m.levelerGainDb });
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * (now > 0.05 ? 1.0 : 0.0);
    meter.reductionDb.store ((float) now, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

void DeEss::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    if (useZyda)
        return processZyda (x, channels, n, context);
    const auto& p = *context.params;
    EssCurve curve;
    curve.set (p);
    const bool wide = p.choice (Param::EssMode) == 2;
    const double f = std::min (p.get (Param::EssFrequency), 0.42 * fs), focus = p.unit (Param::EssFocus), bright = p.unit (Param::EssBrightness);
    const double t = stepSize / fs;
    const double attack = std::exp (-t / std::max (1.0e-5, p.get (Param::EssAttack) * 0.001 / 2.3)), release = std::exp (-t / (p.get (Param::EssRelease) * 0.001 / 2.3));
    const double link = context.linked ? p.unit (Param::EssLink) : 0.0;
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        ch.high1.setParameters (0.72 * f, 0.541, fs);
        ch.high2.setParameters (0.72 * f, 1.307, fs);
        ch.bodyHigh.setParameters (120.0, kButterworthQ, fs);
        ch.bodyLow.setParameters (3000.0, kButterworthQ, fs);
    }
    const double shelfWarp = std::tan (kPi * 0.8 * f / fs), bellWarp = std::tan (kPi * std::min (1.35 * f, 0.45 * fs) / fs);
    const double airWarp = std::tan (kPi * std::min (2.3 * f, 0.46 * fs) / fs);
    double deepest = 0.0;
    int busy = 0;

    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const double in = x[c][i], h = ch.high2.process (ch.high1.process (in).hp).hp, b = ch.bodyLow.process (ch.bodyHigh.process (in).hp).lp;
            ch.highEnergy += h * h;
            ch.bodyEnergy += b * b;
            if (context.detector[(std::size_t) c] != nullptr)
                context.detector[(std::size_t) c][i] = (float) h;
        }
        if (++fill >= stepSize)
        {
            fill = 0;
            const auto& v = context.voice->at (context.inputTime + i);
            const double floorDb = powerToDb (dbToPower (v.bandFloorDb[9]) + dbToPower (v.bandFloorDb[10]) + dbToPower (v.bandFloorDb[11]) + dbToPower (v.bandFloorDb[12]));
            double most = 0.0;
            for (int c = 0; c < channels; ++c)
            {
                auto& ch = channel[(std::size_t) c];
                const auto smooth = [t] (double& state, double energy, double up, double down) {
                    const double db = powerToDb (energy + 1.0e-12);
                    state += (1.0 - std::exp (-t / (db > state ? up : down))) * (db - state);
                };
                smooth (ch.highDb, ch.highEnergy / stepSize, 0.0007, 0.005);
                smooth (ch.bodyDb, ch.bodyEnergy / stepSize, 0.0007, 0.005);
                ch.highEnergy = ch.bodyEnergy = 0.0;
                ch.age = curve.sibilant (ch.highDb, ch.bodyDb) ? ch.age + t : 0.0;
                ch.vowels.update (ch.bodyDb, v.voicing > 0.5f && v.active > 0.5f, t);
                ch.wanted = curve.reduction (ch.highDb, ch.bodyDb, floorDb, ch.vowels, ch.age);
                most = std::max (most, ch.wanted);
            }
            for (int c = 0; c < channels; ++c)
            {
                auto& ch = channel[(std::size_t) c];
                const double goal = ch.wanted + link * (most - ch.wanted);
                ch.reduction = goal + (goal > ch.reduction ? attack : release) * (ch.reduction - goal);
                if (goal == 0.0 && ch.reduction < 0.01)
                {
                    ch.reduction = 0.0;
                    ch.shelf.reset();
                    ch.bell.reset();
                    ch.air.reset();
                }
                else if (! wide)
                {
                    // Dynamic shelf, bell and air shelf in state-variable form: exactly flat at 0 dB.
                    ch.shelf.setRaw (shelfWarp * std::pow (10.0, -ch.reduction * (1.0 - focus) / 80.0), 1.0 / 0.8);
                    ch.bell.setRaw (bellWarp, 1.0 / (0.9 * std::pow (10.0, -ch.reduction * focus / 40.0)));
                    ch.air.setRaw (airWarp * std::pow (10.0, 0.6 * bright * ch.reduction / 80.0), 1.0 / 0.8);
                }
                deepest = std::max (deepest, ch.reduction);
            }
        }
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const int size = (int) ch.line.size();
            ch.line[(std::size_t) ch.pos] = x[c][i];
            const int at = ch.pos - lookahead;
            float y = ch.line[(std::size_t) (at < 0 ? at + size : at)];
            ch.pos = ch.pos + 1 == size ? 0 : ch.pos + 1;
            if (ch.reduction > 0.0)
            {
                ++busy;
                if (wide)
                    y *= (float) fastDbToGain ((float) -ch.reduction);
                else
                {
                    const auto high = [] (Svf& s, double v, double A) {
                        const auto o = s.process (v);
                        return A * A * o.hp + A * s.damping() * o.bp + o.lp;
                    };
                    double v = high (ch.shelf, y, fastDbToGain ((float) (-0.5 * ch.reduction * (1.0 - focus))));
                    const double A = fastDbToGain ((float) (-0.5 * ch.reduction * focus));
                    v += ch.bell.damping() * (A * A - 1.0) * ch.bell.process (v).bp;
                    if (bright > 0.0)
                        v = high (ch.air, v, fastDbToGain ((float) (0.3 * bright * ch.reduction)));
                    y = (float) v;
                }
            }
            x[c][i] = y;
        }
    }
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * ((double) busy / (n * channels));
    meter.reductionDb.store ((float) deepest, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

// ---- short-time spectrum ----------------------------------------------------------------------------------

void SpectralDeEss::prepare (double, int maxBins)
{
    for (auto* v : { &power, &smooth })
        v->assign ((std::size_t) maxBins, 0.0f);
    prefix.assign ((std::size_t) maxBins + 1, 0.0f);
    for (auto& c : channel)
        c.gainDb.assign ((std::size_t) maxBins, 0.0f);
}

void SpectralDeEss::configure (const ParamSet&, const SpectralLayout& l) noexcept
{
    layout = l;
    reset();
}

void SpectralDeEss::reset() noexcept
{
    for (auto& c : channel)
    {
        c.reduction = c.age = 0.0;
        c.vowels = {};
        std::fill (c.gainDb.begin(), c.gainDb.end(), 0.0f);
    }
    activity = 0.0;
}

void SpectralDeEss::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& v = frame.context->voice->at (frame.time);
    EssCurve curve;
    curve.set (p);
    // Hybrid keeps part of the even reduction of the whole band.
    const double focus = p.unit (Param::EssFocus) * (p.choice (Param::EssMode) == 5 ? 0.5 : 1.0);
    const double f = std::min (p.get (Param::EssFrequency), 0.42 * layout.sampleRate), bright = p.unit (Param::EssBrightness);
    const int bins = layout.bins, first = std::max (2, layout.bin (0.6 * f)), from = layout.bin (0.72 * f);
    const int bodyA = std::max (1, layout.bin (120.0)), bodyB = layout.bin (3000.0);
    const double norm = 8.0 / (3.0 * (double) layout.size * layout.size) * 2.0;
    const double floorDb = powerToDb (dbToPower (v.bandFloorDb[9]) + dbToPower (v.bandFloorDb[10]) + dbToPower (v.bandFloorDb[11]) + dbToPower (v.bandFloorDb[12]));
    const float attack = layout.coefficient (p.get (Param::EssAttack) * 0.001 / 2.3), release = layout.coefficient (p.get (Param::EssRelease) * 0.001 / 2.3);
    const double link = frame.context->linked ? p.unit (Param::EssLink) : 0.0;

    std::array<double, kMaxChannels> wanted {}, level {};
    double most = 0.0;
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* re = frame.re[(std::size_t) c];
        const float* im = frame.im[(std::size_t) c];
        double high = 1.0e-20, body = 1.0e-20;
        for (int k = from; k < bins; ++k)
            high += re[k] * re[k] + im[k] * im[k];
        for (int k = bodyA; k < bodyB; ++k)
            body += re[k] * re[k] + im[k] * im[k];
        level[(std::size_t) c] = high / (bins - from);
        auto& ch = channel[(std::size_t) c];
        const double highDb = powerToDb (high * norm + 1.0e-12), bodyDb = powerToDb (body * norm + 1.0e-12);
        ch.age = curve.sibilant (highDb, bodyDb) ? ch.age + layout.hopSeconds() : 0.0;
        ch.vowels.update (bodyDb, v.voicing > 0.5f && v.active > 0.5f, layout.hopSeconds());
        wanted[(std::size_t) c] = curve.reduction (highDb, bodyDb, floorDb, ch.vowels, ch.age);
        most = std::max (most, wanted[(std::size_t) c]);
    }

    double deepest = 0.0;
    for (int c = 0; c < frame.channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        const double r = wanted[(std::size_t) c] + link * (most - wanted[(std::size_t) c]);
        ch.reduction = r;
        deepest = std::max (deepest, r);
        if (frame.wantDetector)
            for (int k = 0; k < from; ++k)
                re[k] = im[k] = 0.0f;

        // Where: the peaks of the spectrum smoothed over a sixth of an octave.
        if (r > 0.0)
        {
            prefix[0] = 0.0f;
            for (int k = 0; k < bins; ++k)
                prefix[(std::size_t) k + 1] = prefix[(std::size_t) k] + re[k] * re[k] + im[k] * im[k];
        }
        for (int k = first; k < bins; ++k)
        {
            const auto i = (std::size_t) k;
            float goal = 0.0f;
            if (r > 0.0)
            {
                const int w = std::max (1, k / 17), a = std::max (first, k - w), b = std::min (bins, k + w + 1);
                const double s = (prefix[(std::size_t) b] - prefix[(std::size_t) a]) / (b - a);
                const double over = fastPowerToDb ((float) (s / level[(std::size_t) c]) + 1.0e-12f);
                const double shape = 1.0 + focus * (1.5 * smoothstep (over, -8.0, 5.0) - 1.0);
                const double hz = k * layout.binHz() / f;
                const double edge = smoothstep (hz, 0.6, 0.85), air = 1.0 - 0.7 * bright * smoothstep (hz, 1.7, 2.8);
                goal = (float) (r * shape * edge * air);
            }
            auto& g = ch.gainDb[i];
            g = goal + (goal > g ? attack : release) * (g - goal);
            if (g < 0.01f)
                g = 0.0f;
            else if (! frame.wantDetector)
            {
                const float m = fastDbToGain (-g);
                re[k] *= m;
                im[k] *= m;
            }
        }
    }
    const float a = layout.coefficient (0.5);
    activity = a * activity + (1.0 - a) * (deepest > 0.1 ? 1.0 : 0.0);
    meter.reductionDb.store ((float) deepest, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

} // namespace zygote::repair
