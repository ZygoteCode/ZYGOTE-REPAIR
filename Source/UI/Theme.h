#pragma once

#include "DSP/Engine/Parameters.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace zygote::ui
{
/** Visual identity shared with ZYGOTE COMP: dark graphite, restrained metal, one colour per module. Text colours keep at
    least 7:1 contrast against the panels. Colour never carries a meaning alone: every module also shows its name. */
namespace colours
{
    inline const juce::Colour background    { 0xff15171b };
    inline const juce::Colour panel         { 0xff1d2026 };
    inline const juce::Colour panelRaised   { 0xff252930 };
    inline const juce::Colour panelEdge     { 0xff32373f };
    inline const juce::Colour metalLight    { 0xffc9ced6 };
    inline const juce::Colour metalDark     { 0xff4a5059 };
    inline const juce::Colour textPrimary   { 0xffe8eaee };
    inline const juce::Colour textSecondary { 0xffa3aab5 };
    inline const juce::Colour textMuted     { 0xff7d8590 };
    inline const juce::Colour accent        { 0xff62c6e4 };
    inline const juce::Colour good          { 0xff5fd394 };
    inline const juce::Colour warning       { 0xffe8615a };
    inline const juce::Colour meterLow      { 0xff4fbf8a };
    inline const juce::Colour meterMid      { 0xffe2c24f };
    inline const juce::Colour meterHigh     { 0xffe8615a };
} // namespace colours

inline juce::Colour colourOf (repair::ModuleId m)
{
    using repair::ModuleId;
    switch (m)
    {
        case ModuleId::DeClip: return juce::Colour (0xffe8615a);
        case ModuleId::DeClick: return juce::Colour (0xfff08a4b);
        case ModuleId::DeCrackle: return juce::Colour (0xfff0aa3c);
        case ModuleId::DeHum: return juce::Colour (0xfff2d65e);
        case ModuleId::DePlosive: return juce::Colour (0xffb8d65a);
        case ModuleId::DeWind: return juce::Colour (0xff5fd394);
        case ModuleId::DeBleed: return juce::Colour (0xff4fc7b8);
        case ModuleId::DeNoise: return juce::Colour (0xff62c6e4);
        case ModuleId::DeReverb: return juce::Colour (0xff8fb8ff);
        case ModuleId::MouthDeClick: return juce::Colour (0xffad86f5);
        case ModuleId::DeBreath: return juce::Colour (0xffd68be8);
        case ModuleId::DeEss: return juce::Colour (0xfff27fb2);
        default: break;
    }
    return colours::accent;
}

inline juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions ("Segoe UI", height, bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Font displayFont (float height)
{
    return juce::Font (juce::FontOptions ("Segoe UI Semibold", height, juce::Font::plain)).withExtraKerningFactor (0.06f);
}

/** Recessed panel with a soft top highlight. */
inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner = 8.0f)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, corner);
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.035f), r.getX(), r.getY(),
                                juce::Colours::transparentWhite, r.getX(), r.getY() + r.getHeight() * 0.35f, false);
    g.setGradientFill (sheen);
    g.fillRoundedRectangle (r, corner);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

} // namespace zygote::ui
