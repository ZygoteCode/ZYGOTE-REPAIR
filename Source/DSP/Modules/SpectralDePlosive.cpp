#include "DSP/Modules/SpectralDePlosive.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Spectral/LsaGain.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
namespace
{
constexpr double kCornerHz[SpectralDePlosive::kCorners] = { 30.0, 45.0, 65.0, 95.0, 140.0, 200.0 };
constexpr double kPower[SpectralDePlosive::kSlopes] = { 4.0, 6.0 }; // 12 and 18 dB per octave
constexpr double kToneHz[] = { 0, 60, 120, 200, 300, 420, 570, 760, 1000, 1300, 1700, 2200, 2900, 3800, 5000, 6500, 8500, 11000, 14500, 19000, 24000 };
}

void SpectralDePlosive::prepare (double, int maxBinsIn)
{
    maxBins = maxBinsIn;
    prepareNetwork (maxBins, false, true);
    shape.assign ((std::size_t) (kShapes * maxBins), 0.0f);
    for (auto* v : { &power, &burst, &gain, &clean, &alone })
        v->assign ((std::size_t) maxBins, 0.0f);
    (void) LsaTable::instance();
    reset();
}

void SpectralDePlosive::configure (const ParamSet&, const SpectralLayout& l) noexcept
{
    stage.configure (l);
    layout = l;
    norm = 8.0 / (3.0 * (double) l.size * l.size) * 2.0;
    top = std::min (l.bins, l.bin (3000.0) + 1);
    for (int j = 0; j < kShapes; ++j)
        for (int k = 0; k < top; ++k)
            shape[(std::size_t) (j * maxBins + k)] = (float) (1.0 / (1.0 + std::pow (std::max (0.5, (double) k) * l.binHz() / kCornerHz[j % kCorners], kPower[j / kCorners])));
    // Bands of the background; every one holds at least one bin, the last one everything above.
    toneEdge[0] = 1;
    for (int b = 1; b <= kTones; ++b)
        toneEdge[(std::size_t) b] = b == kTones ? l.bins : std::min (l.bins - (kTones - b), std::max (toneEdge[(std::size_t) b - 1] + 1, l.bin (kToneHz[b])));
    slow = (float) (1.0 - std::exp (-l.hopSeconds() / 0.05));
    perBlock = std::max (1, (int) std::lround (0.25 / l.hopSeconds()));
    reset();
}

float SpectralDePlosive::Always::push (float now, float quick, int length) noexcept
{
    if (now < 1.0e-10f)
        return 0.0f;
    smooth = filled + count > 0 ? smooth + quick * (now - smooth) : now;
    current = count > 0 ? std::min (current, smooth) : smooth;
    const bool early = filled == 0 && count < length / 2;
    if (++count >= length)
    {
        count = 0;
        block[(std::size_t) at] = current;
        at = (at + 1) % (int) block.size();
        filled = std::min (filled + 1, (int) block.size());
    }
    if (early)
        return 0.0f;
    float lowest = count > 0 ? current : smooth;
    for (int i = 0; i < filled; ++i)
        lowest = std::min (lowest, block[(std::size_t) i]);
    return 1.6f * lowest; // the lowest of many is below the mean
}

void SpectralDePlosive::reset() noexcept
{
    for (auto& c : tone)
        c.fill ({});
    usual = -120.0;
    heard = 0;
    resetNetwork();
    past.fill (-90.0f);
    at = event = holdOff = quiet = 0;
    low = mid = -90.0;
    around = 0.0;
    known = false;
    strongest = burstDb = -120.0f;
    share = talking = pitch = 0.0f;
    level.fill (0.0f);
    score.fill (0.0f);
    std::fill (gain.begin(), gain.end(), 1.0f);
    std::fill (clean.begin(), clean.end(), 0.0f);
}

/** The level that the voice can explain below the focus frequency is its usual level there, or its present level in the
    middle range minus the usual difference. What rises quickly above both is a burst. */
