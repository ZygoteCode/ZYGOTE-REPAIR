#include "DSP/Assistant/RepairAssistant.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/MathUtils.h"
#include "DSP/Engine/RepairEngine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace zygote::repair
{
namespace
{
constexpr int kBlock = 256;
using Audio = std::vector<std::vector<float>>;
using Alive = std::function<bool()>; // false: give up, somebody closes the window

/** The order of the examination: that of the chain, but crackle before clicks, and the room before the noise: the end of its
    tail lies in the noise and would go with it. */
constexpr ModuleId kRound[] = { ModuleId::DeClip, ModuleId::DeCrackle, ModuleId::DeClick, ModuleId::DeHum, ModuleId::DeWind, ModuleId::DePlosive, ModuleId::DeBleed,
                                ModuleId::DeReverb, ModuleId::DeNoise, ModuleId::MouthDeClick, ModuleId::DeBreath, ModuleId::DeEss };

/** Modules that listen for a mouth, or tell a defect from a voice by the way a voice moves. In music they find drums and strings. */
constexpr bool needsVoice (ModuleId m) noexcept
{
    return m == ModuleId::DeWind || m == ModuleId::DePlosive || m == ModuleId::DeReverb || m == ModuleId::MouthDeClick || m == ModuleId::DeBreath || m == ModuleId::DeEss;
}

DefectType defectOf (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::DeClip: return DefectType::Clip;
        case ModuleId::DeClick: return DefectType::Click;
        case ModuleId::DeCrackle: return DefectType::Crackle;
        case ModuleId::DeHum: return DefectType::Hum;
        case ModuleId::DePlosive: return DefectType::Plosive;
        case ModuleId::DeWind: return DefectType::Wind;
        case ModuleId::DeBleed: return DefectType::Bleed;
        case ModuleId::DeNoise: return DefectType::Noise;
        case ModuleId::DeReverb: return DefectType::Reverb;
        case ModuleId::MouthDeClick: return DefectType::Mouth;
        case ModuleId::DeBreath: return DefectType::Breath;
        default: break;
    }
    return DefectType::Sibilance;
}

/** Settings a module measures with: its own detector at the usual sensitivity. asked: De-Clip with its network. */
ParamSet probe (ModuleId m, const ParamSet& base, bool asked = false) noexcept
{
    ParamSet p;
    p.set (Param::Quality, (double) Quality::Balanced);
    p.set (Param::Content, base[Param::Content]);
    p.set (commonParam (m, Common::On), 1.0);
    // The severities were graded with the signal processing at these settings; a network takes away more of everything.
    p.set (Param::NoiseMode, 1.0);
    p.set (Param::NoiseReduction, 24.0);
    p.set (Param::ReverbEngine, 0.0);
    p.set (Param::ClipMethod, asked ? 4.0 : 1.0);
    p.set (Param::MouthEngine, base.version() >= 4 ? 2.0 : 0.0); // since 0.4 it finds whole smacks of real people, and leaves a voice alone that has none
    p.set (Param::WindEngine, 0.0);
    p.set (Param::WindReduction, 20.0);
    p.set (Param::PlosiveEngine, 0.0);
    p.set (Param::BleedModel, 0.0);
    p.set (Param::BleedLeakage, 18.0);
    return p;
}

float middle (std::vector<float> v, double q = 0.5)
{
    if (v.empty())
        return 0.0f;
    const auto k = (std::size_t) std::clamp (q * (double) (v.size() - 1), 0.0, (double) (v.size() - 1));
    std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
    return v[k];
}

std::string text (const char* format, ...)
{
    char buffer[256];
    va_list args;
    va_start (args, format);
    std::vsnprintf (buffer, sizeof (buffer), format, args);
    va_end (args);
    return buffer;
}

/** Runs the engine over the audio with these settings; the output lines up with the input. visit sees every block. */
template <typename Visit>
bool render (RepairEngine& engine, const ParamSet& p, const Audio& in, const float* const* side, Audio& out, const Alive& alive, Visit&& visit)
{
    const int channels = (int) in.size(), n = (int) in[0].size();
    engine.setParameters (p);
    engine.applyNow();
    engine.reset();
    const int latency = engine.latency();
    out.assign ((std::size_t) channels, std::vector<float> ((std::size_t) n));
    std::array<std::array<float, kBlock>, 2> io {}, sc {};
    for (int at = 0; at < n + latency; at += kBlock)
    {
        if (at % (32 * kBlock) == 0 && ! alive())
            return false;
        float* x[2] { io[0].data(), channels > 1 ? io[1].data() : nullptr };
        const float* s[2] { sc[0].data(), sc[1].data() };
        for (int i = 0; i < kBlock; ++i)
            for (int c = 0; c < 2; ++c)
            {
                if (c < channels)
                    x[c][i] = at + i < n ? in[(std::size_t) c][(std::size_t) (at + i)] : 0.0f;
                sc[(std::size_t) c][(std::size_t) i] = side != nullptr && at + i < n ? side[c][at + i] : 0.0f;
            }
        engine.process (x, channels, side != nullptr ? s : nullptr, kBlock);
        for (int i = std::max (0, latency - at); i < kBlock; ++i)
            if (at + i - latency < n)
                for (int c = 0; c < channels; ++c)
                    out[(std::size_t) c][(std::size_t) (at + i - latency)] = x[c][i];
        visit (at);
    }
    return true;
}

/** Do the two sides carry two recordings? One source in two microphones rises and falls on both sides, however far apart they
    stand; two people do not. Compared are the levels of 20 ms, in dB, where either side sounds. */
bool sidesDiffer (const Audio& x, double fs)
{
    if (x.size() < 2)
        return false;
    const int step = std::max (1, (int) (0.02 * fs)), count = (int) x[0].size() / step;
    std::array<std::vector<double>, 2> level;
    std::array<double, 2> top { -200.0, -200.0 };
    for (std::size_t c = 0; c < 2; ++c)
        for (int k = 0; k < count; ++k)
        {
            double power = 1.0e-12;
            for (int i = k * step; i < (k + 1) * step; ++i)
                power += (double) x[c][(std::size_t) i] * x[c][(std::size_t) i];
            level[c].push_back (powerToDb (power / step));
            top[c] = std::max (top[c], level[c].back());
        }
    if (std::abs (top[0] - top[1]) > 25.0) // one side is empty, or carries the leftovers of the other
        return false;
    double n = 0.0, a = 0.0, b = 0.0, aa = 0.0, bb = 0.0, ab = 0.0;
    for (int k = 0; k < count; ++k)
    {
        const double u = std::max (level[0][(std::size_t) k] - top[0], -45.0), v = std::max (level[1][(std::size_t) k] - top[1], -45.0);
        if (std::max (u, v) < -30.0)
            continue;
        n += 1.0;
        a += u;
        b += v;
        aa += u * u;
        bb += v * v;
        ab += u * v;
    }
    if (n < 50.0)
        return false;
    const double spread = std::sqrt (std::max (0.0, aa / n - a * a / (n * n)) * std::max (0.0, bb / n - b * b / (n * n)));
    return spread > 9.0 && (ab / n - a * b / (n * n)) / spread < 0.3; // both sides move by 3 dB and more, and not together
}

/** Does anybody speak or sing? The noise network was trained to hear voices of every kind, and drums and cymbals leave it cold. In
    strong noise it can miss a voice: then nothing is concluded. (A guitar passes for a voice: see VoiceSummary::still.) */
bool nobodyThere (RepairEngine& engine, const Audio& in, double fs, bool& nobody, const Alive& alive)
{
    nobody = false;
    if (! engine.hasNetwork (ModuleId::DeNoise))
        return true;
    ParamSet p;
    p.set (Param::Quality, (double) Quality::Balanced);
    p.set (Param::NoiseOn, 1.0);
    p.set (Param::NoiseMode, 4.0);
    Audio out;
    std::vector<float> levels, floors, presence, heard;
    const bool complete = render (engine, p, in, nullptr, out, alive, [&] (int at) {
        const std::int64_t t = at + kBlock - engine.latency();
        if (t < (std::int64_t) (0.5 * fs))
            return;
        const auto& v = engine.voice().at (t);
        levels.push_back (v.active > 0.5f ? v.levelDb : -200.0f);
        floors.push_back (v.noiseDb);
        presence.push_back (engine.voicePresence (ModuleId::DeNoise));
    });
    if (! complete)
        return false;
    const float loud = middle (levels, 0.95);
    for (std::size_t k = 0; k < levels.size(); ++k)
        if (levels[k] > std::max (loud - 25.0f, -100.0f))
            heard.push_back (presence[k]);
    nobody = heard.size() > 40 && loud - middle (floors) > 20.0f && middle (heard, 0.95) < 0.1f;
    return true;
}

struct Examination
{
    DefectReading reading;
    VoiceSummary voice;
    Audio repaired; // by the settings of the probe
};

/** Level that one of 2000 samples exceeds, dB, of those that sound at all. */
float peaksOf (const Audio& x, int from)
{
    std::vector<float> loud;
    loud.reserve (x[0].size());
    for (std::size_t t = (std::size_t) from; t < x[0].size(); ++t)
        loud.push_back (std::abs (x[0][t]));
    if (loud.empty())
        return -120.0f;
    const float floor = 0.001f * *std::max_element (loud.begin(), loud.end()) + 1.0e-6f;
    std::erase_if (loud, [floor] (float v) { return v < floor; });
    return loud.empty() ? -120.0f : (float) gainToDb (middle (loud, 0.9995));
}

/** One module on one recording. asked: see probe(). */
bool examine (RepairEngine& engine, ModuleId m, const Audio& in, const float* const* side, double fs, const ParamSet& base, bool music, Examination& e, const Alive& alive, bool asked = false)
{
    const int channels = (int) in.size(), n = (int) in[0].size(), skip = std::min (n / 4, (int) (1.0 * fs)); // the trackers settle
    const auto i = (std::size_t) m;
    const auto type = defectOf (m);
    std::vector<DefectEvent> events;
    std::vector<float> values, reductions;
    std::uint64_t read = 0;
    const bool complete = render (engine, probe (m, base, asked), in, side, e.repaired, alive, [&] (int at) {
        const auto& t = engine.telemetry();
        if (at >= skip)
        {
            values.push_back (t.value[i]);
            reductions.push_back (t.reductionDb[i]);
        }
        const auto total = engine.events().total();
        for (read = std::max (read, total > (std::uint64_t) EventLog::kCapacity ? total - (std::uint64_t) EventLog::kCapacity : 0); read < total; ++read)
            if (const auto& d = engine.events().at (read); d.type == type && d.start >= skip && d.start < n)
                events.push_back (d);
    });
    if (! complete)
        return false;
    // What happens in both channels at the same time has happened once. The limits in decide() were found with one channel.
    if (channels == 2 && ! events.empty())
    {
        std::stable_sort (events.begin(), events.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
        std::size_t kept = 0;
        for (const auto d : events)
        {
            bool known = false;
            for (std::size_t j = kept; j > 0 && kept - j < 4 && ! known; --j)
                if (auto& o = events[j - 1]; (o.channel & d.channel) == 0 && d.start < o.start + o.length)
                {
                    o.length = (int) (std::max (o.start + o.length, d.start + d.length) - o.start);
                    o.severity = std::max (o.severity, d.severity);
                    o.channel = (std::uint8_t) (o.channel | d.channel);
                    known = true;
                }
            if (! known)
                events[kept++] = d;
        }
        events.resize (kept);
    }

    // The voice: level of the frames with a pitch, and of the pauses. The analysis hears the input of the engine.
    double speech = 0.0, silence = 0.0, anything = 0.0;
    int spoken = 0, quiet = 0, lively = 0, all = 0;
    std::vector<float> pitches, floors;
    const auto& v = engine.voice();
    int pairs = 0, still = 0;
    for (std::int64_t t = std::max<std::int64_t> (skip, n - (std::int64_t) (20.0 * fs)); t < n; t += v.hopSize(), ++all)
    {
        const auto& f = v.at (t);
        floors.push_back (f.noiseDb);
        if (f.active > 0.5f)
        {
            anything += dbToPower (f.levelDb);
            ++lively;
        }
        if (f.active > 0.5f && f.voicing > 0.5f)
        {
            speech += dbToPower (f.levelDb);
            pitches.push_back (f.f0);
            ++spoken;
            // A voice glides all the time, the string of an instrument does not: compared over 21 ms.
            const auto& before = v.at (t - (std::int64_t) (0.0213 * fs));
            if (before.voicing > 0.5f && before.active > 0.5f && before.f0 > 0.0f && f.f0 > 0.0f)
            {
                ++pairs;
                still += std::abs (12.0f * std::log2 (f.f0 / before.f0)) < 0.08f ? 1 : 0;
            }
        }
        else if (f.active < 0.3f)
        {
            silence += dbToPower (f.levelDb);
            ++quiet;
        }
    }
    // Somebody who whispers has no pitch: everything above the floor is the voice.
    e.voice.music = music;
    e.voice.whispered = ! music && lively > all / 10 && spoken < lively / 25;
    double level = e.voice.whispered ? anything / lively : (spoken > 0 ? speech / spoken : 1.0e-6);
    if (music)
    {
        level = 1.0e-12;
        for (const auto& x : in)
            for (int t = skip; t < n; ++t)
                level += (double) x[(std::size_t) t] * x[(std::size_t) t] / ((double) (n - skip) * channels);
    }
    e.voice.voiceDb = (float) powerToDb (level + 1.0e-12);
    e.voice.noiseDb = quiet > 8 ? (float) powerToDb (silence / quiet + 1.0e-12) : middle (floors);
    e.voice.spoken = (float) (e.voice.whispered ? lively : spoken) / (float) std::max (1, all);
    e.voice.pitch = middle (pitches);
    e.voice.still = pairs > 60 ? (float) still / (float) pairs : 0.0f;

    auto& r = e.reading;
    r = {};
    r.measured = true;
    r.heard = m == ModuleId::MouthDeClick && base.version() >= 4;
    double removed = 0.0;
    for (int c = 0; c < channels; ++c)
        for (int t = skip; t < n; ++t)
        {
            const double d = (double) in[(std::size_t) c][(std::size_t) t] - e.repaired[(std::size_t) c][(std::size_t) t];
            removed += d * d;
        }
    r.removedDb = (float) powerToDb (removed / (level * (n - skip) * channels) + 1.0e-12);
    if (m == ModuleId::DeWind)
    {
        const int step = (int) (0.02 * fs);
        std::vector<float> gusts;
        for (int t = skip; t + step <= n; t += step)
        {
            double power = 1.0e-12;
            for (int c = 0; c < channels; ++c)
                for (int j = t; j < t + step; ++j)
                {
                    const double d = (double) in[(std::size_t) c][(std::size_t) j] - e.repaired[(std::size_t) c][(std::size_t) j];
                    power += d * d / (step * channels);
                }
            gusts.push_back ((float) powerToDb (power));
        }
        r.crest = middle (gusts, 0.97) - middle (gusts);
    }
    double covered = 0.0;
    std::vector<float> strengths, levels;
    for (const auto& d : events)
    {
        covered += d.length;
        strengths.push_back (d.severity);
        r.strong += d.severity >= 0.7f ? 1.0f : 0.0f;
        double power = 0.0;
        const int from = (int) d.start, to = std::min (n, from + std::max (1, d.length));
        for (int t = from; t < to; ++t)
            power += (double) in[0][(std::size_t) t] * in[0][(std::size_t) t];
        levels.push_back ((float) powerToDb (power / (std::max (1, to - from) * level) + 1.0e-12));
    }
    const float minutes = (float) ((n - skip) / fs / 60.0);
    r.busy = (float) std::min (1.0, covered / std::max (1, n - skip));
    r.perMinute = (float) events.size() / minutes;
    r.strong /= minutes;
    r.eventDb = levels.empty() ? -120.0f : middle (levels, 0.6);
    std::sort (strengths.begin(), strengths.end(), std::greater<>());
    const std::size_t half = (strengths.size() + 1) / 2;
    for (std::size_t k = 0; k < half; ++k)
        r.strength += strengths[k] / (float) half;
    if (m == ModuleId::DeClip)
    {
        std::vector<float> loud;
        loud.reserve ((std::size_t) (n - skip));
        for (int t = skip; t < n; ++t)
            loud.push_back (std::abs (in[0][(std::size_t) t]));
        const float floor = 0.001f * *std::max_element (loud.begin(), loud.end()) + 1.0e-6f;
        std::erase_if (loud, [floor] (float v) { return v < floor; });
        if (loud.size() > (std::size_t) (0.5 * fs) && ! music) // drums and strings have peaks of any shape
            r.spread = (float) (gainToDb (middle (loud, 0.9995)) - gainToDb (middle (loud, 0.98)));
    }
    if (m == ModuleId::DeNoise && music) // no pauses to measure: what the module takes for noise
        e.voice.noiseDb = e.voice.voiceDb + r.removedDb;
    if (m == ModuleId::DeNoise)
        r.value = e.voice.voiceDb - e.voice.noiseDb;
    else if (m == ModuleId::DeEss)
        r.value = middle (reductions, 0.97);
    else if (m == ModuleId::DeClip)
    {
        std::erase_if (values, [] (float v) { return v < -100.0f; }); // moments without a known level
        r.value = values.empty() ? -120.0f : middle (values);
        // Nothing passes a level where a converter cut; after a filter something always does.
        int over = 0;
        for (const auto& x : in)
            for (int t = skip; t < n; ++t)
                over += std::abs (x[(std::size_t) t]) > 1.02f * fastDbToGain (r.value) ? 1 : 0;
        r.blurred = r.value > -100.0f && over > 8;
        r.raised = asked ? peaksOf (e.repaired, skip) - peaksOf (in, skip) : 0.0f;
    }
    else if (! values.empty())
        r.value = middle (std::vector<float> (values.begin() + (std::ptrdiff_t) (values.size() / 2), values.end()));
    r.severity = RepairAssistant::severityOf (m, r);
    if (music && m == ModuleId::DeHum && std::abs (r.value - 50.0f) > 0.4f && std::abs (r.value - 60.0f) > 0.4f)
        r.severity = 0.0f; // chords have a common fundamental too, and a mains frequency only by chance
    if (e.voice.whispered && (m == ModuleId::DeBreath || m == ModuleId::DeEss))
        r.severity = 0.0f; // a whisper consists of what these two lower
    return true;
}

/** Without a flat top nothing was cut off, as far as the samples can tell. But a high-pass, another rate or an encoder behind the damage takes the flat tops away, and a preamplifier that
    bends never had any. The network of De-Clip has learned from such recordings since 0.3, and leaves a good one as it is: what it would change says how bad it is. */
bool listenForDamage (RepairEngine& engine, const Audio& in, double fs, const ParamSet& base, bool music, Examination& e, const Alive& alive)
{
    if (music || e.reading.busy >= 0.002f || ! engine.hasNetwork (ModuleId::DeClip))
        return true;
    Examination n;
    if (! examine (engine, ModuleId::DeClip, in, nullptr, fs, base, music, n, alive, true))
        return false;
    n.reading.heard = true;
    n.reading.spread = e.reading.spread;
    n.reading.severity = RepairAssistant::severityOf (ModuleId::DeClip, n.reading);
    // A soft curve that the spread of the loudest samples gives away can be undone without latency: the network has to hear at least as much.
    if (n.reading.severity >= 0.1f && n.reading.severity >= e.reading.severity)
        e.reading = n.reading;
    return true;
}

/** Settings and words for one reading. network: the module has one, so network and signal processing can work together. generation: of that network (NetworkModel::generation);
    since the second one they let a good recording pass as it is, so they may be asked earlier and for more. What those of the third take is gone: asked for less than everything they
    would leave the defect as a veil under the voice. */
Suggestion decide (ModuleId m, const DefectReading& r, bool network, int generation, bool music)
{
    const bool today = network && generation >= 2, all = network && generation >= 3;
    const char* const whom = music ? "music" : "voice";
    Suggestion s;
    s.module = m;
    s.shown = r.severity >= 0.1f;
    // A defect of the recording is repaired as soon as it is there. Noise, room, breaths, mouth and S belong to a natural
    // recording as well: they are offered when they are light, and taken only from there on.
    const bool natural = m == ModuleId::DeNoise || m == ModuleId::DeReverb || m == ModuleId::MouthDeClick || m == ModuleId::DeBreath || m == ModuleId::DeEss;
    s.use = r.severity >= (natural && ! (today && m == ModuleId::DeNoise) ? 0.4f : 0.2f);
    const bool clear = r.severity >= 0.5f, strong = r.severity >= 0.83f;
    const auto set = [&s] (Param p, double v) { s.settings.emplace_back (p, (float) v); };
    const int count = (int) std::lround (r.perMinute);
    switch (m)
    {
        case ModuleId::DeClip:
            if (r.heard)
            {
                s.found = text ("Overdriven: the damage lies %.0f dB below the voice, and no peak is flat any more", std::max (0.0f, -r.removedDb));
                set (Param::ClipShape, 0);
                set (Param::ClipMethod, 4);
                set (Param::ClipAuto, 1);
                s.reason = "A network that has learned from overdriven voices hears it, and gives every sample back what is missing. Adds 45 ms of latency, 13 in Live.";
                break;
            }
            if (r.busy < 0.002f)
            {
                s.found = text ("Rounded peaks: the loudest samples lie within %.1f dB", r.spread);
                set (Param::ClipShape, 1);
                s.reason = "In a voice they spread over 5 to 8 dB. The curve of the saturation is undone, without latency.";
                break;
            }
            s.found = text ("Clipped at %.1f dB, %.0f %% of the time", r.value, 100.0 * r.busy);
            set (Param::ClipMethod, network ? 4 : (clear ? 3 : 1));
            // (A network since 0.3 repairs every sample of such a recording by itself, but only as long as nobody sets a level by hand.)
            if (r.blurred && r.value > -23.5f && generation < 3)
            {
                // By itself the module needs some peaks to find such a level: this way the first word is repaired as well.
                set (Param::ClipAuto, 0);
                set (Param::ClipThreshold, r.value);
            }
            s.reason = network ? "The missing peaks are rebuilt from the samples around them, and a network that knows voices corrects them. Adds 45 ms of latency" + std::string (generation >= 3 ? ", 13 in Live." : ".")
                               : (clear ? "Hybrid: two reconstructions of the missing peaks check each other. Adds a tenth of a second of latency." : "Rebuilds the missing peaks from the samples around them.");
            break;
        case ModuleId::DeCrackle:
            s.found = text ("%d ticks per minute", count);
            set (Param::CrackleDensity, strong ? 65 : 50);
            s.reason = "Takes the ticks off the samples and leaves the rest alone.";
            break;
        case ModuleId::DeClick:
            s.found = text ("%d clicks per minute, %d of them loud", count, (int) std::lround (r.strong));
            set (Param::ClickSensitivity, strong ? 45 : 40);
            s.reason = "Repairs single clicks; the release of a P, T or K is left alone.";
            break;
        case ModuleId::DeHum:
        {
            s.found = text ("Hum at %.1f Hz, %.0f dB below the %s", r.value, -r.removedDb, whom);
            const bool fifty = std::abs (r.value - 50.0f) < 0.7f, sixty = std::abs (r.value - 60.0f) < 0.7f;
            set (Param::HumMode, fifty ? 1 : (sixty ? 2 : 0));
            s.reason = "Narrow filters follow the hum and its harmonics.";
            break;
        }
        case ModuleId::DeWind:
            s.found = text ("%s %.0f dB below the voice", r.strength > 0.45f ? "Wind" : "Low rumble", -r.removedDb);
            // The signal processing takes a part of the voice with the wind; the network can go down further.
            set (Param::WindReduction, all ? 40 : (today ? (strong ? 40 : (clear ? 36 : 30)) : (network ? (strong ? 34 : (clear ? 30 : 24)) : (strong ? 28 : (clear ? 20 : 14)))));
            set (Param::WindEngine, network ? 1 : 0);
            s.reason = all ? "A network that knows voices keeps them and takes the moving air away." : (network ? "A network that knows voices keeps them and lowers the moving air." : "Lowers moving air by the shape of its spectrum; the harmonics of the voice stay.");
            break;
        case ModuleId::DePlosive:
            s.found = text ("%d air blasts per minute", count);
            set (Param::PlosiveSensitivity, 50);
            set (Param::PlosiveEngine, network ? 2 : 0);
            s.reason = network ? "A network that knows voices takes the blasts out, also under them." : "Works out each blast at every frequency and takes it out, also under the voice.";
            break;
        case ModuleId::DeBleed:
            s.found = text ("The side-chain signal is %.0f dB below the %s", -r.removedDb, whom);
            set (Param::BleedModel, network ? 4 : 0);
            if (! network) // since version 0.4 no gain stands between the filter and the network
                set (Param::BleedStrength, strong ? 75 : 60);
            s.reason = "Follows the path from the side-chain into this microphone and subtracts it.";
            break;
        case ModuleId::DeNoise:
        {
            // Down to where nobody hears it. Noise 45 dB below the voice: the networks of today gain a decibel and 0.3 PESQ, that of 0.1 lost five.
            const float reduction = today ? std::clamp (66.0f - r.value, 12.0f, 40.0f) : std::clamp (52.0f - r.value, 6.0f, music ? 14.0f : (strong ? 24.0f : 18.0f));
            s.found = text ("Noise %.0f dB below the %s", r.value, whom);
            if (all)
            {
                set (Param::NoiseReduction, 48);
                set (Param::NoiseMode, 4);
                s.reason = "A network that knows voices takes it away, under the voice and in the pauses. Turn Reduction down to keep some of the place.";
                break;
            }
            set (Param::NoiseReduction, std::round (reduction));
            set (Param::NoiseMode, network ? 4 : 1);
            s.reason = text ("%.0f dB of reduction bring it to %.0f dB below the %s.", std::round (reduction), r.value + std::round (reduction), whom);
            s.reason += network ? " By a network that knows voices." : "";
            break;
        }
        case ModuleId::DeReverb:
            s.found = text ("The room rings for %.2f s", r.value);
            set (Param::ReverbAmount, strong ? 75 : (clear ? 62 : 48));
            // Of a room something has to stay: with 30 dB listeners' votes were higher than with everything (48 recordings, all qualities), and less of the voice went with it.
            set (Param::ReverbTail, all ? 30 : (today ? (strong ? 36 : (clear ? 30 : 24)) : (strong ? 24 : (clear ? 18 : 12))));
            set (Param::ReverbEngine, network ? 2 : 0);
            s.reason = "Predicts the tail from the past of the voice and lowers it.";
            break;
        case ModuleId::MouthDeClick:
            s.found = text (r.heard ? "%d smacks and clicks of the mouth per minute" : "%d mouth clicks per minute", count);
            set (Param::MouthSensitivity, strong ? 60 : 50);
            set (Param::MouthEngine, today ? 2 : 0);
            s.reason = r.heard ? "Found by two small networks, which leave the consonants. A click is rebuilt from the voice around it, a whole smack goes down to the level of the room."
                               : (today ? "Found by a small network, which leaves the consonants; the samples are rebuilt from the voice around them." : "A small network tells tongue and lip clicks from consonants.");
            break;
        case ModuleId::DeBreath:
        {
            const int reduction = (int) std::lround (std::clamp (r.eventDb + 40.0f, 6.0f, 18.0f));
            s.found = text ("%d breaths per minute, %.0f dB below the voice", count, -r.eventDb);
            if (all)
            {
                set (Param::BreathMode, 2);
                s.reason = "Taken out down to the tone of the room, which stays in their place; the first consonant of a word is left alone. Natural only lowers them.";
                break;
            }
            set (Param::BreathMode, 0);
            set (Param::BreathReduction, reduction);
            s.reason = text ("%d dB lower: still there, no longer in front.", reduction);
            break;
        }
        case ModuleId::DeEss:
            s.found = text ("S sounds up to %.0f dB too strong", r.value);
            set (Param::EssMode, 0);
            s.reason = "Brings every S to the same level; the vowels are not touched.";
            break;
        default: break;
    }
    if (network && m == ModuleId::DeReverb)
        s.reason += " Network and signal processing together.";
    if (! s.shown)
        s.settings.clear();
    return s;
}
} // namespace

float RepairAssistant::severityOf (ModuleId m, const DefectReading& r) noexcept
{
    // Four points: nothing, light, clear, strong. From readings of clean voices and of graded defects
    // (Analysis/Python/assistant.py); between them the severity is a straight line.
    const auto grade = [] (float x, float none, float light, float clear, float strong) {
        const float p[] = { none, light, clear, strong };
        if (x <= none)
            return 0.0f;
        for (int k = 0; k < 3; ++k)
            if (x < p[k + 1])
                return ((float) k + (x - p[k]) / (p[k + 1] - p[k])) / 3.0f;
        return 1.0f;
    };
    switch (m)
    {
        case ModuleId::DeClip:
            // Good voices are changed by -41 dB at most, those in rooms by -48, damaged ones by -25 and more; and what was cut off comes back higher.
            if (r.heard)
                return std::min (grade (r.removedDb, -36.0f, -28.0f, -18.0f, -8.0f), grade (r.raised, 0.2f, 0.5f, 1.5f, 3.0f));
            return r.busy >= 0.002f ? grade (r.busy, 0.002f, 0.03f, 0.12f, 0.22f) : grade (-r.spread, -3.9f, -3.2f, -2.2f, -1.2f);
        case ModuleId::DeCrackle: return grade (r.perMinute, 680.0f, 860.0f, 1600.0f, 2300.0f);
        // Many that stand out, and audible ones: a dry voice has sharp edges of its own.
        case ModuleId::DeClick: return std::min (grade (r.strong, 12.0f, 30.0f, 70.0f, 180.0f), grade (r.removedDb, -52.0f, -47.0f, -42.0f, -33.0f));
        case ModuleId::DeHum: return r.value > 0.0f ? grade (r.removedDb, -60.0f, -45.0f, -32.0f, -20.0f) : 0.0f;
        case ModuleId::DeWind: return grade (r.removedDb, -27.0f, -20.0f, -12.0f, -4.0f);
        case ModuleId::DePlosive: return grade (r.perMinute * r.strength, 2.0f, 4.0f, 9.0f, 22.0f);
        case ModuleId::DeBleed: return grade (r.removedDb, -45.0f, -30.0f, -16.0f, -8.0f);
        case ModuleId::DeNoise: return grade (-r.value, -50.0f, -40.0f, -28.0f, -16.0f);
        // How long the room rings, and how much of the sound is tail.
        case ModuleId::DeReverb: return grade (std::log2 (std::max (r.value, 0.05f) / 0.32f) + (r.removedDb + 19.0f) / 6.0f, 0.5f, 0.8f, 1.3f, 2.3f);
        // Everybody has some: times their strength, people who talk to each other make 20 a minute (nine of ten stay below 40), readers at home 45; where they disturb it is more than 100. The old
        // detector took the edges of the voice for clicks as well.
        case ModuleId::MouthDeClick: return r.heard ? grade (r.perMinute * r.strength, 45.0f, 72.0f, 112.0f, 180.0f) : grade (r.perMinute * r.strength, 130.0f, 170.0f, 270.0f, 400.0f);
        case ModuleId::DeBreath: return r.perMinute > 3.0f && r.strength > 0.5f ? grade (r.eventDb, -38.0f, -30.0f, -22.0f, -14.0f) : 0.0f;
        case ModuleId::DeEss: return grade (r.value, 5.0f, 6.5f, 8.5f, 11.0f);
        default: break;
    }
    return 0.0f;
}

ParamSet RepairAssistant::applied (const ParamSet& base, const std::vector<Suggestion>& suggestions)
{
    ParamSet p = base;
    for (int m = 0; m < kNumModules; ++m)
        p.set (commonParam ((ModuleId) m, Common::On), 0.0);
    for (const auto& s : suggestions)
        if (s.use)
        {
            p.set (commonParam (s.module, Common::On), 1.0);
            for (const auto& [param, value] : s.settings)
                p.set (param, value);
        }
    return p;
}

AssistantReport RepairAssistant::run (const float* const* x, int channels, int n, double fs, const float* const* side, const ParamSet& base, const KeepGoing& keepGoing) const
{
    AssistantReport report;
    report.seconds = n / fs;
    if (n < (int) (2.0 * fs) || channels < 1)
        return report;
    std::atomic<bool> stop { false };
    std::atomic<int> steps { 0 };
    const Alive alive = [&] {
        if (! stop && keepGoing && ! keepGoing (std::min (1.0f, (float) steps / 32.0f)))
            stop = true;
        return ! stop;
    };

    // 1. One kind of defect after the other, each on the recording as the earlier repairs leave it.
    Audio now;
    for (int c = 0; c < std::min (channels, 2); ++c)
        now.emplace_back (x[c], x[c] + n);
    const Audio original = now;
    const bool separate = sidesDiffer (original, fs);
    ParamSet settings = base; // with the content that was heard
    bool music = false;
    const auto equip = [this, fs] (RepairEngine& engine) {
        engine.prepare (fs, kBlock);
        for (int m = 0; m < kNumModules; ++m)
            engine.setNetworks ((ModuleId) m, networks[(std::size_t) m]);
    };
    {
        RepairEngine engine;
        equip (engine);
        bool nobody = false;
        if (! nobodyThere (engine, now, fs, nobody, alive))
            return report;
        if (nobody)
            settings.set (Param::Content, 1.0);
        music = settings.choice (Param::Content) == 1;
        std::vector<ModuleId> round (std::begin (kRound), std::end (kRound));
        bool bursts = false;
        for (std::size_t k = 0; k < round.size(); ++k)
        {
            Examination e;
            const auto m = round[k];
            const auto i = (std::size_t) m;
            if ((m != ModuleId::DeBleed || side != nullptr) && ! (music && needsVoice (m)))
            {
                if (! examine (engine, m, now, side, fs, settings, music, e, alive))
                    return report;
                const auto* const net = networks[i][settings.choice (Param::Content) == 0 ? 1 : kForMusic].get();
                const bool within = (m == ModuleId::MouthDeClick || m == ModuleId::DeBreath) && settings.version() >= 3; // their networks are a part of the module
                const int generation = within ? 3 : (net == nullptr ? 0 : net->generation);
                if (m == ModuleId::DeClip && generation >= 3 && ! listenForDamage (engine, now, fs, settings, music, e, alive))
                    return report;
                if (m == kRound[0])
                {
                    report.voice = e.voice;
                    report.voice.separate = separate;
                }
                if (music && m == ModuleId::DeNoise)
                    report.voice.noiseDb = e.voice.noiseDb;
                report.before[i] = e.reading;
                auto s = decide (m, e.reading, within || net != nullptr, generation, music);
                // Gusts of wind stand up to 16 dB above its median, the blast of a P 23 dB and more above whatever rumbles under it.
                // Then the blasts are looked for first, before anything has been taken away, and the wind once more in what is left.
                if (m == ModuleId::DeWind && s.use && e.reading.crest > 18.0f && ! bursts)
                {
                    bursts = true;
                    std::swap (round[k], round[k + 1]);
                    --k;
                    continue;
                }
                if (music && ! s.settings.empty())
                    s.settings.emplace_back (Param::Content, 1.0f);
                if (separate && ! s.settings.empty())
                    s.settings.emplace_back (commonParam (m, Common::Channels), (float) ChannelMode::DualMono);
                if (s.use)
                {
                    ParamSet p = probe (m, settings), q = p;
                    for (const auto& [param, value] : s.settings)
                        q.set (param, value);
                    // The present network for wind takes steady noise out as well: after it nobody would find the noise, and De-Noise, which is better at it, would never be proposed.
                    // So the rest is measured on what the network before it leaves, which keeps the noise (De-Plosive works with it).
                    const auto& kept = networks[(std::size_t) ModuleId::DePlosive];
                    const bool stays = m == ModuleId::DeWind && generation >= 3 && kept[1] != nullptr && kept[1]->generation < 3;
                    if (stays)
                        engine.setNetworks (m, kept);
                    if (q.values != p.values && ! render (engine, q, now, side, e.repaired, alive, [] (int) {}))
                        return report;
                    if (stays)
                        engine.setNetworks (m, networks[i]);
                    now.swap (e.repaired);
                }
                report.suggestions.push_back (std::move (s));
            }
            ++steps;
        }
    }
    std::sort (report.suggestions.begin(), report.suggestions.end(), [] (const Suggestion& a, const Suggestion& b) {
        return paramInfo (commonParam (a.module, Common::Order)).defaultValue < paramInfo (commonParam (b.module, Common::Order)).defaultValue;
    });

    // 2. The proposed chain as the plug-in would run it: its latency, its load, and what is left of the defects.
    {
        RepairEngine engine;
        equip (engine);
        const auto p = applied (settings, report.suggestions);
        const auto start = std::chrono::steady_clock::now();
        if (! render (engine, p, original, side, now, alive, [] (int) {}))
            return report;
        report.load = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / report.seconds;
        report.latency = engine.latency();
        steps += 8;
    }
    // What a module leaves of its first moments, while it finds its bearings, is no defect of the rest.
    const int begun = n > (int) (5.0 * fs) ? (int) (1.0 * fs) : 0;
    for (auto& v : now)
        v.erase (v.begin(), v.begin() + begun);
    const float* const later[2] { side != nullptr ? side[0] + begun : nullptr, side != nullptr ? (channels > 1 ? side[1] : side[0]) + begun : nullptr };
    std::atomic<int> next { 0 };
    const auto work = [&] {
        RepairEngine engine;
        engine.prepare (fs, kBlock);
        for (int k = next++; k < kNumModules && alive(); k = next++)
        {
            const auto m = kRound[k];
            const bool heard = m == ModuleId::DeClip && report.before[(std::size_t) m].heard;
            engine.setNetworks (ModuleId::DeClip, heard ? networks[(std::size_t) m] : NetworkSet {}); // who heard the damage has to say whether it is gone
            Examination e;
            if ((m != ModuleId::DeBleed || side != nullptr) && ! (music && needsVoice (m)) && examine (engine, m, now, side != nullptr ? later : nullptr, fs, settings, music, e, alive)
                && (! heard || listenForDamage (engine, now, fs, settings, music, e, alive)))
            {
                if (m == ModuleId::DeClip && ! e.reading.heard && (heard || report.before[(std::size_t) m].busy >= 0.002f))
                {
                    // Rebuilt peaks stay a little lower than the lost ones: that is not a saturation.
                    e.reading.spread = 100.0f;
                    e.reading.severity = severityOf (m, e.reading);
                }
                report.after[(std::size_t) m] = e.reading;
                if (music ? m == ModuleId::DeNoise : k == 0)
                    report.voiceAfter = e.voice;
            }
            ++steps;
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < std::clamp (threads, 1, 8); ++t)
        pool.emplace_back (work);
    work();
    for (auto& t : pool)
        t.join();
    report.valid = ! stop;
    return report;
}

} // namespace zygote::repair
