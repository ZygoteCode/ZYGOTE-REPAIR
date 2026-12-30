#pragma once

#include "DSP/Engine/Parameters.h"
#include "DSP/Modules/Module.h"
#include "DSP/Neural/Network.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace zygote::models
{
/** What a network is for within its task: a quality of the plug-in, or the network of version 0.1, which served all of them. */
enum class Place
{
    Live = 0,
    Balanced,
    Studio,
    Classic
};
[[nodiscard]] const char* nameOf (Place p) noexcept;

/** One network and where it comes from. */
struct Entry
{
    Place place = Place::Balanced;
    juce::String task, name, version, licence, data, rooms, hash, benchmark, error; // error: why a file was refused
    juce::String modules;                                                            // who uses it
    int parameters = 0, bytes = 0, steps = 0, generation = 0; // NetworkModel::generation
    double minutes = 0.0;
    bool installed = false; // a file of the user replaces the built-in version
    std::shared_ptr<const repair::NetworkModel> weights; // of a file; those of a built-in network are read when somebody wants them (ModelStore::weightsOf)
    const void* inside = nullptr;                        // a built-in one
    [[nodiscard]] bool isReady() const noexcept { return weights != nullptr || inside != nullptr; }
};

/** The networks of the plug-in (ZAME): built into the binary, and optionally newer versions from files. Shared by all instances of a process. Every task has a network for each quality; those of
    versions 0.1 to 0.3 are there as well, so that sessions saved with them sound the same. A model is used only after its hash, its structure and its own test frames have been checked;
    a refused file never replaces a working model, and the built-in version can be restored at any time.
    Of a built-in network only the head is read when the plug-in opens: what it is for and where it comes from. Its weights are read and checked when a session wants them, once for all
    instances, and given back when nobody uses them any more. More than half of the files are for sessions of earlier versions, and most people have none of those.

    Lists and files belong to the message thread. networks(), weightsOf() and generation() may be called from any thread but the audio thread: some hosts prepare their plug-ins on threads of
    their own. The audio thread sees weights through RepairEngine::setNetwork. */
class ModelStore
{
public:
    ModelStore();

    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return list; }
    /** What earlier versions had where there is something newer now. */
    [[nodiscard]] const std::vector<Entry>& earlier() const noexcept { return before; }
    /** Weights for every module that has a network. version: a value of Param::Networks (0 those of today, 1 to 3 those of versions 0.1 to 0.3). The first call for a version reads and checks them,
        on several threads: that takes a moment, so not while the audio thread waits. */
    [[nodiscard]] std::array<repair::NetworkSet, repair::kNumModules> networks (int version) const;
    /** The weights of one entry, read and checked if nobody uses them yet. Null if there are none, or if they are damaged. */
    [[nodiscard]] std::shared_ptr<const repair::NetworkModel> weightsOf (const Entry& e) const;
    /** How many built-in networks are in memory now. */
    [[nodiscard]] int inMemory() const;
    static constexpr int kCurrent = 0, kVersion01 = 1, kVersion02 = 2, kVersion03 = 3;

    /** Checks a file and, if it is sound, uses it from now on instead of the built-in version of the same task and place. */
    juce::Result install (const juce::File& file);
    /** Back to the built-in version. */
    void restore (const juce::String& task, Place place);
    /** Raised by every change: the instances compare it and take the new weights. Read before networks(): a change in between is then seen as one. */
    [[nodiscard]] int generation() const noexcept { return changes.load (std::memory_order_acquire); }

    [[nodiscard]] static juce::File folder();
    /** Tests only: another folder for installed models. */
    static void setFolderOverride (const juce::File& f);

private:
    static Entry read (const void* data, std::size_t size);
    static Entry readHead (const void* data, std::size_t size);
    [[nodiscard]] static juce::File fileOf (const juce::String& task, Place place);
    void refresh();
    /** Which network a task has in every place of a NetworkSet; null for none. */
    using Choice = std::array<const Entry*, std::tuple_size_v<repair::NetworkSet>>;
    [[nodiscard]] Choice choose (const juce::String& task, int version) const;

    std::vector<Entry> builtIn, list, before;
    mutable std::map<const void*, std::weak_ptr<const repair::NetworkModel>> loaded; // by Entry::inside
    juce::CriticalSection door;                                                      // to `loaded`, and to `list` and `before` where they change
    std::atomic<int> changes { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModelStore)
};

} // namespace zygote::models
