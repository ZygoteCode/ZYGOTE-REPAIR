#include "UI/Models.h"

#include "Parameters/ParameterHelp.h"
#include "Parameters/ParameterLayout.h"

namespace zygote::ui
{
using models::Place;
using repair::ModuleId;

namespace
{
juce::String amount (int weights)
{
    return weights >= 100000 ? juce::String (weights / 1.0e6, 2) + " M" : juce::String (weights);
}
ModuleId moduleOfTask (const juce::String& task)
{
    return task == "noise" ? ModuleId::DeNoise : (task == "reverb" || task == "music" ? ModuleId::DeReverb : (task == "wind" ? ModuleId::DeWind : (task == "clip" ? ModuleId::DeClip : (task == "mouth" ? ModuleId::MouthDeClick : ModuleId::DeBleed))));
}
} // namespace

ModelsView::ModelsView (models::ModelStore& s, juce::AudioProcessorValueTreeState& state)
    : store (s), version (state.getRawParameterValue (params::idOf (repair::Param::Networks))), versions (state, repair::Param::Networks, "SOUND OF")
{
    versions.sideBySide = true;
    install.setTooltip ("Uses a network from a .zrn file instead of the built-in one. The file is checked first; a damaged or unknown one is refused.");
    restore.setTooltip ("Removes the installed file of this place and goes back to the version inside the plug-in.");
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
        if (chosen().installed)
        {
            store.restore (rows[(std::size_t) row].task, (Place) place);
            message = "The built-in version is back.";
            rebuild();
        }
    };
    for (auto* c : std::initializer_list<juce::Component*> { &install, &restore, &versions })
        addAndMakeVisible (c);
    rebuild();
}

void ModelsView::rebuild()
{
    seen = store.generation();
    rows.clear();
    for (const auto& e : store.entries())
    {
        if (rows.empty() || rows.back().task != e.task)
        {
            Row r;
            r.task = e.task;
            r.name = e.modules.isNotEmpty() ? e.modules : juce::String (repair::moduleName (moduleOfTask (e.task)));
            if (e.task == "music")
                r.name << ", music";
            if (e.task == "mouth")
                r.name << ", 0.2"; // today the small ones below do its work
            r.colour = colourOf (moduleOfTask (e.task));
            rows.push_back (std::move (r));
        }
        auto& c = rows.back().cells[(std::size_t) e.place];
        c.there = true;
        c.ready = e.isReady();
        c.installed = e.installed;
        c.text = ! e.isReady() ? juce::String ("refused") : amount (e.parameters) + (e.installed ? " *" : "");
        c.details << rows.back().name << ", " << models::nameOf (e.place) << ": ";
        if (e.isReady())
        {
            c.details << e.name << " v" << e.version << (e.installed ? ", installed from a file" : ", built in") << ", " << amount (e.parameters) << " weights, " << juce::String (e.bytes / 1048576.0, 1) << " MB";
            if (e.minutes > 0.0)
                c.details << ", trained for " << juce::roundToInt (e.minutes) << " min (" << e.steps << " steps)";
            c.details << ".\n";
        }
        if (e.error.isNotEmpty())
            c.details << e.error << "\n";
        if (e.task == "mouth")
            c.details << "For sessions of version 0.2 only.\n";
        if (e.isReady())
            c.details << (e.benchmark.isNotEmpty() ? "Measured: " + e.benchmark + "\n" : juce::String()) << "Trained on " << e.data << (e.rooms.isNotEmpty() ? "; rooms: " + e.rooms : juce::String()) << ".\nLicence: " << e.licence << "\nHash "
                      << e.hash << ". Checked when loaded: hash, structure, and test frames that must give the results of the training environment.";
    }
    for (auto& r : rows) // the engine takes the network of Balanced where Studio has none of its own
        if (auto& studio = r.cells[(std::size_t) Place::Studio]; ! studio.there && r.cells[(std::size_t) Place::Balanced].there)
            studio.text = "as Balanced";
    const auto add = [this] (ModuleId m, int weights, const char* text, const char* what = "detector") {
        Row r;
        r.name = juce::String (repair::moduleName (m)) + ", " + what;
        r.colour = colourOf (m);
        for (int p = 0; p < 3; ++p)
        {
            auto& c = r.cells[(std::size_t) p];
            c.there = true;
            c.text = juce::String (weights);
            c.details = text;
        }
        rows.push_back (std::move (r));
    };
    add (ModuleId::DeBreath, 6305,
         "Z-BreathNet v1, part of the module, the same for every quality. Tells breaths from S sounds, aspiration and noise. It only decides where; the reduction is done by the module.\nTrained on recordings of VCTK, TSP and VocalSet with breaths "
         "of the Freesound part of DNS Challenge 5 (CC0).");
    add (ModuleId::MouthDeClick, 17441,
         "Z-WhereNet v1, part of the module, used by Neural Repair; Live has one that looks 5 ms ahead instead of 9. Says every 0.67 ms where a click is. What the voice was like there is computed from the samples around it.\nTrained on the voices of the "
         "other networks with computed clicks and sharp pieces of recorded sounds; releases of consonants and creaking voices were its counter-examples.",
         "repair");
    add (ModuleId::MouthDeClick, 3145,
         "Z-MouthNet v1, part of the module, used by the engine Neural, the same for every quality. Tells tongue and lip clicks from consonants. It only decides where; the module makes them quieter.\nTrained on recordings of VCTK, TSP and VocalSet with synthetic mouth "
         "clicks.");
    select (juce::jlimit (0, (int) rows.size() - 1, row), place);
    resized();
}

