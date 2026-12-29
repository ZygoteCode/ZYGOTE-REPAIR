#include "DSP/Modules/DeBreath.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"
#include "DSP/Modules/BreathModel.h"
#include "DSP/Modules/BreathModel01.h"
#include "DSP/Modules/BreathModel02.h"
#include "DSP/Modules/BreathModel03.h"

#include <algorithm>
#include <cmath>

namespace zygote::repair
{
// ---- the network ------------------------------------------------------------------------------------------

namespace
{
constexpr int kInputs = breathmodel::kInputs;
static_assert (kInputs == breathmodel01::kInputs && kInputs == breathmodel02::kInputs && kInputs == breathmodel03::kInputs);

/** One of the two networks of a version: with or without frames that come later. */
struct Half
{
    const int* offsets;
    int count;
    const float *frame, *frameBias, *join, *joinBias, *last, *lastBias;
};
struct Version
{
    int inner, hidden;
    Half now, ahead;
};
#define ZR_BREATH_HALF(model, tag)                                                                                                                                                                 \
    {                                                                                                                                                                                              \
        model::k##tag##Offsets, (int) std::size (model::k##tag##Offsets), model::k##tag##Frame, model::k##tag##FrameBias, model::k##tag##Join, model::k##tag##JoinBias, model::k##tag##Last,        \
            model::k##tag##LastBias                                                                                                                                                                \
    }
constexpr Version kPresent { breathmodel::kInner, breathmodel::kHidden, ZR_BREATH_HALF (breathmodel, Now), ZR_BREATH_HALF (breathmodel, Ahead) };
constexpr Version kFirst { breathmodel01::kInner, breathmodel01::kHidden, ZR_BREATH_HALF (breathmodel01, Now), ZR_BREATH_HALF (breathmodel01, Ahead) };
constexpr Version kSecond { breathmodel02::kInner, breathmodel02::kHidden, ZR_BREATH_HALF (breathmodel02, Now), ZR_BREATH_HALF (breathmodel02, Ahead) };
constexpr Version kThird { breathmodel03::kInner, breathmodel03::kHidden, ZR_BREATH_HALF (breathmodel03, Now), ZR_BREATH_HALF (breathmodel03, Ahead) };
#undef ZR_BREATH_HALF
[[nodiscard]] constexpr const Version& versionOf (int used) noexcept { return used == 1 ? kFirst : (used == 2 ? kSecond : (used == 3 ? kThird : kPresent)); }
/** What BreathNet counts on. */
[[nodiscard]] constexpr bool fits (const Version& v, int inner, int history, int ahead) noexcept
{
    return inner >= v.inner && v.ahead.offsets[v.ahead.count - 1] == ahead && history > ahead - v.ahead.offsets[0];
}

/** The same 37 values as features() in ML/zygote_ml/breath.py. */
std::array<float, (std::size_t) kInputs> describe (const VoiceFrame& v) noexcept
{
    std::array<float, (std::size_t) kInputs> x;
    std::size_t i = 0;
    x[i++] = std::clamp (v.levelDb - v.speechLevelDb, -60.0f, 20.0f) / 20.0f;
    x[i++] = std::clamp (v.snrDb, 0.0f, 60.0f) / 20.0f;
    x[i++] = v.voicing;
    x[i++] = v.sibilance;
    x[i++] = v.flatness;
    x[i++] = std::log2 (std::max (v.centroid, 50.0f) / 2000.0f);
    x[i++] = v.partials / 8.0f;
    x[i++] = std::clamp (v.onset, -20.0f, 40.0f) / 10.0f;
    x[i++] = v.active;
    for (int b = 0; b < VoiceFrame::kBands; ++b)
        x[i++] = std::clamp (v.bandDb[(std::size_t) b] - v.levelDb, -60.0f, 10.0f) / 20.0f;
    for (int b = 0; b < VoiceFrame::kBands; ++b)
        x[i++] = std::clamp (v.bandDb[(std::size_t) b] - v.bandFloorDb[(std::size_t) b], 0.0f, 50.0f) / 20.0f;
    return x;
}

template <std::size_t N>
void firstLayer (const std::array<float, (std::size_t) kInputs>& x, const Half& m, int inner, std::array<float, N>& y) noexcept
{
    for (std::size_t r = 0; r < (std::size_t) inner; ++r)
    {
        float s = m.frameBias[r];
        for (std::size_t c = 0; c < (std::size_t) kInputs; ++c)
            s += m.frame[r * (std::size_t) kInputs + c] * x[c];
        y[r] = std::tanh (s);
    }
}

template <typename History>
float lastLayers (const History& h, int newest, const Half& m, const Version& v) noexcept
{
    float z = m.lastBias[0];
    for (std::size_t u = 0; u < (std::size_t) v.hidden; ++u)
    {
        float s = m.joinBias[u];
        const float* w = m.join + u * (std::size_t) (m.count * v.inner);
        for (int o = 0; o < m.count; ++o, w += v.inner)
        {
            const auto& e = h[(std::size_t) ((newest + m.offsets[o] + 4 * (int) h.size()) % (int) h.size())];
            for (std::size_t i = 0; i < (std::size_t) v.inner; ++i)
                s += w[i] * e[i];
        }
        z += m.last[u] * std::tanh (s);
    }
    return 1.0f / (1.0f + std::exp (-z));
}
} // namespace

void BreathNet::use (int version) noexcept
{
    if (version == used)
        return;
    used = version;
    reset();
}

void BreathNet::reset() noexcept
{
    for (auto* h : { &before, &wide })
        for (auto& e : *h)
            e.fill (0.0f);
    count = 0;
}

void BreathNet::push (const VoiceFrame& v) noexcept
{
    static_assert (fits (kPresent, kInner, kHistory, kAhead) && fits (kFirst, kInner, kHistory, kAhead) && fits (kSecond, kInner, kHistory, kAhead) && fits (kThird, kInner, kHistory, kAhead), "the first layer has to remember every frame that is asked for");
    const auto& m = versionOf (used);
    const auto x = describe (v);
    const auto slot = (std::size_t) (count++ % kHistory);
    firstLayer (x, m.now, m.inner, before[slot]);
    firstLayer (x, m.ahead, m.inner, wide[slot]);
    if (count == 1)
    {
        // Nothing came before the first frame: as if it had always sounded like this.
        before.fill (before[slot]);
        wide.fill (wide[slot]);
    }
}

float BreathNet::now() const noexcept
{
    const auto& m = versionOf (used);
    return count < 12 ? 0.0f : lastLayers (before, (count - 1) % kHistory, m.now, m);
}

float BreathNet::ahead() const noexcept
{
    const auto& m = versionOf (used);
    return count < 12 ? 0.0f : lastLayers (wide, (count - 1 - kAhead) % kHistory, m.ahead, m);
}

// ---- the module -------------------------------------------------------------------------------------------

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
    above.fill (0.0f);
    decided = 0;
    start = last = opening = -1;
    levelSum = noiseSum = roomSum = sureSum = 0.0;
    net.reset();
    opinions.fill (0.0f);
    members = pitched = 0;
    confirmed = rejected = false;
    wantedDb = 0.0f;
    quietest.fill (kUnknown);
    second = inSecond = whole = silent = 0;
    sinceCut = sinceEarlier = 1 << 20;
    levels.fill (0.0);
    past.fill (-120.0f);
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
    lag = q == Quality::Live ? 0 : BreathNet::kAhead;
    latency = q == Quality::Live ? 0 : std::clamp (lookahead - freeLookahead, 0, (int) line[0].size() - 4);
    return latency;
}

