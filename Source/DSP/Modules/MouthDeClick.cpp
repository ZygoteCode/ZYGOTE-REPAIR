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
    constexpr int kClosing = 3; // frames without a click after which one is over
    constexpr double kEdges[12] = { 1050, 1500, 2100, 2800, 3600, 4600, 5800, 7200, 9000, 11500, 15000, 20000 };
}

void MouthDeClick::prepare (double sampleRate, int maxBlock)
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
    samples.prepare (fs, maxBlock);
    samples.engine.prepare (samples.rate(), 64, (int) (2048 * samples.rate() / 48000.0) + 1, (int) (0.0165 * samples.rate()) + 16, (int) (0.06 * samples.rate()) + 512, (int) (720 * samples.rate() / 48000.0) + 1);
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
        c.high.assign ((std::size_t) kFrames, -120.0f);
        c.other.assign ((std::size_t) ringSize, 0.0f);
        c.left.assign ((std::size_t) ringSize, 1.0f);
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
        std::fill (c.high.begin(), c.high.end(), -120.0f);
        c.usual = 0.0;
        c.eventStart = c.eventEnd = -1;
        c.eventPeak = 0.0f;
        c.firstOn = c.lastOn = -1;
        c.tooLong = c.passed = false;
        c.finder.reset();
        c.odds = -20.0f;
        std::fill (c.other.begin(), c.other.end(), 0.0f);
        std::fill (c.left.begin(), c.left.end(), 1.0f);
        c.gate = 0.0f;
        c.smack.reset();
        c.opinion.fill (-20.0f);
        c.rebuilt.fill (false);
        c.stretched.fill (false);
        for (auto& s : c.block)
            s.fill (0.0f);
        c.blocks = -1;
        c.beginning.reset();
        for (auto& s : c.still)
            s.fill (200.0f);
        c.came.fill (-120.0f);
        c.alone = false;
        c.since = -1;
    }
    half = inHalf = 0;
    samples.reset();
    fill = laneFill = 0;
    frames = clock = 0;
    activity = 0.0;
}

int MouthDeClick::configure (const ParamSet& p, Quality q, int) noexcept
{
    reset();
    const bool music = p.choice (Param::Content) != 0, today = p.version() >= 3;
    helped = smacks = false;
    restoring = today && ! music && p.choice (Param::MouthEngine) == kRebuild;
    rebuilding = ! today && p.choice (Param::MouthEngine) == kRebuild && lane.has (q, music);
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
    if (restoring)
    {
        // A click is known from its first to its last frame before its first sample goes out.
        for (auto& c : channel)
            c.finder.use (q == Quality::Live);
        ahead = channel[0].finder.ahead() - 1;
        const int ratio = samples.ratio();
        const double rate = samples.rate(), r = rate / 48000.0;
        longest = (int) (std::min (0.6 * eventSize, q == Quality::Live ? 0.004 : (q == Quality::Balanced ? 0.010 : 0.015)) * fs);
        ImpulseSettings s;
        s.given = true;
        s.order = (int) std::lround (ZR_TUNED (mrOrder, 48) * std::sqrt (r));
        s.window = (int) (ZR_TUNED (mrWindow, 1536) * r);
        s.history = (int) (720 * r);
        s.hop = hop / ratio;
        s.maxGap = longest / ratio + 1;
        s.after = ((ahead + kClosing) * hop + size / 2) / ratio + ImpulseRepair::kLead;
        s.threshold = 1.0f;
        s.replace = (float) ZR_TUNED (mrReplace, 0.5); // half way between taking the click off the samples and replacing them
        samples.configure (s);
        latency = samples.latency();
        smacks = p.version() >= 4;
        helped = ! smacks && lane.has (q, music) && ZR_TUNED (mwHelp, 1.0) > 0.5;
        wait = 0;
        if (smacks)
        {
            for (auto& c : channel)
                c.smack.use (q == Quality::Live);
            // A step is judged when ahead() more have come, and a frame is lowered when the step after its own has been judged.
            more = (int) ZR_TUNED (msMore, 0);
            lagging = SmackFinder::kPool * (channel[0].smack.ahead() + 2 + more) - 1;
            // Where the samples wait longer than that anyway (Studio), so does the lowering: only then the attack of a long click has not gone out yet when it turns out to be one.
            lagging = std::max (lagging, (latency - size) / hop);
            wait = std::max (0, lagging * hop + size - latency);
            latency += wait;
        }
        if (helped)
        {
            lane.configure (q, music);
            wait = std::max (0, lane.latency() - latency);
            latency += wait;
        }
    }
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
    if (restoring)
    {
        const auto power = [&] (int from, int to) {
            float s = 0.0f;
            for (int k = from; k < to; ++k)
                s += (re[k] * re[k] + im[k] * im[k]) * norm;
            return s;
        };
        const float high = power (edges[0], edges[kBands]) + 1.1e-11f;
        c.high[slot] = fastPowerToDb (high);
        c.odds = c.finder.push (out, fastPowerToDb (high + power (bodyLow, bodyHigh) + 1.0e-12f), hop / fs);
        if (smacks)
            listen (c);
    }
}