void ModelsView::select (int r, int p)
{
    row = r;
    if (p == (int) Place::Studio && ! rows[(std::size_t) r].cells[(std::size_t) p].there)
        p = (int) Place::Balanced;
    if (rows[(std::size_t) r].cells[(std::size_t) p].there)
        place = p;
    else
        for (place = kPlaces - 1; place > 0 && ! chosen().there;)
            --place;
    restore.setEnabled (chosen().installed);
    repaint();
}

void ModelsView::refresh()
{
    if (store.generation() != seen)
        rebuild();
    if (juce::roundToInt (version->load()) != shownVersion)
        repaint();
}

juce::Rectangle<int> ModelsView::cellArea (int i, int p) const
{
    const auto r = rowArea (i);
    const int first = r.getWidth() * 34 / 100, width = (r.getWidth() - first) / kPlaces;
    return { r.getX() + first + p * width, r.getY(), width, r.getHeight() };
}

void ModelsView::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) rows.size(); ++i)
        if (rowArea (i).contains (e.getPosition()))
        {
            int p = place;
            for (int k = 0; k < kPlaces; ++k)
                if (cellArea (i, k).contains (e.getPosition()))
                    p = k;
            message.clear();
            select (i, p);
        }
}

void ModelsView::resized()
{
    // The table on the left, what is known about the chosen network beside it, the buttons below both.
    auto r = getLocalBounds().reduced (14, 10);
    auto keys = r.removeFromBottom (26);
    r.removeFromBottom (6);
    details = r.removeFromRight (r.getWidth() * 42 / 100);
    r.removeFromRight (16);
    r.removeFromTop (22);
    rowHeight = juce::jlimit (16, 28, r.getHeight() / juce::jmax (1, (int) rows.size()));
    table = r.removeFromTop (rowHeight * (int) rows.size());
    install.setBounds (keys.removeFromLeft (170));
    keys.removeFromLeft (6);
    restore.setBounds (keys.removeFromLeft (150));
    keys.removeFromLeft (14);
    versions.setBounds (keys.removeFromLeft (220));
}

void ModelsView::paint (juce::Graphics& g)
{
    shownVersion = juce::roundToInt (version->load());
    g.setFont (font (11.0f, true));
    g.setColour (colours::textMuted);
    const auto head = [&] (juce::Rectangle<int> r, const juce::String& text) { g.drawFittedText (text, r.withHeight (20).translated (0, -22), juce::Justification::centredLeft, 1, 0.8f); };
    if (! rows.empty())
    {
        head (rowArea (0).withTrimmedLeft (16), "USED BY");
        for (int p = 0; p < kPlaces; ++p)
            head (cellArea (0, p), juce::String (models::nameOf ((Place) p)).toUpperCase());
    }
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& r = rows[(std::size_t) i];
        const auto area = rowArea (i);
        if (i == row)
        {
            g.setColour (colours::panelRaised);
            g.fillRoundedRectangle (area.toFloat(), 4.0f);
            g.setColour (r.colour.withAlpha (0.35f));
            g.fillRoundedRectangle (cellArea (i, place).toFloat().withTrimmedRight (10.0f).translated (-6.0f, 0.0f).reduced (0.0f, 2.0f), 4.0f);
        }
        g.setColour (r.colour);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ (float) area.getX() + 7.0f, (float) area.getCentreY() }));
        g.setFont (font (12.5f, i == row));
        g.setColour (colours::textPrimary);
        g.drawFittedText (r.name, area.withTrimmedLeft (16).withRight (cellArea (i, 0).getX() - 4), juce::Justification::centredLeft, 1, 0.8f);
        for (int p = 0; p < kPlaces; ++p)
        {
            const auto& c = r.cells[(std::size_t) p];
            const bool used = r.task.isEmpty() || (p == (int) Place::Classic) == (shownVersion == models::ModelStore::kVersion01);
            g.setColour (! c.ready ? colours::warning : (used && c.there ? colours::textPrimary : colours::textMuted));
            g.drawFittedText (c.text.isNotEmpty() ? c.text : juce::String ("-"), cellArea (i, p).withTrimmedRight (12), juce::Justification::centredLeft, 1, 0.8f);
        }
    }
    juce::AttributedString words;
    words.setLineSpacing (2.0f);
    if (shownVersion != models::ModelStore::kCurrent)
        words.append ("The networks and rules of version " + juce::String (shownVersion == models::ModelStore::kVersion01 ? "0.1" : "0.2") + " are in use: this session was saved with that version, or somebody chose them. Set SOUND OF to Current to use the present ones.\n", font (12.0f, true), colours::warning);
    if (! rows.empty())
        words.append (chosen().details, font (12.0f), colours::textSecondary);
    words.draw (g, details.toFloat());
    if (message.isNotEmpty())
    {
        g.setFont (font (12.0f));
        g.setColour (colours::textPrimary);
        g.drawFittedText (message, juce::Rectangle<int> (versions.getRight() + 8, versions.getY(), getWidth() - versions.getRight() - 20, versions.getHeight()), juce::Justification::centredLeft, 1, 0.8f);
    }
}

} // namespace zygote::ui
