#include "UI/Models.h"

#include "DSP/Modules/BreathModel.h"
#include "DSP/Modules/MouthModel.h"
#include "DSP/Modules/MouthSmack.h"
#include "DSP/Modules/MouthWhere.h"
#include "DSP/Zyda/Engine/ZNSE/Models/NeuralModels.h"
#include "Parameters/ParameterHelp.h"
#include "Parameters/ParameterLayout.h"

#include <algorithm>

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
/** Weights of the networks that are compiled into a module, counted here so that the page cannot fall behind them. */
template <typename... Arrays>
constexpr int weightsIn (const Arrays&... a)
{
    return (int) (std::size (a) + ...);
}
namespace breath = repair::breathmodel;
namespace mouth = repair::mouthmodel;
namespace where = repair::mouthwhere;
namespace smack = repair::mouthsmack;
constexpr int kBreathLive = weightsIn (breath::kNowFrame, breath::kNowFrameBias, breath::kNowJoin, breath::kNowJoinBias, breath::kNowLast, breath::kNowLastBias),
              kBreath = weightsIn (breath::kAheadFrame, breath::kAheadFrameBias, breath::kAheadJoin, breath::kAheadJoinBias, breath::kAheadLast, breath::kAheadLastBias),
              kMouth = weightsIn (mouth::kFirst, mouth::kFirstBias, mouth::kSecond, mouth::kSecondBias, mouth::kLast, mouth::kLastBias),
              kWhereLive = weightsIn (where::kLive0, where::kLive0Bias, where::kLive1, where::kLive1Bias, where::kLive2, where::kLive2Bias, where::kLive3, where::kLive3Bias, where::kLive4, where::kLive4Bias, where::kLiveLast, where::kLiveLastBias),
              kWhere = weightsIn (where::kWhere0, where::kWhere0Bias, where::kWhere1, where::kWhere1Bias, where::kWhere2, where::kWhere2Bias, where::kWhere3, where::kWhere3Bias, where::kWhere4, where::kWhere4Bias, where::kWhereLast, where::kWhereLastBias),
              kSmackLive = weightsIn (smack::kLive0, smack::kLive0Bias, smack::kLive1, smack::kLive1Bias, smack::kLive2, smack::kLive2Bias, smack::kLive3, smack::kLive3Bias, smack::kLive4, smack::kLive4Bias, smack::kLive5, smack::kLive5Bias,
                                      smack::kLiveLast, smack::kLiveLastBias),
              kSmack = weightsIn (smack::kFull0, smack::kFull0Bias, smack::kFull1, smack::kFull1Bias, smack::kFull2, smack::kFull2Bias, smack::kFull3, smack::kFull3Bias, smack::kFull4, smack::kFull4Bias, smack::kFull5, smack::kFull5Bias,
                                  smack::kFullLast, smack::kFullLastBias);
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

void ModelsView::describe (Row& r, const models::Entry& e) const
{
    auto& c = r.cells[(std::size_t) e.place];
    c.there = true;
    c.ready = e.isReady();
    c.installed = e.installed && r.task.isNotEmpty();
    c.generation = e.generation;
    c.text = ! e.isReady() ? juce::String ("refused") : amount (e.parameters) + (e.installed ? " *" : "");
    c.details << r.name << ", " << models::nameOf (e.place) << ": ";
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
        c.details << "For sessions of versions 0.2 and 0.3 only. Since version 0.4 a small network inside the module finds whole smacks of the lips, in Live as well.\n";
    if (r.task.isEmpty() && e.place != Place::Classic)
        c.details << (e.task == "bleed" ? "What version 0.2 had. The present networks hear the side-chain, and without one they are no better than this: Neural alone uses it, Reference + Neural the present ones.\n"
                                        : "What version 0.2 had for wind. The present networks take steady noise out as well, and in the middle of a burst that would be a hole in the noise.\n");
    if (e.isReady())
        c.details << (e.benchmark.isNotEmpty() ? "Measured: " + e.benchmark + "\n" : juce::String()) << "Trained on " << e.data << (e.rooms.isNotEmpty() ? "; rooms: " + e.rooms : juce::String()) << ".\nLicence: " << e.licence << "\nHash "
                  << e.hash << ". Checked when loaded: hash, structure, and test frames that must give the results of the training environment.";
}