/** Whole smacks: the opinion about a step, and how quiet every band has been when nobody made a sound: the lowest mean of the last four seconds. */
void MouthDeClick::listen (Channel& c) noexcept
{
    const float* now = levels (c, frames);
    c.rebuilt[(std::size_t) (frames & (kFrames - 1))] = c.stretched[(std::size_t) (frames & (kFrames - 1))] = false;
    if (c.smack.push (now, hop / fs))
    {
#ifdef ZYGOTE_TUNING
        if (ZR_TUNED (msDump, 0.0) > 0.0)
            tuning().dump.push_back (c.smack.answer()); // to compare with Python
#endif
        c.opinion[(std::size_t) (((frames + 1) / SmackFinder::kPool - 1 - c.smack.ahead()) & (kSteps - 1))] = c.smack.answer();
    }
    // Means over 21 ms, a new one every 10.7 ms, with sharp ends: something that dies away slowly would never come down to the room in the pause between two words.
    for (std::size_t b = 0; b <= kBands; ++b)
        c.block[1][b] += fastDbToPower (now[b]);
    if ((frames & 15) != 15)
        return;
    float whole = 0.0f;
    for (const float v : c.block[1])
        whole += v;
    // Digital silence is no room as long as there is another one, nor is the faint noise of a silent track in front of the recording.
    if (c.beginning.push (whole / 16.0f))
        for (auto& s : c.still)
            s.fill (200.0f);
    const bool sounds = whole > 4.0e-10f; // twice what the least level of every band, 1e-12, adds up to
    if (c.blocks > 0 && sounds)
        for (std::size_t b = 0; b <= kBands; ++b)
            c.still[(std::size_t) half][b] = std::min (c.still[(std::size_t) half][b], fastPowerToDb ((c.block[0][b] + c.block[1][b]) / 32.0f));
    c.blocks = sounds ? c.blocks + 1 : -1;
    c.block[0] = c.block[1];
    c.block[1].fill (0.0f);
}

float MouthDeClick::smacking (const Channel& c, std::int64_t f, const VoiceFrame& v) const noexcept
{
    if (c.stretched[(std::size_t) (f & (kFrames - 1))])
        return 1.0f;
    const std::int64_t s = f / SmackFinder::kPool;
    float o = -20.0f;
    for (std::int64_t k = s - 1; k <= s + 1 + more; ++k)
        o = std::max (o, c.opinion[(std::size_t) (k & (kSteps - 1))]);
    // Once it has begun it goes on until the network is sure that it is over: between two bursts it wavers.
    const float quiet = 1.0f - v.active * std::clamp (2.0f * v.voicing, 0.0f, 1.0f);
    return (float) smoothstep (o - (float) thresholdSmack + (c.since >= 0 ? (float) ZR_TUNED (msHold, 4.0) : 0.0f) + (float) ZR_TUNED (msPause, 0.5) * quiet, -0.3, 0.7);
}

