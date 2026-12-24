#include "DSP/Modules/MouthDeClick.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Modules/MouthModel.h"
#include "DSP/Neural/TinyNet.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
namespace
{
    constexpr int kRebuild = 2; // Param::MouthEngine
    constexpr double kEdges[12] = { 1050, 1500, 2100, 2800, 3600, 4600, 5800, 7200, 9000, 11500, 15000, 20000 };
}

void MouthDeClick::prepare (double sampleRate, int)
{
    fs = sampleRate;
    size = 128;
    while (size * 48000.0 < 128.0 * fs * 0.75)
        size *= 2;
    hop = size / 4;
    bins = size / 2 + 1;
    fft.prepare (size);
    window.resize ((std::size_t) size);
    for (int i = 0; i < size; ++i)
        window[(std::size_t) i] = (float) std::sin (kPi * (i + 0.5) / size);
    scratch.assign ((std::size_t) size, 0.0f);
    workRe.assign ((std::size_t) bins, 0.0f);
    workIm.assign ((std::size_t) bins, 0.0f);
    gainCurve.assign ((std::size_t) bins, 0.0f);
    for (int b = 0; b <= kBands; ++b)
        edges[(std::size_t) b] = std::clamp ((int) std::lround (std::min (kEdges[b], 0.47 * fs) * size / fs), 2, bins - 1);
    for (int b = 1; b <= kBands; ++b)
        edges[(std::size_t) b] = std::max (edges[(std::size_t) b], std::min (edges[(std::size_t) b - 1] + 1, bins - 1));
    bodyLow = std::max (1, (int) std::lround (300.0 * size / fs));
    bodyHigh = std::max (bodyLow + 1, edges[0]);
    ringSize = 1;
    lane.prepare (fs, false);
    while (ringSize < std::max ((int) (0.075 * fs) + 2 * size, lane.size() + (NetworkModel::kMaxDelay + 5) * lane.hop()))
        ringSize *= 2;
    for (auto& c : channel)
    {
        c.input.prepare (ringSize, 4096);
        c.fix.assign ((std::size_t) ringSize, 0.0f);
        c.re.assign ((std::size_t) (kFrames * bins), 0.0f);
        c.im.assign ((std::size_t) (kFrames * bins), 0.0f);
        c.band.assign ((std::size_t) (kFrames * (kBands + 1)), -120.0f);
        c.score.assign ((std::size_t) kFrames, 0.0f);
    }
    reset();
}

void MouthDeClick::reset() noexcept
{
    for (auto& c : channel)
    {
        c.input.reset();
        std::fill (c.fix.begin(), c.fix.end(), 0.0f);
        std::fill (c.band.begin(), c.band.end(), -120.0f);
        std::fill (c.score.begin(), c.score.end(), -20.0f);
        c.usual = 0.0;
        c.eventStart = c.eventEnd = -1;
        c.eventPeak = 0.0f;
    }
    fill = 0;
    frames = clock = 0;
    activity = 0.0;
}

int MouthDeClick::configure (const ParamSet& p, Quality q, int) noexcept
{
    reset();
    const bool music = p.choice (Param::Content) != 0;
    rebuilding = p.choice (Param::MouthEngine) == kRebuild && lane.has (q, music);
    if (rebuilding)
    {
        lane.configure (q, music);
        return latency = lane.latency();
    }
    const double eventSize = 0.001 * p.get (Param::MouthSize), step = hop / fs;
    behind = std::clamp ((int) std::lround (eventSize / step), 6, kFrames / 2 - 8);
    // How far it looks past the click: enough for the click itself in Live, both sides alike in Studio.
    const double reach = q == Quality::Live ? std::min (0.006, eventSize) : (q == Quality::Balanced ? std::min (0.6 * eventSize, 0.012) : eventSize);
    ahead = std::clamp ((int) std::lround (reach / step), 5, behind);
    latency = (ahead + 3) * hop + size;
    return latency;
}

