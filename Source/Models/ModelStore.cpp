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
const Task kTasks[] = { { "noise", { ModuleId::DeNoise } }, { "reverb", { ModuleId::DeReverb } }, { "wind", { ModuleId::DeWind, ModuleId::DePlosive } }, { "bleed", { ModuleId::DeBleed } } };

const Task* find (const juce::String& name)
{
    for (const auto& t : kTasks)
        if (name == t.name)
            return &t;
    return nullptr;
}
} // namespace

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
    const auto info = juce::JSON::parse (juce::String::fromUTF8 (e.weights->description.data(), (int) e.weights->description.size()));
    e.name = info.getProperty ("id", e.task).toString();
    e.version = info.getProperty ("version", "1").toString();
    e.licence = info.getProperty ("licence", {}).toString();
    e.rooms = info.getProperty ("rooms", {}).toString();
    e.benchmark = info.getProperty ("benchmark", {}).toString();
    e.steps = (int) info.getProperty ("steps", 0);
    e.minutes = (double) info.getProperty ("minutes", 0.0);
    if (const auto* sources = info.getProperty ("data", {}).getDynamicObject())
        for (const auto& p : sources->getProperties())
            e.data << (e.data.isEmpty() ? "" : "; ") << p.name.toString() << ": " << p.value.toString();
    e.parameters = e.weights->parameters;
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
    for (const auto& t : kTasks)
    {
        const Entry* own = nullptr;
        for (const auto& b : builtIn)
            if (b.task == t.name)
                own = &b;
        Entry chosen;
        if (own != nullptr)
            chosen = *own;
        const auto file = folder().getChildFile (juce::String (t.name) + ".zrn");
        if (file.existsAsFile())
        {
            juce::MemoryBlock data;
            auto e = file.loadFileAsData (data) ? read (data.getData(), data.getSize()) : Entry();
            if (e.isReady() && e.task == t.name)
            {
                e.installed = true;
                chosen = std::move (e);
            }
            else
                chosen.error = "The installed file was refused: " + (e.error.isEmpty() ? juce::String ("it cannot be read") : e.error);
        }
        if (chosen.isReady() || chosen.error.isNotEmpty())
        {
            chosen.task = t.name;
            list.push_back (std::move (chosen));
        }
    }
    changes.fetch_add (1, std::memory_order_relaxed);
}

std::array<std::shared_ptr<const repair::NetworkModel>, repair::kNumModules> ModelStore::networks() const
{
    std::array<std::shared_ptr<const repair::NetworkModel>, repair::kNumModules> n {};
    for (const auto& e : list)
        if (const auto* t = find (e.task))
            for (const auto m : t->modules)
                n[(std::size_t) m] = e.weights;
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
    const auto target = folder().getChildFile (e.task + ".zrn");
    juce::TemporaryFile temporary (target); // the old file stays until the new one is complete
    if (! temporary.getFile().replaceWithData (data.getData(), data.getSize()) || ! temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("The model cannot be written to " + folder().getFullPathName() + ".");
    refresh();
    return juce::Result::ok();
}

void ModelStore::restore (const juce::String& task)
{
    if (find (task) != nullptr)
        folder().getChildFile (task + ".zrn").deleteFile();
    refresh();
}

} // namespace zygote::models
