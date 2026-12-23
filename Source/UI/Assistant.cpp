#include "UI/Assistant.h"

#include "Parameters/ParameterLayout.h"

namespace zygote::ui
{
using repair::ModuleId;

namespace
{
juce::String wordFor (float severity)
{
    return severity >= 0.83f ? "strong" : (severity >= 0.5f ? "clear" : (severity >= 0.2f ? "light" : "none"));
}
constexpr int kNameWidth = 128, kBarWidth = 96, kWordWidth = 50;
} // namespace

/** One defect. */
class AssistantView::Row final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Row (repair::Suggestion& s, float before, float after) : suggestion (s), severity (before), left (after)
    {
        const juce::String name (repair::moduleName (s.module));
        include.setToggleState (s.use, juce::dontSendNotification);
        include.setTitle ("Use " + name);
        include.setTooltip ("Include " + name + " when the proposal is applied.");
        include.onClick = [this] { suggestion.use = include.getToggleState(); repaint(); };
        addAndMakeVisible (include);
        setTooltip (juce::String (s.found) + ". " + juce::String (s.reason) + "\nThe bar shows the severity, the white mark what is left after the proposed chain. Click to open the module.");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void resized() override { include.setBounds (0, 0, 40, getHeight()); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (getLocalBounds().contains (e.getPosition()) && onClick)
            onClick();
    }
    void paint (juce::Graphics& g) override
    {
        const auto colour = colourOf (suggestion.module);
        const float alpha = suggestion.use ? 1.0f : 0.45f;
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::panelEdge.withAlpha (0.6f));
        g.drawHorizontalLine (getHeight() - 1, 0.0f, r.getRight());
        r.removeFromLeft (44.0f);
        g.setFont (font (12.5f, true));
        g.setColour (colours::textPrimary.withMultipliedAlpha (alpha));
        g.drawText (juce::String (repair::moduleName (suggestion.module)).toUpperCase(), r.removeFromLeft ((float) kNameWidth), juce::Justification::centredLeft);
        auto bar = r.removeFromLeft ((float) kBarWidth).withSizeKeepingCentre ((float) kBarWidth, 7.0f);
        g.setColour (colours::panelEdge);
        g.fillRoundedRectangle (bar, 3.5f);
        g.setColour (colour.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (4.0f, bar.getWidth() * severity)), 3.5f);
        g.setColour (juce::Colours::white.withAlpha (0.9f * alpha));
        g.fillRect (juce::Rectangle<float> (2.0f, 13.0f).withCentre ({ bar.getX() + juce::jlimit (1.0f, bar.getWidth() - 1.0f, bar.getWidth() * left), bar.getCentreY() }));
        r.removeFromLeft (8.0f);
        g.setFont (font (12.0f));
        g.setColour (colours::textSecondary.withMultipliedAlpha (alpha));
        g.drawText (wordFor (severity), r.removeFromLeft ((float) kWordWidth), juce::Justification::centredLeft);
        g.setColour (colours::textPrimary.withMultipliedAlpha (alpha));
        const float half = juce::jlimit (190.0f, 330.0f, r.getWidth() * 0.42f);
        g.drawFittedText (juce::String (suggestion.found), r.removeFromLeft (half).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        r.removeFromLeft (8.0f);
        g.setColour (colours::textSecondary.withMultipliedAlpha (alpha));
        g.drawFittedText (juce::String (suggestion.reason), r.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    }

    std::function<void()> onClick;

private:
    repair::Suggestion& suggestion;
    const float severity, left;
    juce::ToggleButton include;
};

AssistantView::AssistantView (ZygoteRepairProcessor& p) : processor (p)
{
    go.setTooltip ("Measures every kind of defect in the last seconds you played, on a copy and away from the audio.");
    use.setTooltip ("Switches the ticked modules on with the proposed settings, and the others off. One step for UNDO.\nThe settings from before go into the other slot (A / B) for comparison.");
    save.setTooltip ("Stores the applied settings as a preset of yours.");
    use.setColour (juce::TextButton::buttonColourId, colours::accent.withAlpha (0.35f));
    go.onClick = [this] { analyse(); };
    use.onClick = [this] { apply(); };
    save.onClick = [this] { if (onSave) onSave(); };
    for (auto* b : { &go, &use, &save })
        addAndMakeVisible (b);
    show();
}

AssistantView::~AssistantView() = default;

void AssistantView::visibilityChanged()
{
    if (isVisible())
        processor.getAssistant().listen();
}

void AssistantView::analyse()
{
    auto& assistant = processor.getAssistant();
    if (assistant.isRunning())
        assistant.cancel();
    else if (processor.startAssistant())
    {
        report = nullptr;
        rows.clear();
        applied = false;
    }
    show();
}

void AssistantView::apply()
{
    if (report == nullptr)
        return;
    auto& state = processor.getValueTreeState();
    auto& history = processor.getEditHistory();
    history.beginAction();
    history.copyToOtherSlot();
    const auto now = processor.readSettings();
    const auto wanted = repair::RepairAssistant::applied (now, report->suggestions);
    for (int i = 0; i < repair::kNumParams; ++i)
    {
        const auto p = (repair::Param) i;
        if (juce::approximatelyEqual (now[p], wanted[p]))
            continue;
        if (auto* parameter = state.getParameter (params::idOf (p)))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (wanted[p]));
            parameter->endChangeGesture();
        }
    }
    history.endAction();
    applied = true;
    show();
}