void SpectralDePlosive::detect (const SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const auto& v = frame.context->voice->at (frame.time);
    const double step = layout.hopSeconds();
    const int lowTop = std::max (3, layout.bin (1.3 * p.get (Param::PlosiveFocus)) + 1), midFrom = layout.bin (700.0), midTo = std::min (top, layout.bin (3000.0));
    double l = 1.0e-11, m = 1.0e-11;
    for (int k = 1; k < lowTop; ++k)
        l += power[(std::size_t) k];
    for (int k = midFrom; k < midTo; ++k)
        m += power[(std::size_t) k];
    low = powerToDb (l);
    mid = powerToDb (m);
    double earlier = 1.0e9;
    for (int j = std::max (1, (int) std::lround (0.012 / step)); j <= std::min (kPast - 1, (int) std::lround (0.048 / step)); ++j)
        earlier = std::min (earlier, (double) past[(std::size_t) ((at + kPast - j) % kPast)]);
    past[(std::size_t) at] = (float) low;
    at = (at + 1) % kPast;

    if (! known)
    {
        usualLow = v.speechLevelDb - 4.0;
        usualDifference = -2.0;
    }
    if (event == 0 && v.voicing > 0.6f && v.active > 0.5f)
    {
        const double k = 1.0 - std::exp (-step / (known ? 1.5 : 0.25));
        usualLow += k * (low - usualLow);
        usualDifference += k * (low - mid - usualDifference);
        known = known || std::abs (usualLow - low) < 3.0;
    }
    const double margin = ZR_TUNED (psMargin, 10.94) - 16.0 * (p.unit (Param::PlosiveSensitivity) - 0.5) + p.get (Param::PlosiveDetection);
    // Moving air is strongest at the very bottom, a voice at its pitch: a burst with that shape needs less level.
    double bottom = 1.0e-13, above = 1.0e-13;
    const int split = std::max (1, (int) std::floor (62.0 / layout.binHz()));
    for (int k = 1; k <= split; ++k)
        bottom += power[(std::size_t) k];
    for (int k = split + 1; k < std::max (split + 2, layout.bin (260.0) + 1); ++k)
        above += power[(std::size_t) k];
    const double airy = clamp01 ((powerToDb (bottom) - powerToDb (above) - ZR_TUNED (psAiryFrom, -7.0)) / ZR_TUNED (psAiryWidth, 6.0)) * ZR_TUNED (psAiry, 6.0);
    // Wind and rumble have bursts all the time: only what stands out of the last seconds is a plosive.
    const double unsteady = powerToDb (around) + ZR_TUNED (psAround, 4.0);
    if (event == 0)
        around += (1.0 - std::exp (-step / ZR_TUNED (psAroundTime, 1.0))) * (bottom - around);
    const double explained = std::max (std::max (usualLow, mid + usualDifference) - airy, unsteady + low - powerToDb (bottom));
    holdOff = std::max (0, holdOff - 1);
    if (event == 0 && holdOff == 0 && low > explained + margin && low - earlier > ZR_TUNED (psRise, 7.277) && low > -95.0)
    {
        event = 1;
        quiet = 0;
        before = earlier;
        strongest = -120.0f;
        since = frame.time;
        level.fill (0.0f);
        score.fill (0.0f);
        std::fill (clean.begin(), clean.end(), 0.0f);
    }
}

