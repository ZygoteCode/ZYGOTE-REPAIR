// zyrepair_render - offline renderer of the ZYGOTE REPAIR engine, driven by the validation harness.
//
//   zyrepair_render --in in.wav --out out.wav [--side ref.wav] [--set key=value]... [--learn a,b]
//                   [--block N] [--align] [--json report.json] [--frames frames.bin] [--repeat N] [--list]
//                   [--net "De-Noise=file.zrn"]... [--assist report.json]
//   zyrepair_render --batch jobs.txt [--threads N]
//
// A batch file holds one job per line, the arguments separated by tabs: hundreds of short renders run in one
// process.
//
// Keys are the plug-in parameter identifiers (--list prints them), values are plain units. --learn holds the
// noise-profile control between two times (seconds) in a first pass, then renders from the start. --align
// removes the latency, so input and output line up. The JSON report holds latency, meters and events. --assist writes
// what the repair assistant measures and proposes, instead of rendering.

#include "DSP/Assistant/RepairAssistant.h"
#include "DSP/Core/Tune.h"
#include "DSP/Engine/RepairEngine.h"
#include "DSP/Neural/Network.h"
#include "RenderTool/WavFile.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
 #include <intrin.h>
#endif

using namespace zygote;
using namespace zygote::repair;

/** Processor time of this thread in seconds: other programs on the machine do not count. */
static double threadSeconds()
{
#ifdef _WIN32
    static const double rate = [] {
        const auto t0 = std::chrono::steady_clock::now();
        const auto c0 = __rdtsc();
        while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds (40)) {}
        const auto c1 = __rdtsc();
        return (double) (c1 - c0) / std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    }();
    ULONG64 cycles = 0;
    QueryThreadCycleTime (GetCurrentThread(), &cycles);
    return (double) cycles / rate;
#else
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

/** Weights are read once per process. */
static std::shared_ptr<const NetworkModel> loadNetwork (const std::string& file)
{
    static std::mutex guard;
    static std::map<std::string, std::shared_ptr<const NetworkModel>> known;
    const std::lock_guard<std::mutex> lock (guard);
    if (const auto k = known.find (file); k != known.end())
        return k->second;
    std::ifstream is (file, std::ios::binary);
    const std::vector<char> data ((std::istreambuf_iterator<char> (is)), std::istreambuf_iterator<char>());
    std::string error;
    auto m = NetworkModel::load (data.data(), data.size(), error);
    if (m == nullptr)
        std::fprintf (stderr, "network %s: %s\n", file.c_str(), error.c_str());
    return known[file] = m;
}

/** "file": the place of its quality; "-file": works in Live as well; "*file": for music; "~file": for De-Bleed without a side-chain. */
static int takePlace (std::string& file)
{
    const int place = file.rfind ('*', 0) == 0 ? (int) kForMusic : (file.rfind ('~', 0) == 0 ? (int) kWithoutReference : (file.rfind ('-', 0) == 0 ? (int) Quality::Live : -1));
    if (place >= 0)
        file.erase (0, 1);
    return place;
}
/** The place of a network when it is known what it is. */
static int placeOf (int asked, const NetworkModel& weights)
{
    return asked < 0 ? weights.quality() : (asked == (int) kWithoutReference && weights.quality() != 0 ? asked + 1 : asked);
}