void ModelsView::rebuild()
{
    seen = store.generation();
    rows.clear();
    // Two modules keep networks of version 0.2 for something (ModelStore::networks): De-Plosive has a row of its own below De-Wind, and De-Bleed without a side-chain one below De-Bleed.
    const auto kept = [this] (juce::String task) { // a copy: the row it comes from may move
        const auto m = task == "wind" ? ModuleId::DePlosive : ModuleId::DeBleed;
        Row r;
        r.name = juce::String (repair::moduleName (m)) + (task == "wind" ? "" : ", alone");
        r.colour = colourOf (m);
        // A file of the user for De-Bleed works in both.
        const auto replaced = [this, &task] (Place at) { return task == "bleed" && std::any_of (store.entries().begin(), store.entries().end(), [&] (const auto& e) { return e.task == task && e.place == at && e.installed; }); };
        for (const auto* some : { &store.entries(), &store.earlier() })
            for (const auto& e : *some)
                if (e.task == task && e.isReady() && (e.generation == 2 || (e.generation < 2 && task == "wind")) && ! r.cells[(std::size_t) e.place].there && ! replaced (e.place))
                    describe (r, e);
        rows.push_back (std::move (r));
    };
    for (const auto& e : store.entries())
    {
        if (rows.empty() || rows.back().task != e.task)
        {
            if (! rows.empty() && (rows.back().task == "wind" || rows.back().task == "bleed"))
                kept (rows.back().task);
            Row r;
            r.task = e.task;
            r.name = repair::moduleName (moduleOfTask (e.task));
            if (e.task == "music")
                r.name << ", music";
            r.colour = colourOf (moduleOfTask (e.task));
            rows.push_back (std::move (r));
        }
        describe (rows.back(), e);
    }
    for (auto& r : rows) // the engine takes the network of Balanced where Studio has none of its own
        if (auto& studio = r.cells[(std::size_t) Place::Studio]; ! studio.there && r.cells[(std::size_t) Place::Balanced].there)
            studio.text = "as Balanced";
    const auto add = [this] (ModuleId m, const char* what, int inLive, int elsewhere, bool always, const juce::String& text) {
        Row r;
        r.name = juce::String (repair::moduleName (m)) + ", " + what;
        r.colour = colourOf (m);
        r.compiled = true;
        r.always = always;
        for (int p = 0; p < 3; ++p)
        {
            auto& c = r.cells[(std::size_t) p];
            c.there = true;
            c.text = juce::String (p == (int) Place::Live ? inLive : elsewhere);
            c.details = text;
        }
        rows.push_back (std::move (r));
    };
    add (ModuleId::DeBreath, "detector", kBreathLive, kBreath, false,
         "Z-BreathNet v4, part of the module; Live has one that knows nothing of what comes next, the others hear 21 ms of it. Tells breaths from S sounds, from the consonants a word begins with and from noise. It only decides where; the reduction is done by the "
         "module.\nTrained on voices of VCTK and TSP with breaths and other sounds of the Freesound part of DNS Challenge 5 (CC0), on readers of LibriVox with the breaths of their own, and on people whose breaths somebody marked by hand: 48 people "
         "who talk to each other (HCRC Map Task Corpus) and singers (VocalSet), both CC BY 4.0.");
    add (ModuleId::MouthDeClick, "finder", kWhereLive, kWhere, false,
         "Z-WhereNet v1, part of the module, used by Neural Repair; Live has one that looks 5 ms ahead instead of 9. Says every 0.67 ms where a click is. What the voice was like there is computed from the samples around it.\nTrained on the voices of the "
         "other networks with computed clicks and sharp pieces of recorded sounds; releases of consonants and creaking voices were its counter-examples.");
    add (ModuleId::MouthDeClick, "smacks", kSmackLive, kSmack, false,
         "Z-SmackNet v1, part of the module, used by Neural Repair; Live has one that looks 5 ms ahead instead of 16. Says every 2.7 ms whether the lips smack, and until when. As long as they do, every band goes down to the level of the room.\nTrained on 6 200 "
         "smacks of 48 people who talk to each other, two thirds of them marked by hand (HCRC Map Task Corpus, CC BY 4.0).");
    add (ModuleId::MouthDeClick, "detector", kMouth, kMouth, true,
         "Z-MouthNet v1, part of the module, used by the engine Neural, the same for every quality. Tells tongue and lip clicks from consonants. It only decides where; the module makes them quieter.\nTrained on voices of VCTK and TSP with synthetic mouth clicks and "
         "short pieces of Freesound recordings (CC0).");
    add (ModuleId::DeEss, "sibilants", (int) (2 * dsp::models::kLiveNetWords), (int) (2 * dsp::models::kLiveNetWords), false, // two weights in a word
         "The live network of ZYGOTE DEESS 0.6.0, part of the module, for Detector: Neural, the same for every quality. Says within milliseconds that an S has begun and how loud all of it will be, so that its beginning is treated like the rest. Detector: Studio asks a second one with "
             + amount ((int) (2 * dsp::models::kStudioNetWords))
             + " weights, which hears every S to its end; Classic is the small classifier of versions 0.1 to 0.3.\nTrained by that project on the band levels, not the sound, of PTDB-TUG (ODbL 1.0), VocalSet, VCTK (CC BY 4.0), TSP, LibriVox and CC0 noises.");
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
    rowHeight = juce::jlimit (14, 28, r.getHeight() / juce::jmax (1, (int) rows.size()));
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
            const bool newer = shownVersion >= models::ModelStore::kVersion02 && c.generation > shownVersion; // a session of version 0.2 or 0.3 has the one it was made with
            const bool idle = r.task == "mouth" && shownVersion == models::ModelStore::kCurrent; // two small networks do its work since version 0.4
            const bool used = ! idle && (r.compiled ? r.always || shownVersion == models::ModelStore::kCurrent : ((p == (int) Place::Classic) == (shownVersion == models::ModelStore::kVersion01) && ! newer));
            g.setColour (! c.ready ? colours::warning : (used && c.there ? colours::textPrimary : colours::textMuted));
            g.drawFittedText (c.text.isNotEmpty() ? c.text : juce::String ("-"), cellArea (i, p).withTrimmedRight (12), juce::Justification::centredLeft, 1, 0.8f);
        }
    }
    juce::AttributedString words;
    words.setLineSpacing (2.0f);
    if (shownVersion != models::ModelStore::kCurrent)
        words.append ("The networks and rules of version 0." + juce::String (shownVersion) + " are in use: this session was saved with that version, or somebody chose them. Set SOUND OF to Current to use the present ones.\n", font (12.0f, true), colours::warning);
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
