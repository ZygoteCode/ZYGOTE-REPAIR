// zyrepair_bench_host - a minimal offline VST3 host for comparisons at equal settings.
//
// Loads any VST3 plug-in (ZYGOTE REPAIR's own bundle included, so every product goes through the same
// host), sets parameters by name, processes WAV files offline and writes the output aligned for the
// plug-in's reported latency. Used by benchmarks/competitors.py.
//
//   zyrepair_bench_host --plugin X.vst3 [--name "Sub-plug-in"] --list
//   zyrepair_bench_host --plugin X.vst3 [--name N] --params [--state-in S] [--state-out S]
//   zyrepair_bench_host --plugin X.vst3 [--name N] --jobs jobs.json --report report.json
//
// jobs.json: { "sampleRate": 48000, "block": 512, "passes": 1, "warmup": 0.5, "jobs": [
//   { "in": "a.wav", "out": "b.wav", "set": { "Depth": 0.5 }, "text": { "Mode": "Soft" }, "passes": 2 } ] }
// "set" takes normalised values (0..1), "text" takes the plug-in's own text for a value, "state" loads a state saved
// with --state-out first, "stateOut" saves the state the job ended with, "sc" feeds a file to the first sidechain bus (the product must have one). Every job gets a
// fresh instance unless "reuse": true. With "passes": 2 the whole file is played once before the pass that is
// recorded (for products that adapt or learn while they play). The report lists, per job, the latency, the
// parameters as the plug-in shows them after setting, and the processing time.
#include <juce_audio_processors/juce_audio_processors.h>

#include <pluginterfaces/base/ipluginbase.h>

#include "../RenderTool/WavFile.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using zygote::tools::AudioData;

namespace
{
struct BenchPlayHead final : juce::AudioPlayHead
{
    juce::int64 samples = 0;
    double sampleRate = 48000.0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setTimeInSamples (samples);
        info.setTimeInSeconds ((double) samples / sampleRate);
        info.setBpm (120.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setPpqPosition ((double) samples / sampleRate * 2.0);
        info.setIsPlaying (playing);
        return info;
    }
};

juce::String jsonEscape (const juce::String& s)
{
    return juce::JSON::toString (juce::var (s), true);
}

/** The effects in a file, read from its factory without creating any of them. A shell with hundreds of plug-ins would otherwise create
    each one, with its licence window, to learn how many channels it has. */
std::vector<juce::PluginDescription> classesOf (const juce::String& path)
{
    std::vector<juce::PluginDescription> found;
    if (! juce::File (path).existsAsFile())
        return found; // a bundle: one plug-in, the usual way is fine
    static juce::DynamicLibrary library; // stays open: shells do not like to be unloaded
    if (! library.open (path))
        return found;
    if (auto* start = reinterpret_cast<bool (*)()> (library.getFunction ("InitDll")))
        start();
    auto* get = reinterpret_cast<Steinberg::IPluginFactory* (*)()> (library.getFunction ("GetPluginFactory"));
    auto* factory = get != nullptr ? get() : nullptr;
    for (int i = 0; factory != nullptr && i < factory->countClasses(); ++i)
    {
        Steinberg::PClassInfo info {};
        factory->getClassInfo (i, &info);
        if (std::strcmp (info.category, "Audio Module Class") != 0)
            continue;
        juce::PluginDescription d;
        d.name = juce::String::fromUTF8 (info.name);
        d.pluginFormatName = "VST3";
        d.fileOrIdentifier = path;
        std::uint32_t hash = 0; // the number JUCE knows a class by
        for (const auto c : info.cid)
            hash = hash * 31u + (std::uint32_t) c;
        d.deprecatedUid = (int) hash;
        found.push_back (d);
    }
    return found;
}

std::unique_ptr<juce::PluginDescription> findType (const juce::String& path, const juce::String& name, bool list)
{
    if (const auto inside = classesOf (path); inside.size() > 1)
    {
        for (const auto& d : inside)
            if (list)
                std::printf ("%s\n", d.name.toRawUTF8());
            else if (d.name.equalsIgnoreCase (name))
                return std::make_unique<juce::PluginDescription> (d);
        return nullptr;
    }
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile (types, path);
    if (list)
    {
        for (auto* t : types)
            std::printf ("%s | %s | %s | in %d out %d\n", t->name.toRawUTF8(), t->manufacturerName.toRawUTF8(),
                         t->version.toRawUTF8(), t->numInputChannels, t->numOutputChannels);
        return nullptr;
    }
    for (auto* t : types)
        if (name.isEmpty() || t->name == name)
            return std::make_unique<juce::PluginDescription> (*t);
    for (auto* t : types)
        if (t->name.equalsIgnoreCase (name) || t->name.containsIgnoreCase (name))
            return std::make_unique<juce::PluginDescription> (*t);
    return nullptr;
}

std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription& desc, double fs, int block,
                                                           juce::String& error, bool sidechain = false)
{
    juce::VST3PluginFormat format;
    auto instance = format.createInstanceFromDescription (desc, fs, block, error);
    if (instance == nullptr)
        return nullptr;

    // Main buses stereo, every other bus (sidechain) disabled; fall back to whatever the plug-in accepts.
    auto layout = instance->getBusesLayout();
    if (! layout.inputBuses.isEmpty())
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    for (int i = 1; i < layout.inputBuses.size(); ++i)
        layout.inputBuses.getReference (i) = (sidechain && i == 1) ? juce::AudioChannelSet::stereo()
                                                                   : juce::AudioChannelSet::disabled();
    if (! layout.outputBuses.isEmpty())
        layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    for (int i = 1; i < layout.outputBuses.size(); ++i)
        layout.outputBuses.getReference (i) = juce::AudioChannelSet::disabled();
    if (! instance->setBusesLayout (layout))
        instance->enableAllBuses();
    instance->setNonRealtime (true);
    return instance;
}

