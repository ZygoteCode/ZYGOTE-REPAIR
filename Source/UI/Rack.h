#pragma once

#include "UI/Controls.h"
#include "UI/SignalFeed.h"

#include <functional>

namespace zygote::ui
{
/** One module in the rack: power switch, name, what it is doing right now. A click opens its controls. */
class ModuleCard final : public juce::Component, public juce::SettableTooltipClient, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    ModuleCard (State& state, repair::ModuleId module);
    ~ModuleCard() override;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
    void setSelected (bool s);
    void update (const repair::RepairEngine::Telemetry& t);
    [[nodiscard]] bool isOn() const;
    void toggleOn();

    std::function<void()> onSelect;

private:
    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override { repaint(); }
    [[nodiscard]] juce::Rectangle<float> powerArea() const { return { 6.0f, 0.0f, 26.0f, (float) getHeight() }; }

    State& state;
    const repair::ModuleId module;
    juce::RangedAudioParameter *on = nullptr, *solo = nullptr, *bypass = nullptr, *lane = nullptr;
    bool selected = false;
    float reduction = 0.0f, activity = 0.0f;
};

/** All controls of one module: its own in a grid, the shared ones (gain, mix, listen, channels, lane) beside it. */
class ModulePanel final : public juce::Component
{
public:
    ModulePanel (State& state, repair::ModuleId module);
    void paint (juce::Graphics&) override;
    void resized() override;
    /** Module specific status line (hum frequency, decay time, learned spectra ...). */
    void setStatus (const juce::String& text);
    /** Dims the controls that the other settings leave without effect. */
    /** Dims what has no effect now. alone: set to a network, but the signal processing works, so its controls count. */
    void refresh (bool alone);

private:
    State& state;
    const repair::ModuleId module;
    Toggle power;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::vector<repair::Param> parameters; // of the controls
    Knob inGain, outGain, mix;
    LatchButton solo, bypass;
    ChoiceBox listen, channels, lane;
    juce::String status;
    int columns = 8;
};

[[nodiscard]] juce::String statusText (repair::ModuleId module, const repair::RepairEngine::Telemetry& t);

} // namespace zygote::ui