/** The shared analysis takes the quietest moment of the last 1.6 seconds for the noise. Where somebody goes on talking in a room, that is
    the tail of the last word, as loud as a breath, and nothing of the breath would be lowered. The lowest of these values over eight
    seconds has seen a pause. */
double DeBreath::roomLevel (const VoiceFrame& v, double level, int version) noexcept
{
    if (++inSecond >= (int) (fs / hop))
    {
        inSecond = 0;
        second = (second + 1) % (int) quietest.size();
        quietest[(std::size_t) second] = kUnknown;
    }
    if (version >= 3)
    {
        // The frames at the beginning of a recording hold what was before it, nothing: the noise of the shared analysis was 12 dB too low for the first eight seconds, and a breath
        // that goes down to such a level leaves a hole. The quietest 43 ms, of whole frames only.
        const bool sounds = v.levelDb > (version >= 4 ? v.silenceDb() : -110.0f);
        whole = sounds ? whole + 1 : 0;
        levels[(std::size_t) (whole & 7)] = dbToPower (level);
        if (whole >= 14)
        {
            double sum = 0.0;
            for (const double l : levels)
                sum += l;
            quietest[(std::size_t) second] = std::min (quietest[(std::size_t) second], (float) (powerToDb (sum / 8.0) + ZR_TUNED (brBias, 1.0)));
        }
        const float lowest = *std::min_element (quietest.begin(), quietest.end());
        if (version >= 4)
        {
            // Where pauses were cut to silence, silence is the room: more than one of them within eight seconds, or nothing else yet.
            const int memory = (int) (8.0 * fs / hop);
            silent = sounds ? 0 : silent + 1;
            if (silent == 8) // 43 ms
                sinceEarlier = sinceCut;
            sinceCut = silent >= 8 ? 0 : std::min (sinceCut + 1, memory);
            sinceEarlier = std::min (sinceEarlier + 1, memory);
            if (sinceCut < memory && (lowest >= kUnknown || (sinceEarlier < memory && ZR_TUNED (brCut, 1.0) > 0.5)))
                return (double) v.silenceDb();
        }
        return lowest < kUnknown ? (double) lowest : std::min (v.noiseDb, (float) level);
    }
    if (v.noiseDb > -110.0f && decided > 40) // no digital silence, and not before the analysis has settled
        quietest[(std::size_t) second] = std::min (quietest[(std::size_t) second], v.noiseDb);
    return std::min (v.noiseDb, *std::min_element (quietest.begin(), quietest.end()));
}