/** Power of the burst in every bin. */
void SpectralDePlosive::estimate (const VoiceFrame& voice) noexcept
{
    const float now = std::clamp ((voice.voicing - 0.3f) * 2.5f, 0.0f, 1.0f) * std::clamp ((voice.partials - 1.05f) * 4.0f, 0.0f, 1.0f);
    talking = std::max (now, talking * layout.coefficient (0.02));
    if (now > 0.4f && voice.f0 > 60.0f)
        pitch = voice.f0;
    // No voice can be below `limit`: there the burst is alone.
    const double limit = talking > 0.4f && pitch > 0.0f ? ZR_TUNED (psBelow, 0.5927) * pitch : ZR_TUNED (psUnvoiced, 169.4);
    const int first = std::max (1, (int) std::ceil (10.0 / layout.binHz())), last = std::max (first + 1, (int) std::floor (std::max (limit, 58.0) / layout.binHz()) + 1);
    // The pitch leaks into the bins below it, along the known transform of the window (square root of a Hann window).
    double leak = 1.0e-12;
    {
        const double centre = pitch / layout.binHz();
        float peak = 0.0f;
        if (talking > 0.05f && pitch > 0.0f)
            for (int k = std::max (1, (int) centre - 1); k <= std::min (top - 1, (int) centre + 2); ++k)
                peak = std::max (peak, power[(std::size_t) k]);
        for (int k = first; k < last; ++k)
        {
            const double d = std::abs (k - centre), n = 1.0 - 4.0 * d * d;
            const double window = std::abs (d - 0.5) < 0.05 ? 0.785 : std::cos (kPi * d) / n;
            const float own = d < 0.8 ? 0.0f : (float) ((window * window + ZR_TUNED (psSkirt, 0.004)) * ZR_TUNED (psLeak, 1.5)) * peak * std::min (1.0f, 2.0f * talking);
            alone[(std::size_t) k] = std::max (power[(std::size_t) k] - own, 0.05f * power[(std::size_t) k]) + 1.0e-14f;
            leak += own;
        }
    }
    leaked = (float) powerToDb (leak);
    const float ease = std::pow ((float) ZR_TUNED (psEase, 0.1056), (float) (layout.hopSeconds() / 0.0053333)), memory = layout.coefficient (ZR_TUNED (psMemory, 0.2342));
    float best = -1.0e30f;
    for (int j = 0; j < kShapes; ++j)
    {
        const float* s = shape.data() + (std::ptrdiff_t) j * maxBins;
        float g = 0.0f;
        for (int k = first; k < last; ++k)
            g += alone[(std::size_t) k] / s[k];
        g = g / (float) (last - first) + 1.0e-14f;
        auto& own = level[(std::size_t) j];
        own = own > 0.0f ? g + ease * (own - g) : g;
        // Likelihood of exponentially distributed powers.
        float fit = 0.0f;
        for (int k = first; k < last; ++k)
        {
            const float n = own * s[k];
            fit -= 0.6931472f * fastLog2 (n) + alone[(std::size_t) k] / n;
        }
        score[(std::size_t) j] = memory * score[(std::size_t) j] + fit * (float) std::min (1.0, layout.hopSeconds() / 0.0053333);
        best = std::max (best, score[(std::size_t) j]);
    }
    std::array<float, kShapes> w {};
    float sum = 0.0f;
    for (int j = 0; j < kShapes; ++j)
    {
        w[(std::size_t) j] = fastExp2 (std::max (-40.0f, 1.442695f * (float) ZR_TUNED (psSharp, 1.574) * (score[(std::size_t) j] - best)));
        sum += w[(std::size_t) j];
    }
    const float over = (float) ZR_TUNED (psOver, 0.8472);
    double total = 1.0e-12;
    for (int k = 0; k < top; ++k)
    {
        float z = 0.0f;
        for (int j = 0; j < kShapes; ++j)
            if (w[(std::size_t) j] > 1.0e-3f * sum)
                z += w[(std::size_t) j] * fastLog2 (level[(std::size_t) j] * shape[(std::size_t) (j * maxBins + k)] + 1.0e-20f);
        burst[(std::size_t) k] = over * fastExp2 (z / sum);
        total += burst[(std::size_t) k];
    }
    burstDb = (float) powerToDb (total);
    strongest = std::max (strongest, burstDb);
}

void SpectralDePlosive::close (const SpectralFrame& frame, bool burst_) noexcept
{
    const auto& p = *frame.context->params;
    const auto& voice = frame.context->voice->at (frame.time);
    if (burst_)
    {
        DefectEvent e;
        e.type = DefectType::Plosive;
        e.start = since;
        e.length = (std::int32_t) (frame.time - since);
        e.severity = (float) clamp01 ((strongest - voice.speechLevelDb + 10.0) / 30.0);
        e.confidence = 0.85f;
        e.lowHz = 20.0f;
        e.highHz = (float) (3.0 * p.get (Param::PlosiveFocus));
        e.channel = 3;
        e.repaired = true;
        frame.context->events->add (e);
    }
    holdOff = burst_ ? 0 : (int) std::lround (0.10 / layout.hopSeconds()); // it went on: not a burst
    event = 0;
}

