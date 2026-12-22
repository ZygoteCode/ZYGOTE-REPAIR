#include "DSP/Modules/DeBreath.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
void DeBreath::prepare (double sampleRate, int)
{
    fs = sampleRate;
    for (auto& l : line)
        l.assign ((std::size_t) std::ceil (0.75 * fs) + 8, 0.0f);
    toneLength = (int) std::lround (0.35 * fs);
    for (auto& t : tone)
        t.assign ((std::size_t) toneLength, 0.0f);
    reset();
}

void DeBreath::reset() noexcept
{
    plan.fill (0.0f);
    decided = 0;
    start = last = -1;
    levelSum = noiseSum = sureSum = followsVoice = 0.0;
    sinceVoice = 1.0;
    members = 0;
    confirmed = rejected = false;
    wantedDb = 0.0f;
    for (auto& l : line)
        std::fill (l.begin(), l.end(), 0.0f);
    pos = toneWrite = toneRead = quiet = 0;
    toneReady = false;
    reduction = toneGain = activity = 0.0;
}

int DeBreath::configure (const ParamSet& p, Quality q, int freeLookahead) noexcept
{
    reset();
    // Live reacts while the breath runs, Balanced sees its beginning, Studio knows its minimum length beforehand.
    const double wanted = q == Quality::Live ? 0.0 : (q == Quality::Balanced ? 0.035 : 0.001 * p.get (Param::BreathMinimum) + 0.03);
    lookahead = (int) std::lround (wanted * fs);
    latency = q == Quality::Live ? 0 : std::clamp (lookahead - freeLookahead, 0, (int) line[0].size() - 4);
    return latency;
}

/** End of a candidate: what is known now decides about it. */
void DeBreath::finish (std::int64_t end, bool intoVoice, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double frameSeconds = hop / fs, duration = (double) (end - start) * frameSeconds;
    const double protect = p.unit (Param::BreathVoice);
    // A short hiss that runs into a vowel is an h, an f or an aspirated stop.
    const bool consonant = intoVoice && duration < 0.05 + 0.13 * protect;
    if (! confirmed || consonant)
        for (std::int64_t f = start; f < end; ++f)
            plan[(std::size_t) (f & (kFrames - 1))] = 0.0f;
    else
    {
        // The last frames before a voice are its beginning.
        const int guard = intoVoice ? (int) std::lround (0.020 * protect / frameSeconds) : 0;
        for (std::int64_t f = std::max (start, end - guard); f < end; ++f)
            plan[(std::size_t) (f & (kFrames - 1))] = 0.0f;
        DefectEvent e;
        e.type = DefectType::Breath;
        e.start = start * hop;
        e.length = (std::int32_t) ((end - start) * hop);
        e.severity = (float) clamp01 ((levelSum - noiseSum) / std::max (1, members) / 30.0);
        e.confidence = (float) clamp01 (sureSum / std::max (1, members));
        e.lowHz = 200.0f;
        e.highHz = 10000.0f;
        e.channel = 3;
        e.repaired = true;
        context.events->add (e);
    }
    start = last = -1;
    members = 0;
    levelSum = noiseSum = sureSum = 0.0;
    confirmed = rejected = false;
}