/** Spectrum and band levels of the newest frame. */
void MouthDeClick::analyse (Channel& c) noexcept
{
    const auto slot = (std::size_t) (frames & (kFrames - 1));
    const float* x = c.input.last (size);
    for (int i = 0; i < size; ++i)
        scratch[(std::size_t) i] = x[i] * window[(std::size_t) i];
    float* re = c.re.data() + slot * (std::size_t) bins;
    float* im = c.im.data() + slot * (std::size_t) bins;
    fft.forward (scratch.data(), re, im);
    float* out = c.band.data() + slot * (kBands + 1);
    const float norm = 4.0f / ((float) size * (float) size);
    const auto sum = [&] (int from, int to) {
        float s = 1.0e-12f;
        for (int k = from; k < to; ++k)
            s += (re[k] * re[k] + im[k] * im[k]) * norm;
        return fastPowerToDb (s);
    };
    for (int b = 0; b < kBands; ++b)
        out[b] = sum (edges[(std::size_t) b], edges[(std::size_t) b + 1]);
    out[kBands] = sum (bodyLow, bodyHigh);
}

/** What the network sees of a frame. Levels in dB / 20: the frame itself against the speech; its difference to seven
    places around it (medians of 18 .. 8 ms and 7.3 .. 3.3 ms before, 2.7 and 1.3 ms before, the same after up to 6 ms) and to
    one pitch period before; then what the shared analysis says. 117 values. */
namespace
{
constexpr int kMouthInputs = 117;
}

float MouthDeClick::ask (const Channel& c, std::int64_t frame, const VoiceFrame& v, [[maybe_unused]] double time) const noexcept
{
    constexpr int B = kBands + 1;
    const float* now = levels (c, frame);
    // Cheap test first: something must have risen within the last few milliseconds and gone down again.
    {
        const float* early = levels (c, frame - 5);
        const float* late = levels (c, frame + 5);
        float rise = 0.0f, fall = 0.0f;
        for (int b = 0; b < kBands; ++b)
        {
            rise = std::max (rise, now[b] - early[b]);
            fall = std::max (fall, now[b] - late[b]);
        }
        if (std::max (rise, fall) < 4.0f)
            return -20.0f;
    }
    std::array<float, (std::size_t) kMouthInputs> x;
    std::size_t at = 0;
    const auto put = [&x, &at] (float dB) { x[at++] = std::clamp (dB, -60.0f, 60.0f) / 20.0f; };
    for (int b = 0; b < B; ++b)
        put (now[b] - v.speechLevelDb);
    const auto median = [&] (int b, int from, int to) {
        std::array<float, 24> s;
        int n = 0;
        for (int j = from; j <= to; ++j)
            s[(std::size_t) n++] = levels (c, frame + j)[b];
        std::nth_element (s.begin(), s.begin() + n / 2, s.begin() + n);
        return s[(std::size_t) (n / 2)];
    };
    const int far = std::min (behind, 27);
    for (int b = 0; b < B; ++b)
        put (now[b] - median (b, -far, -std::min (12, far)));
    for (int b = 0; b < B; ++b)
        put (now[b] - median (b, -std::min (11, far), -5));
    for (const int j : { -4, -2, 2, 4 })
        for (int b = 0; b < B; ++b)
            put (now[b] - levels (c, frame + j)[b]);
    for (int b = 0; b < B; ++b)
        put (now[b] - median (b, 5, std::clamp (ahead, 5, 9)));
    const double step = hop / fs;
    const int period = v.voicing > 0.3f && v.f0 > 0.0f ? (int) std::lround (1.0 / (v.f0 * step)) : 0;
    for (int b = 0; b < B; ++b)
        put (period > 1 && period < behind ? now[b] - std::max (levels (c, frame - period)[b], std::max (levels (c, frame - period - 1)[b], levels (c, frame - period + 1)[b])) : 0.0f);
    x[at++] = v.voicing;
    x[at++] = v.sibilance;
    x[at++] = v.breath;
    x[at++] = v.partials / 8.0f;
    x[at++] = period > 0 ? std::log2 (v.f0 / 150.0f) : 0.0f;
    x[at++] = std::clamp (v.onset, -20.0f, 40.0f) / 10.0f;
    x[at++] = std::clamp (v.levelDb - v.speechLevelDb, -60.0f, 20.0f) / 20.0f;
    x[at++] = std::clamp (v.snrDb, 0.0f, 60.0f) / 20.0f;
    x[at++] = v.flatness;
#ifdef ZYGOTE_TUNING
    if (ZR_TUNED (moDump, 0.0) > 0.0)
    {
        auto& d = tuning().dump;
        d.push_back ((float) time);
        d.insert (d.end(), x.begin(), x.end());
        return -20.0f;
    }
#endif
    std::array<float, 24> first;
    std::array<float, 12> second;
    float odds = 0.0f;
    tinyLayer (mouthmodel::kFirst, mouthmodel::kFirstBias, kMouthInputs, 24, x.data(), first.data());
    tinyLayer (mouthmodel::kSecond, mouthmodel::kSecondBias, 24, 12, first.data(), second.data());
    tinyLayer (mouthmodel::kLast, mouthmodel::kLastBias, 12, 1, second.data(), &odds, false);
#ifdef ZYGOTE_TUNING
    if (ZR_TUNED (moDump, 0.0) < 0.0)
        tuning().dump.push_back (odds); // to compare with Python
#endif
    // Two thresholds: a click that is gone 2.7 ms later on both sides, and the longer smacks. The guards ask for more proof
    // where a mistake costs more.
    float brief = -60.0f;
    for (int b = 0; b < kBands; ++b)
        brief = std::max (brief, now[b] - std::max (levels (c, frame - 4)[b], levels (c, frame + 4)[b]));
    const float w = (float) smoothstep (brief, 6.0, 14.0);
    const float asked = (float) (w * thresholdClick + (1.0f - w) * thresholdMouth);
    const float near = (float) (ZR_TUNED (mnConsonant, 2.0) * (consonant - 0.6) * v.active + ZR_TUNED (mnBreath, 3.0) * (breathing - 0.5) * v.breath);
    return (float) ZR_TUNED (mnSlope, 1.0) * (odds - asked - near);
}

