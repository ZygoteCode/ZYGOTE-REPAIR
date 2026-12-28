#include "UI/Rack.h"

#include "Parameters/ParameterHelp.h"
#include "Parameters/ParameterLayout.h"

namespace zygote::ui
{
using repair::Common;
using repair::commonParam;
using repair::ModuleId;
using repair::Param;

ModuleCard::ModuleCard (State& s, ModuleId m) : state (s), module (m)
{
    on = state.getParameter (params::idOf (commonParam (m, Common::On)));
    solo = state.getParameter (params::idOf (commonParam (m, Common::Solo)));
    bypass = state.getParameter (params::idOf (commonParam (m, Common::Bypass)));
    lane = state.getParameter (params::idOf (commonParam (m, Common::Lane)));
    for (auto* p : { on, solo, bypass, lane })
        if (p != nullptr)
            p->addListener (this);
    setTooltip (juce::String (params::helpFor (m)) + "\nClick the round switch to turn it on, the card to open its controls.");
    setTitle (juce::String (repair::moduleName (m)) + " module");
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

ModuleCard::~ModuleCard()
{
    for (auto* p : { on, solo, bypass, lane })
        if (p != nullptr)
            p->removeListener (this);
    cancelPendingUpdate();
}

bool ModuleCard::isOn() const { return on != nullptr && on->getValue() >= 0.5f; }

void ModuleCard::toggleOn()
{
    if (on == nullptr)
        return;
    on->beginChangeGesture();
    on->setValueNotifyingHost (isOn() ? 0.0f : 1.0f);
    on->endChangeGesture();
}

void ModuleCard::setSelected (bool s)
{
    if (selected != s)
    {
        selected = s;
        repaint();
    }
}

void ModuleCard::update (const repair::RepairEngine::Telemetry& t)
{
    const auto i = (std::size_t) module;
    const float r = t.active[i] ? t.reductionDb[i] : 0.0f, a = t.active[i] ? t.activity[i] : 0.0f;
    if (std::abs (r - reduction) > 0.05f || std::abs (a - activity) > 0.01f)
    {
        reduction = r;
        activity = a;
        repaint();
    }
}

void ModuleCard::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition()))
        return;
    if (powerArea().contains (e.position))
        toggleOn();
    else if (onSelect)
        onSelect();
}

bool ModuleCard::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::returnKey && onSelect)
    {
        onSelect();
        return true;
    }
    if (k == juce::KeyPress::spaceKey)
    {
        toggleOn();
        return true;
    }
    return false;
}

void ModuleCard::paint (juce::Graphics& g)
{
    const auto colour = colourOf (module);
    const bool lit = isOn(), quiet = bypass != nullptr && bypass->getValue() >= 0.5f;
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (selected ? colours::panelRaised.brighter (0.12f) : (isMouseOver() ? colours::panelRaised : colours::panel));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (selected ? colour : (hasKeyboardFocus (false) ? colours::textSecondary : colours::panelEdge));
    g.drawRoundedRectangle (r, 6.0f, selected ? 1.6f : 1.0f);

    // Power switch.
    const auto p = powerArea().getCentre();
    if (lit)
    {
        g.setColour (colour.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (20.0f, 20.0f).withCentre (p));
    }
    g.setColour (lit ? (quiet ? colours::textMuted : colour) : colours::metalDark);
    g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (p), 1.8f);
    if (lit)
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (p));

    auto text = r.withTrimmedLeft (34.0f).withTrimmedRight (6.0f);
    auto bottom = text.removeFromBottom (12.0f);
    g.setFont (font (12.5f, true));
    g.setColour (lit ? colours::textPrimary : colours::textMuted);
    auto line = text.withTrimmedTop (3.0f);
    const auto value = lit ? (quiet ? juce::String ("BYP") : (reduction > 0.05f ? "-" + juce::String (reduction, 1) : juce::String ("0.0"))) : juce::String();
    if (value.isNotEmpty())
    {
        g.setFont (font (11.0f));
        g.setColour (quiet ? colours::warning : colours::textSecondary);
        g.drawText (value, line.removeFromRight (34.0f), juce::Justification::centredRight);
        g.setFont (font (12.5f, true));
        g.setColour (colours::textPrimary);
    }
    g.drawFittedText (juce::String (repair::moduleName (module)).toUpperCase(), line.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);

    // Activity, lane and solo.
    const int laneIndex = lane != nullptr ? juce::roundToInt (lane->convertFrom0to1 (lane->getValue())) : 0;
    const bool alone = solo != nullptr && solo->getValue() >= 0.5f;
    if (lit && (laneIndex > 0 || alone))
    {
        g.setFont (font (9.5f, true));
        g.setColour (alone ? colours::meterMid : colours::textSecondary);
        g.drawText (alone ? "SOLO" : (laneIndex == 1 ? "LANE A" : "LANE B"), bottom.removeFromRight (36.0f), juce::Justification::centredRight);
    }
    auto bar = bottom.withSizeKeepingCentre (bottom.getWidth(), 3.0f).withY (bottom.getY() + 3.0f);
    g.setColour (colours::panelEdge);
    g.fillRoundedRectangle (bar, 1.5f);
    if (lit && activity > 0.0f)
    {
        g.setColour (colour);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (3.0f, bar.getWidth() * juce::jlimit (0.0f, 1.0f, activity))), 1.5f);
    }
}