void AssistantView::refresh()
{
    auto& assistant = processor.getAssistant();
    if (auto r = assistant.takeReport())
    {
        report = std::move (r);
        rows.clear();
        absent.clear();
        for (auto& s : report->suggestions)
        {
            const auto i = (std::size_t) s.module;
            if (! s.shown)
            {
                absent << (absent.isEmpty() ? "" : ", ") << repair::moduleName (s.module);
                continue;
            }
            rows.push_back (std::make_unique<Row> (s, report->before[i].severity, report->after[i].severity));
            const auto m = s.module;
            rows.back()->onClick = [this, m] { if (onSelect) onSelect (m); };
            addAndMakeVisible (*rows.back());
        }
        resized();
    }
    show();
}

void AssistantView::show()
{
    auto& assistant = processor.getAssistant();
    const double heard = assistant.secondsHeard();
    const bool enough = heard >= AssistantSession::kLeast;
    running = assistant.isRunning();
    progress = running ? assistant.progress() : 0.0f;
    juce::String h, m;
    if (running)
    {
        h = "Measuring";
        m = "One kind of defect after the other, each on the recording as the earlier repairs leave it. Playback goes on.";
    }
    else if (report != nullptr)
    {
        const auto& v = report->voice;
        int count = 0;
        for (const auto& s : report->suggestions)
            count += s.use ? 1 : 0;
        h = applied ? "Applied" : (count > 0 ? "Proposal" : (rows.empty() ? "Nothing to repair" : "Nothing necessary"));
        if (applied)
            m << "The settings from before are in the other slot: compare with A and B. UNDO takes the whole step back.\n";
        m << "Voice " << juce::roundToInt (v.voiceDb) << " dB, pauses " << juce::roundToInt (v.noiseDb) << " dB";
        if (report->voiceAfter.noiseDb > -119.0f && count > 0)
            m << " (after: " << juce::roundToInt (report->voiceAfter.noiseDb) << " dB)";
        m << ".\n" << count << (count == 1 ? " module" : " modules") << ", latency " << juce::roundToInt (1000.0 * report->latency / processor.getEngineSampleRate()) << " ms, "
          << juce::roundToInt (100.0 * report->load) << " % of one processor core, no graphics card needed.";
        if (v.spoken < 0.08f)
            m << "\nHardly any voice was heard: the proposal may not fit music.";
    }
    else
    {
        h = "Repair assistant";
        m << (enough ? "" : "Play the recording. ") << juce::String (heard, 1) << " s heard" << (enough ? "." : ", at least " + juce::String (juce::roundToInt (AssistantSession::kLeast)) + " s are needed.")
          << "\nANALYSE measures every kind of defect and proposes a chain with its reasons. Nothing changes before you press APPLY.";
    }
    go.setButtonText (running ? "CANCEL" : (report != nullptr ? "ANALYSE AGAIN" : "ANALYSE"));
    go.setEnabled (running || enough);
    use.setVisible (report != nullptr && ! running);
    use.setEnabled (report != nullptr && std::any_of (report->suggestions.begin(), report->suggestions.end(), [] (const repair::Suggestion& s) { return s.use; }));
    save.setVisible (applied && ! running);
    if (h != heading || m != message || running)
    {
        heading = h;
        message = m;
        repaint();
    }
}

void AssistantView::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    side = r.removeFromLeft (juce::jlimit (220, 290, r.getWidth() / 4));
    r.removeFromLeft (18);
    list = r;
    auto keys = side.removeFromBottom (26);
    go.setBounds (keys.removeFromLeft (keys.getWidth() / 2).withTrimmedRight (3));
    use.setBounds (keys.withTrimmedLeft (3));
    save.setBounds (side.removeFromBottom (32).withTrimmedBottom (6));
    const int height = juce::jlimit (20, 30, (list.getHeight() - 24) / juce::jmax (1, (int) rows.size()));
    auto lines = list;
    for (auto& row : rows)
        row->setBounds (lines.removeFromTop (height));
}

void AssistantView::paint (juce::Graphics& g)
{
    auto r = side;
    g.setColour (colours::textPrimary);
    g.setFont (displayFont (17.0f));
    g.drawText (heading, r.removeFromTop (24), juce::Justification::centredLeft);
    if (running)
    {
        auto bar = r.removeFromTop (14).toFloat().withSizeKeepingCentre ((float) r.getWidth(), 5.0f);
        g.setColour (colours::panelEdge);
        g.fillRoundedRectangle (bar, 2.5f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (5.0f, bar.getWidth() * progress)), 2.5f);
    }
    r.removeFromTop (4);
    juce::AttributedString words;
    words.setJustification (juce::Justification::topLeft);
    words.setLineSpacing (2.0f);
    words.append (message, font (12.5f), colours::textSecondary);
    words.draw (g, r.toFloat());
    g.setColour (colours::panelEdge);
    g.drawVerticalLine (side.getRight() + 9, 10.0f, (float) getHeight() - 10.0f);

    if (rows.empty())
    {
        g.setColour (colours::textMuted);
        g.setFont (font (13.0f));
        g.drawFittedText (report != nullptr ? "No defect above the threshold. A recording that is good is best left alone."
                                            : "Clipping, clicks, crackle, hum, wind, plosives, bleed, noise, room, mouth clicks, breaths and sibilance:\neach is measured by the detector of its own module.",
                          list, juce::Justification::centred, 3);
        return;
    }
    if (absent.isNotEmpty())
    {
        g.setColour (colours::textMuted);
        g.setFont (font (11.5f));
        g.drawFittedText ("Nothing found for " + absent + ".", list.withTrimmedTop (rows.back()->getBottom() - list.getY() + 4).withHeight (18), juce::Justification::centredLeft, 1, 0.8f);
    }
}

} // namespace zygote::ui
