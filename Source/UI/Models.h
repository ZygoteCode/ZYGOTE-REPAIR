#pragma once

#include "Models/ModelStore.h"
#include "UI/Controls.h"
#include "UI/Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace zygote::ui
{
/** The networks of the plug-in: one row per task, with a network for each quality and the one of version 0.1 (those of 0.2 that have a successor are not listed); where each comes from
    and how it was checked. A newer version can be installed from a file, and the built-in one restored. */
class ModelsView final : public juce::Component
{
public:
    ModelsView (models::ModelStore& s, juce::AudioProcessorValueTreeState& state);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Called by the timer of the editor: another instance may have changed the store. */
    void refresh();

private:
    static constexpr int kPlaces = 4;
    struct Cell
    {
        juce::String text, details;
        bool there = false, ready = true, installed = false;
        int generation = 0;
    };
    struct Row
    {
        juce::String name, task; // no task: nothing can be installed there
        juce::Colour colour;
        bool compiled = false, always = false; // compiled into the module: into every version, or only into the current one
        std::array<Cell, (std::size_t) kPlaces> cells;
    };
    void rebuild();
    void describe (Row& row, const models::Entry& e) const;
    void select (int row, int place);
    [[nodiscard]] juce::Rectangle<int> rowArea (int i) const { return table.withHeight (rowHeight).translated (0, i * rowHeight); }
    [[nodiscard]] juce::Rectangle<int> cellArea (int i, int place) const;
    [[nodiscard]] const Cell& chosen() const { return rows[(std::size_t) row].cells[(std::size_t) place]; }

    models::ModelStore& store;
    std::vector<Row> rows;
    int row = 0, place = 1, seen = -1, rowHeight = 26;
    int shownVersion = 0;
    std::atomic<float>* version = nullptr;
    juce::Rectangle<int> table, details;
    ChoiceBox versions;
    juce::TextButton install { "INSTALL A MODEL..." }, restore { "BUILT-IN VERSION" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
};

} // namespace zygote::ui