namespace
{
/** Level from 300 Hz up, where a breath is heard, of a frame or of its noise floor. The rumble of a room may be as loud as a breath that stands 20 dB over all the rest: measured on the whole
    spectrum there was nothing to take away (people of the HCRC Map Task Corpus: 23 dB over the room, 10 of them were left). */
[[nodiscard]] double audible (const std::array<float, VoiceFrame::kBands>& bands) noexcept
{
    float s = 1.0e-12f;
    for (std::size_t b = 3; b < bands.size(); ++b)
        s += fastDbToPower (bands[b]);
    return fastPowerToDb (s);
}
} // namespace

/** End of a candidate: what is known now decides about it. */
void DeBreath::finish (std::int64_t end, std::int64_t frame, bool intoVoice, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double frameSeconds = hop / fs, duration = (double) (end - start) * frameSeconds;
    const double protect = p.unit (Param::BreathVoice);
    // A short hiss that runs into a vowel is an h, an f or an aspirated stop.
    const double sure = sureSum / std::max (1, members);
    double shortest = (0.05 + 0.13 * protect) * (1.0 - smoothstep (sure, ZR_TUNED (brSure0, 0.6), ZR_TUNED (brSure1, 0.95)));
    if (p.version() >= 3)
    {
        // Who has breathed in stops the air before the voice begins: the level goes down once more. The h or the f at the beginning of a word goes up into the vowel without a gap.
        float lowest = 200.0f, mean = 0.0f;
        for (std::int64_t f = start; f < end; ++f)
            mean += above[(std::size_t) (f & (kFrames - 1))] / (float) (end - start);
        for (std::int64_t f = std::max (start, end - 8); f < end; ++f)
            lowest = std::min (lowest, above[(std::size_t) (f & (kFrames - 1))]);
        // The analysis is sure of a voice 30 to 60 ms after it has begun. Its level is there at once.
        for (std::int64_t f = end; f <= frame; ++f)
            intoVoice = intoVoice || above[(std::size_t) (f & (kFrames - 1))] > mean + (float) ZR_TUNED (brRise, 8.0);
        shortest = lowest > mean - (float) ZR_TUNED (brGap, 4.0) ? ZR_TUNED (brRising, 0.10) + 0.20 * protect : 0.05 + 0.13 * protect;
    }
    const bool consonant = intoVoice && duration < shortest;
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
    levelSum = noiseSum = roomSum = sureSum = 0.0;
    confirmed = rejected = false;
}