static int runAssistant (const std::string& file, const tools::AudioData& audio, const tools::AudioData* reference, const ParamSet& base,
                         const std::vector<std::pair<std::string, std::string>>& networks)
{
    const int channels = std::min (2, audio.numChannels());
    const float* x[2] = { audio.channels[0].data(), audio.channels[(std::size_t) (channels - 1)].data() };
    const float* s[2] = { nullptr, nullptr };
    if (reference != nullptr && reference->numSamples() >= audio.numSamples())
        for (int c = 0; c < 2; ++c)
            s[c] = reference->channels[(std::size_t) std::min (c, reference->numChannels() - 1)].data();
    RepairAssistant assistant;
    assistant.threads = 1; // the batch has its own
    for (auto [name, model] : networks)
    {
        const int place = takePlace (model);
        const auto weights = loadNetwork (model);
        if (weights == nullptr)
            return 1; // never quietly without it
        for (int m = 0; m < kNumModules; ++m)
            if (name == moduleName ((ModuleId) m))
                assistant.networks[(std::size_t) m][(std::size_t) placeOf (place, *weights)] = weights;
    }
    const double start = threadSeconds();
    const auto r = assistant.run (x, channels, audio.numSamples(), audio.sampleRate, s[0] != nullptr ? s : nullptr, base);
    std::ostringstream os;
    const auto readings = [&os] (const DefectReadings& d) {
        os << "{";
        for (int m = 0; m < kNumModules; ++m)
        {
            const auto& q = d[(std::size_t) m];
            os << (m > 0 ? "," : "") << "\"" << moduleName ((ModuleId) m) << "\":{\"measured\":" << (q.measured ? "true" : "false") << ",\"severity\":" << q.severity << ",\"removed\":" << q.removedDb
               << ",\"busy\":" << q.busy << ",\"perMinute\":" << q.perMinute << ",\"strong\":" << q.strong << ",\"strength\":" << q.strength << ",\"level\":" << q.eventDb << ",\"value\":" << q.value << "}";
        }
        os << "}";
    };
    os << "{\"valid\":" << (r.valid ? "true" : "false") << ",\"voice\":[" << r.voice.voiceDb << "," << r.voice.noiseDb << "," << r.voice.spoken << "," << r.voice.pitch
       << "],\"still\":" << r.voice.still << ",\"music\":" << (r.voice.music ? "true" : "false") << ",\"whispered\":" << (r.voice.whispered ? "true" : "false") << ",\"separate\":" << (r.voice.separate ? "true" : "false") << ",\"voiceAfter\":[" << r.voiceAfter.voiceDb << "," << r.voiceAfter.noiseDb << "],\"latency\":" << r.latency << ",\"load\":" << r.load << ",\"seconds\":" << threadSeconds() - start << ",\"before\":";
    readings (r.before);
    os << ",\"after\":";
    readings (r.after);
    os << ",\"suggestions\":[";
    for (std::size_t i = 0; i < r.suggestions.size(); ++i)
    {
        const auto& q = r.suggestions[i];
        os << (i > 0 ? "," : "") << "{\"module\":\"" << moduleName (q.module) << "\",\"shown\":" << (q.shown ? "true" : "false") << ",\"use\":" << (q.use ? "true" : "false") << ",\"found\":\"" << q.found << "\",\"reason\":\"" << q.reason << "\",\"settings\":{";
        for (std::size_t k = 0; k < q.settings.size(); ++k)
            os << (k > 0 ? "," : "") << "\"" << paramInfo (q.settings[k].first).id << "\":" << q.settings[k].second;
        os << "}}";
    }
    os << "]}";
    std::ofstream (file) << os.str();
    return r.valid ? 0 : 1;
}