void SpectralDePlosive::processFrame (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    if (p.choice (Param::PlosiveEngine) == 2 && stage.ready())
        return processNetwork (frame);
    workAlone();
    const auto& voice = frame.context->voice->at (frame.time);
    // Both channels hear the same mouth: one estimate from their mean power, one gain.
    std::fill (power.begin(), power.begin() + top, 0.0f);
    for (int c = 0; c < frame.channels; ++c)
        for (int k = 0; k < top; ++k)
            power[(std::size_t) k] += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * (float) norm / (float) frame.channels;
    detect (frame);
    if (event > 0)
    {
        ++event;
        estimate (voice);
        // Over when its power has gone below what a voice hides, for a few frames; given up when it lasts too long.
        const double hidden = std::max ({ before + 3.0, voice.speechLevelDb - ZR_TUNED (psHidden, 28.0), (double) strongest - 30.0, (double) leaked + ZR_TUNED (psAboveLeak, 0.0) });
        quiet = burstDb < hidden ? quiet + 1 : 0;
        const double seconds = event * layout.hopSeconds(), longest = ZR_TUNED (psLongest, 2.765) * 0.001 * p.get (Param::PlosiveDuration);
        if (quiet > std::max (2, (int) std::lround (0.016 / layout.hopSeconds())))
            close (frame, true);
        else if (seconds > longest)
            close (frame, false);
    }

    const float reduction = (float) p.get (Param::PlosiveReduction), trust = 0.1f + (float) p.unit (Param::PlosiveVoice);
    const float keep = std::pow ((float) ZR_TUNED (psPrior, 0.96), (float) (layout.hopSeconds() / 0.0053333));
    const float release = layout.coefficient (0.35 * p.get (Param::PlosiveRelease) * 0.001);
    const auto& lsa = LsaTable::instance();
    double removed = 0.0, whole = 1.0e-20;
    bool busy = false;
    for (int k = 0; k < top; ++k)
    {
        const auto i = (std::size_t) k;
        float g = 1.0f;
        if (event > 0 && burst[i] > 1.0e-4f * power[i])
        {
            const float f = (float) (k * layout.binHz());
            float h = 0.0f;
            if (talking > 0.0f && pitch > 0.0f && f > 0.6f * pitch)
            {
                const float d = (f - pitch * std::max (1.0f, std::floor (f / pitch + 0.5f))) / ((float) ZR_TUNED (psWidth, 21.52) + 0.012f * f);
                h = fastExp2 (-0.7213475f * d * d);
                h += (1.0f - h) * 0.6f * std::clamp ((f - 1200.0f) * 0.001f, 0.0f, 1.0f);
            }
            const float u = std::clamp (0.5f * fastLog2 (std::max (f, 1.0f) / (float) ZR_TUNED (psLowest, 170.2)), 0.0f, 1.0f);
            const float q = std::clamp ((talking * (0.9f * h + 0.02f) + (1.0f - talking) * (float) ZR_TUNED (psOther, 0.1602) * u) * trust, 0.001f, 0.97f);
            const float gamma = std::min (power[i] / burst[i], 1.0e6f), instant = gamma > 1.0f ? gamma - 1.0f : 0.0f;
            const float xi = std::max (keep * clean[i] / burst[i] + (1.0f - keep) * instant, 1.0e-3f), s = xi / (1.0f + xi), v = std::max (s * gamma, 1.0e-4f);
            const float here = std::max (std::min (s * lsa.factor (v), 1.0f), 1.0e-4f);
            const float present = 1.0f / (1.0f + (1.0f - q) / q * (1.0f + xi) * fastExp2 (-1.442695f * std::min (v, 60.0f)));
            g = std::max (fastExp2 (present * fastLog2 (here) - (1.0f - present) * reduction * 0.1660964f), fastDbToGain (-reduction));
        }
        auto& now = gain[i];
        now = g < now ? g : g + release * (now - g);
        if (now > 0.9999f)
            now = 1.0f;
        clean[i] = now * now * power[i];
        busy = busy || now < 1.0f;
        removed += (1.0 - (double) now * now) * power[i];
        whole += power[i];
    }
    for (int c = 0; c < frame.channels; ++c)
    {
        float* re = frame.re[(std::size_t) c];
        float* im = frame.im[(std::size_t) c];
        if (busy || frame.wantDetector)
            for (int k = 0; k < top; ++k)
            {
                const float g = frame.wantDetector ? 1.0f - gain[(std::size_t) k] : gain[(std::size_t) k];
                re[k] *= g;
                im[k] *= g;
            }
        if (frame.wantDetector)
            for (int k = top; k < layout.bins; ++k)
                re[k] = im[k] = 0.0f;
    }
    meter.reductionDb.store ((float) std::clamp (-powerToDb (1.0 - removed / whole), 0.0, 60.0), std::memory_order_relaxed);
    meter.activity.store (event > 0 ? 1.0f : 0.0f, std::memory_order_relaxed);
}