float MouthDeClick::quieten (int at, std::int64_t f, float open, float deepest, float strength, const VoiceFrame& v) noexcept
{
    auto& c = channel[(std::size_t) at];
    if (c.since < 0)
    {
        c.since = f;
        for (int b = 0; b <= kBands; ++b)
        {
            std::array<float, 16> before;
            for (int j = 0; j < (int) before.size(); ++j)
                before[(std::size_t) j] = levels (c, std::max<std::int64_t> (0, f - 4 - j))[b];
            std::nth_element (before.begin(), before.begin() + 8, before.end());
            c.came[(std::size_t) b] = before[8];
        }
        // In a gated take the gate opens for the smack. What was heard of the room last may be the smack itself, and there is no room around it that a hole could be heard in.
        int silent = 0;
        for (int j = 0; j < 48; ++j)
            silent += c.high[(std::size_t) (std::max<std::int64_t> (0, f - 4 - j) & (kFrames - 1))] < -105.0f ? 1 : 0;
        c.alone = silent >= 24;
    }
    if (c.rebuilt[(std::size_t) (f & (kFrames - 1))])
        return 0.0f; // the samples of a click in it are new already
    const float* now = levels (c, f);
    // After a word the smack stands on its tail, which falls: 200 dB per second. Beside a voice that goes on nothing falls.
    const bool voiced = v.voicing > 0.5f && v.active > 0.5f;
    const float fallen = voiced ? 0.0f : (float) (ZR_TUNED (msFall, 200.0) * (double) (f - c.since) * hop / fs);
    std::array<float, kBands> goal {};
    float depth = 0.0f, low = 0.0f;
    for (int b = 0; b <= kBands; ++b)
    {
        float room = 200.0f;
        for (const auto& s : c.still)
            room = std::min (room, s[(std::size_t) b]);
        const float target = c.alone ? -120.0f : std::max (room > 100.0f ? now[b] : room + (float) ZR_TUNED (msRoom, 2.5), c.came[(std::size_t) b] - fallen);
        const float g = std::clamp (target - now[b], deepest, 0.0f) * open * strength;
        if (b < kBands)
        {
            goal[(std::size_t) b] = g;
            depth = std::min (depth, g);
        }
        else if (! voiced)
            low = g;
    }
    if (depth < -0.05f)
        repair (c, f, goal, low);
    return depth;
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
    return beyond (c, frame, v, odds);
}

