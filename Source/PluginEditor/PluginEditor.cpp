#include "PluginEditor/PluginEditor.h"

#include "PluginProcessor/PluginProcessor.h"

namespace zygote
{
using repair::ModuleId;
using repair::Param;
namespace c = ui::colours;

static constexpr const char* kModelsTip = "The networks: what they are for, where they come from, how they are checked.";

ZygoteRepairEditor::ZygoteRepairEditor (ZygoteRepairProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      presetBar (p.getPresetManager(), p.getValueTreeState(),
                 [this] {
                     for (auto* prm : processor.getParameters())
                         if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                             if (! params::isExcludedFromPresets (r->getParameterID()))
                                 r->setValueNotifyingHost (r->getDefaultValue());
                 }),
      quality (p.getValueTreeState(), Param::Quality, "Quality"),
      content (p.getValueTreeState(), Param::Content, "Content"),
      delta (p.getValueTreeState(), Param::Delta, "DELTA"),
      match (p.getValueTreeState(), Param::GainMatch, "MATCH"),
      bypass (p.getValueTreeState(), Param::Bypass, "BYPASS"),
      ceilingOn (p.getValueTreeState(), Param::CeilingOn, "LIMIT"),
      input (p.getValueTreeState(), Param::InputGain, c::metalLight, "Input"),
      output (p.getValueTreeState(), Param::OutputGain, c::metalLight, "Output"),
      mix (p.getValueTreeState(), Param::GlobalMix, c::accent, "Mix"),
      ceiling (p.getValueTreeState(), Param::Ceiling, c::accent, "Ceiling"),
      routing (p.getValueTreeState(), feed),
      assistant (p),
      models (p.getModels(), p.getValueTreeState())
{
    auto& s = p.getValueTreeState();

    presetBar.onEditBegin = [this] { processor.getEditHistory().beginAction(); };
    presetBar.onEditEnd = [this] { processor.getEditHistory().endAction(); };
    undoButton.setTooltip ("Undo (Ctrl+Z). A preset or an A/B switch is one step.");
    redoButton.setTooltip ("Redo (Ctrl+Shift+Z or Ctrl+Y).");
    undoButton.onClick = [this] { processor.getEditHistory().undo(); refreshHistoryButtons(); };
    redoButton.onClick = [this] { processor.getEditHistory().redo(); refreshHistoryButtons(); };
    for (auto* b : { &slotA, &slotB })
    {
        b->setTooltip ("Two complete settings to compare. Both are saved with the session.");
        b->setColour (juce::TextButton::buttonOnColourId, c::accent.withAlpha (0.55f));
    }
    copySlot.setTooltip ("Copy the settings you hear to the other slot.");
    slotA.onClick = [this] { processor.getEditHistory().selectSlot (0); refreshHistoryButtons(); };
    slotB.onClick = [this] { processor.getEditHistory().selectSlot (1); refreshHistoryButtons(); };
    copySlot.onClick = [this] { processor.getEditHistory().copyToOtherSlot(); refreshHistoryButtons(); };
    quality.sideBySide = content.sideBySide = true;

    const char* names[] = { "OVERVIEW", "SPECTROGRAM", "ROUTING", "PERFORMANCE", "ASSISTANT", "MODELS" };
    const char* tips[] = { "Waveform, defects and spectrum.", "What arrives, what leaves and what is taken out, over time and frequency.",
                           "Order and lanes of the modules. Drag them to where you want them.", "Latency and processor load of every module.",
                           "Measures what is wrong with the recording and proposes a chain, with its reasons.",
                           kModelsTip };
    for (int i = 0; i < (int) View::Count; ++i)
    {
        auto& t = tabs[(std::size_t) i];
        t.setButtonText (names[i]);
        t.setTooltip (tips[i]);
        t.setClickingTogglesState (true);
        t.setRadioGroupId (0x7ab5);
        t.setColour (juce::TextButton::buttonOnColourId, c::panelRaised.brighter (0.28f));
        t.setColour (juce::TextButton::textColourOnId, c::textPrimary);
        t.onClick = [this, i] { if (tabs[(std::size_t) i].getToggleState()) showView ((View) i); };
        addAndMakeVisible (t);
    }
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &presetBar, &undoButton, &redoButton, &slotA, &slotB, &copySlot, &quality, &content, &delta, &match, &bypass,
                                                                          &ceilingOn, &input, &output, &mix, &ceiling, &inMeter, &outMeter })
        addAndMakeVisible (comp);
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &overview, &spectrogram, &routing, &performance, &assistant, &models })
        addChildComponent (comp);
    assistant.onSelect = [this] (ModuleId m) { selectModule (m); };
    assistant.onSave = [this] { presetBar.save(); };
    routing.onSelect = [this] (ModuleId m) { selectModule (m); };
    routing.onEditBegin = [this] { processor.getEditHistory().beginAction(); };
    routing.onEditEnd = [this] { processor.getEditHistory().endAction(); };

    for (int m = 0; m < repair::kNumModules; ++m)
    {
        cards.push_back (std::make_unique<ui::ModuleCard> (s, (ModuleId) m));
        cards.back()->onSelect = [this, m] { selectModule ((ModuleId) m); };
        addAndMakeVisible (*cards.back());
    }
    panels.resize ((std::size_t) repair::kNumModules); // built when first opened

    setLookAndFeel (&lookAndFeel); // after the children exist: they rebuild their value boxes with it
    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1080, 700, 2200, 1420);
    setSize (1280, 820);
    tabs[0].setToggleState (true, juce::dontSendNotification);
    showView (View::Overview);
    selectModule (ModuleId::DeNoise);
    refreshHistoryButtons();
    showVersion();
    processor.setDisplayWanted (true);
    startTimerHz (30);
}

