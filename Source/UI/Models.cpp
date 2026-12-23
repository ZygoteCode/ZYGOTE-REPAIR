#include "UI/Models.h"

namespace zygote::ui
{
using repair::ModuleId;

namespace
{
juce::String amount (int weights)
{
    return weights >= 1000000 ? juce::String (weights / 1.0e6, 2) + " M weights" : juce::String (weights) + " weights";
}
juce::Colour colourOfTask (const juce::String& task)
{
    return colourOf (task == "noise" ? ModuleId::DeNoise : (task == "reverb" ? ModuleId::DeReverb : (task == "wind" ? ModuleId::DeWind : ModuleId::DeBleed)));
}
} // namespace

ModelsView::ModelsView (models::ModelStore& s) : store (s)
{
    install.setTooltip ("Uses a network from a .zrn file instead of the built-in one. The file is checked first; a damaged or unknown one is refused.");
    restore.setTooltip ("Removes the installed file of this task and goes back to the version inside the plug-in.");
    install.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser> ("Install a model", juce::File(), "*.zrn");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) {
            if (c.getResult() == juce::File())
                return;
            const auto r = store.install (c.getResult());
            message = r.wasOk() ? juce::String ("Installed. All open instances use it from now on.") : r.getErrorMessage();
            rebuild();
        });
    };
    restore.onClick = [this] {
        if (selected < (int) lines.size() && lines[(std::size_t) selected].installed)
        {
            store.restore (lines[(std::size_t) selected].task);
            message = "The built-in version is back.";
            rebuild();
        }
    };
    addAndMakeVisible (install);
    addAndMakeVisible (restore);
    rebuild();
}

void ModelsView::rebuild()
{
    seen = store.generation();
    lines.clear();
    for (const auto& e : store.entries())
    {
        Line l;
        l.task = e.task;
        l.colour = colourOfTask (e.task);
        l.ready = e.isReady();
        l.installed = e.installed;
        l.name = e.isReady() ? e.name + "  v" + e.version : e.task;
        l.use = e.modules;
        l.state = ! e.isReady() ? "refused" : (e.installed ? "installed" : "built in");
        l.size = e.isReady() ? amount (e.parameters) + ", " + juce::String (e.bytes / 1048576.0, 1) + " MB" : juce::String();
        l.trained = e.minutes > 0.0 ? juce::String (juce::roundToInt (e.minutes)) + " min, " + juce::String (e.steps) + " steps" : juce::String();
        if (e.error.isNotEmpty())
            l.details << e.error << "\n";
        if (e.isReady())
        {
            l.details << (e.benchmark.isNotEmpty() ? "Measured: " + e.benchmark + "\n" : juce::String()) << "Trained on " << e.data << "; rooms: " << e.rooms << ".\nLicence: " << e.licence << "\nHash " << e.hash
                      << ". Checked when loaded: hash, structure, and 40 test frames that must give the results of the training environment.";
        }
        lines.push_back (std::move (l));
    }
    const auto add = [this] (const char* name, ModuleId m, int weights, const char* text) {
        Line l;
        l.name = name;
        l.use = repair::moduleName (m);
        l.state = "built in";
        l.size = amount (weights);
        l.colour = colourOf (m);
        l.details = text;
        lines.push_back (std::move (l));
    };
    add ("Z-BreathNet  v1", ModuleId::DeBreath, 6305,
         "Tells breaths from S sounds, aspiration and noise. It only decides where; the reduction is done by the module.\nTrained on recordings of VCTK, TSP and VocalSet with breaths of the Freesound part of DNS Challenge 5 (CC0).");
    add ("Z-MouthNet  v1", ModuleId::MouthDeClick, 3145,
         "Tells tongue and lip clicks from consonants. It only decides where; the repair is done by the module.\nTrained on recordings of VCTK, TSP and VocalSet with synthetic mouth clicks.");
    selected = juce::jlimit (0, juce::jmax (0, (int) lines.size() - 1), selected);
    restore.setEnabled (selected < (int) lines.size() && lines[(std::size_t) selected].installed);
    resized();
    repaint();
}

void ModelsView::refresh()
{
    if (store.generation() != seen)
        rebuild();
}

void ModelsView::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) lines.size(); ++i)
        if (lineArea (i).contains (e.getPosition()))
        {
            selected = i;
            restore.setEnabled (lines[(std::size_t) i].installed);
            repaint();
        }
}

void ModelsView::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    r.removeFromTop (22);
    lineHeight = juce::jlimit (20, 28, (r.getHeight() - 110) / juce::jmax (1, (int) lines.size()));
    rows = r.removeFromTop (lineHeight * (int) lines.size());
    r.removeFromTop (8);
    auto keys = r.removeFromBottom (26);
    install.setBounds (keys.removeFromLeft (170));
    keys.removeFromLeft (6);
    restore.setBounds (keys.removeFromLeft (150));
    r.removeFromBottom (4);
    details = r;
}

void ModelsView::paint (juce::Graphics& g)
{
    const std::array<float, 5> share { 0.24f, 0.22f, 0.12f, 0.22f, 0.20f };
    const auto cells = [&] (juce::Rectangle<int> r, const std::array<juce::String, 5>& text) {
        auto line = r.toFloat().withTrimmedLeft (16.0f);
        const float w = line.getWidth();
        for (std::size_t i = 0; i < text.size(); ++i)
            g.drawFittedText (text[i], line.removeFromLeft (w * share[i]).toNearestInt().withTrimmedRight (6), juce::Justification::centredLeft, 1, 0.8f);
    };
    g.setFont (font (11.0f, true));
    g.setColour (colours::textMuted);
    cells (rows.withHeight (20).translated (0, -22), { "NETWORK", "USED BY", "SOURCE", "SIZE", "TRAINING" });
    for (int i = 0; i < (int) lines.size(); ++i)
    {
        const auto& l = lines[(std::size_t) i];
        const auto r = lineArea (i);
        if (i == selected)
        {
            g.setColour (colours::panelRaised);
            g.fillRoundedRectangle (r.toFloat(), 4.0f);
        }
        g.setColour (l.ready ? l.colour : colours::warning);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ (float) r.getX() + 7.0f, (float) r.getCentreY() }));
        g.setFont (font (12.5f, i == selected));
        g.setColour (l.ready ? colours::textPrimary : colours::warning);
        cells (r, { l.name, l.use, l.state, l.size, l.trained });
    }
    juce::AttributedString words;
    words.setLineSpacing (2.0f);
    if (selected < (int) lines.size())
        words.append (lines[(std::size_t) selected].details, font (12.0f), colours::textSecondary);
    words.draw (g, details.toFloat());
    if (message.isNotEmpty())
    {
        g.setFont (font (12.0f));
        g.setColour (colours::textPrimary);
        g.drawFittedText (message, juce::Rectangle<int> (restore.getRight() + 12, restore.getY(), getWidth() - restore.getRight() - 24, restore.getHeight()), juce::Justification::centredLeft, 1, 0.8f);
    }
}

} // namespace zygote::ui