/** Two thresholds: a click that is gone 2.7 ms later on both sides, and the longer smacks. The guards ask for more proof where a mistake costs more. */
float MouthDeClick::beyond (const Channel& c, std::int64_t frame, const VoiceFrame& v, float odds) const noexcept
{
    const float* now = levels (c, frame);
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
void MouthDeClick::repair (Channel& c, std::int64_t frame, const std::array<float, kBands>& gainDb, float low) noexcept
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
    if (low < 0.0f)
        std::fill (gainCurve.begin(), gainCurve.begin() + edges[0], low);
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

void MouthDeClick::setThresholds (const ParamSet& p) noexcept
{
    network = p.choice (Param::MouthEngine) != 1; // where the large network cannot work the small one does
    if (restoring)
    {
        // 1418 inserted clicks: with the large network beside it 96 of 100 in pauses go at any threshold between 0.7 and 1.7; the higher one touches less of the voice.
        thresholdClick = (helped ? ZR_TUNED (mwBase1, 1.3) : ZR_TUNED (mwBaseAlone1, 0.7)) + 12.0 * (0.5 - p.unit (Param::MouthClicks));
        thresholdMouth = (helped ? ZR_TUNED (mwBase2, 1.3) : ZR_TUNED (mwBaseAlone2, 0.7)) + 12.0 * (0.5 - p.unit (Param::MouthSensitivity));
        thresholdSmack = ZR_TUNED (msBase, -0.5) + (channel[0].smack.ahead() < mouthsmack::kFullAhead ? 0.3 : 0.0) + 8.0 * (0.5 - p.unit (Param::MouthSensitivity));
    }
    else if (network)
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
}

/** Scores of a frame for every channel. Adaptive: where the score is always restless (creaky voice, crackle) more is asked for. */
void MouthDeClick::score (int channels, std::int64_t judged, const VoiceFrame& v, bool adaptive) noexcept
{
    for (int c = 0; c < channels; ++c)
    {
        auto& ch = channel[(std::size_t) c];
        const float s = restoring ? beyond (ch, judged, v, ch.odds) : (network ? ask (ch, judged, v, (double) ((judged + 1) * hop - size / 2)) : judge (ch, judged, v));
        // Adaptive: where the score is always restless (creaky voice, crackle) more is asked for.
        const double t = hop / fs;
        ch.usual += s > ch.usual ? 0.05 * std::min (6.0, s - ch.usual) : -t / 0.35 * ch.usual;
        ch.score[(std::size_t) (judged & (kFrames - 1))] = s - (adaptive ? (float) (0.5 * std::max (0.0, ch.usual)) : 0.0f);
    }
}

float MouthDeClick::lower (Channel& c, std::int64_t frame, float open, float deepest, float strength, float texture, bool& any) noexcept
{
    const float* now = levels (c, frame);
    float depth = 0.0f;
    if (open > 0.0f)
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
                    side[(std::size_t) k++] = levels (c, frame + j)[b];
                std::nth_element (side.begin(), side.begin() + k / 2, side.begin() + k);
                return side[(std::size_t) (k / 2)];
            };
            const float level = 0.5f * (median (-behind, -g) + median (g, far)) + texture;
            goal[(std::size_t) b] = std::clamp (level - now[b], deepest, 0.0f) * open * strength;
            depth = std::min (depth, goal[(std::size_t) b]);
        }
        if (depth < -0.05f)
        {
            repair (c, frame, goal);
            any = true;
        }
    }
    return depth;
}

float MouthDeClick::cameBefore (const Channel& c) const noexcept
{
    const auto at = [&c] (std::int64_t f) { return c.high[(std::size_t) (std::max<std::int64_t> (f, 0) & (kFrames - 1))]; };
    float peak = -200.0f;
    for (std::int64_t f = c.firstOn; f <= c.lastOn; ++f)
        peak = std::max (peak, at (f));
    std::array<float, 18> earlier;
    for (int i = 0; i < (int) earlier.size(); ++i)
        earlier[(std::size_t) i] = at (c.firstOn - 4 - i);
    std::nth_element (earlier.begin(), earlier.begin() + 8, earlier.end());
    return earlier[8] - peak;
}

float MouthDeClick::goesOn (const Channel& c, std::int64_t newest) const noexcept
{
    const auto at = [&c] (std::int64_t f) { return c.high[(std::size_t) (std::max<std::int64_t> (f, 0) & (kFrames - 1))]; };
    float peak = -200.0f;
    for (std::int64_t f = c.firstOn; f <= c.lastOn; ++f)
        peak = std::max (peak, at (f));
    // Most of the time, not once: clicks come in twos and threes.
    std::array<float, 18> later;
    int n = 0;
    for (std::int64_t f = c.lastOn + 4; f <= std::min (c.lastOn + 21, newest); ++f)
        later[(std::size_t) n++] = at (f);
    if (n == 0)
        return -100.0f;
    const auto middle = later.begin() + (int) (ZR_TUNED (mwShare, 0.5) * (n - 1));
    std::nth_element (later.begin(), middle, later.begin() + n);
    return *middle - peak;
}