juce::AudioProcessorParameter* findParameter (juce::AudioPluginInstance& p, const juce::String& key)
{
    const auto& params = p.getParameters();
    if (key.containsOnly ("0123456789") && key.isNotEmpty())
    {
        const int index = key.getIntValue();
        return juce::isPositiveAndBelow (index, params.size()) ? params[index] : nullptr;
    }
    for (auto* q : params)
        if (q->getName (256) == key)
            return q;
    for (auto* q : params)
        if (q->getName (256).equalsIgnoreCase (key))
            return q;
    for (auto* q : params)
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (q))
            if (h->getParameterID() == key)
                return q;
    return nullptr;
}

juce::String describeParameters (juce::AudioPluginInstance& p, bool full)
{
    juce::String s = "[";
    const auto& params = p.getParameters();
    for (int i = 0; i < params.size(); ++i)
    {
        auto* q = params[i];
        if (i > 0)
            s << ",\n ";
        juce::String id;
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (q))
            id = h->getParameterID();
        s << "{\"index\":" << i << ",\"id\":" << jsonEscape (id) << ",\"name\":" << jsonEscape (q->getName (256))
          << ",\"value\":" << juce::String (q->getValue(), 6) << ",\"text\":" << jsonEscape (q->getCurrentValueAsText())
          << ",\"label\":" << jsonEscape (q->getLabel());
        if (full)
        {
            s << ",\"steps\":" << q->getNumSteps() << ",\"discrete\":" << (q->isDiscrete() ? "true" : "false")
              << ",\"boolean\":" << (q->isBoolean() ? "true" : "false")
              << ",\"default\":" << juce::String (q->getDefaultValue(), 6);
            // A coarse map of value -> text, to read units and ranges.
            s << ",\"map\":[";
            for (int k = 0; k <= 10; ++k)
                s << (k ? "," : "") << jsonEscape (q->getText ((float) k / 10.0f, 64));
            s << "]";
            if (q->isDiscrete() && q->getNumSteps() <= 64)
            {
                s << ",\"choices\":[";
                auto all = q->getAllValueStrings();
                if (all.isEmpty())
                    for (int k = 0; k < q->getNumSteps(); ++k)
                        all.add (q->getText ((float) k / (float) juce::jmax (1, q->getNumSteps() - 1), 64));
                for (int k = 0; k < all.size(); ++k)
                    s << (k ? "," : "") << jsonEscape (all[k]);
                s << "]";
            }
        }
        s << "}";
    }
    return s + "]";
}

