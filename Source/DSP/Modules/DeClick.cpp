#include "DSP/Modules/DeClick.h"

#include "DSP/Core/Tune.h"

namespace zygote::repair
{
void LowRatePath::prepare (double, int factorIn, int)
{
    factor = factorIn;
    length = factor * 16 + 1;
    taps.assign ((std::size_t) length, 0.0f);
    double sum = 0.0;
    const double centre = 0.5 * (length - 1), cut = 0.42 / factor;
    for (int i = 0; i < length; ++i)
    {
        const double t = i - centre;
        const double sinc = std::abs (t) < 1.0e-9 ? 2.0 * cut : std::sin (kTwoPi * cut * t) / (kPi * t);
        const double w = 0.42 + 0.5 * std::cos (kPi * t / centre) + 0.08 * std::cos (2.0 * kPi * t / centre);
        taps[(std::size_t) i] = (float) (sinc * w);
        sum += sinc * w;
    }
    for (auto& t : taps)
        t = (float) (t / sum);
    history.assign ((std::size_t) (2 * length), 0.0f);
    lowLength = length / factor + 2;
    lowHistory.assign ((std::size_t) lowLength, 0.0f);
    reset();
}

void LowRatePath::reset() noexcept
{
    std::fill (history.begin(), history.end(), 0.0f);
    std::fill (lowHistory.begin(), lowHistory.end(), 0.0f);
    pos = phase = lowPos = 0;
}

namespace
{
    /** Sensitivity 0..1 to a threshold in robust standard deviations: 24 .. 3.6, about 9 at half travel. */
    float thresholdFor (double sensitivity, double offsetDb, float half) noexcept
    {
        const double t = half * std::pow (2.0, (0.5 - sensitivity) * 2.8);
        return (float) (t * dbToGain (offsetDb));
    }
    int roundUp (double v, int step) noexcept { return ((int) std::ceil (v) + step - 1) / step * step; }
}

void DeClick::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    fast.prepare (fs, maxBlock, [] (ImpulseRepair& e, double rate) {
        const double r = rate / 48000.0;
        e.prepare (rate, 64, (int) (2048 * std::max (1.0, r)), (int) (0.007 * rate) + 16, (int) (0.03 * rate) + 512, (int) (720 * r) + 1);
    });
    factor = 16 * (int) std::lround (fs / fast.rate());
    slow.prepare (fs / factor, 32, (int) (0.18 * fs / factor) + 16, (int) (0.021 * fs / factor) + 16, (int) (0.08 * fs / factor) + 128, (int) (0.016 * fs / factor) + 1);
    for (auto& l : low)
        l.prepare (fs, factor, maxBlock);
    for (auto& d : align)
        d.prepare ((int) (0.16 * fs) + 1024);
    for (auto& d : slowAlign)
        d.prepare ((int) (0.16 * fs) + 1024);
    for (auto& d : lowDry)
        d.prepare ((int) (0.1 * fs / factor) + 256);
    reset();
}

void DeClick::reset() noexcept
{
    fast.reset();
    slow.reset();
    for (auto& l : low)
        l.reset();
    for (auto& d : align)
        d.reset();
    for (auto& d : slowAlign)
        d.reset();
    for (auto& d : lowDry)
        d.reset();
    lowOffset = 0;
    activity = 0.0;
}