static int runJob (const std::vector<std::string>& args)
{
    const int argc = (int) args.size();
    std::string in, out, json, side, frames, dump, assist;
    std::vector<std::pair<std::string, std::string>> networks; // module name, file
    int block = 512, repeat = 1;
    bool align = false;
    double learnFrom = -1.0, learnTo = -1.0;
    ParamSet p;
#ifdef ZYGOTE_TUNING
    tuning().values.clear();
    tuning().dump.clear();
    ++tuning().generation;
#endif
    for (int i = 0; i < argc; ++i)
    {
        const std::string& a = args[(std::size_t) i];
        auto next = [&] { return (i + 1 < argc) ? args[(std::size_t) ++i] : std::string(); };
        if (a == "--in") in = next();
        else if (a == "--out") out = next();
        else if (a == "--side") side = next();
        else if (a == "--json") json = next();
        else if (a == "--frames") frames = next();
        else if (a == "--net")
        {
            const auto kv = next();
            const auto eq = kv.find ('=');
            if (eq != std::string::npos)
                networks.emplace_back (kv.substr (0, eq), kv.substr (eq + 1));
        }
        else if (a == "--dump") dump = next();
        else if (a == "--assist") assist = next();
        else if (a == "--align") align = true;
        else if (a == "--block") block = std::max (1, std::atoi (next().c_str()));
        else if (a == "--repeat") repeat = std::max (1, std::atoi (next().c_str()));
        else if (a == "--learn")
        {
            const auto v = next();
            learnFrom = std::atof (v.c_str());
            learnTo = v.find (',') != std::string::npos ? std::atof (v.c_str() + v.find (',') + 1) : learnFrom;
        }
        else if (a == "--list")
        {
            for (int k = 0; k < kNumParams; ++k)
            {
                const auto& q = paramInfo ((Param) k);
                std::printf ("%s\t%s\t%s\t%g\t%g\t%g\t%s\n", q.id, moduleName (q.module), q.name, q.minimum, q.maximum, q.defaultValue, q.labels);
            }
            return 0;
        }
#ifdef ZYGOTE_TUNING
        else if (a == "--tune")
        {
            const auto kv = next();
            const auto eq = kv.find ('=');
            if (eq != std::string::npos)
                tuning().values.emplace_back (kv.substr (0, eq), std::atof (kv.c_str() + eq + 1));
            ++tuning().generation;
        }
#endif
        else if (a == "--set")
        {
            const auto kv = next();
            const auto eq = kv.find ('=');
            const auto id = eq == std::string::npos ? Param::Count : findParam (std::string_view (kv).substr (0, eq));
            if (id == Param::Count)
            {
                std::fprintf (stderr, "unknown setting: %s\n", kv.c_str());
                return 2;
            }
            p.set (id, std::atof (kv.c_str() + eq + 1));
        }
        else
        {
            std::fprintf (stderr, "unknown argument: %s\n", a.c_str());
            return 2;
        }
    }
    if (in.empty())
    {
        std::fprintf (stderr, "usage: zyrepair_render --in in.wav --out out.wav [--side ref.wav] [--set key=value]... [--learn a,b] [--align] [--json report.json]\n");
        return 2;
    }
    tools::AudioData audio, reference;
    std::string error;
    if (! tools::readWav (in, audio, error) || (! side.empty() && ! tools::readWav (side, reference, error)))
    {
        std::fprintf (stderr, "error: %s\n", error.c_str());
        return 1;
    }
    const int channels = std::min (2, audio.numChannels()), n = audio.numSamples();

    if (! assist.empty())
        return runAssistant (assist, audio, side.empty() ? nullptr : &reference, p, networks);

    RepairEngine engine;
    engine.setParameters (p);
    engine.prepare (audio.sampleRate, block);
    for (auto [name, file] : networks)
    {
        const int place = takePlace (file);
        const auto weights = loadNetwork (file);
        if (weights == nullptr)
            return 1;
        for (int m = 0; m < kNumModules; ++m)
            if (name == moduleName ((ModuleId) m))
                engine.setNetwork ((ModuleId) m, weights, placeOf (place, *weights));
    }
    std::vector<float> silence ((std::size_t) block, 0.0f);

    const auto run = [&] (std::vector<std::vector<float>>& data, int total, bool learn) {
        for (int offset = 0; offset < total; offset += block)
        {
            const int len = std::min (block, total - offset);
            if (learn)
            {
                const double t = offset / audio.sampleRate;
                p.set (Param::NoiseLearn, t >= learnFrom && t < learnTo ? 1.0 : 0.0);
                p.set (Param::BleedLearn, p[Param::NoiseLearn]);
            }
            engine.setParameters (p);
            float* io[2] = { data[0].data() + offset, channels > 1 ? data[1].data() + offset : nullptr };
            const float* sc[2] = { silence.data(), silence.data() };
            if (! side.empty() && offset + len <= reference.numSamples())
                for (int c = 0; c < 2; ++c)
                    sc[c] = reference.channels[(std::size_t) std::min (c, reference.numChannels() - 1)].data() + offset;
            engine.process (io, channels, side.empty() ? nullptr : sc, len);
        }
        p.set (Param::NoiseLearn, 0.0);
        p.set (Param::BleedLearn, 0.0);
    };

    if (learnTo > learnFrom && learnFrom >= 0.0)
    {
        auto scratch = audio.channels;
        run (scratch, std::min (n, (int) ((learnTo + 0.05) * audio.sampleRate)), true);
        engine.setParameters (p);
        DeNoise::Profile profile;
        engine.denoise().exportProfile (profile);
        engine.reset();
        engine.denoise().importProfile (profile);
    }

    engine.applyNow();
    engine.reset();
    const int latency = engine.latency();
    std::vector<std::vector<float>> data;
    double seconds = 1.0e30;
    for (int r = 0; r < repeat; ++r)
    {
        data = audio.channels;
        data.resize ((std::size_t) channels);
        for (auto& c : data)
            c.resize ((std::size_t) (n + (align ? latency : 0)), 0.0f);
        const double start = threadSeconds();
        run (data, n + (align ? latency : 0), false);
        seconds = std::min (seconds, threadSeconds() - start);
    }
    if (! out.empty())
    {
        tools::AudioData result;
        result.sampleRate = audio.sampleRate;
        for (auto& c : data)
            result.channels.emplace_back (c.begin() + (align ? latency : 0), c.begin() + (align ? latency : 0) + n);
        if (! tools::writeWavFloat32 (out, result, error))
        {
            std::fprintf (stderr, "error: %s\n", error.c_str());
            return 1;
        }
    }
#ifdef ZYGOTE_TUNING
    if (! dump.empty())
        std::ofstream (dump, std::ios::binary).write (reinterpret_cast<const char*> (tuning().dump.data()), (std::streamsize) (tuning().dump.size() * sizeof (float)));
#endif
    if (! frames.empty())
    {
        // Frames of the shared voice analysis, raw 32-bit floats in the order of VoiceFrame.
        static_assert (sizeof (VoiceFrame) == (17 + 2 * VoiceFrame::kBands) * sizeof (float));
        std::ofstream os (frames, std::ios::binary);
        const auto& v = engine.voice();
        for (std::int64_t f = std::max<std::int64_t> (0, v.frameCount() - 4000); f < v.frameCount(); ++f)
            os.write (reinterpret_cast<const char*> (&v.at ((f - 1) * v.hopSize())), sizeof (VoiceFrame));
    }
    if (! json.empty())
    {
        const auto& t = engine.telemetry();
        std::ostringstream os;
        os << "{\"sampleRate\":" << audio.sampleRate << ",\"samples\":" << n << ",\"latency\":" << latency << ",\"seconds\":" << seconds
           << ",\"load\":" << seconds / (n / audio.sampleRate) << ",\"inputDb\":" << t.inputDb << ",\"outputDb\":" << t.outputDb
           << ",\"bandwidth\":" << engine.voice().bandwidth() << ",\"speechDb\":" << t.speechDb << ",\"noiseDb\":" << t.noiseDb << ",\"modules\":{";
        bool first = true;
        for (int m = 0; m < kNumModules; ++m)
            if (t.active[(std::size_t) m])
            {
                os << (first ? "" : ",") << "\"" << moduleName ((ModuleId) m) << "\":{\"latency\":" << t.moduleLatency[(std::size_t) m]
                   << ",\"upstream\":" << t.upstream[(std::size_t) m] << ",\"load\":" << t.load[(std::size_t) m]
                   << ",\"value\":" << t.value[(std::size_t) m] << ",\"reduction\":" << t.reductionDb[(std::size_t) m] << "}";
                first = false;
            }
        os << "},\"events\":[";
        const auto total = engine.events().total();
        const auto begin = total > EventLog::kCapacity ? total - EventLog::kCapacity : 0;
        for (auto e = begin; e < total; ++e)
        {
            const auto& v = engine.events().at (e);
            os << (e > begin ? "," : "") << "{\"type\":" << (int) v.type << ",\"start\":" << v.start << ",\"length\":" << v.length << ",\"severity\":" << v.severity
               << ",\"confidence\":" << v.confidence << ",\"channel\":" << (int) v.channel << "}";
        }
        os << "]}";
        std::ofstream (json) << os.str();
    }
    return 0;
}

int main (int argc, char** argv)
{
    std::vector<std::string> args (argv + 1, argv + argc);
    std::string batch;
    int threads = 4;
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
    {
        if (args[i] == "--batch")
            batch = args[i + 1];
        if (args[i] == "--threads")
            threads = std::clamp (std::atoi (args[i + 1].c_str()), 1, 64);
    }
    if (batch.empty())
        return runJob (args);

    std::vector<std::vector<std::string>> jobs;
    std::ifstream file (batch);
    for (std::string line; std::getline (file, line);)
    {
        if (! line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        auto& job = jobs.emplace_back();
        std::istringstream is (line);
        for (std::string part; std::getline (is, part, '\t');)
            job.push_back (part);
    }
    std::atomic<std::size_t> next { 0 };
    std::atomic<int> failures { 0 };
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&] {
            for (std::size_t j = next++; j < jobs.size(); j = next++)
                if (runJob (jobs[j]) != 0)
                    ++failures;
        });
    for (auto& t : pool)
        t.join();
    return failures > 0 ? 1 : 0;
}