void pump (int ms)
{
    if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
        mm->runDispatchLoopUntil (ms);
}

bool loadState (juce::AudioPluginInstance& p, const juce::String& path)
{
    juce::MemoryBlock data;
    if (! juce::File (path).loadFileAsData (data) || data.isEmpty())
        return false;
    p.setStateInformation (data.getData(), (int) data.getSize());
    pump (100);
    return true;
}

struct JobResult
{
    bool ok = false;
    juce::String error, parameters;
    int latency = 0;
    double seconds = 0.0, audioSeconds = 0.0;
};

/** Plays `in` through the plug-in (passes - 1 unrecorded passes first) and returns the recorded output, already
    shifted by the reported latency. */
JobResult runJob (juce::AudioPluginInstance& p, const AudioData& in, const AudioData* sc, AudioData& out, double fs,
                  int block, int passes, double warmupSeconds, const juce::var& set, const juce::var& text)
{
    JobResult r;
    BenchPlayHead head;
    head.sampleRate = fs;
    p.setPlayHead (&head);
    p.prepareToPlay (fs, block);

    auto apply = [&p, &r] (const juce::var& obj, bool asText)
    {
        if (auto* o = obj.getDynamicObject())
            for (const auto& prop : o->getProperties())
            {
                auto* q = findParameter (p, prop.name.toString());
                if (q == nullptr)
                {
                    r.error << "unknown parameter '" << prop.name.toString() << "'; ";
                    continue;
                }
                const float v = asText ? q->getValueForText (prop.value.toString())
                                       : (float) (double) prop.value;
                q->beginChangeGesture();
                q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
                q->endChangeGesture();
            }
    };
    apply (text, true);
    apply (set, false);
    if (r.error.isNotEmpty())
        return r;

    const int channels = juce::jmax (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buffer (channels, block);
    juce::MidiBuffer midi;

    // Warm-up on silence: delivers the parameter changes and lets latency changes reach the host.
    const int warmBlocks = juce::jmax (4, (int) (warmupSeconds * fs / block));
    for (int b = 0; b < warmBlocks; ++b)
    {
        buffer.clear();
        p.processBlock (buffer, midi);
        midi.clear();
        head.samples += block;
    }
    pump (50);
    r.latency = p.getLatencySamples();
    r.parameters = describeParameters (p, false);

    const int n = in.numSamples();
    const int total = n + r.latency;
    out.sampleRate = fs;
    out.channels.assign (2, std::vector<float> ((size_t) n, 0.0f));
    const auto t0 = juce::Time::getHighResolutionTicks();
    for (int pass = 0; pass < passes; ++pass)
    {
        const bool record = pass == passes - 1;
        head.samples = 0;
        for (int start = 0; start < total; start += block)
        {
            const int len = juce::jmin (block, total - start);
            buffer.clear();
            for (int c = 0; c < 2; ++c)
            {
                const auto& src = in.channels[(size_t) juce::jmin (c, in.numChannels() - 1)];
                for (int i = 0; i < len; ++i)
                {
                    const int k = start + i;
                    buffer.setSample (c, i, k < n ? src[(size_t) k] : 0.0f);
                }
            }
            if (sc != nullptr && channels >= 4)
                for (int c = 0; c < 2; ++c)
                {
                    const auto& src = sc->channels[(size_t) juce::jmin (c, sc->numChannels() - 1)];
                    for (int i = 0; i < len; ++i)
                    {
                        const int k = start + i;
                        buffer.setSample (2 + c, i, k < (int) src.size() ? src[(size_t) k] : 0.0f);
                    }
                }
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), channels, len);
            p.processBlock (view, midi);
            midi.clear();
            head.samples += len;
            if (record)
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < len; ++i)
                    {
                        const int k = start + i - r.latency;
                        if (k >= 0 && k < n)
                            out.channels[(size_t) c][(size_t) k] = view.getSample (c, i);
                    }
        }
    }
    r.seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    r.audioSeconds = (double) n * passes / fs;
    p.releaseResources();
    p.setPlayHead (nullptr);
    r.ok = true;
    return r;
}