bool MouthDeClick::isOver (const Channel& c, std::int64_t newest) const noexcept
{
    // On 24 voices and 798 inserted clicks: with this 5 of 100 releases are touched instead of 11, and 80 of 100 clicks in pauses go instead of 84.
    const double after = goesOn (c, newest), before = cameBefore (c);
    double asked = ZR_TUNED (mwRelease, 5.0) * smoothstep (after, -9.0, -7.0) + ZR_TUNED (mwLouder, 20.0) * smoothstep (after, -7.0, -5.0);
    // What hardly stands above the voice around it is seldom a click, and none that anybody hears: 40 of 100 events in voices without clicks, and two thirds of all that was taken away
    // from them; 12 of 100 clicks that can be heard. With the large network beside it only what stands alone is rebuilt: all the rest is better off there.
    const double stands = helped ? ZR_TUNED (mwStands, -20.0) : ZR_TUNED (mwStandsAlone, -12.0);
    asked += (helped ? ZR_TUNED (mwAmong, 20.0) : ZR_TUNED (mwAmongAlone, 4.0)) * smoothstep (before, stands - 1.0, stands + 1.0);
    // The release of a consonant after its closure: silence before, breath or voice behind it, even if both are far below the spike.
    asked += (helped ? ZR_TUNED (mwBegins, 20.0) : ZR_TUNED (mwBeginsAlone, 7.0)) * smoothstep (after - before, ZR_TUNED (mwRise, 10.0) - 1.0, ZR_TUNED (mwRise, 10.0) + 1.0) * smoothstep (after, ZR_TUNED (mwDeep, -32.0) - 2.0, ZR_TUNED (mwDeep, -32.0) + 2.0);
    return c.best > consonant * asked;
}

void MouthDeClick::help (int channels, const ModuleContext& context, float share) noexcept
{
    const std::int64_t start = clock - lane.size();
    std::array<const float*, kMaxChannels> now {};
    for (int c = 0; c < channels; ++c)
        now[(std::size_t) c] = channel[(std::size_t) c].input.last (lane.size());
    const float odds = (float) ZR_TUNED (mrOdds, -5.0), width = (float) ZR_TUNED (mrWidth, 1.2);
    bool any = false;
    lane.run (
        now, nullptr, channels, context.linked, context,
        [&] (SpectralFrame& f, const NeuralStage& stage) {
            const float chance = std::clamp (stage.presence(), 1.0e-6f, 1.0f - 1.0e-6f);
            const float o = share * (float) smoothstep (std::log (chance / (1.0f - chance)), odds - width, odds + width);
            any = o > 0.0f;
            for (int c = 0; c < f.channels; ++c)
            {
                float *re = f.re[(std::size_t) c], *im = f.im[(std::size_t) c];
                const float *xr = stage.originalRe (c), *xi = stage.originalIm (c);
                for (int k = 0; k <= lane.size() / 2; ++k)
                {
                    re[k] = o * (xr[k] - re[k]);
                    im[k] = o * (xi[k] - im[k]);
                }
            }
        },
        [&] (int c, const float* v, int back) {
            if (any)
                for (int k = 0; k < lane.size(); ++k)
                    channel[(std::size_t) c].other[(std::size_t) ((start - back + k) & (ringSize - 1))] += v[k];
        });
}