ImpulseSettings DeClick::fastSettings (const ParamSet& p, Quality q, double rate) noexcept
{
    const double r = rate / 48000.0;
    const int mode = p.choice (Param::ClickMode);
    const double sizeMs = std::min (p.get (Param::ClickSize), q == Quality::Live ? 1.5 : 6.0);
    ImpulseSettings s;
    s.order = std::min (64, (int) std::lround ((q == Quality::Live ? 28 : (q == Quality::Balanced ? ZR_TUNED (order, 32) : 48)) * std::sqrt (r)));
    s.window = (int) ((q == Quality::Live ? 768 : (q == Quality::Balanced ? 1024 : 2048)) * r);
    s.history = ZR_TUNED (pitch, 1) > 0.5 ? (int) (720 * r) : 0;
    s.hop = std::max (16, (int) ((q == Quality::Live ? 32 : 128) * r));
    s.maxGap = std::max (4, (int) std::lround (sizeMs * 0.001 * rate));
    s.after = (int) ((q == Quality::Live ? 0.0012 : (q == Quality::Balanced ? 0.003 : 0.005)) * rate);
    s.threshold = thresholdFor (p.unit (Param::ClickSensitivity), p.get (Param::ClickThreshold), mode == 1 ? 14.0f : (float) ZR_TUNED (threshold, 9.5));
    s.edge = (float) ZR_TUNED (edge, 2.2);
    s.density = mode == 1 ? 0.06f : 0.2f;
    s.transient = (float) p.unit (Param::ClickTransient) * (mode == 1 ? 0.7f : 1.0f);
    s.periodic = (float) p.unit (Param::ClickTransient) * (mode == 2 ? 0.7f : 1.0f);
    s.consonants = true;
    s.standOut = p.choice (Param::Networks) != 0 ? 0.0f : (float) (2.0 * p.unit (Param::ClickTransient) * (mode == 0 ? 1.0 : 0.6)); // an old record is full of long clicks
    s.silence = p.choice (Param::Networks) == 0;
    s.link = (float) p.unit (Param::ClickLink);
    s.reduction = (float) p.unit (Param::ClickReduction);
    s.widen = (float) p.unit (Param::ClickWidth) * (mode == 1 ? 0.5f : 1.0f);
    // Additive: the click is taken off the samples. Replace: the samples are rebuilt from the surroundings.
    const int method = p.choice (Param::ClickInterpolation);
    s.replace = method == 0 ? 0.0f : 1.0f;
    s.texture = method == 2 ? 0.7f : 0.0f;
    s.mergeGap = mode == 1 ? 2 : (int) ZR_TUNED (merge, 10);
    s.lowHz = p.get (Param::ClickFocusLow);
    s.highHz = p.get (Param::ClickFocusHigh);
    return s;
}

ImpulseSettings DeClick::slowSettings (const ParamSet& p, Quality) const noexcept
{
    // Runs at about 3 kHz. A thump is as smooth as speech, a model residual does not see it; what gives it
    // away is energy below the fundamental of the voice, where a clean recording is nearly empty.
    const double rate = fs / factor, r = rate / 3000.0;
    ImpulseSettings s;
    s.order = std::min (32, (int) std::lround (ZR_TUNED (slowOrder, 14) * std::sqrt (r)));
    s.window = (int) (ZR_TUNED (slowWindow, 384) * r);
    s.history = (int) (0.015 * rate);
    s.hop = 8;
    s.maxGap = std::max (12, (int) std::lround (std::max (p.get (Param::ClickSize), 6.0) * 0.001 * rate));
    s.after = (int) (ZR_TUNED (slowAfter, 0.014) * rate);
    s.threshold = thresholdFor (p.unit (Param::ClickSensitivity), p.get (Param::ClickThreshold), (float) ZR_TUNED (slowThreshold, 7));
    s.edge = (float) ZR_TUNED (slowEdge, 2.0);
    s.density = 0.5f;
    s.transient = (float) p.unit (Param::ClickTransient);
    s.link = (float) p.unit (Param::ClickLink);
    s.reduction = (float) p.unit (Param::ClickReduction);
    s.widen = (float) p.unit (Param::ClickWidth);
    s.replace = p.choice (Param::ClickInterpolation) == 0 ? 0.0f : 1.0f;
    s.mergeGap = std::max (2, (int) (0.0015 * rate));
    s.level = true;
    s.lowHz = 25.5;
    s.highHz = ZR_TUNED (slowHigh, 60);
    s.levelDelay = (int) std::lround (ZR_TUNED (slowDelay, 0.0045) * 75.0 / s.highHz * rate);
    s.periodic = 0.0f; // the band lies below the fundamental of a voice
    return s;
}

int DeClick::configure (const ParamSet& p, Quality q, int) noexcept
{
    const int mode = p.choice (Param::ClickMode);
    useFast = mode != 3;
    useSlow = mode == 3 || (q != Quality::Live && (mode == 2 || p.get (Param::ClickSize) > 6.0));
    fast.configure ([&] (double rate) { return fastSettings (p, q, rate); });
    slow.configure (slowSettings (p, q));
    const int fastLatency = useFast ? fast.latency() : 0;
    slowLatency = useSlow ? slow.settings().latency() * factor + low[0].latency() : 0;
    latency = fastLatency + slowLatency;
    for (auto& d : slowAlign)
        d.setDelay (slowLatency);
    for (auto& d : lowDry)
        d.setDelay (slow.settings().latency());
    for (auto& d : align)
        d.setDelay (0);
    reset();
    return latency;
}