int usage()
{
    std::fprintf (stderr, "usage: zyrepair_bench_host --plugin X.vst3 [--name N] (--list | --params | --jobs J --report R)\n");
    return 2;
}
} // namespace

int main (int argc, char** argv)
{
    juce::String pluginPath, name, jobsPath, reportPath, stateIn, stateOut;
    bool list = false, params = false;
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        auto next = [&]() { return i + 1 < argc ? juce::String (juce::CharPointer_UTF8 (argv[++i])) : juce::String(); };
        if (a == "--plugin") pluginPath = next();
        else if (a == "--name") name = next();
        else if (a == "--jobs") jobsPath = next();
        else if (a == "--report") reportPath = next();
        else if (a == "--state-in") stateIn = next();
        else if (a == "--state-out") stateOut = next();
        else if (a == "--list") list = true;
        else if (a == "--params") params = true;
        else return usage();
    }
    if (pluginPath.isEmpty())
        return usage();

    juce::ScopedJuceInitialiser_GUI juceInit;
    if (list)
    {
        findType (pluginPath, name, true);
        return 0;
    }
    auto desc = findType (pluginPath, name, false);
    if (desc == nullptr)
    {
        std::fprintf (stderr, "plug-in not found: %s %s\n", pluginPath.toRawUTF8(), name.toRawUTF8());
        return 1;
    }

    if (params)
    {
        juce::String error;
        auto p = createInstance (*desc, 48000.0, 512, error);
        if (p == nullptr)
        {
            std::fprintf (stderr, "cannot create: %s\n", error.toRawUTF8());
            return 1;
        }
        pump (200);
        if (stateIn.isNotEmpty() && ! loadState (*p, stateIn))
            std::fprintf (stderr, "cannot load state %s\n", stateIn.toRawUTF8());
        if (stateOut.isNotEmpty())
        {
            juce::MemoryBlock data;
            p->getStateInformation (data);
            juce::File (stateOut).replaceWithData (data.getData(), data.getSize());
        }
        std::printf ("{\"name\":%s,\"vendor\":%s,\"version\":%s,\"latency\":%d,\"inputs\":%d,\"outputs\":%d,\n\"parameters\":%s}\n",
                     jsonEscape (desc->name).toRawUTF8(), jsonEscape (desc->manufacturerName).toRawUTF8(),
                     jsonEscape (desc->version).toRawUTF8(), p->getLatencySamples(), p->getTotalNumInputChannels(),
                     p->getTotalNumOutputChannels(), describeParameters (*p, true).toRawUTF8());
        return 0;
    }

    if (jobsPath.isEmpty() || reportPath.isEmpty())
        return usage();
    const auto spec = juce::JSON::parse (juce::File (jobsPath).loadFileAsString());
    const double fs = spec.getProperty ("sampleRate", 48000.0);
    const int block = spec.getProperty ("block", 512);
    const int defaultPasses = spec.getProperty ("passes", 1);
    const double warmup = spec.getProperty ("warmup", 0.5);
    const auto* jobs = spec.getProperty ("jobs", juce::var()).getArray();
    if (jobs == nullptr)
        return usage();

    juce::String report;
    report << "{\"name\":" << jsonEscape (desc->name) << ",\"vendor\":" << jsonEscape (desc->manufacturerName)
           << ",\"version\":" << jsonEscape (desc->version) << ",\"sampleRate\":" << fs << ",\"block\":" << block
           << ",\"jobs\":[";
    std::unique_ptr<juce::AudioPluginInstance> shared;
    int failures = 0;
    for (int j = 0; j < jobs->size(); ++j)
    {
        const auto& job = jobs->getReference (j);
        const juce::String inPath = job.getProperty ("in", "").toString();
        const juce::String outPath = job.getProperty ("out", "").toString();
        const int passes = job.getProperty ("passes", defaultPasses);
        const bool reuse = job.getProperty ("reuse", false);
        const juce::String scPath = job.getProperty ("sc", "").toString();
        const juce::String statePath = job.getProperty ("state", "").toString();

        AudioData in, out, sc;
        std::string err;
        JobResult r;
        if (! zygote::tools::readWav (inPath.toStdString(), in, err))
            r.error = "cannot read " + inPath + ": " + juce::String (err);
        else if (scPath.isNotEmpty() && ! zygote::tools::readWav (scPath.toStdString(), sc, err))
            r.error = "cannot read " + scPath + ": " + juce::String (err);
        else if (std::abs (in.sampleRate - fs) > 0.5)
            r.error = "sample rate of " + inPath + " differs from the job's";
        else
        {
            juce::String error;
            std::unique_ptr<juce::AudioPluginInstance> fresh;
            juce::AudioPluginInstance* p = nullptr;
            if (reuse)
            {
                if (shared == nullptr)
                    shared = createInstance (*desc, fs, block, error, scPath.isNotEmpty());
                p = shared.get();
            }
            else
            {
                fresh = createInstance (*desc, fs, block, error, scPath.isNotEmpty());
                p = fresh.get();
            }
            if (p == nullptr)
                r.error = "cannot create: " + error;
            else
            {
                pump (100);
                if (statePath.isNotEmpty() && ! loadState (*p, statePath))
                    r.error = "cannot load state " + statePath;
                else
                    r = runJob (*p, in, scPath.isNotEmpty() ? &sc : nullptr, out, fs, block, passes, warmup,
                                job.getProperty ("set", juce::var()), job.getProperty ("text", juce::var()));
                const juce::String keepPath = job.getProperty ("stateOut", "").toString();
                if (r.ok && keepPath.isNotEmpty())
                {
                    juce::MemoryBlock data;
                    p->getStateInformation (data);
                    juce::File (keepPath).replaceWithData (data.getData(), data.getSize());
                }
                if (r.ok && ! zygote::tools::writeWavFloat32 (outPath.toStdString(), out, err))
                {
                    r.ok = false;
                    r.error = "cannot write " + outPath + ": " + juce::String (err);
                }
            }
        }
        if (! r.ok)
            ++failures;
        report << (j ? ",\n" : "\n") << "{\"in\":" << jsonEscape (inPath) << ",\"out\":" << jsonEscape (outPath)
               << ",\"ok\":" << (r.ok ? "true" : "false") << ",\"error\":" << jsonEscape (r.error)
               << ",\"latency\":" << r.latency << ",\"seconds\":" << r.seconds << ",\"audioSeconds\":" << r.audioSeconds
               << ",\"parameters\":" << (r.parameters.isEmpty() ? juce::String ("[]") : r.parameters) << "}";
        std::fprintf (stderr, "[%d/%d] %s %s\n", j + 1, jobs->size(), r.ok ? "ok" : "FAILED", r.error.toRawUTF8());
    }
    report << "]}\n";
    shared.reset();
    juce::File (reportPath).replaceWithText (report);
    return failures == 0 ? 0 : 1;
}