/** Neural Repair: from the first to the last frame of a click its samples are given to the interpolation. */
void MouthDeClick::restore (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    setThresholds (p);
    const double range = p.get (Param::MouthReduction);
    const float deepest = (float) -range, strength = (float) p.unit (Param::MouthRepair), texture = (float) (4.0 * p.unit (Param::MouthTexture));
    const float share = strength * (range > 39.95 ? 1.0f : (float) (1.0 - dbToGain (-range))); // of a click that may go, whoever takes it out
    const bool adaptive = p.on (Param::MouthAdaptive);
    {
        ImpulseSettings s = samples.engine.settings();
        s.reduction = share;
        s.texture = (float) (ZR_TUNED (mrTexture, 0.4) * p.unit (Param::MouthTexture));
        samples.engine.update (s);
    }
    float most = 0.0f;
    int busy = 0, steps = 0, done = 0;
    const auto event = [&] (std::int64_t from, int length, float depth, int c) {
        DefectEvent e;
        e.type = DefectType::Mouth;
        e.start = from;
        e.length = length;
        e.severity = (float) clamp01 (depth / 24.0);
        e.confidence = (float) clamp01 (0.5 + depth / 40.0);
        e.lowHz = 1000.0f;
        e.highHz = 12000.0f;
        e.channel = (std::uint8_t) (1 << c);
        e.repaired = true;
        context.events->add (e);
    };
    while (done < n)
    {
        const int m = std::min (n - done, hop - fill);
        std::array<float*, kMaxChannels> part {};
        for (int c = 0; c < channels; ++c)
        {
            part[(std::size_t) c] = x[c] + done;
            channel[(std::size_t) c].input.push (x[c] + done, m);
        }
        clock += m;
        fill += m;
        if (fill == hop)
        {
            fill = 0;
            for (int c = 0; c < channels; ++c)
                analyse (channel[(std::size_t) c]);
            if (smacks && ++inHalf >= (int) (0.5 * fs / hop))
            {
                inHalf = 0;
                half = (half + 1) % (int) channel[0].still.size();
                for (auto& c : channel)
                    c.still[(std::size_t) half].fill (200.0f);
            }
            const std::int64_t judged = frames++ - ahead - 1;
            const auto centre = [&] (std::int64_t f) { return (f + 1) * hop - size / 2; }; // samples since reset()
            const std::int64_t toInput = context.inputTime + done + m - clock;
            if (judged >= behind + 2)
            {
                ++steps;
                score (channels, judged, context.voice->at (toInput + centre (judged)), adaptive);
                const auto at = [&] (const Channel& c, std::int64_t f) { return c.score[(std::size_t) (f & (kFrames - 1))]; };
                bool any = false;
                for (int c = 0; c < channels; ++c)
                    any = any || at (channel[(std::size_t) c], judged) > 0.0f;
                for (int c = 0; c < channels; ++c)
                {
                    auto& ch = channel[(std::size_t) c];
                    const auto openness = [&] (std::int64_t f) {
                        float o = -20.0f;
                        for (int j = -2; j <= 2; ++j)
                            for (int k = 0; k < channels; ++k)
                                if (k == c || context.linked)
                                    o = std::max (o, at (channel[(std::size_t) k], f + j) - 0.5f * (float) std::abs (j));
                        return (float) smoothstep (o, 0.0, 3.0);
                    };
                    bool touched = false;
                    if (at (ch, judged) > 0.0f || (context.linked && any))
                    {
                        if (ch.firstOn < 0)
                        {
                            ch.firstOn = judged;
                            ch.tooLong = ch.passed = false;
                            ch.best = 0.0f;
                        }
                        ch.lastOn = judged;
                        ch.best = std::max (ch.best, at (ch, judged));
                        if (smacks)
                        {
                            // Longer than anything that can be rebuilt: it is lowered like a smack, whether the other network is sure of it or not.
                            if (! ch.tooLong && (ch.lastOn - ch.firstOn) * hop + 3 * hop / 2 > longest)
                            {
                                ch.tooLong = true;
                                ch.passed = ! isOver (ch, frames - 1);
                            }
                            if (ch.tooLong && ! ch.passed)
                                for (std::int64_t f = std::max<std::int64_t> (ch.firstOn - (int) ZR_TUNED (msLead, 3), 0); f < std::min (judged + (int) ZR_TUNED (msTrail, 2), frames); ++f)
                                    ch.stretched[(std::size_t) (f & (kFrames - 1))] = true;
                        }
                        else if (! ch.tooLong && ! helped && (ch.lastOn - ch.firstOn) * hop + 3 * hop / 2 > longest)
                        {
                            // Longer than anything that can be rebuilt: lowered frame by frame, as the engine Neural does it.
                            ch.tooLong = true;
                            ch.passed = ! isOver (ch, frames - 1);
                            for (std::int64_t f = std::max<std::int64_t> (ch.firstOn - 2, behind + 2); f < judged - 2 && ! ch.passed; ++f)
                                most = std::max (most, -lower (ch, f, openness (f), deepest, strength, texture, touched));
                        }
                    }
                    else if (ch.firstOn >= 0 && judged - ch.lastOn >= kClosing)
                    {
                        const std::int64_t from = centre (ch.firstOn) - 3 * hop / 4;
                        const int length = (int) (ch.lastOn - ch.firstOn) * hop + 3 * hop / 2;
                        if (smacks)
                        {
                            // Inside of a smack nothing is rebuilt: all of it goes down to the room.
                            if (length <= longest && ch.since < 0 && isOver (ch, frames - 1))
                            {
                                samples.give (c, from + wait, length);
                                for (std::int64_t f = (from + hop - 1) / hop - 1; (f + 1) * hop - size < from + length; ++f)
                                    if (f >= 0 && f < frames)
                                        ch.rebuilt[(std::size_t) (f & (kFrames - 1))] = true;
                            }
                        }
                        else if (helped)
                        {
                            if (length <= longest && isOver (ch, frames - 1))
                            {
                                samples.give (c, from + wait, length);
                                // It belongs to the repair; within a millisecond on both sides the network lets go.
                                const int soft = (int) (0.001 * fs);
                                for (int i = -soft; i < length + soft; ++i)
                                {
                                    const float w = (float) std::max (0, i < 0 ? -i : i - length + 1) / (float) soft;
                                    float& l = ch.left[(std::size_t) ((from + i) & (ringSize - 1))];
                                    l = std::min (l, w);
                                }
                            }
                        }
                        else if (! ch.tooLong)
                        {
                            if (isOver (ch, frames - 1))
                                samples.give (c, from, length);
                        }
                        else if (! ch.passed)
                            event (toInput + from, length, 12.0f, c);
                        ch.firstOn = -1;
                    }
                    if (! smacks && ch.firstOn >= 0 && ch.tooLong && ! ch.passed)
                        most = std::max (most, -lower (ch, judged - 2, openness (judged - 2), deepest, strength, texture, touched));
                    busy += touched ? 1 : 0;
                }
            }
            if (const std::int64_t f = frames - 1 - lagging; smacks && f >= 24)
            {
                std::array<float, kMaxChannels> open {};
                float joint = 0.0f;
                const auto& v = context.voice->at (toInput + centre (f));
                for (int c = 0; c < channels; ++c)
                    joint = std::max (joint, open[(std::size_t) c] = smacking (channel[(std::size_t) c], f, v));
                for (int c = 0; c < channels; ++c)
                {
                    auto& ch = channel[(std::size_t) c];
                    const float o = channels == 2 && context.linked ? joint : open[(std::size_t) c];
                    if (o > 0.0f)
                    {
                        const float depth = -quieten (c, f, o, deepest, strength, v);
                        ch.eventPeak = std::max (ch.eventPeak, depth);
                        most = std::max (most, depth);
                        busy += depth > 0.5f ? 1 : 0;
                    }
                    else if (ch.since >= 0)
                    {
                        if (ch.eventPeak > 1.0f)
                            event (toInput + centre (ch.since), (int) (f - ch.since) * hop, ch.eventPeak, c);
                        ch.since = -1;
                        ch.eventPeak = 0.0f;
                    }
                }
            }
        }
        if (helped)
        {
            if ((laneFill += m) >= lane.hop())
            {
                laneFill -= lane.hop();
                help (channels, context, share);
            }
        }
        if (wait > 0)
            for (int c = 0; c < channels; ++c) // the repair works on the recording as it was when the network heard it
                std::copy_n (channel[(std::size_t) c].input.last (wait + m), m, part[(std::size_t) c]);
        samples.process (
            part.data(), channels, m, [] (int) { return 0.0f; },
            [&] (int at, int length, const ImpulseEvent& e) {
                event (context.inputTime + done + at - wait, length, 18.0f, e.channel);
                most = std::max (most, 18.0f);
                busy += std::max (1, length / hop);
            });
        for (int c = 0; c < channels; ++c)
        {
            auto& ch = channel[(std::size_t) c];
            const float* delayed = ch.input.last (latency + m);
            float* y = part[(std::size_t) c];
            // The network acts where the detector has at least a suspicion.
            float open = 0.0f;
            if (helped)
            {
                const std::int64_t f = (clock - latency + size / 2) / hop - 1;
                float o = -20.0f;
                for (std::int64_t j = std::max<std::int64_t> (f - 6, 0); j <= f + 8; ++j)
                    for (int k = 0; k < channels; ++k)
                        if (k == c || context.linked)
                            o = std::max (o, channel[(std::size_t) k].score[(std::size_t) (j & (kFrames - 1))]);
                open = (float) smoothstep (o, -ZR_TUNED (mwSuspect, 3.0) - 1.0, -ZR_TUNED (mwSuspect, 3.0) + 1.0);
            }
            const float slope = (open - ch.gate) / (float) m;
            float was = 1.0e-20f, is = 1.0e-20f; // what the network finds here, and what it leaves
            for (int i = 0; i < m; ++i)
            {
                const auto slot = (std::size_t) ((clock - m + i - latency) & (ringSize - 1));
                float& f = ch.fix[slot];
                y[i] -= f;
                f = 0.0f;
                if (helped)
                {
                    ch.gate += slope;
                    was += y[i] * y[i];
                    y[i] -= ch.gate * ch.left[slot] * ch.other[slot];
                    is += y[i] * y[i];
                    ch.other[slot] = 0.0f;
                    ch.left[slot] = 1.0f;
                }
                if (context.detector[(std::size_t) c] != nullptr)
                    context.detector[(std::size_t) c][done + i] = delayed[i] - y[i];
            }
            if (helped)
            {
                // The meter and the defect graph show it like a click that was rebuilt.
                const float depth = was > 1.12f * is ? std::min (fastPowerToDb (was) - fastPowerToDb (is), 40.0f) : 0.0f;
                const std::int64_t from = context.inputTime + done - latency;
                if (depth > 0.5f)
                {
                    if (ch.eventStart < 0)
                        ch.eventStart = from;
                    ch.eventEnd = from + m;
                    ch.eventPeak = std::max (ch.eventPeak, depth);
                    most = std::max (most, depth);
                    busy += fill == 0 ? 1 : 0;
                }
                else if (ch.eventStart >= 0 && from > ch.eventEnd + 8 * hop)
                {
                    event (ch.eventStart, (int) (ch.eventEnd - ch.eventStart), ch.eventPeak, c);
                    ch.eventStart = -1;
                    ch.eventPeak = 0.0f;
                }
            }
        }
        done += m;
    }
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * (steps > 0 ? std::min (1.0, (double) busy / steps) : 0.0);
    meter.reductionDb.store (most, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

void MouthDeClick::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    if (rebuilding)
        return rebuild (x, channels, n, context);
    if (restoring)
        return restore (x, channels, n, context);
    const auto& p = *context.params;
    setThresholds (p);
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
        score (channels, judged, v, adaptive);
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
            const float depth = lower (ch, repaired, o, deepest, strength, texture, any);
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
