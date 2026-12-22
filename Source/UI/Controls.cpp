#include "UI/Controls.h"

#include "Parameters/ParameterHelp.h"
#include "Parameters/ParameterLayout.h"

namespace zygote::ui
{
using repair::Param;

namespace
{
void setUpLabel (juce::Label& l, const juce::String& text, juce::Justification j)
{
    l.setText (text.toUpperCase(), juce::dontSendNotification);
    l.setJustificationType (j);
    l.setFont (font (11.5f));
    l.setMinimumHorizontalScale (0.65f);
    l.setInterceptsMouseClicks (false, false);
}
}

Knob::Knob (State& state, Param parameter, juce::Colour colour, const juce::String& name)
{
    const auto& info = repair::paramInfo (parameter);
    const auto help = juce::String (params::helpFor (parameter));
    setUpLabel (label, name.isNotEmpty() ? name : juce::String (info.name), juce::Justification::centred);
    addAndMakeVisible (label);

    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 18);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    slider.setTooltip (help);
    slider.setTitle (params::hostName (parameter));
    slider.setDescription (help);
    slider.setWantsKeyboardFocus (true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityModeParameters (0.8, 1, 0.05, true, juce::ModifierKeys::shiftModifier);
    addAndMakeVisible (slider);

    const auto id = params::idOf (parameter);
    attachment = std::make_unique<State::SliderAttachment> (state, id, slider);
    if (auto* p = state.getParameter (id))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (juce::jlimit (13, 18, r.getHeight() / 6)));
    slider.setBounds (r);
}

Toggle::Toggle (State& state, Param parameter, const juce::String& text)
{
    const auto help = juce::String (params::helpFor (parameter));
    button.setButtonText (text);
    button.setTooltip (help);
    button.setTitle (params::hostName (parameter));
    button.setDescription (help);
    addAndMakeVisible (button);
    attachment = std::make_unique<State::ButtonAttachment> (state, params::idOf (parameter), button);
}

LatchButton::LatchButton (State& state, Param parameter, const juce::String& text, juce::Colour colour)
{
    const auto help = juce::String (params::helpFor (parameter));
    button.setButtonText (text);
    button.setClickingTogglesState (true);
    button.setTooltip (help);
    button.setTitle (params::hostName (parameter));
    button.setDescription (help);
    button.setColour (juce::TextButton::buttonOnColourId, colour);
    addAndMakeVisible (button);
    attachment = std::make_unique<State::ButtonAttachment> (state, params::idOf (parameter), button);
}

void LatchButton::resized()
{
    const auto r = getLocalBounds();
    button.setBounds (compact ? r : r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 10, 96), juce::jmin (r.getHeight(), 28)));
}

ChoiceBox::ChoiceBox (State& state, Param parameter, const juce::String& name)
{
    const auto& info = repair::paramInfo (parameter);
    const auto help = juce::String (params::helpFor (parameter)), id = params::idOf (parameter);
    setUpLabel (label, name.isNotEmpty() ? name : juce::String (info.name), juce::Justification::centred);
    addAndMakeVisible (label);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
        box.addItemList (choice->choices, 1);
    box.setTooltip (help);
    box.setTitle (params::hostName (parameter));
    box.setDescription (help);
    addAndMakeVisible (box);
    attachment = std::make_unique<State::ComboBoxAttachment> (state, id, box);
}

void ChoiceBox::resized()
{
    auto r = getLocalBounds();
    if (sideBySide)
    {
        label.setJustificationType (juce::Justification::centredRight);
        label.setBounds (r.removeFromLeft (juce::jmin (r.getWidth() / 2, 78)));
        box.setBounds (r.withSizeKeepingCentre (r.getWidth() - 6, juce::jmin (r.getHeight(), 24)));
        return;
    }
    label.setBounds (r.removeFromTop (juce::jlimit (13, 18, r.getHeight() / 6)));
    box.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 6, 150), juce::jmin (r.getHeight(), 26)));
}

std::unique_ptr<juce::Component> makeControl (State& state, Param parameter, juce::Colour colour)
{
    const auto& info = repair::paramInfo (parameter);
    switch (info.unit)
    {
        case repair::Unit::Choice: return std::make_unique<ChoiceBox> (state, parameter);
        case repair::Unit::Toggle:
            return std::make_unique<LatchButton> (state, parameter, juce::String (info.name).toUpperCase(), colour);
        default: break;
    }
    return std::make_unique<Knob> (state, parameter, colour);
}

} // namespace zygote::ui