/** Score of a frame: dB above both sides, corrected by the guards; above zero it is a click. */
float MouthDeClick::judge (const Channel& c, std::int64_t frame, const VoiceFrame& v) const noexcept
{
    const float* now = levels (c, frame);
    // Cheap test first: something must have risen within the last few milliseconds and gone down again.
    float rise = 0.0f, fall = 0.0f;
    const float* early = levels (c, frame - 5);
    const float* late = levels (c, frame + 5);
    for (int b = 0; b < kBands; ++b)
    {
        rise = std::max (rise, now[b] - early[b]);
        fall = std::max (fall, now[b] - late[b]);
    }
    if (std::max (rise, fall) < 4.0f)
        return -20.0f;

    const double step = hop / fs;
    const int period = v.voicing > 0.4f && v.f0 > 0.0f ? (int) std::lround (1.0 / (v.f0 * step)) : 0;
    float best = -20.0f;
    std::array<float, kFrames / 2> side;
    for (int scale = 0; scale < 2; ++scale)
    {
        const int guard = std::max (4, (int) std::lround ((scale == 0 ? ZR_TUNED (moGuard1, 0.002455) : ZR_TUNED (moGuard2, 0.006972)) / step));
        if (guard >= ahead + 1 && scale == 1)
            continue;
        std::array<float, kBands> excess;
        float iso = 0.0f, isoWeight = 1.0e-6f;
        const auto quartile = [&] (int b, int from, int to) { // upper quartile, frames relative to `frame`
            int n = 0;
            for (int j = from; j <= to; ++j)
                side[(std::size_t) n++] = levels (c, frame + j)[b];
            const auto high = side.begin() + std::min (n - 1, (int) (ZR_TUNED (moQuantile, 0.51) * n));
            std::nth_element (side.begin(), high, side.begin() + n);
            return *high;
        };
        const int far = std::max (guard + 1, ahead);
        for (int b = 0; b < kBands; ++b)
        {
            const float before = quartile (b, -behind, -guard), after = quartile (b, guard, far);
            float reference = std::max (before, after);
            if (period > 0 && period < behind)
                for (int j = -1; j <= 1; ++j)
                {
                    reference = std::max (reference, levels (c, frame - period + j)[b]);
                    if (period + j <= ahead + 1)
                        reference = std::max (reference, levels (c, frame + period + j)[b]);
                }
            const float e = now[b] - reference;
            excess[(std::size_t) b] = e;
            const float w = std::max (0.0f, e);
            iso += w * w / (w + (float) ZR_TUNED (moStep, 1.453) * std::abs (after - before) + 1.0e-3f);
            isoWeight += w;
        }
        // The five most conspicuous bands: a click rings at one or two frequencies.
        std::nth_element (excess.begin(), excess.begin() + 4, excess.end(), std::greater<float>());
        float s = 0.0f;
        for (int b = 0; b < 5; ++b)
            s += 0.2f * excess[(std::size_t) b];
        if (s < 2.0f)
            continue;
        const float voiced = v.voicing * std::clamp ((v.partials - 1.05f) * 4.0f, 0.0f, 1.0f);

        // Guards, all in dB on the score.
        const float isolation = iso / isoWeight;
        const float bodyBefore = quartile (kBands, -behind, -guard), bodyAfter = quartile (kBands, guard, far);
        const float body = now[kBands] - std::max (bodyBefore, bodyAfter);
        float high = 0.0f;
        for (int b = 0; b < kBands; ++b)
            high = std::max (high, now[b]);
        s *= 1.0f - (float) (consonant * ZR_TUNED (moIso, 1.003)) * (1.0f - isolation);
        s -= (float) (consonant * ZR_TUNED (moLoud, 10.88) * smoothstep (high - v.speechLevelDb, ZR_TUNED (moLoud0, -29.22), ZR_TUNED (moLoud0, -29.22) + 16.0));
        s -= (float) (consonant * ZR_TUNED (moVoiced, 1.367)) * voiced;
        s -= (float) (consonant * ZR_TUNED (moHiss, 7.734)) * v.sibilance;
        s -= (float) (consonant * ZR_TUNED (moBody, 4.702) * smoothstep (body - s, -4.0, 4.0) * smoothstep (now[kBands] - high, -6.0, 6.0));
        s -= (float) (breathing * ZR_TUNED (moBreath, 12.46) * v.breath);
        s -= (float) (scale == 0 ? thresholdClick : thresholdMouth);
        best = std::max (best, s);
    }
    return best;
}