ZygoteRepairEditor::~ZygoteRepairEditor()
{
    stopTimer();
    processor.setDisplayWanted (false);
    processor.getEditHistory().commitOpenActions();
    setLookAndFeel (nullptr);
}

void ZygoteRepairEditor::showView (View v)
{
    view = v;
    tabs[(std::size_t) v].setToggleState (true, juce::dontSendNotification);
    overview.setVisible (v == View::Overview);
    spectrogram.setVisible (v == View::Spectrogram);
    routing.setVisible (v == View::Routing);
    performance.setVisible (v == View::Performance);
    assistant.setVisible (v == View::Assistant);
    models.setVisible (v == View::Models);
}

void ZygoteRepairEditor::selectModule (ModuleId m)
{
    selected = m;
    auto& panel = panels[(std::size_t) m];
    if (panel == nullptr)
    {
        panel = std::make_unique<ui::ModulePanel> (processor.getValueTreeState(), m);
        addChildComponent (*panel);
        panel->sendLookAndFeelChange();
    }
    for (int i = 0; i < repair::kNumModules; ++i)
    {
        cards[(std::size_t) i]->setSelected (i == (int) m);
        if (panels[(std::size_t) i] != nullptr)
            panels[(std::size_t) i]->setVisible (i == (int) m);
    }
    resized();
}

void ZygoteRepairEditor::refreshHistoryButtons()
{
    const auto& h = processor.getEditHistory();
    undoButton.setEnabled (h.canUndo());
    redoButton.setEnabled (h.canRedo());
    slotA.setToggleState (h.getActiveSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (h.getActiveSlot() == 1, juce::dontSendNotification);
    copySlot.setButtonText (h.getActiveSlot() == 0 ? "A>B" : "B>A");
    historyCount = h.getChangeCount();
}

bool ZygoteRepairEditor::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (! mods.isCommandDown())
        return false;
    const auto code = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
    if (code == 'z' || code == 'y')
    {
        if (code == 'y' || mods.isShiftDown())
            processor.getEditHistory().redo();
        else
            processor.getEditHistory().undo();
        refreshHistoryButtons();
        return true;
    }
    return false;
}

void ZygoteRepairEditor::refreshFromProcessor()
{
    const bool added = feed.pull (processor);
    const auto& t = feed.telemetry();
    inMeter.push (t.inputDb, t.inputPeak);
    outMeter.push (t.outputDb, t.outputPeak);
    for (auto& card : cards)
        card->update (t);
    if (auto& panel = panels[(std::size_t) selected]; panel != nullptr)
    {
        panel->setStatus (ui::statusText (selected, t));
        panel->refresh (t.alone[(std::size_t) selected] != repair::RepairEngine::Alone::No);
    }
    if (added)
    {
        if (view == View::Overview)
            overview.repaint();
        else if (view == View::Spectrogram)
            spectrogram.refresh();
    }
    if (++slowTick % 6 == 0)
    {
        if (view == View::Performance)
            performance.repaint();
        else if (view == View::Routing)
            routing.repaint();
        else if (view == View::Assistant)
            assistant.refresh();
        else if (view == View::Models)
            models.refresh();
        presetBar.update();
        if (processor.getEditHistory().getChangeCount() != historyCount)
            refreshHistoryButtons();
        showVersion();

        const double rate = feed.sampleRate();
        const auto db = [] (float v) { return v > -100.0f ? juce::String (v, 1) + " dB" : juce::String ("-"); };
        const juce::String left = "VOICE " + db (t.speechDb) + "     NOISE " + db (t.noiseDb) + "     SNR " + (t.snrDb > 0.0f ? juce::String (juce::roundToInt (t.snrDb)) + " dB" : juce::String ("-"))
                                  + "     PITCH " + (t.voicing > 0.5f && t.f0 > 0.0f ? juce::String (juce::roundToInt (t.f0)) + " Hz" : juce::String ("-"))
                                  + (t.bandwidth > 0.0f ? "     ENDS AT " + juce::String (0.001 * t.bandwidth, 1) + " kHz" : juce::String());
        float load = 0.0f;
        for (const float l : t.load)
            load += l;
        const juce::String right = "DEFECTS IN VIEW " + juce::String ((int) feed.events().size()) + "     CPU " + juce::String (100.0f * load, 1) + " %     LATENCY " + juce::String (1000.0 * t.latency / rate, 1) + " ms";
        if (left != stripLeft || right != stripRight)
        {
            stripLeft = left;
            stripRight = right;
            repaint (stripArea);
        }
    }
}