// ---- controls of one module -------------------------------------------------------------------------------

ModulePanel::ModulePanel (State& s, ModuleId m)
    : state (s),
      module (m),
      power (s, commonParam (m, Common::On), juce::String (repair::moduleName (m)).toUpperCase()),
      inGain (s, commonParam (m, Common::In), colours::metalLight, "In"),
      outGain (s, commonParam (m, Common::Out), colours::metalLight, "Out"),
      mix (s, commonParam (m, Common::Mix), colours::metalLight, "Mix"),
      solo (s, commonParam (m, Common::Solo), "SOLO", colours::meterMid),
      bypass (s, commonParam (m, Common::Bypass), "BYPASS", colours::warning),
      listen (s, commonParam (m, Common::Listen), "Listen"),
      channels (s, commonParam (m, Common::Channels), "Channels"),
      lane (s, commonParam (m, Common::Lane), "Lane")
{
    setTitle (juce::String (repair::moduleName (m)) + " controls");
    for (int i = 0; i < repair::kNumParams; ++i)
    {
        const auto p = (Param) i;
        if (repair::paramInfo (p).module != m)
            continue;
        bool shared = false;
        for (int c = 0; c < (int) Common::Count; ++c)
            shared = shared || commonParam (m, (Common) c) == p;
        if (shared)
            continue;
        controls.push_back (makeControl (s, p, colourOf (m)));
        parameters.push_back (p);
        addAndMakeVisible (*controls.back());
    }
    columns = juce::jmax (6, ((int) controls.size() + 1) / 2);
    solo.compact = bypass.compact = true;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &power, &inGain, &outGain, &mix, &solo, &bypass, &listen, &channels, &lane })
        addAndMakeVisible (c);
}

void ModulePanel::refresh (bool alone)
{
    repair::ParamSet now;
    for (int i = 0; i < repair::kNumParams; ++i)
        if (repair::paramInfo ((Param) i).module == module)
            now[(Param) i] = state.getRawParameterValue (repair::paramInfo ((Param) i).id)->load();
    now[Param::Content] = alone ? 1.0f : 0.0f; // the reason does not matter here
    for (const auto p : { Param::Quality, Param::Networks })
        now[p] = state.getRawParameterValue (repair::paramInfo (p).id)->load();
    for (std::size_t i = 0; i < controls.size(); ++i)
    {
        const float alpha = repair::inUse (parameters[i], now) ? 1.0f : 0.32f;
        if (! juce::approximatelyEqual (controls[i]->getAlpha(), alpha))
            controls[i]->setAlpha (alpha);
    }
}

void ModulePanel::setStatus (const juce::String& text)
{
    if (status != text)
    {
        status = text;
        repaint (0, 0, getWidth(), 34);
    }
}

void ModulePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawPanel (g, r);
    g.setColour (colourOf (module));
    g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 9.0f, 4.0f, 18.0f), 2.0f);
    g.setFont (font (12.5f));
    g.setColour (colours::textSecondary);
    g.drawFittedText (params::helpFor (module), juce::Rectangle<int> (212, 6, juce::jmax (100, getWidth() - 480), 24), juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (colours::textPrimary);
    g.setFont (font (12.5f, true));
    g.drawText (status, juce::Rectangle<int> (getWidth() - 262, 6, 250, 24), juce::Justification::centredRight);
    const float x = (float) getWidth() - 292.0f;
    g.setColour (colours::panelEdge);
    g.drawVerticalLine (juce::roundToInt (x), 40.0f, r.getBottom() - 10.0f);
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    power.setBounds (r.removeFromTop (26).withTrimmedLeft (14).withWidth (180));
    r.removeFromTop (4);
    auto shared = r.removeFromRight (278);
    r.removeFromRight (10);

    // Shared controls: three knobs above, lists and buttons below.
    auto top = shared.removeFromTop (juce::roundToInt ((float) shared.getHeight() * 0.52f));
    const int kw = top.getWidth() / 3;
    inGain.setBounds (top.removeFromLeft (kw));
    outGain.setBounds (top.removeFromLeft (kw));
    mix.setBounds (top);
    shared.removeFromTop (4);
    auto lists = shared.removeFromTop (juce::jmin (46, shared.getHeight() - 30));
    const int lw = lists.getWidth() / 3;
    listen.setBounds (lists.removeFromLeft (lw));
    channels.setBounds (lists.removeFromLeft (lw));
    lane.setBounds (lists);
    shared.removeFromTop (6);
    auto keys = shared.removeFromTop (juce::jmin (26, shared.getHeight()));
    solo.setBounds (keys.removeFromLeft (keys.getWidth() / 2).reduced (4, 0));
    bypass.setBounds (keys.reduced (4, 0));

    const int n = (int) controls.size(), rows = (n + columns - 1) / columns;
    const float cw = (float) r.getWidth() / (float) columns, ch = (float) r.getHeight() / (float) juce::jmax (1, rows);
    for (int i = 0; i < n; ++i)
        controls[(std::size_t) i]->setBounds (juce::Rectangle<float> ((float) r.getX() + cw * (float) (i % columns), (float) r.getY() + ch * (float) (i / columns), cw, ch).reduced (2.0f, 1.0f).toNearestInt());
}

juce::String statusText (ModuleId module, const repair::RepairEngine::Telemetry& t)
{
    const auto i = (std::size_t) module;
    if (! t.active[i])
        return {};
    if (t.alone[i] == repair::RepairEngine::Alone::NoModel)
        return "No model: signal processing at work";
    if (t.alone[i] == repair::RepairEngine::Alone::OtherContent)
        return "Not a voice: signal processing at work";
    if (t.alone[i] == repair::RepairEngine::Alone::LiveQuality)
        return module == ModuleId::DeClip ? "Live quality: the autoregressive method at work" : "Live quality: the small detector at work";
    if (t.alone[i] == repair::RepairEngine::Alone::NoReference)
        return "No side-chain: connect it, or choose Neural";
    const float v = t.value[i];
    switch (module)
    {
        case ModuleId::DeClip: return v > -100.0f ? "Clipping level " + juce::String (v, 1) + " dB" : juce::String ("No clipping found");
        case ModuleId::DeHum: return v > 0.0f ? "Hum at " + juce::String (v, 2) + " Hz" : juce::String ("No hum found");
        case ModuleId::DeWind:
            if (v < 0.0f)
                return t.activity[i] > 0.3f ? "Wind " + juce::String (juce::roundToInt (v)) + " dB" : juce::String ("No wind found");
            break;
        case ModuleId::DeNoise: return "Noise " + juce::String (juce::roundToInt (v)) + " dB";
        case ModuleId::DeReverb:
            if (v > 0.0f)
                return "Decay " + juce::String (v, 2) + " s";
            break;
        case ModuleId::DeBleed: return v > 0.0f ? juce::String (juce::roundToInt (v)) + " spectra learned" : juce::String();
        default: break;
    }
    return t.reductionDb[i] > 0.05f ? "-" + juce::String (t.reductionDb[i], 1) + " dB" : juce::String();
}

} // namespace zygote::ui
