#pragma once

#include "DSP/Engine/Parameters.h"
#include "DSP/Modules/Module.h"
#include "DSP/Neural/Network.h"

#include <juce_core/juce_core.h>

#include <atomic>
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
    int parameters = 0, bytes = 0, steps = 0;
    double minutes = 0.0;
    bool installed = false; // a file of the user replaces the built-in version
    std::shared_ptr<const repair::NetworkModel> weights;
    [[nodiscard]] bool isReady() const noexcept { return weights != nullptr; }
};

/** The networks of the plug-in (ZAME): built into the binary, and optionally newer versions from files. Read once per process and
    shared by all instances. Every task has a network for each quality, and the one of version 0.1, so that sessions saved with
    that version sound the same. A model is used only after its hash, its structure and its own test frames have been checked;
    a refused file never replaces a working model, and the built-in version can be restored at any time.

    Message thread only; the audio thread sees weights through RepairEngine::setNetwork. */
class ModelStore
{
public:
    ModelStore();

    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return list; }
    /** Weights for every module that has a network. classic: those of version 0.1. */
    [[nodiscard]] std::array<repair::NetworkSet, repair::kNumModules> networks (bool classic) const;

    /** In Studio two networks answer for this task: the newer one, and that of version 0.1, which was trained in another way and errs in
        other places. A file that somebody installed works alone. */
    [[nodiscard]] bool hasPartner (const juce::String& task) const;

    /** Checks a file and, if it is sound, uses it from now on instead of the built-in version of the same task and place. */
    juce::Result install (const juce::File& file);
    /** Back to the built-in version. */
    void restore (const juce::String& task, Place place);
    /** Raised by every change: the instances compare it and take the new weights. */
    [[nodiscard]] int generation() const noexcept { return changes.load (std::memory_order_relaxed); }

    [[nodiscard]] static juce::File folder();
    /** Tests only: another folder for installed models. */
    static void setFolderOverride (const juce::File& f);

private:
    static Entry read (const void* data, std::size_t size);
    [[nodiscard]] static juce::File fileOf (const juce::String& task, Place place);
    void refresh();

    std::vector<Entry> builtIn, list;
    std::atomic<int> changes { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModelStore)
};

} // namespace zygote::models