/** De-Wind has worked on this signal with its network at full strength: it knows bursts as well as wind. (The network of De-Noise knows them, too. But leaving them to it costs 0.03 dB to 0.18 dB of the
    voice that could be heard, and intelligibility: 60 recordings with bursts, with and without noise.) */
static bool windHasTakenThem (const ParamSet& p) noexcept
{
    const auto on = [&p] (ModuleId m, Common c) { return p.on (commonParam (m, c)); };
    const auto get = [&p] (ModuleId m, Common c) { return p.get (commonParam (m, c)); };
    bool solo = false;
    for (int m = 0; m < kNumModules; ++m)
        solo = solo || (on ((ModuleId) m, Common::On) && on ((ModuleId) m, Common::Solo));
    constexpr auto wind = ModuleId::DeWind, plosive = ModuleId::DePlosive;
    return on (wind, Common::On) && ! on (wind, Common::Bypass) && (! solo || on (wind, Common::Solo)) && p.choice (Param::WindEngine) > 0 && p.get (Param::WindReduction) >= 20.0
           && get (wind, Common::Mix) > 99.0 && get (wind, Common::Lane) == get (plosive, Common::Lane) && get (wind, Common::Order) < get (plosive, Common::Order);
}

void SpectralDePlosive::keepBackground (int c, const VoiceFrame& voice, const float* xr, const float* xi, float* yr, float* yi) noexcept
{
    std::array<float, kTones> room {};
    for (int b = 0; b < kTones; ++b)
    {
        float all = 0.0f;
        for (int k = toneEdge[(std::size_t) b]; k < toneEdge[(std::size_t) b + 1]; ++k)
            all += xr[k] * xr[k] + xi[k] * xi[k];
        room[(std::size_t) b] = tone[(std::size_t) c][(std::size_t) b].push (all, slow, perBlock);
    }
    // In a quiet room nobody misses the background, and the rest of the burst that would stand for it is heard.
    const float needed = (float) smoothstep (voice.noiseDb - voice.speechLevelDb, ZR_TUNED (psRoom0, -36.0), ZR_TUNED (psRoom1, -26.0));
    if ((share <= 0.0f && event == 0) || needed <= 0.0f)
        return;
    for (int b = 0; b < kTones; ++b)
    {
        const int from = toneEdge[(std::size_t) b], to = toneEdge[(std::size_t) b + 1];
        float left = 0.0f, gone = 0.0f;
        for (int k = from; k < to; ++k)
        {
            const float dr = xr[k] - yr[k], di = xi[k] - yi[k];
            left += yr[k] * yr[k] + yi[k] * yi[k];
            gone += dr * dr + di * di;
        }
        if (left >= room[(std::size_t) b] || gone <= 0.0f)
            continue;
        const float back = needed * std::sqrt (std::min (1.0f, (room[(std::size_t) b] - left) / gone));
        for (int k = from; k < to; ++k)
        {
            yr[k] += back * (xr[k] - yr[k]);
            yi[k] += back * (xi[k] - yi[k]);
        }
    }
}

