#pragma once

#include "UI/Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace zygote::ui
{
using State = juce::AudioProcessorValueTreeState;

/** Rotary control of a parameter: name, value, tooltip, keyboard focus, double-click to reset, Shift for fine steps. */
class Knob final : public juce::Component
{
public:
    Knob (State& state, repair::Param parameter, juce::Colour colour, const juce::String& name = {});
    void resized() override;

    juce::Slider slider;

private:
    juce::Label label;
    std::unique_ptr<State::SliderAttachment> attachment;
};

/** Switch of a boolean parameter. */
class Toggle final : public juce::Component
{
public:
    Toggle (State& state, repair::Param parameter, const juce::String& text);
    void resized() override { button.setBounds (getLocalBounds()); }

    juce::ToggleButton button;

private:
    std::unique_ptr<State::ButtonAttachment> attachment;
};

/** Button that stays lit while a boolean parameter is on (LEARN, SOLO, BYPASS). */
class LatchButton final : public juce::Component
{
public:
    LatchButton (State& state, repair::Param parameter, const juce::String& text, juce::Colour colour);
    void resized() override;

    juce::TextButton button;
    bool compact = false;

private:
    std::unique_ptr<State::ButtonAttachment> attachment;
};

/** Name and list of a choice parameter. */
class ChoiceBox final : public juce::Component
{
public:
    ChoiceBox (State& state, repair::Param parameter, const juce::String& name = {});
    void resized() override;

    juce::ComboBox box;
    bool sideBySide = false; // name to the left of the list

private:
    juce::Label label;
    std::unique_ptr<State::ComboBoxAttachment> attachment;
};

/** The control that suits a parameter: knob, list, switch. */
[[nodiscard]] std::unique_ptr<juce::Component> makeControl (State& state, repair::Param parameter, juce::Colour colour);

} // namespace zygote::ui