void DeClick::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    double changed = 0.0;
    float excess = 0.0f;
    std::int64_t time = context.inputTime;

    if (useSlow)
    {
        slow.update (slowSettings (p, context.quality));
        // Low-rate copy, repaired; the difference to its own delayed input is what the thump repair removes.
        for (int i = 0; i < n; ++i)
        {
            std::array<float, kMaxChannels> lowSample {};
            bool ready = false;
            for (int c = 0; c < channels; ++c)
                ready = low[(std::size_t) c].push (x[c][i], lowSample[(std::size_t) c]);
            if (ready)
            {
                std::array<float, kMaxChannels> repairedLow = lowSample;
                std::array<float*, kMaxChannels> ptr { &repairedLow[0], &repairedLow[1] };
                slow.process (ptr.data(), channels, 1, [] (int) { return 0; }, [&] (const ImpulseEvent& e, int) {
                    changed += e.length * factor;
                    excess = std::max (excess, e.excess);
                    DefectEvent d;
                    d.start = time + i - slowLatency + low[0].latency() / 2 + (std::int64_t) e.start * factor;
                    d.length = e.length * factor;
                    d.severity = (float) clamp01 (0.35 + 0.15 * std::log2 (std::max (1.0f, e.excess)));
                    d.confidence = (float) clamp01 (0.5 + 0.25 * std::log2 (std::max (1.0f, e.excess)));
                    d.lowHz = 20.0f;
                    d.highHz = (float) (0.4 * fs / factor);
                    d.type = DefectType::Click;
                    d.channel = (std::uint8_t) (1 << e.channel);
                    d.repaired = true;
                    context.events->add (d);
                });
                for (int c = 0; c < channels; ++c)
                {
                    float dry = 0.0f;
                    lowDry[(std::size_t) c].process (&lowSample[(std::size_t) c], &dry, 1);
                    low[(std::size_t) c].feed (repairedLow[(std::size_t) c] - dry);
                }
                lowOffset = 0;
            }
            for (int c = 0; c < channels; ++c)
            {
                float delayed = 0.0f;
                slowAlign[(std::size_t) c].process (&x[c][i], &delayed, 1);
                x[c][i] = delayed + low[(std::size_t) c].pull (lowOffset);
            }
            lowOffset = std::min (lowOffset + 1, factor - 1);
        }
    }

    if (useFast)
    {
        fast.update ([&] (double rate) { return fastSettings (p, context.quality, rate); });
        const std::int64_t first = time - slowLatency;
        fast.process (
            x, channels, n, context.voice->bandwidth(),
            [&] (int at) {
                const auto& v = context.voice->at (first + at);
                return v.voicing > 0.35f && v.f0 > 50.0f ? v.f0 : 0.0f;
            },
            [&] (int at, int length, const ImpulseEvent& e) {
                changed += length;
                excess = std::max (excess, e.excess);
                DefectEvent d;
                d.start = first + at;
                d.length = length;
                d.severity = (float) clamp01 (0.25 + 0.15 * std::log2 (std::max (1.0f, e.excess)));
                d.confidence = (float) clamp01 (0.5 + 0.25 * std::log2 (std::max (1.0f, e.excess)));
                d.lowHz = (float) p.get (Param::ClickFocusLow);
                d.highHz = (float) std::min (p.get (Param::ClickFocusHigh), 0.5 * fs);
                d.type = DefectType::Click;
                d.channel = (std::uint8_t) (1 << e.channel);
                d.repaired = true;
                context.events->add (d);
            },
            context.detector.data());
    }

    const double a = std::exp (-(double) n / (0.3 * fs));
    activity = a * activity + (1.0 - a) * std::min (1.0, 8.0 * changed / std::max (1, n));
    meter.activity.store ((float) clamp01 (activity * 4.0), std::memory_order_relaxed);
    const float previous = meter.reductionDb.load (std::memory_order_relaxed);
    meter.reductionDb.store (std::max (excess > 0.0f ? (float) std::min (40.0, 6.0 + gainToDb (excess)) : 0.0f, previous * (float) a), std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------------------------------------

void DeCrackle::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    repair.prepare (fs, maxBlock, [] (ImpulseRepair& e, double rate) {
        e.prepare (rate, 48, (int) (2048 * std::max (1.0, rate / 48000.0)), (int) (0.0015 * rate) + 8, (int) (0.01 * rate) + 512);
    });
    reset();
}

