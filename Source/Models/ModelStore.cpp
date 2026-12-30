#include "Models/ModelStore.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <system_error>
#include <thread>

#if __has_include(<ZygoteRepairModels.h>)
 #include <ZygoteRepairModels.h>
 #define ZYGOTE_HAS_MODELS 1
#else
 #define ZYGOTE_HAS_MODELS 0
#endif

namespace zygote::models
{
using repair::ModuleId;

namespace
{
juce::File& overrideFolder()
{
    static juce::File f;
    return f;
}
/** Order in the list, and the modules a task belongs to. */
struct Task
{
    const char* name;
    std::initializer_list<ModuleId> modules;
};
const Task kTasks[] = { { "noise", { ModuleId::DeNoise } }, { "reverb", { ModuleId::DeReverb } }, { "wind", { ModuleId::DeWind, ModuleId::DePlosive } }, { "bleed", { ModuleId::DeBleed } }, { "clip", { ModuleId::DeClip } }, { "mouth", { ModuleId::MouthDeClick } },
                       { "music", { ModuleId::DeReverb } } }; // the last one works while Content is set to music
constexpr Place kPlaces[] = { Place::Live, Place::Balanced, Place::Studio, Place::Classic };

const Task* find (const juce::String& name)
{
    for (const auto& t : kTasks)
        if (name == t.name)
            return &t;
    return nullptr;
}
} // namespace

const char* nameOf (Place p) noexcept
{
    switch (p)
    {
        case Place::Live: return "Live";
        case Place::Balanced: return "Balanced";
        case Place::Studio: return "Studio";
        case Place::Classic: break;
    }
    return "Version 0.1";
}

/** Version 0.1 had one file per task. */
juce::File ModelStore::fileOf (const juce::String& task, Place place)
{
    return folder().getChildFile (place == Place::Classic ? task + ".zrn" : task + "-" + juce::String (nameOf (place)).toLowerCase() + ".zrn");
}

juce::File ModelStore::folder()
{
    if (overrideFolder() != juce::File())
        return overrideFolder();
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ZygoteCode").getChildFile ("ZYGOTE REPAIR").getChildFile ("Models");
}

void ModelStore::setFolderOverride (const juce::File& f) { overrideFolder() = f; }

/** What the description of a network says. Task, generation and size are known already. */
static void tell (Entry& e, const juce::var& info, const void* data)
{
    e.name = info.getProperty ("id", e.task).toString();
    e.version = info.getProperty ("version", "1").toString();
    e.licence = info.getProperty ("licence", {}).toString();
    e.rooms = info.getProperty ("rooms", {}).toString();
    e.benchmark = info.getProperty ("benchmark", {}).toString();
    e.steps = (int) info.getProperty ("steps", 0);
    e.minutes = (double) info.getProperty ("minutes", 0.0);
    if (const auto* sources = info.getProperty ("data", {}).getDynamicObject())
    {
        juce::StringArray names; // several kinds of sounds come from the same collection
        for (const auto& p : sources->getProperties())
            names.addIfNotAlreadyThere (p.value.toString());
        e.data = names.joinIntoString ("; ");
    }
    std::uint64_t hash = 0;
    std::memcpy (&hash, static_cast<const char*> (data) + e.bytes - 8, 8);
    e.hash = juce::String::toHexString ((juce::int64) hash).paddedLeft ('0', 16);
    if (const auto* t = find (e.task))
    {
        for (const auto m : t->modules)
            if (m != ModuleId::DePlosive || e.generation <= 2) // networks()
                e.modules << (e.modules.isEmpty() ? "" : ", ") << repair::moduleName (m);
    }
    else
    {
        e.error = "for a task this version does not know (" + e.task + ")";
        e.weights = nullptr;
        e.inside = nullptr;
    }
}

/** A file of the user: everything is read and checked before anybody relies on it. */
Entry ModelStore::read (const void* data, std::size_t size)
{
    Entry e;
    std::string why;
    e.weights = repair::NetworkModel::load (data, size, why);
    if (e.weights == nullptr)
    {
        e.error = juce::String (why);
        return e;
    }
    e.task = juce::String (e.weights->task);
    e.place = e.weights->kind == repair::NetworkModel::Kind::Grid ? (Place) e.weights->quality() : Place::Classic;
    e.parameters = e.weights->parameters;
    e.generation = e.weights->generation;
    e.bytes = (int) size;
    tell (e, juce::JSON::parse (juce::String::fromUTF8 (e.weights->description.data(), (int) e.weights->description.size())), data);
    return e;
}

/** A built-in network: what stands in front of the weights, and nothing else. (The test suite compares it with the weights themselves.) */
Entry ModelStore::readHead (const void* data, std::size_t size)
{
    Entry e;
    const auto* bytes = static_cast<const char*> (data);
    std::int32_t words = 0, letters = 0;
    if (size < 40 || std::memcmp (bytes, "ZRN", 3) != 0)
        return e;
    std::memcpy (&words, bytes + 4, 4);
    if (words < 0 || (std::size_t) words + 40 > size)
        return e;
    std::memcpy (&letters, bytes + 8 + words, 4);
    if (letters < 0 || letters > 64 || (std::size_t) (words + letters) + 40 > size)
        return e;
    const auto info = juce::JSON::parse (juce::String::fromUTF8 (bytes + 8, words));
    e.task = juce::String::fromUTF8 (bytes + 12 + words, letters);
    e.generation = bytes[3] - '0';
    e.parameters = repair::NetworkModel::weightsIn (data, size); // (the description counts those of the training, and some of them never leave it)
    e.bytes = (int) size;
    e.place = e.generation < 2 ? Place::Classic : ((bool) info.getProperty ("live", false) ? Place::Live : ((int) info.getProperty ("architecture", {}).getProperty ("look", 0) > 0 ? Place::Studio : Place::Balanced));
    e.inside = data;
    tell (e, info, data);
    return e;
}

std::shared_ptr<const repair::NetworkModel> ModelStore::weightsOf (const Entry& e) const
{
    if (e.inside == nullptr)
        return e.weights;
    {
        const juce::ScopedLock one (door);
        if (auto known = loaded[e.inside].lock())
            return known;
    }
    std::string why;
    auto weights = repair::NetworkModel::load (e.inside, (std::size_t) e.bytes, why);
    jassert (weights != nullptr); // the test suite checks every built-in model
    const juce::ScopedLock one (door);
    loaded[e.inside] = weights;
    return weights;
}

int ModelStore::inMemory() const
{
    const juce::ScopedLock one (door);
    return (int) std::count_if (loaded.begin(), loaded.end(), [] (const auto& k) { return ! k.second.expired(); });
}

ModelStore::ModelStore()
{
#if ZYGOTE_HAS_MODELS
    for (int i = 0; i < ZygoteRepairModels::namedResourceListSize; ++i)
    {
        int size = 0;
        if (const char* data = ZygoteRepairModels::getNamedResource (ZygoteRepairModels::namedResourceList[i], size))
        {
            auto e = readHead (data, (std::size_t) size);
            jassert (e.isReady());
            if (e.isReady())
                builtIn.push_back (std::move (e));
        }
    }
#endif
    refresh();
}

/** Built-in models, replaced by sound files of the user's folder. */
void ModelStore::refresh()
{
    std::vector<Entry> now, earlierOnes;
    for (const auto& t : kTasks)
        for (const auto place : kPlaces)
        {
            Entry chosen;
            for (const auto& b : builtIn)
                if (b.task == t.name && b.place == place && b.generation >= chosen.generation)
                    chosen = b;
            for (const auto& b : builtIn)
                if (b.task == t.name && b.place == place && b.generation < chosen.generation)
                    earlierOnes.push_back (b);
            const auto file = fileOf (t.name, place);
            if (file.existsAsFile())
            {
                juce::MemoryBlock data;
                auto e = file.loadFileAsData (data) ? read (data.getData(), data.getSize()) : Entry();
                if (e.isReady() && e.task == t.name && e.place == place && e.generation < chosen.generation)
                    chosen.error = "The installed file is older than the built-in network and is not used.";
                else if (e.isReady() && e.task == t.name && e.place == place)
                {
                    e.installed = true;
                    if (chosen.isReady() && chosen.generation < e.generation)
                        earlierOnes.push_back (chosen); // sessions of its version, and De-Plosive, still need it
                    chosen = std::move (e);
                }
                else
                    chosen.error = "The installed file was refused: " + (e.error.isEmpty() ? juce::String (e.isReady() ? "it belongs to another place" : "it cannot be read") : e.error);
            }
            if (chosen.isReady() || chosen.error.isNotEmpty())
            {
                chosen.task = t.name;
                chosen.place = place;
                now.push_back (std::move (chosen));
            }
        }
    {
        const juce::ScopedLock one (door);
        list.swap (now);
        before.swap (earlierOnes);
    }
    changes.fetch_add (1, std::memory_order_release);
}

ModelStore::Choice ModelStore::choose (const juce::String& task, int version) const
{
    // The generation of a network is the version it came with: 2 those of 0.2, 3 those of 0.3. A session has the newest one its version knew, and what came later has to go also where that
    // version had no network of its own.
    const int newest = version == kCurrent ? std::numeric_limits<int>::max() : version;
    Choice best {};
    const Entry* old = nullptr;
    for (const auto* some : { &list, &before })
        for (const auto& e : *some)
            if (e.task == task && e.isReady())
            {
                if (e.place == Place::Classic)
                    old = old == nullptr ? &e : old;
                else if (auto& b = best[(std::size_t) e.place]; e.generation <= newest && (b == nullptr || e.generation > b->generation))
                    b = &e;
            }
    // The network of version 0.1 served every quality from the place of Balanced.
    if (version == kVersion01)
        return { nullptr, old, nullptr, nullptr };
    // A quality without a network of its own keeps the one of version 0.1.
    for (const auto q : { Place::Live, Place::Balanced })
        if (best[(std::size_t) q] == nullptr)
            best[(std::size_t) q] = old;
    return best;
}

std::array<repair::NetworkSet, repair::kNumModules> ModelStore::networks (int version) const
{
    // What a session wants: each network once, and for every place of every module which of them it is.
    std::vector<Entry> wanted;
    std::array<std::array<int, std::tuple_size_v<repair::NetworkSet>>, repair::kNumModules> which {};
    {
        const juce::ScopedLock one (door); // copies, for the lists may change while the weights are read
        std::array<Choice, repair::kNumModules> n {};
        // Since version 0.4 Mouth De-Click finds whole smacks by itself (SmackFinder.h).
        for (const auto& t : kTasks)
            if (const juce::String task (t.name); task != "music" && (task != "mouth" || version != kCurrent))
                for (const auto m : t.modules)
                    n[(std::size_t) m] = choose (task, version);
        // De-Plosive keeps the networks that version 0.2 had for wind. Those that came after them take steady noise out as well: right against wind, but during a burst it leaves a hole
        // in the noise. (Voices with noise and plosives, De-Noise behind it: a model of listeners votes 4.10 with them, 4.06 with the new ones.)
        if (version == kCurrent || version == kVersion03)
            n[(std::size_t) ModuleId::DePlosive] = choose ("wind", kVersion02);
        // De-Bleed without a side-chain keeps those of version 0.2, too. Its present ones hear the side-chain and what the filter has taken out, and are far better with both; without them they are
        // not. (88 recordings with another voice, drums, a band, a guitar or a speaker: ESTOI 0.882 with the old one and 0.867 with the new one, votes 3.36 and 3.32; in Live, with drums, 3.15 and 2.75.)
        if (version == kCurrent)
            if (auto& bleed = n[(std::size_t) ModuleId::DeBleed]; true)
                for (const std::size_t k : { 0, 1 })
                    if (const auto* old = choose ("bleed", kVersion02)[k]; bleed[k] != nullptr && ! bleed[k]->installed && old != bleed[k]) // a file of the user works everywhere
                        bleed[repair::kWithoutReference + k] = old;
        if (version != kVersion01)
            n[(std::size_t) ModuleId::DeReverb][repair::kForMusic] = choose ("music", version)[(std::size_t) Place::Balanced];
        for (std::size_t m = 0; m < n.size(); ++m)
            for (std::size_t k = 0; k < n[m].size(); ++k)
            {
                which[m][k] = -1;
                if (const auto* e = n[m][k])
                {
                    const auto at = std::find_if (wanted.begin(), wanted.end(), [e] (const Entry& w) { return w.inside == e->inside && w.weights == e->weights; });
                    which[m][k] = (int) (at - wanted.begin());
                    if (at == wanted.end())
                        wanted.push_back (*e);
                }
            }
    }
    // Read on up to four threads.
    std::vector<std::shared_ptr<const repair::NetworkModel>> weights (wanted.size());
    std::atomic<std::size_t> next { 0 };
    const auto fetch = [&] {
        for (std::size_t i = next++; i < wanted.size(); i = next++)
            try
            {
                weights[i] = weightsOf (wanted[i]);
            }
            catch (const std::exception&) // no memory: the module works without its network
            {
            }
    };
    std::vector<std::thread> others;
    try
    {
        for (std::size_t k = std::min<std::size_t> ({ 4, wanted.size(), std::max (1u, std::thread::hardware_concurrency()) }); k > 1; --k)
            others.emplace_back (fetch);
    }
    catch (const std::system_error&) // no more threads: fewer do it
    {
    }
    fetch();
    for (auto& t : others)
        t.join();
    std::array<repair::NetworkSet, repair::kNumModules> sets {};
    for (std::size_t m = 0; m < which.size(); ++m)
        for (std::size_t k = 0; k < which[m].size(); ++k)
            if (which[m][k] >= 0)
                sets[m][k] = weights[(std::size_t) which[m][k]];
    return sets;
}

juce::Result ModelStore::install (const juce::File& file)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data))
        return juce::Result::fail ("The file cannot be read.");
    const auto e = read (data.getData(), data.getSize());
    if (! e.isReady())
        return juce::Result::fail ("This model was refused: " + e.error + ".");
    for (const auto& b : builtIn)
        if (b.task == e.task && b.place == e.place && b.generation > e.generation)
            return juce::Result::fail ("This model (" + e.name + " v" + e.version + ") is older than the one inside the plug-in, " + b.name + " v" + b.version + ", and would not be used.");
    if (const auto r = folder().createDirectory(); r.failed())
        return r;
    const auto target = fileOf (e.task, e.place);
    juce::TemporaryFile temporary (target); // the old file stays until the new one is complete
    if (! temporary.getFile().replaceWithData (data.getData(), data.getSize()) || ! temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("The model cannot be written to " + folder().getFullPathName() + ".");
    refresh();
    return juce::Result::ok();
}

void ModelStore::restore (const juce::String& task, Place place)
{
    if (find (task) != nullptr)
        fileOf (task, place).deleteFile();
    refresh();
}

} // namespace zygote::models
