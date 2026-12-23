#pragma once

#include "PluginProcessor/PluginProcessor.h"
#include "UI/Theme.h"

namespace zygote::ui
{
/** The repair assistant: listens, measures, proposes, explains. On the left what to do next, on the right one row per defect
    with its severity before and after, the measured figure and the reason for the settings. Nothing changes in the plug-in
    before APPLY, and every proposal can be left out. */
class AssistantView final : public juce::Component
{
public:
    explicit AssistantView (ZygoteRepairProcessor& p);
    ~AssistantView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    /** Called by the timer of the editor. */
    void refresh();

    /** Opens the module of a row. */
    std::function<void (repair::ModuleId)> onSelect;
    /** Asks for a name and stores the settings as a preset. */
    std::function<void()> onSave;

private:
    class Row;
    void analyse();
    void apply();
    void show();

    ZygoteRepairProcessor& processor;
    juce::TextButton go { "ANALYSE" }, use { "APPLY" }, save { "SAVE AS PRESET" };
    std::vector<std::unique_ptr<Row>> rows;
    std::unique_ptr<repair::AssistantReport> report;
    juce::Rectangle<int> side, list;
    juce::String heading, message, absent;
    float progress = 0.0f;
    bool running = false, applied = false;
};

} // namespace zygote::ui