/** A session of an earlier version keeps its sound: whoever opens one after an update has to see why nothing has changed, and where to change it. */
void ZygoteRepairEditor::showVersion()
{
    const int version = processor.wantedVersion();
    if (version == shownVersion)
        return;
    shownVersion = version;
    auto& tab = tabs[(std::size_t) View::Models];
    if (version == zygote::models::ModelStore::kCurrent)
    {
        tab.setButtonText ("MODELS");
        tab.setTooltip (kModelsTip);
        tab.removeColour (juce::TextButton::textColourOffId);
        return;
    }
    const juce::String name = version == zygote::models::ModelStore::kVersion01 ? "0.1" : "0.2";
    tab.setButtonText ("SOUND OF " + name);
    tab.setTooltip ("The networks and rules of version " + name + " are at work: this session was saved with that version and sounds as it did. Open this page and set SOUND OF to Current for the present ones.");
    tab.setColour (juce::TextButton::textColourOffId, c::warning);
}

void ZygoteRepairEditor::paint (juce::Graphics& g)
{
    g.fillAll (c::background);
    juce::ColourGradient light (juce::Colours::white.withAlpha (0.03f), 0.0f, 0.0f, juce::Colours::transparentWhite, 0.0f, 90.0f, false);
    g.setGradientFill (light);
    g.fillRect (getLocalBounds().removeFromTop (90));
    g.setColour (c::panelEdge);
    g.drawHorizontalLine (55, 0.0f, (float) getWidth());
    g.setColour (c::textPrimary);
    g.setFont (ui::displayFont (20.0f));
    g.drawText ("ZYGOTE REPAIR", 18, 0, 190, 56, juce::Justification::centredLeft);
    ui::drawPanel (g, displayArea.toFloat());
    ui::drawPanel (g, stripArea.toFloat(), 6.0f);
    g.setFont (ui::font (11.5f, true));
    g.setColour (c::textSecondary);
    g.drawText (stripLeft, stripArea.reduced (12, 0), juce::Justification::centredLeft);
    g.drawText (stripRight, stripArea.reduced (12, 0), juce::Justification::centredRight);
}

void ZygoteRepairEditor::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (56).reduced (10, 12);
    header.removeFromLeft (190);
    bypass.setBounds (header.removeFromRight (84));
    match.setBounds (header.removeFromRight (78));
    delta.setBounds (header.removeFromRight (78));
    header.removeFromRight (6);
    quality.setBounds (header.removeFromRight (176).expanded (0, 2));
    header.removeFromRight (8);
    copySlot.setBounds (header.removeFromRight (44).reduced (2, 0));
    slotB.setBounds (header.removeFromRight (30).reduced (2, 0));
    slotA.setBounds (header.removeFromRight (30).reduced (2, 0));
    header.removeFromRight (6);
    redoButton.setBounds (header.removeFromRight (54).reduced (2, 0));
    undoButton.setBounds (header.removeFromRight (54).reduced (2, 0));
    header.removeFromRight (8);
    presetBar.setBounds (header);

    r.reduce (10, 6);
    auto left = r.removeFromLeft (76), right = r.removeFromRight (76);
    r.reduce (8, 0);
    const int knob = juce::jlimit (84, 110, getHeight() / 8);
    mix.setBounds (left.removeFromBottom (knob));
    input.setBounds (left.removeFromBottom (knob));
    inMeter.setBounds (left.withTrimmedBottom (6).reduced (4, 0));
    ceilingOn.setBounds (right.removeFromBottom (24));
    ceiling.setBounds (right.removeFromBottom (knob - 10));
    output.setBounds (right.removeFromBottom (knob));
    outMeter.setBounds (right.withTrimmedBottom (6).reduced (4, 0));

    auto bar = r.removeFromTop (26);
    content.setBounds (bar.removeFromRight (190));
    for (auto& t : tabs)
        t.setBounds (bar.removeFromLeft (108).reduced (2, 0));
    r.removeFromTop (6);

    const int panelHeight = juce::jlimit (236, 380, juce::roundToInt ((float) getHeight() * 0.34f));
    if (auto& panel = panels[(std::size_t) selected]; panel != nullptr)
        panel->setBounds (r.removeFromBottom (panelHeight));
    else
        r.removeFromBottom (panelHeight);
    r.removeFromBottom (6);
    auto rack = r.removeFromBottom (92);
    r.removeFromBottom (6);
    stripArea = r.removeFromBottom (24);
    r.removeFromBottom (6);
    displayArea = r;
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &overview, &spectrogram, &routing, &performance, &assistant, &models })
        comp->setBounds (displayArea);
    const float cw = (float) rack.getWidth() / 6.0f, ch = (float) rack.getHeight() / 2.0f;
    for (int i = 0; i < (int) cards.size(); ++i)
        cards[(std::size_t) i]->setBounds (juce::Rectangle<float> ((float) rack.getX() + cw * (float) (i % 6), (float) rack.getY() + ch * (float) (i / 6), cw, ch).reduced (2.0f).toNearestInt());
}

} // namespace zygote