void DeCrackle::reset() noexcept
{
    repair.reset();
    activity = 0.0;
    lastEvent = -1;
}

ImpulseSettings DeCrackle::settings (const ParamSet& p, Quality q, double rate) noexcept
{
    const double r = rate / 48000.0;
    const int mode = p.choice (Param::CrackleMode);
    const double density = p.unit (Param::CrackleDensity);
    ImpulseSettings s;
    s.order = std::min (48, (int) std::lround ((q == Quality::Studio ? 40 : 28) * std::sqrt (r)));
    s.window = (int) ((q == Quality::Live ? 768 : 1024) * r);
    s.hop = std::max (16, (int) ((q == Quality::Live ? 32 : 128) * r));
    s.maxGap = std::max (3, (int) std::lround ((mode == 0 ? 0.0009 : 0.0007) * rate));
    s.after = (int) (0.001 * rate);
    s.threshold = thresholdFor (p.unit (Param::CrackleSensitivity), 0.0, mode == 0 ? 5.0f : (mode == 1 ? 5.8f : 6.0f));
    const bool today = p.choice (Param::Networks) == 0; // sessions of earlier versions keep their sound
    s.edge = today ? (float) ZR_TUNED (crackleEdge, 2.4) : 1.9f;
    s.density = (float) (0.02 + 0.4 * density * density);
    // Dense crackle raises the residual scale itself: the detector goes lower as the density control rises.
    s.threshold *= (float) (1.25 - 0.5 * density);
    s.transient = (float) p.unit (Param::CrackleTransient) * (mode == 2 ? 1.4f : 0.8f);
    s.periodic = mode == 0 ? 0.0f : (float) p.unit (Param::CrackleTransient) * (mode == 1 ? 1.4f : 0.7f);
    s.link = 0.0f;
    s.silence = today;
    s.crowd = today ? (float) ZR_TUNED (crackleCrowd, 0.6) : 0.0f;
    s.crowdLoud = today ? (float) ZR_TUNED (crackleLoud, 0.3) : 0.0f;
    s.reduction = (float) p.unit (Param::CrackleReduction);
    s.replace = (float) p.unit (Param::CrackleRebuild);
    s.smoothing = (float) p.unit (Param::CrackleSmoothing);
    s.widen = 0.0f;
    s.mergeGap = 2;
    s.refine = false;
    s.lowHz = p.get (Param::CrackleLow);
    s.highHz = p.get (Param::CrackleHigh);
    return s;
}

int DeCrackle::configure (const ParamSet& p, Quality q, int) noexcept
{
    repair.configure ([&] (double rate) { return settings (p, q, rate); });
    return repair.latency();
}

void DeCrackle::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    repair.update ([&] (double rate) { return settings (p, context.quality, rate); });
    const int latency = repair.latency();
    double changed = 0.0;
    int count = 0;
    repair.process (
        x, channels, n, context.voice->bandwidth(),
        [&] (int at) {
            const auto& v = context.voice->at (context.inputTime + at);
            return v.voicing > 0.35f && v.f0 > 50.0f ? v.f0 : 0.0f;
        },
        [&] (int, int length, const ImpulseEvent&) {
            changed += length;
            ++count;
        },
        context.detector.data());
    if (count > 0 && context.inputTime - lastEvent > (std::int64_t) (0.02 * fs))
    {
        // One event stands for the crackle of the block: thousands of ticks would flood the log.
        lastEvent = context.inputTime;
        DefectEvent d;
        d.start = context.inputTime - latency;
        d.length = std::max (n, (int) (0.02 * fs));
        d.severity = (float) clamp01 (0.15 + 0.1 * count);
        d.confidence = 0.6f;
        d.lowHz = (float) p.get (Param::CrackleLow);
        d.highHz = (float) std::min (p.get (Param::CrackleHigh), 0.5 * fs);
        d.type = DefectType::Crackle;
        d.channel = 3;
        d.repaired = true;
        context.events->add (d);
    }
    const double a = std::exp (-(double) n / (0.3 * fs));
    activity = a * activity + (1.0 - a) * changed / std::max (1, n * channels);
    meter.activity.store ((float) clamp01 (activity * 20.0), std::memory_order_relaxed);
    meter.reductionDb.store ((float) std::min (40.0, activity * 400.0), std::memory_order_relaxed);
}

} // namespace zygote::repair