/** One analysis frame of the shared voice analysis. */
void DeBreath::decide (const VoiceFrame& v, std::int64_t frame, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double frameSeconds = hop / fs;
    const double sensitivity = p.unit (Param::BreathSensitivity), protect = p.unit (Param::BreathVoice);
    plan[(std::size_t) (frame & (kFrames - 1))] = 0.0f;

    double evidence = v.breath * smoothstep (v.levelDb, p.get (Param::BreathThreshold) - 3.0, p.get (Param::BreathThreshold) + 1.0);
    evidence *= 1.0 - protect * smoothstep (v.voicing, 0.15, 0.45);
    const double begin = 0.62 - 0.5 * sensitivity, keep = 0.5 * begin;
    const bool voice = v.voicing > 0.45f && v.active > 0.5f;

    sinceVoice = voice ? 0.0 : sinceVoice + frameSeconds;
    if (start < 0)
    {
        if (evidence < begin)
            return;
        start = last = frame;
        followsVoice = 1.0 - smoothstep (sinceVoice, 0.10, 0.20);
    }
    else if (evidence >= keep)
        last = frame;
    else if (voice || (double) (frame - last) * frameSeconds > 0.03)
    {
        finish (last + 1, voice, context);
        return;
    }
    ++members;
    levelSum += v.levelDb;
    noiseSum += v.noiseDb;
    sureSum += evidence;

    const double duration = (double) (frame - start + 1) * frameSeconds;
    if (duration > 0.001 * p.get (Param::BreathMaximum))
    {
        // Too long for a breath: noise. What is already planned stays, the rest is left alone.
        rejected = true;
        return;
    }
    if (rejected)
        return;

    const double level = levelSum / members, noise = noiseSum / members, natural = p.unit (Param::BreathNatural);
    double r = p.get (Param::BreathReduction);
    switch (p.choice (Param::BreathMode))
    {
        case 0: r = std::clamp (level - (v.speechLevelDb + p.get (Param::BreathLevel)), 0.0, r); break;
        case 1: break;
        default: r = 60.0; break;
    }
    // Natural: the breath stays that much above the tone of the room.
    if (p.choice (Param::BreathMode) != 2)
        r = std::min (r, std::max (0.0, level - noise - 14.0 * natural));
    wantedDb = (float) r;

    // Close to a voice and loud, a hiss has to last longer than any consonant before it counts as a breath.
    const double minimum = 0.001 * p.get (Param::BreathMinimum)
                           + protect * (ZR_TUNED (brNear, 0.10) * followsVoice + ZR_TUNED (brLoud, 0.06) * smoothstep (level - v.speechLevelDb, -22.0, -10.0));
    if (! confirmed && duration >= minimum && sureSum / members > 0.8 * begin)
    {
        confirmed = true;
        for (std::int64_t f = start; f <= frame; ++f)
            plan[(std::size_t) (f & (kFrames - 1))] = wantedDb;
    }
    if (confirmed)
        plan[(std::size_t) (frame & (kFrames - 1))] = wantedDb;
    else
    {
        // Without enough look-ahead: start gently while the evidence grows.
        const double grown = std::clamp ((duration - 0.35 * minimum) / (0.65 * minimum), 0.0, 1.0);
        plan[(std::size_t) (frame & (kFrames - 1))] = (float) (wantedDb * grown * grown);
    }
}

/** Keeps the last third of a second of undisturbed room tone. */
void DeBreath::captureRoomTone (const float* const* x, int channels, const VoiceFrame& v) noexcept
{
    const bool room = v.snrDb < 5.0f && v.voicing < 0.3f && v.breath < 0.1f && v.levelDb > -110.0f;
    quiet = room ? quiet + 1 : 0;
    // The current frame reaches 1.5 hops back; only the inside of a longer quiet stretch is used.
    if (quiet < 6)
        return;
    for (int i = 0; i < hop; ++i)
    {
        for (int c = 0; c < kMaxChannels; ++c)
            tone[(std::size_t) c][(std::size_t) toneWrite] = x[c < channels ? c : 0][i];
        if (++toneWrite == toneLength)
        {
            toneWrite = 0;
            toneReady = true;
        }
    }
}