/** The same moments, but the network says what is a burst and what is a voice. */
void SpectralDePlosive::processNetwork (SpectralFrame& frame) noexcept
{
    const auto& p = *frame.context->params;
    const bool detector = frame.wantDetector;
    frame.wantDetector = false;
    const bool joined = takeBefore (frame, layout.bins); // another network of the family has worked: its answer waits
    handsOn = stage.knowsAllVoices();
    // A second time it would only take the beginnings of words for bursts (16 recordings: PESQ +1.63 instead of +1.71).
    if (handsOn && windHasTakenThem (p))
    {
        stage.pass (frame);
        for (int c = 0; c < frame.channels; ++c)
        {
            float* re = frame.re[(std::size_t) c];
            float* im = frame.im[(std::size_t) c];
            if (joined)
            {
                std::copy (earlierRe (c), earlierRe (c) + layout.bins, re);
                std::copy (earlierIm (c), earlierIm (c) + layout.bins, im);
            }
            if (detector)
                for (auto* v : { re, im })
                    std::fill (v, v + layout.bins, 0.0f);
        }
        event = 0;
        share = 0.0f;
        meter.reductionDb.store (0.0f, std::memory_order_relaxed);
        meter.activity.store (0.0f, std::memory_order_relaxed);
        return;
    }
    // Its own answer does not go on to De-Noise together with what it has heard: outside of a burst nothing was touched, and De-Noise does better
    // without the burst (hiss and pops: +18.5 dB and PESQ +1.78, joined +18.1 dB and +1.75).
    handsOn = false;
    stage.process (frame, stage.generation() >= 3 ? remains (p.get (Param::PlosiveReduction), 40.0) : (float) dbToGain (-p.get (Param::PlosiveReduction)));

    // What the network took out below four times the focus frequency, and what is left there.
    const int edge = std::min (layout.bins, layout.bin (4.0 * p.get (Param::PlosiveFocus)) + 2);
    const double scale = 8.0 / (3.0 * (double) layout.size * layout.size) * 2.0;
    double gone = 1.0e-12, kept = 1.0e-12;
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = stage.originalRe (c);
        const float* xi = stage.originalIm (c);
        for (int k = 1; k < edge; ++k)
        {
            const float dr = xr[k] - frame.re[(std::size_t) c][k], di = xi[k] - frame.im[(std::size_t) c][k];
            gone += (dr * dr + di * di) * scale;
            kept += (frame.re[(std::size_t) c][k] * frame.re[(std::size_t) c][k] + frame.im[(std::size_t) c][k] * frame.im[(std::size_t) c][k]) * scale;
        }
    }
    // Noise that it takes out all the time is no burst, however it wavers: in voices with noise and without a single plosive it used to act for 60 % of the time. (Sessions of
    // earlier versions keep their sound.)
    const bool careful = p.version() >= 3;
    const float now = (float) powerToDb (gone);
    const double step = layout.hopSeconds(), clear = 6.0 - 12.0 * (p.unit (Param::PlosiveSensitivity) - 0.5) + p.get (Param::PlosiveDetection);
    if (careful && now > -110.0f)
    {
        heard = std::min (heard + 1, 1 << 20);
        usual += std::max (step / 1.0, 1.0 / heard) * (now - usual);
    }
    bool stands = ! careful || (now > usual + clear + ZR_TUNED (psUsual, 4.0) && heard * step > 0.08);
    if (! stands && heard * step < 0.5)
    {
        // Nothing is usual yet, and the first word may begin with a P. Air is all at the bottom, noise is not: of brown noise 12 dB less lie four octaves up, of a burst more than 36.
        double above = 1.0e-12;
        for (int c = 0; c < frame.channels; ++c)
            for (int k = layout.bin (1500.0); k < std::min (layout.bins, layout.bin (4000.0)); ++k)
            {
                const float dr = stage.originalRe (c)[k] - frame.re[(std::size_t) c][k], di = stage.originalIm (c)[k] - frame.im[(std::size_t) c][k];
                above += (dr * dr + di * di) * scale;
            }
        stands = now > powerToDb (above) + ZR_TUNED (psAir, 35.0);
    }
    // Quietest value of the 25 to 70 ms before: a burst has risen since then.
    float quietest = 1.0e9f;
    for (int j = (int) (0.025 / step); j <= std::min (kPast - 1, (int) (0.070 / step)); ++j)
        quietest = std::min (quietest, past[(std::size_t) ((at + kPast - j) % kPast)]);
    past[(std::size_t) at] = now;
    at = (at + 1) % kPast;

    // The first network was held to loud bursts and to their lowest frequencies, because it took more than it should. That cost more than it saved:
    // on 24 recordings PESQ +1.29 with these limits and +1.56 without. The networks after it answer for all frequencies, begin 6 dB earlier and
    // let go more slowly; clean recordings stay as they are (+1.55, no recording worse).
    const bool trusted = stage.knowsAllVoices();
    const auto& voice = frame.context->voice->at (frame.time);
    const double margin = clear - (trusted ? 6.0 : 0.0);
    const int longest = std::max (3, (int) std::lround (2.0 * p.get (Param::PlosiveDuration) * 0.001 / step));
    holdOff = std::max (0, holdOff - 1);
    // After something that went on and was no burst it takes a clearer one. (Nothing at all was heard then, and the first plosive after the rumble of a room stayed.)
    if (event == 0 && (holdOff == 0 || p.version() >= 3) && now - quietest > margin + 2.0 + (holdOff > 0 ? ZR_TUNED (psAgain, 6.0) : 0.0) && now > voice.speechLevelDb - 24.0 && now > -95.0f && stands)
    {
        event = 1;
        strongest = now;
        since = frame.time;
        burstSeen = false;
    }
    burstSeen = burstSeen || now - quietest > clear + 2.0;
    float goal = 0.0f;
    if (event > 0)
    {
        ++event;
        strongest = std::max (strongest, now);
        goal = 1.0f;
        // Back at what is usual, once that is known; always below the level at which a burst may begin, or it would end at once and begin again.
        const double back = careful && heard * step > 0.5 ? usual + std::min (ZR_TUNED (psBack, 3.0), clear + ZR_TUNED (psUsual, 4.0) - 1.0) : -200.0;
        const bool over = now < std::max ({ strongest - 26.0f, (float) voice.speechLevelDb - 34.0f, (float) back });
        if (over || event > longest)
        {
            DefectEvent e;
            e.type = DefectType::Plosive;
            e.start = since - stage.lag() * layout.hop;
            e.length = (std::int32_t) (frame.time - since);
            e.severity = (float) clamp01 ((strongest - voice.speechLevelDb + 20.0) / 30.0);
            e.confidence = 0.8f;
            e.lowHz = 20.0f;
            e.highHz = (float) (4.0 * p.get (Param::PlosiveFocus));
            e.channel = 3;
            e.repaired = true;
            if (burstSeen)
                frame.context->events->add (e);
            holdOff = over ? 0 : (int) std::lround (0.25 / step); // it went on: not a burst
            event = 0;
        }
    }
    const float a = goal > share ? 0.0f : layout.coefficient ((p.get (Param::PlosiveRelease) + (trusted ? 100.0 : 0.0)) * 0.001);
    share = goal + a * (share - goal);
    if (share < 0.001f)
        share = 0.0f;

    if (joined)
        joinBefore (frame, layout.bins, 1.0f / kNoisePrior);
    for (int c = 0; c < frame.channels; ++c)
    {
        const float* xr = joined ? earlierRe (c) : stage.originalRe (c);
        const float* xi = joined ? earlierIm (c) : stage.originalIm (c);
        float* yr = frame.re[(std::size_t) c];
        float* yi = frame.im[(std::size_t) c];
        if (careful)
            keepBackground (c, voice, xr, xi, yr, yi);
        for (int k = 0; k < layout.bins; ++k)
        {
            const float w = trusted ? share : share * std::clamp ((float) (2 * edge - k) / (float) edge, 0.0f, 1.0f);
            const float r = xr[k] + w * (yr[k] - xr[k]), i = xi[k] + w * (yi[k] - xi[k]);
            yr[k] = detector ? xr[k] - r : r;
            yi[k] = detector ? xi[k] - i : i;
        }
    }
    meter.reductionDb.store (share * (float) std::clamp (powerToDb ((gone + kept) / kept), 0.0, 60.0), std::memory_order_relaxed);
    meter.activity.store (share, std::memory_order_relaxed);
}
} // namespace zygote::repair