/** Takes the excess of one frame out of the signal (overlap-add of what is removed). */
void MouthDeClick::repair (Channel& c, std::int64_t frame, const std::array<float, kBands>& gainDb) noexcept
{
    const auto slot = (std::size_t) (frame & (kFrames - 1));
    const float* re = c.re.data() + slot * (std::size_t) bins;
    const float* im = c.im.data() + slot * (std::size_t) bins;
    // Band gains interpolated between the band centres; below the first band the change fades out.
    std::fill (gainCurve.begin(), gainCurve.end(), 0.0f);
    int b = 0;
    for (int k = std::max (1, edges[0] - 1); k < bins; ++k)
    {
        while (b < kBands - 1 && k >= edges[(std::size_t) b + 1])
            ++b;
        gainCurve[(std::size_t) k] = k < edges[0] ? 0.5f * gainDb[0] : gainDb[(std::size_t) b];
    }
    for (int k = 0; k < bins; ++k)
    {
        const float r = 1.0f - fastDbToGain (gainCurve[(std::size_t) k]);
        workRe[(std::size_t) k] = gainCurve[(std::size_t) k] < 0.0f ? re[k] * r : 0.0f;
        workIm[(std::size_t) k] = gainCurve[(std::size_t) k] < 0.0f ? im[k] * r : 0.0f;
    }
    fft.inverse (workRe.data(), workIm.data(), scratch.data());
    // Sum of the squared windows with a hop of a quarter is 2.
    const std::int64_t first = (frame + 1) * hop - size;
    for (int i = 0; i < size; ++i)
        c.fix[(std::size_t) ((first + i) & (ringSize - 1))] += 0.5f * scratch[(std::size_t) i] * window[(std::size_t) i];
}