/** One analysis frame of the shared voice analysis. */
void DeBreath::decide (const VoiceFrame& v, double probability, std::int64_t frame, const ModuleContext& context) noexcept
{
    const auto& p = *context.params;
    const double frameSeconds = hop / fs;
    const double sensitivity = p.unit (Param::BreathSensitivity), protect = p.unit (Param::BreathVoice);
    plan[(std::size_t) (frame & (kFrames - 1))] = 0.0f;
    const bool heard = p.version() >= 4;
    const double height = heard ? audible (v.bandDb) : (double) v.levelDb, floor = heard ? audible (v.bandFloorDb) : (double) v.noiseDb; // of this frame, and of the noise in it
    const double room = p.version() == 1 ? (double) v.noiseDb : roomLevel (v, height, p.version());
    above[(std::size_t) (frame & (kFrames - 1))] = (float) std::clamp (height - room, 0.0, 60.0);

    // Nearly as loud as the voice is an S; for a breath it is taken only when the network has no doubt. As loud as the voice it is never one.
    const double loud = v.levelDb - v.speechLevelDb, unsure = 1.0 - smoothstep (probability, ZR_TUNED (brSafe0, 0.8), ZR_TUNED (brSafe1, 0.95));
    // (Breathing out is louder than anybody thought: -11 dB in the median of 600 people's. Since version 0.4 the network knows them, and may be believed longer.)
    const double more = heard ? ZR_TUNED (brMore, 6.0) : 0.0;
    const double nearly = std::max (unsure * smoothstep (loud, ZR_TUNED (brLoud0, -13.0) + more, ZR_TUNED (brLoud1, -5.0) + more), smoothstep (loud, ZR_TUNED (brLoud2, -7.0) + more, ZR_TUNED (brLoud3, -2.0) + more));
    // Most recordings begin with a breath. Before the first word nobody knows how loud the voice will be: the network alone decides.
    const double alone = 1.0 - smoothstep (probability, ZR_TUNED (brFirst0, 0.45), ZR_TUNED (brFirst1, 0.7));
    const int version = p.version();
    const double doubt = version == 1 ? 0.0 : (version == 2 ? nearly : nearly + (1.0 - v.heard) * (alone - nearly));
    // To this module whispered words are breaths: it keeps still while somebody whispers.
    const double evidence = probability * (1.0 - doubt) * (1.0 - v.whisper) * smoothstep (v.levelDb, p.get (Param::BreathThreshold) - 3.0, p.get (Param::BreathThreshold) + 1.0);
    const double begin = std::clamp (1.0 - sensitivity, 0.04, 0.96), keep = ZR_TUNED (brKeep, 0.5) * begin;
    const bool voice = v.voicing > 0.45f && v.active > 0.5f && probability < 0.5;

    // A breath has no pitch, whatever the network says: it learnt from people who speak, and took soft notes of singers for breaths. In those the pitch holds for 200 ms and more, in
    // breaths for 20. Such a note is a voice from its first frame on.
    pitched = v.voicing > 0.6f && v.active > 0.5f ? pitched + 1 : 0;
    if (version >= 3 && pitched * frameSeconds > ZR_TUNED (brPitched, 0.05))
    {
        const std::int64_t note = frame - pitched + 1;
        if (start >= 0 && note > start)
            finish (note, frame, true, context);
        start = last = -1;
        members = 0;
        levelSum = noiseSum = roomSum = sureSum = 0.0;
        confirmed = rejected = false;
        for (std::int64_t f = std::max (note, frame - kFrames + 1); f <= frame; ++f)
            plan[(std::size_t) (f & (kFrames - 1))] = 0.0f;
        opening = std::max (opening, note);
        past[(std::size_t) (frame & 7)] = (float) height;
        return;
    }

    // Something louder than the breath begins, and it is none: the level has to be back when it does, not some time after.
    if (start >= 0 && opening < start && evidence < keep && height > levelSum / std::max (1, members) + ZR_TUNED (brOpen, 3.0) && p.version() != 1)
        opening = frame;

    // Breath swells and fades. Once the room is all that is left it is over, and what jumps up inside of it is another sound: the h, the f or the s a word begins with sounds like
    // breath as well, and is judged by itself from there on.
    const float recent = *std::max_element (past.begin(), past.end());
    past[(std::size_t) (frame & 7)] = (float) height;
    if (version >= 3 && start >= 0 && members >= 8 && evidence >= keep)
    {
        const double mean = levelSum / members;
        const bool over = height < room + ZR_TUNED (brGone, 5.0) && mean > room + ZR_TUNED (brGone, 5.0) + 6.0;
        if (over || (height > recent + ZR_TUNED (brJump, 8.0) && height > mean + ZR_TUNED (brJump, 8.0)))
        {
            finish (frame, frame, false, context);
            opening = frame;
            if (over)
                return;
        }
    }

    if (start < 0)
    {
        if (evidence < begin)
            return;
        start = last = frame;
    }
    else if (evidence >= keep)
    {
        // A dip of up to 30 ms inside a breath belongs to it.
        if (confirmed && ! rejected)
            for (std::int64_t f = last + 1; f < frame; ++f)
                plan[(std::size_t) (f & (kFrames - 1))] = wantedDb;
        last = frame;
    }
    else if (voice || (double) (frame - last) * frameSeconds > 0.03 || (version >= 3 && height > levelSum / std::max (1, members) + ZR_TUNED (brRise, 8.0)))
    {
        finish (last + 1, frame, voice, context);
        return;
    }
    ++members;
    levelSum += height;
    noiseSum += floor;
    roomSum += room;
    sureSum += evidence;

    if (evidence < keep)
        return; // perhaps its end: the frame keeps its level until the breath is heard again
    const double duration = (double) (frame - start + 1) * frameSeconds;
    if (duration > 0.001 * p.get (Param::BreathMaximum))
    {
        // Too long for a breath: noise. What is already planned stays, the rest is left alone.
        rejected = true;
        return;
    }
    if (rejected)
        return;

    // The surer the network, the more counts the level of the room itself: what may as well be the tail of a word stays above that.
    const double sure = sureSum / members, trust = smoothstep (sure, ZR_TUNED (brRoom0, 0.7), ZR_TUNED (brRoom1, 0.9));
    const double level = levelSum / members, noise = (noiseSum + trust * (roomSum - noiseSum)) / members, natural = p.unit (Param::BreathNatural);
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
    else if (version >= 3)
        // A room without a breath is not silent. Until its tone has been recorded the breath goes down to its level and no further: a hole in the room is heard as well as a
        // breath, and what was no breath after all loses less.
        r = std::clamp (level - noise + (toneReady ? ZR_TUNED (brUnder, 12.0) : ZR_TUNED (brOver, 0.0)) + ZR_TUNED (brEdge, 6.0), 0.0, 60.0);
    wantedDb = (float) r;

    // The surer the network, the sooner. Balanced waits a little longer than until 0.2, where every consonant that sounds like breath was one at once. Live cannot take anything back, and
    // what it waits for has been heard. What stays of a breath over the room, and moments of the beginnings of words lowered by 6 dB: Balanced 6.9 dB and 9 % (0.2.1: 16 and 10), Live
    // 9.8 dB and 7 % (0.2.1: 18 and 8). A loud hiss has to last longer than a consonant.
    const double sooner = version < 3 ? 0.6 : (lag == 0 ? ZR_TUNED (brFastLive, 0.8) : (version == 3 ? 0.3 : ZR_TUNED (brFast, 0.5)));
    const double minimum = 0.001 * p.get (Param::BreathMinimum) * (1.0 - sooner * smoothstep (sure, ZR_TUNED (brSure0, 0.6), ZR_TUNED (brSure1, 0.95)))
                           + protect * ZR_TUNED (brLoud, 0.03) * smoothstep (level - v.speechLevelDb, -22.0, -10.0);
    if (! confirmed && duration >= minimum && sure > 0.8 * begin)
    {
        confirmed = true;
        for (std::int64_t f = start; f <= frame; ++f)
            plan[(std::size_t) (f & (kFrames - 1))] = wantedDb;
    }
    if (confirmed)
        plan[(std::size_t) (frame & (kFrames - 1))] = wantedDb;
    else if (version < 3 || lag == 0)
    {
        // Without enough look-ahead: start gently while the evidence grows.
        const double grown = std::clamp ((duration - 0.35 * minimum) / (0.65 * minimum), 0.0, 1.0);
        plan[(std::size_t) (frame & (kFrames - 1))] = (float) (wantedDb * grown * grown);
    }
    else // a little at once: of a consonant nobody misses that much
        plan[(std::size_t) (frame & (kFrames - 1))] = std::min (wantedDb, (float) ZR_TUNED (brCap, 5.0));
}