void DeBreath::process (float* const* x, int channels, int n, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    hop = context.voice->hopSize();
    const int size = (int) line[0].size();
    for (int c = 0; c < channels; ++c)
        for (int i = 0, at = pos; i < n; ++i, at = at + 1 == size ? 0 : at + 1)
            line[(std::size_t) c][(std::size_t) at] = x[c][i];

    // New analysis frames (they are centred on frame * hop, on the clock of the engine's input).
    const std::int64_t available = context.voice->frameCount();
    decided = std::max (decided, available - 64);
    for (; decided < available; ++decided)
    {
        const std::int64_t centre = decided * hop + hop - hop * 2; // sample at the middle of the window
        const auto& v = context.voice->at (centre);
        decide (v, centre / hop, context);
        // The same stretch in the module's own signal, when it has already arrived and is still in the line.
        const std::int64_t behind = context.inputTime + n - (centre - hop / 2);
        if (behind >= hop && behind < size - hop)
        {
            std::array<const float*, kMaxChannels> source {};
            const int from = (int) (((pos + n - behind) % size + size) % size);
            if (from + hop <= size)
            {
                for (int c = 0; c < channels; ++c)
                    source[(std::size_t) c] = line[(std::size_t) c].data() + from;
                captureRoomTone (source.data(), channels, v);
            }
        }
    }

    const double attack = std::exp (-1.0 / (std::max (0.0005, p.get (Param::BreathAttack) * 0.001 / 2.3) * fs));
    const double release = std::exp (-1.0 / (std::max (0.0005, p.get (Param::BreathRelease) * 0.001 / 2.3) * fs));
    const int before = (int) (0.001 * p.get (Param::BreathAttack) * fs), after = (int) (0.001 * p.get (Param::BreathHold) * fs);
    const bool fill = p.choice (Param::BreathMode) == 2 && toneReady;
    const double toneLevel = p.unit (Param::BreathNatural) * 0.5 + 0.5;
    double deepest = 0.0;
    int busy = 0;
    double goal = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const std::int64_t now = context.inputTime + i - latency; // sample that leaves now
        if (i == 0 || (now & 15) == 0)
        {
            // Largest planned reduction from now - hold to now + attack, as far as it is decided.
            goal = 0.0;
            const std::int64_t b = std::min<std::int64_t> ((now + before) / hop, decided - 2);
            const std::int64_t a = std::clamp<std::int64_t> ((now - after) / hop, decided - kFrames + 2, std::max (b, decided - kFrames + 2));
            for (std::int64_t f = std::max<std::int64_t> (0, a); f <= b; ++f)
                goal = std::max (goal, (double) plan[(std::size_t) (f & (kFrames - 1))]);
        }
        reduction = goal + (goal > reduction ? attack : release) * (reduction - goal);
        if (goal == 0.0 && reduction < 0.01)
            reduction = 0.0;
        int at = pos - latency;
        at = at < 0 ? at + size : at;
        if (reduction > 0.0)
        {
            ++busy;
            deepest = std::max (deepest, reduction);
            const float g = fastDbToGain ((float) -reduction);
            // Room tone in the place of a removed breath, equal power, read as an endless crossfaded loop.
            const float w = fill ? (float) (toneLevel * std::sqrt (std::max (0.0, 1.0 - (double) g * g))) : 0.0f;
            const int half = toneLength / 2, other = toneRead < half ? toneRead + half : toneRead - half;
            const float f = (float) std::sin (kPi * (toneRead + 0.5) / toneLength), h = (float) std::sin (kPi * (other + 0.5) / toneLength);
            for (int c = 0; c < channels; ++c)
            {
                float y = line[(std::size_t) c][(std::size_t) at] * g;
                if (fill)
                    y += w * (tone[(std::size_t) c][(std::size_t) toneRead] * f + tone[(std::size_t) c][(std::size_t) other] * h);
                x[c][i] = y;
            }
            toneRead = toneRead + 1 == toneLength ? 0 : toneRead + 1;
        }
        else
            for (int c = 0; c < channels; ++c)
                x[c][i] = line[(std::size_t) c][(std::size_t) at];
        for (int c = 0; c < channels; ++c)
            if (context.detector[(std::size_t) c] != nullptr)
                context.detector[(std::size_t) c][i] = goal > 0.0 ? line[(std::size_t) c][(std::size_t) at] : 0.0f;
        pos = pos + 1 == size ? 0 : pos + 1;
    }
    const double a = std::exp (-n / (0.5 * fs));
    activity = a * activity + (1.0 - a) * ((double) busy / n);
    meter.reductionDb.store ((float) deepest, std::memory_order_relaxed);
    meter.activity.store ((float) activity, std::memory_order_relaxed);
}

} // namespace zygote::repair