/** Neural Repair. In every frame the difference between the recording and the answer of the network, times how sure it is of a click. */
void MouthDeClick::rebuild (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const float limit = (float) (1.0 - dbToGain (-p.get (Param::MouthReduction))), strength = (float) p.unit (Param::MouthRepair) * limit;
    // The network knows by itself what it takes from a frame; how sure it is of a click only has to say where nothing shall change at all. So the
    // chance that opens the gate is low, and lies on the scale of odds: in rooms, where a click is smeared, it is never sure.
    const float odds = (float) (ZR_TUNED (mrOdds, -5.0) - ZR_TUNED (mrSpan, 12.0) * (p.unit (Param::MouthSensitivity) - 0.5)), width = (float) ZR_TUNED (mrWidth, 1.2);
    float most = 0.0f;
    int busy = 0, steps = 0, done = 0;
    while (done < n)
    {
        const int m = std::min (n - done, lane.hop() - fill);
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            ch.input.push (x[c] + done, m);
            const float* delayed = ch.input.last (latency + m);
            for (int i = 0; i < m; ++i)
            {
                float& f = ch.fix[(std::size_t) ((clock + i - latency) & (ringSize - 1))];
                x[c][done + i] = delayed[i] - f;
                if (context.detector[(std::size_t) c] != nullptr)
                    context.detector[(std::size_t) c][done + i] = f;
                f = 0.0f;
            }
        }
        clock += m;
        fill += m;
        done += m;
        if (fill < lane.hop())
            break;
        fill = 0;
        ++steps;
        const std::int64_t start = clock - lane.size();
        std::array<const float*, kMaxChannels> now {};
        for (int c = 0; c < channels; ++c)
            now[(std::size_t) c] = channel[(std::size_t) c].input.last (lane.size());
        bool any = false;
        lane.run (
            now, nullptr, channels, context.linked, context,
            [&] (SpectralFrame& f, const NeuralStage& stage) {
                const float chance = std::clamp (stage.presence(), 1.0e-6f, 1.0f - 1.0e-6f);
                const float o = strength * (float) smoothstep (std::log (chance / (1.0f - chance)), odds - width, odds + width);
                double before = 1.0e-20, taken = 0.0;
                const int count = lane.size() / 2 + 1;
                for (int c = 0; c < f.channels; ++c)
                {
                    float* re = f.re[(std::size_t) c];
                    float* im = f.im[(std::size_t) c];
                    const float* xr = stage.originalRe (c);
                    const float* xi = stage.originalIm (c);
                    for (int k = 0; k < count; ++k)
                    {
                        re[k] = o * (xr[k] - re[k]);
                        im[k] = o * (xi[k] - im[k]);
                        if (k > count / 24) // above 1 kHz
                        {
                            before += xr[k] * xr[k] + xi[k] * xi[k];
                            taken += re[k] * re[k] + im[k] * im[k];
                        }
                    }
                }
                sure = o;
                any = o > 0.0f;
                const float depth = any ? (float) std::clamp (-10.0 * std::log10 (std::max (1.0e-6, 1.0 - taken / before)), 0.0, 40.0) : 0.0f;
                most = std::max (most, depth);
                // Defect graph: one event for a stretch of sure frames.
                auto& ch = channel[0];
                const std::int64_t at = context.inputTime + done - lane.size() / 2 - stage.lagSamples();
                if (o > 0.5f * strength && depth > 0.5f)
                {
                    if (ch.eventStart < 0)
                        ch.eventStart = at - lane.hop() / 2;
                    ch.eventEnd = at + lane.hop() / 2;
                    ch.eventPeak = std::max (ch.eventPeak, depth);
                }
                else if (ch.eventStart >= 0 && at > ch.eventEnd + 2 * lane.hop())
                {
                    DefectEvent e;
                    e.type = DefectType::Mouth;
                    e.start = ch.eventStart;
                    e.length = (std::int32_t) (ch.eventEnd - ch.eventStart);
                    e.severity = (float) clamp01 (ch.eventPeak / 24.0);
                    e.confidence = (float) clamp01 (0.5 + ch.eventPeak / 40.0);
                    e.lowHz = 1000.0f;
                    e.highHz = 12000.0f;
                    e.channel = (std::uint8_t) (channels == 2 ? 3 : 1);
                    e.repaired = true;
                    context.events->add (e);
                    ch.eventStart = -1;
                    ch.eventPeak = 0.0f;
                }
            },
            [&] (int c, const float* v, int back) {
                if (any)
                    for (int k = 0; k < lane.size(); ++k)
                        channel[(std::size_t) c].fix[(std::size_t) ((start - back + k) & (ringSize - 1))] += v[k];
            });
        busy += any ? 1 : 0;
    }
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * (steps > 0 ? (double) busy / steps : 0.0);
    meter.reductionDb.store (most, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

void MouthDeClick::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    if (rebuilding)
        return rebuild (x, channels, n, context);
    const auto& p = *context.params;
    network = p.choice (Param::MouthEngine) != 1; // where the large network cannot work the small one does
    if (network)
    {
        thresholdClick = ZR_TUNED (mnBase1, 0.8) + 12.0 * (0.5 - p.unit (Param::MouthClicks));
        thresholdMouth = ZR_TUNED (mnBase2, 0.8) + 12.0 * (0.5 - p.unit (Param::MouthSensitivity));
    }
    else
    {
        thresholdClick = ZR_TUNED (moBase1, 13.99) - 14.0 * p.unit (Param::MouthClicks);
        thresholdMouth = ZR_TUNED (moBase2, 21.66) - 14.0 * p.unit (Param::MouthSensitivity);
    }
    consonant = p.unit (Param::MouthConsonant);
    breathing = p.unit (Param::MouthBreath);
    const float deepest = (float) -p.get (Param::MouthReduction), strength = (float) p.unit (Param::MouthRepair);
    const float texture = (float) (4.0 * p.unit (Param::MouthTexture));
    const bool adaptive = p.on (Param::MouthAdaptive);
    float most = 0.0f;
    int busy = 0, steps = 0;

    int done = 0;
    while (done < n)
    {
        const int m = std::min (n - done, hop - fill);
        for (int c = 0; c < channels; ++c)
            channel[(std::size_t) c].input.push (x[c] + done, m);
        // Output: the delayed input minus what the finished frames removed.
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const float* delayed = ch.input.last (latency + m);
            for (int i = 0; i < m; ++i)
            {
                const std::int64_t at = clock + i - latency;
                float& f = ch.fix[(std::size_t) (at & (ringSize - 1))];
                x[c][done + i] = delayed[i] - f;
                if (context.detector[(std::size_t) c] != nullptr)
                    context.detector[(std::size_t) c][done + i] = f;
                f = 0.0f;
            }
        }
        clock += m;
        fill += m;
        done += m;
        if (fill < hop)
            break;
        fill = 0;

        for (int c = 0; c < channels; ++c)
            analyse (channel[(std::size_t) c]);
        const std::int64_t newest = frames++;
        const std::int64_t judged = newest - ahead - 1, repaired = judged - 2;
        if (judged < behind + 2)
            continue;
        ++steps;
        const auto timeOf = [&] (std::int64_t f) { return context.inputTime + done - clock + (f + 1) * hop - size / 2; };
        const auto& v = context.voice->at (timeOf (judged));
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const float s = network ? ask (ch, judged, v, (double) ((judged + 1) * hop - size / 2)) : judge (ch, judged, v);
            // Adaptive: where the score is always restless (creaky voice, crackle) more is asked for.
            const double t = hop / fs;
            ch.usual += s > ch.usual ? 0.05 * std::min (6.0, s - ch.usual) : -t / 0.35 * ch.usual;
            ch.score[(std::size_t) (judged & (kFrames - 1))] = s - (adaptive ? (float) (0.5 * std::max (0.0, ch.usual)) : 0.0f);
        }
        if (repaired < behind + 2)
            continue;
        float joint = 0.0f;
        std::array<float, kMaxChannels> open {};
        for (int c = 0; c < channels; ++c)
        {
            const auto& ch = channel[(std::size_t) c];
            float s = -20.0f;
            for (int j = -2; j <= 2; ++j)
                s = std::max (s, ch.score[(std::size_t) ((repaired + j) & (kFrames - 1))] - 0.5f * (float) std::abs (j));
            open[(std::size_t) c] = (float) smoothstep (s, 0.0, 3.0);
            joint = std::max (joint, open[(std::size_t) c]);
        }
        bool any = false;
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const float o = channels == 2 && context.linked ? joint : open[(std::size_t) c];
            const float* now = levels (ch, repaired);
            float depth = 0.0f;
            if (o > 0.0f)
            {
                std::array<float, kBands> goal {};
                for (int b = 0; b < kBands; ++b)
                {
                    // Level around the click: medians of both sides, straight line between them.
                    std::array<float, kFrames / 2> side;
                    const int g = std::max (5, (int) std::lround (0.005 * fs / hop)), far = std::max (g + 1, ahead);
                    const auto median = [&] (int from, int to) {
                        int k = 0;
                        for (int j = from; j <= to; ++j)
                            side[(std::size_t) k++] = levels (ch, repaired + j)[b];
                        std::nth_element (side.begin(), side.begin() + k / 2, side.begin() + k);
                        return side[(std::size_t) (k / 2)];
                    };
                    const float level = 0.5f * (median (-behind, -g) + median (g, far)) + texture;
                    goal[(std::size_t) b] = std::clamp (level - now[b], deepest, 0.0f) * o * strength;
                    depth = std::min (depth, goal[(std::size_t) b]);
                }
                if (depth < -0.05f)
                {
                    repair (ch, repaired, goal);
                    any = true;
                }
            }
            most = std::max (most, -depth);
            // Defect graph.
            const std::int64_t at = timeOf (repaired);
            if (depth < -3.0f)
            {
                if (ch.eventStart < 0)
                    ch.eventStart = at - hop;
                ch.eventEnd = at + hop;
                ch.eventPeak = std::max (ch.eventPeak, -depth);
            }
            else if (ch.eventStart >= 0 && at > ch.eventEnd + 2 * hop)
            {
                DefectEvent e;
                e.type = DefectType::Mouth;
                e.start = ch.eventStart;
                e.length = (std::int32_t) (ch.eventEnd - ch.eventStart);
                e.severity = (float) clamp01 (ch.eventPeak / 24.0);
                e.confidence = (float) clamp01 (0.5 + ch.eventPeak / 40.0);
                e.lowHz = 1000.0f;
                e.highHz = 12000.0f;
                e.channel = (std::uint8_t) (1 << c);
                e.repaired = true;
                context.events->add (e);
                ch.eventStart = -1;
                ch.eventPeak = 0.0f;
            }
        }
        busy += any ? 1 : 0;
    }
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * (steps > 0 ? (double) busy / steps : 0.0);
    meter.reductionDb.store (most, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

} // namespace zygote::repair
