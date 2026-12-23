#pragma once

#include "DSP/Engine/Parameters.h"
#include "DSP/Neural/Network.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <vector>

namespace zygote::models
{
/** One network and where it comes from. */
struct Entry
{
    juce::String task, name, version, licence, data, rooms, hash, benchmark, error; // error: why a file was refused
    juce::String modules;                                                            // who uses it
    int parameters = 0, bytes = 0, steps = 0;
    double minutes = 0.0;
    bool installed = false; // a file of the user replaces the built-in version
    std::shared_ptr<const repair::NetworkModel> weights;
    [[nodiscard]] bool isReady() const noexcept { return weights != nullptr; }
};

/** The networks of the plug-in (ZAME): built into the binary, and optionally newer versions from files. Read once per process and
    shared by all instances. A model is used only after its hash, its structure and its own test frames have been checked;
    a refused file never replaces a working model, and the built-in version can be restored at any time.

    Message thread only; the audio thread sees weights through RepairEngine::setNetwork. */
class ModelStore
{
public:
    ModelStore();

    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return list; }
    /** Weights for every module that has a network. */
    [[nodiscard]] std::array<std::shared_ptr<const repair::NetworkModel>, repair::kNumModules> networks() const;

    /** Checks a file and, if it is sound, uses it from now on instead of the built-in version of the same task. */
    juce::Result install (const juce::File& file);
    /** Back to the built-in version. */
    void restore (const juce::String& task);
    /** Raised by every change: the instances compare it and take the new weights. */
    [[nodiscard]] int generation() const noexcept { return changes.load (std::memory_order_relaxed); }

    [[nodiscard]] static juce::File folder();
    /** Tests only: another folder for installed models. */
    static void setFolderOverride (const juce::File& f);

private:
    static Entry read (const void* data, std::size_t size);
    void refresh();

    std::vector<Entry> builtIn, list;
    std::atomic<int> changes { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModelStore)
};

} // namespace zygote::models