/** Keeps the last third of a second of undisturbed room tone. */
void DeBreath::captureRoomTone (const float* const* x, int channels, const VoiceFrame& v, float leastDb) noexcept
{
    const bool room = v.snrDb < 5.0f && v.voicing < 0.3f && v.breath < 0.1f && v.levelDb > leastDb;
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
    net.use (p.version()); // sessions of earlier versions keep their sound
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
        const auto& w = context.voice->at (centre - lag * hop);
        if (p.choice (Param::BreathEngine) == 1)
            decide (w, w.breath * (1.0 - smoothstep (w.voicing, 0.15, 0.45)), centre / hop - lag, context);
        else
        {
            net.push (v);
#ifdef ZYGOTE_TUNING
            if (ZR_TUNED (brDump, 0.0) > 0.0)
            {
                tuning().dump.push_back (net.now()); // to compare with Python
                tuning().dump.push_back (net.ahead());
            }
#endif
            // Until somebody has spoken the network has little to compare with and wavers; its first opinion of a frame and the one with a look ahead waver
            // at different moments.
            const auto slot = (std::size_t) (decided & (std::int64_t) (opinions.size() - 1));
            opinions[slot] = net.now();
            const float later = lag == 0 ? net.now() : net.ahead(), sooner = opinions[(std::size_t) ((decided - lag) & (std::int64_t) (opinions.size() - 1))];
            const bool open = w.heard < 1.0f && p.version() >= 3;
            decide (w, open ? std::max (later, sooner) : later, centre / hop - lag, context);
        }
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
                captureRoomTone (source.data(), channels, v, p.version() >= 4 ? v.silenceDb() : -110.0f);
            }
        }
    }

    const double attack = std::exp (-1.0 / (std::max (0.0005, p.get (Param::BreathAttack) * 0.001 / 2.3) * fs));
    const double release = std::exp (-1.0 / (std::max (0.0005, p.get (Param::BreathRelease) * 0.001 / 2.3) * fs));
    const int before = (int) (0.001 * p.get (Param::BreathAttack) * fs), after = (int) (0.001 * p.get (Param::BreathHold) * fs);
    const bool fill = p.choice (Param::BreathMode) == 2 && toneReady;
    const double toneLevel = p.unit (Param::BreathNatural) * 0.5 + 0.5;
    const double quick = std::min (release, std::exp (-1.0 / (0.001 * ZR_TUNED (brQuick, 8.0) / 2.3 * fs)));
    const std::int64_t early = (std::int64_t) (0.001 * ZR_TUNED (brEarly, 5.0) * fs);
    // A room without a breath is not silent, and a hole in it is heard as well as a breath: at no moment the output goes below the level of the room (with its tone under it: a
    // little). What was no breath after all loses less, too.
    const bool bounded = p.version() >= 3 && p.choice (Param::BreathMode) == 2;
    const double under = fill ? ZR_TUNED (brUnder, 12.0) : ZR_TUNED (brOver, 0.0);
    double most = 60.0;
    bool opened = false;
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
            const std::int64_t known = decided - lag, b = std::min<std::int64_t> ((now + before) / hop, known - 2);
            std::int64_t a = std::clamp<std::int64_t> ((now - after) / hop, known - kFrames + 2, std::max (b, known - kFrames + 2));
            opened = opening >= 0 && now >= opening * hop - early;
            if (opened)
                a = std::max (a, opening); // nothing from before it is held any longer
            for (std::int64_t f = std::max<std::int64_t> (0, a); f <= b; ++f)
                goal = std::max (goal, (double) plan[(std::size_t) (f & (kFrames - 1))]);
            if (bounded)
            {
                const double at = std::clamp ((double) now / hop, 0.0, (double) std::max<std::int64_t> (0, known - 2)); // the newest frame that has been judged
                const auto f = (std::int64_t) at;
                const auto of = [this] (std::int64_t k) { return (double) above[(std::size_t) (k & (kFrames - 1))]; };
                most = of (f) + (at - (double) f) * (of (std::min (f + 1, std::max<std::int64_t> (0, known - 2))) - of (f)) + under;
            }
        }
        reduction = goal + (goal > reduction ? attack : (opened ? quick : release)) * (reduction - goal);
        if (goal == 0.0 && reduction < 0.01)
            reduction = 0.0;
        int at = pos - latency;
        at = at < 0 ? at + size : at;
        if (reduction > 0.0)
        {
            ++busy;
            deepest = std::max (deepest, reduction);
            const float g = fastDbToGain ((float) -std::clamp (reduction, 0.0, std::max (0.0, most)));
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
