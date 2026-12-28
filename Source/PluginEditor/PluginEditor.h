#pragma once

#include "UI/Assistant.h"
#include "UI/Controls.h"
#include "UI/Displays.h"
#include "UI/Models.h"
#include "UI/PresetBar.h"
#include "UI/Rack.h"
#include "UI/Routing.h"
#include "UI/ZygoteLookAndFeel.h"

namespace zygote
{
class ZygoteRepairProcessor;

/** The interface: header with presets and comparison, a display that can be switched, the rack of the twelve modules, and
    the controls of the selected one. */
class ZygoteRepairEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    enum class View
    {
        Overview = 0,
        Spectrogram,
        Routing,
        Performance,
        Assistant,
        Models,
        Count
    };

    explicit ZygoteRepairEditor (ZygoteRepairProcessor& p);
    ~ZygoteRepairEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void showView (View v);
    void selectModule (repair::ModuleId m);
    /** One refresh of displays and meters (timer; also called by the snapshot tool). */
    void refreshFromProcessor();

private:
    void timerCallback() override { refreshFromProcessor(); }
    void refreshHistoryButtons();
    void showVersion();

    ZygoteRepairProcessor& processor;
    ui::ZygoteLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    ui::SignalFeed feed;

    ui::PresetBar presetBar;
    juce::TextButton undoButton { "UNDO" }, redoButton { "REDO" }, slotA { "A" }, slotB { "B" }, copySlot { "A>B" };
    ui::ChoiceBox quality, content;
    ui::Toggle delta, match, bypass, ceilingOn;
    ui::Knob input, output, mix, ceiling;
    ui::LevelMeter inMeter { "IN" }, outMeter { "OUT" };

    std::array<juce::TextButton, (std::size_t) View::Count> tabs;
    ui::OverviewView overview { feed };
    ui::SpectrogramView spectrogram { feed };
    ui::RoutingView routing;
    ui::PerformanceView performance { feed };
    ui::AssistantView assistant;
    ui::ModelsView models;
    View view = View::Overview;

    std::vector<std::unique_ptr<ui::ModuleCard>> cards;
    std::vector<std::unique_ptr<ui::ModulePanel>> panels;
    repair::ModuleId selected = repair::ModuleId::DeNoise;
    juce::Rectangle<int> displayArea, stripArea;
    juce::String stripLeft, stripRight;
    int historyCount = -1, slowTick = 0, shownVersion = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZygoteRepairEditor)
};

} // namespace zygote
