#pragma once

#include "Models/ModelStore.h"
#include "UI/Theme.h"

namespace zygote::ui
{
/** The networks of the plug-in: what each one is for, where it comes from, how it was checked. A newer version can be
    installed from a file, and the built-in one restored. */
class ModelsView final : public juce::Component
{
public:
    explicit ModelsView (models::ModelStore& s);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Called by the timer of the editor: another instance may have changed the store. */
    void refresh();

private:
    struct Line
    {
        juce::String name, use, state, size, trained, details;
        juce::Colour colour;
        juce::String task; // empty: compiled into the module
        bool ready = true, installed = false;
    };
    void rebuild();
    [[nodiscard]] juce::Rectangle<int> lineArea (int i) const { return rows.withHeight (lineHeight).translated (0, i * lineHeight); }

    models::ModelStore& store;
    std::vector<Line> lines;
    int selected = 0, seen = -1, lineHeight = 24;
    juce::Rectangle<int> rows, details;
    juce::TextButton install { "INSTALL A MODEL..." }, restore { "BUILT-IN VERSION" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
};

} // namespace zygote::ui
