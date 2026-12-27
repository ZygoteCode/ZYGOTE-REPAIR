#include "Models/ModelStore.h"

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
    const auto info = juce::JSON::parse (juce::String::fromUTF8 (e.weights->description.data(), (int) e.weights->description.size()));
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
    e.parameters = e.weights->parameters;
    e.generation = e.weights->generation;
    e.bytes = (int) size;
    std::uint64_t hash = 0;
    std::memcpy (&hash, static_cast<const char*> (data) + size - 8, 8);
    e.hash = juce::String::toHexString ((juce::int64) hash).paddedLeft ('0', 16);
    if (const auto* t = find (e.task))
        for (const auto m : t->modules)
            e.modules << (e.modules.isEmpty() ? "" : ", ") << repair::moduleName (m);
    else
    {
        e.error = "for a task this version does not know (" + e.task + ")";
        e.weights = nullptr;
    }
    return e;
}

ModelStore::ModelStore()
{
#if ZYGOTE_HAS_MODELS
    for (int i = 0; i < ZygoteRepairModels::namedResourceListSize; ++i)
    {
        int size = 0;
        if (const char* data = ZygoteRepairModels::getNamedResource (ZygoteRepairModels::namedResourceList[i], size))
        {
            auto e = read (data, (std::size_t) size);
            jassert (e.isReady()); // the test suite checks every built-in model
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
    list.clear();
    before.clear();
    for (const auto& t : kTasks)
        for (const auto place : kPlaces)
        {
            Entry chosen;
            for (const auto& b : builtIn)
                if (b.task == t.name && b.place == place && b.generation >= chosen.generation)
                    chosen = b;
            for (const auto& b : builtIn)
                if (b.task == t.name && b.place == place && b.generation < chosen.generation)
                    before.push_back (b);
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
                    chosen = std::move (e);
                }
                else
                    chosen.error = "The installed file was refused: " + (e.error.isEmpty() ? juce::String (e.isReady() ? "it belongs to another place" : "it cannot be read") : e.error);
            }
            if (chosen.isReady() || chosen.error.isNotEmpty())
            {
                chosen.task = t.name;
                chosen.place = place;
                list.push_back (std::move (chosen));
            }
        }
    changes.fetch_add (1, std::memory_order_relaxed);
}

std::array<repair::NetworkSet, repair::kNumModules> ModelStore::networks (int version) const
{
    const bool classic = version == kVersion01;
    std::array<repair::NetworkSet, repair::kNumModules> n {};
    for (const auto& t : kTasks)
    {
        repair::NetworkSet set;
        std::shared_ptr<const repair::NetworkModel> old;
        for (const auto& e : list)
            if (e.task == t.name)
                (e.place == Place::Classic ? old : set[(std::size_t) e.place]) = e.weights;
        if (version == kVersion02)
        {
            // What came later has to go, also where that version had no network of its own.
            for (auto& w : set)
                if (w != nullptr && w->generation > 2)
                    w = nullptr;
            for (const auto& e : before)
                if (e.task == t.name && e.place != Place::Classic)
                    set[(std::size_t) e.place] = e.weights;
        }
        if (juce::String (t.name) == "music")
        {
            if (! classic)
                for (const auto m : t.modules)
                    n[(std::size_t) m][repair::kForMusic] = set[1];
            continue;
        }
        // The network of version 0.1 served every quality from the place of Balanced. A quality without a network of its own keeps it.
        if (classic)
            set = { nullptr, old, nullptr, nullptr };
        else
        {
            if (set[0] == nullptr)
                set[0] = old;
            if (set[1] == nullptr)
                set[1] = old;
        }
        if (version == kCurrent && juce::String (t.name) == "mouth")
            continue; // since 0.3 the module finds a click with the small network inside it and rebuilds the samples
        for (const auto m : t.modules)
            n[(std::size_t) m] = set;
    }
    return n;
}

juce::Result ModelStore::install (const juce::File& file)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data))
        return juce::Result::fail ("The file cannot be read.");
    const auto e = read (data.getData(), data.getSize());
    if (! e.isReady())
        return juce::Result::fail ("This model was refused: " + e.error + ".");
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
