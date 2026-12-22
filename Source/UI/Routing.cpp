#include "UI/Routing.h"

#include "Parameters/ParameterLayout.h"

namespace zygote::ui
{
using repair::Common;
using repair::commonParam;
using repair::ModuleId;
using repair::Param;

RoutingView::RoutingView (State& s, const SignalFeed& f)
    : state (s),
      feed (f),
      splitMode (s, Param::SplitMode, "Lane split"),
      mergeMode (s, Param::MergeMode, "Lane merge"),
      splitFrequency (s, Param::SplitFrequency, colours::accent, "Split freq"),
      blend (s, Param::LaneBlend, colours::accent, "Blend A-B")
{
    setTitle ("Routing");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &splitMode, &mergeMode, &splitFrequency, &blend })
        addAndMakeVisible (c);
    for (int m = 0; m < repair::kNumModules; ++m)
        for (const auto c : { Common::On, Common::Lane, Common::Order, Common::Bypass })
            state.addParameterListener (params::idOf (commonParam ((ModuleId) m, c)), this);
}

RoutingView::~RoutingView()
{
    for (int m = 0; m < repair::kNumModules; ++m)
        for (const auto c : { Common::On, Common::Lane, Common::Order, Common::Bypass })
            state.removeParameterListener (params::idOf (commonParam ((ModuleId) m, c)), this);
    cancelPendingUpdate();
}

int RoutingView::value (Param p) const
{
    const auto* v = state.getRawParameterValue (params::idOf (p));
    return v != nullptr ? juce::roundToInt (v->load()) : 0;
}

void RoutingView::set (Param p, float v)
{
    if (auto* q = state.getParameter (params::idOf (p)); q != nullptr && std::abs (q->convertFrom0to1 (q->getValue()) - v) > 1.0e-4f)
    {
        q->beginChangeGesture();
        q->setValueNotifyingHost (q->convertTo0to1 (v));
        q->endChangeGesture();
    }
}

std::array<std::vector<ModuleId>, RoutingView::Zones> RoutingView::arrangement() const
{
    std::vector<ModuleId> order;
    for (int m = 0; m < repair::kNumModules; ++m)
        if (value (commonParam ((ModuleId) m, Common::On)) > 0)
            order.push_back ((ModuleId) m);
    std::stable_sort (order.begin(), order.end(), [this] (ModuleId a, ModuleId b) { return value (commonParam (a, Common::Order)) < value (commonParam (b, Common::Order)); });
    // The same rule as in the engine: main modules before the first lane module come first, the others after the lanes.
    std::array<std::vector<ModuleId>, Zones> out;
    bool parallel = false;
    for (const auto m : order)
    {
        const int lane = value (commonParam (m, Common::Lane));
        parallel = parallel || lane > 0;
        out[(std::size_t) (lane == 1 ? LaneA : (lane == 2 ? LaneB : (parallel ? After : Before)))].push_back (m);
    }
    return out;
}

void RoutingView::move (ModuleId module, Zone zone, int position)
{
    auto z = arrangement();
    for (auto& list : z)
        if (const auto at = std::find (list.begin(), list.end(), module); at != list.end())
        {
            if (&list == &z[(std::size_t) zone] && (int) (at - list.begin()) < position)
                --position;
            list.erase (at);
        }
    // Without lane modules there is one main line only.
    if (zone == After && z[LaneA].empty() && z[LaneB].empty())
    {
        position += (int) z[Before].size();
        z[Before].insert (z[Before].end(), z[After].begin(), z[After].end());
        z[After].clear();
        zone = Before;
    }
    auto& target = z[(std::size_t) zone];
    target.insert (target.begin() + juce::jlimit (0, (int) target.size(), position), module);

    if (onEditBegin)
        onEditBegin();
    int number = 1;
    for (int k = 0; k < Zones; ++k)
        for (const auto m : z[(std::size_t) k])
        {
            set (commonParam (m, Common::Order), (float) number++);
            set (commonParam (m, Common::Lane), k == LaneA ? 1.0f : (k == LaneB ? 2.0f : 0.0f));
        }
    if (onEditEnd)
        onEditEnd();
}

void RoutingView::handleAsyncUpdate()
{
    layOut();
    repaint();
}

void RoutingView::resized()
{
    auto side = getLocalBounds().reduced (10, 8).removeFromRight (190);
    auto row = side.removeFromTop (46);
    splitMode.setBounds (row);
    side.removeFromTop (4);
    mergeMode.setBounds (side.removeFromTop (46));
    side.removeFromTop (6);
    auto knobs = side.removeFromTop (juce::jmin (96, side.getHeight()));
    splitFrequency.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2));
    blend.setBounds (knobs);
    layOut();
}

void RoutingView::layOut()
{
    hovered = nullptr;
    chips.clear();
    auto r = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    r.removeFromRight (204.0f);
    const auto z = arrangement();
    const float chipHeight = juce::jlimit (22.0f, 34.0f, r.getHeight() / 8.0f), gap = 6.0f;
    input = r.removeFromLeft (46.0f);
    output = r.removeFromRight (52.0f);
    const float width = r.getWidth();
    zones[Before] = r.removeFromLeft (width * 0.27f).reduced (5.0f, 0.0f);
    split = r.removeFromLeft (width * 0.05f);
    zones[After] = r.removeFromRight (width * 0.27f).reduced (5.0f, 0.0f);
    merge = r.removeFromRight (width * 0.05f);
    zones[LaneA] = r.removeFromTop (r.getHeight() * 0.5f).reduced (4.0f, 4.0f);
    zones[LaneB] = r.reduced (4.0f, 4.0f);
    for (int k = 0; k < Zones; ++k)
    {
        const auto& list = z[(std::size_t) k];
        const auto area = zones[(std::size_t) k].withTrimmedTop (18.0f).reduced (6.0f, 2.0f);
        const int n = (int) list.size(), perColumn = juce::jmax (1, (int) ((area.getHeight() + gap) / (chipHeight + gap)));
        const int columnsNeeded = juce::jmax (1, (n + perColumn - 1) / perColumn);
        const float cw = (area.getWidth() - gap * (float) (columnsNeeded - 1)) / (float) columnsNeeded;
        for (int i = 0; i < n; ++i)
            chips.push_back ({ list[(std::size_t) i], (Zone) k, i,
                               { area.getX() + (cw + gap) * (float) (i / perColumn), area.getY() + (chipHeight + gap) * (float) (i % perColumn), cw, chipHeight } });
    }
}

const RoutingView::Chip* RoutingView::chipAt (juce::Point<float> p) const
{
    for (const auto& c : chips)
        if (c.area.contains (p))
            return &c;
    return nullptr;
}

std::pair<RoutingView::Zone, int> RoutingView::targetAt (juce::Point<float> p) const
{
    int zone = Before;
    float best = 1.0e9f;
    for (int k = 0; k < Zones; ++k)
    {
        const float d = zones[(std::size_t) k].getConstrainedPoint (p).getDistanceSquaredFrom (p);
        if (d < best)
        {
            best = d;
            zone = k;
        }
    }
    int position = 0;
    for (const auto& c : chips)
        if (c.zone == zone && (c.area.getRight() < p.x || (p.x >= c.area.getX() && c.area.getCentreY() < p.y)))
            position = juce::jmax (position, c.index + 1);
    return { (Zone) zone, position };
}

void RoutingView::mouseMove (const juce::MouseEvent& e)
{
    const auto* c = chipAt (e.position);
    if (c != hovered)
    {
        hovered = c;
        setMouseCursor (c != nullptr ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void RoutingView::mouseDown (const juce::MouseEvent& e)
{
    moved = false;
    dragged.reset();
    if (const auto* c = chipAt (e.position))
        dragged = c->module;
}

void RoutingView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragged.has_value() || (! moved && e.getDistanceFromDragStart() < 5))
        return;
    moved = true;
    dragPoint = e.position;
    repaint();
}

void RoutingView::mouseUp (const juce::MouseEvent& e)
{
    if (dragged.has_value())
    {
        const auto m = *dragged;
        dragged.reset();
        if (moved)
        {
            const auto [zone, position] = targetAt (e.position);
            move (m, zone, position);
        }
        else if (onSelect)
            onSelect (m);
    }
    layOut();
    repaint();
}

void RoutingView::paint (juce::Graphics& g)
{
    const auto z = arrangement();
    const bool parallel = ! z[LaneA].empty() || ! z[LaneB].empty();
    const auto& t = feed.telemetry();
    const double rate = feed.sampleRate();
    const char* names[] = { "MAIN", "LANE A", "LANE B", parallel ? "MAIN, AFTER THE LANES" : "" };
    const auto wire = colours::metalDark;
    const float y = zones[Before].getCentreY();
    g.setColour (wire);
    const auto line = [&g] (juce::Point<float> a, juce::Point<float> b) {
        juce::Path p;
        p.startNewSubPath (a);
        const float mx = 0.5f * (a.x + b.x);
        p.cubicTo ({ mx, a.y }, { mx, b.y }, b);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    };
    line ({ input.getRight() - 4.0f, y }, { zones[Before].getX(), y });
    if (parallel)
        for (const int k : { (int) LaneA, (int) LaneB })
        {
            line ({ zones[Before].getRight(), y }, { zones[(std::size_t) k].getX(), zones[(std::size_t) k].getCentreY() });
            line ({ zones[(std::size_t) k].getRight(), zones[(std::size_t) k].getCentreY() }, { zones[After].getX(), y });
        }
    else
        line ({ zones[Before].getRight(), y }, { output.getX() + 4.0f, y });
    if (parallel)
        line ({ zones[After].getRight(), y }, { output.getX() + 4.0f, y });

    g.setFont (font (11.0f, true));
    g.setColour (colours::textSecondary);
    g.drawText ("IN", input, juce::Justification::centred);
    g.drawText ("OUT", output, juce::Justification::centred);

    const auto target = dragged.has_value() && moved ? targetAt (dragPoint) : std::pair<Zone, int> { Zones, 0 };
    for (int k = 0; k < Zones; ++k)
    {
        const auto area = zones[(std::size_t) k];
        const bool empty = z[(std::size_t) k].empty(), aimed = target.first == k;
        const bool shown = parallel || k == Before || (dragged.has_value() && moved) || k == LaneA || k == LaneB;
        if (! shown)
            continue;
        g.setColour (aimed ? colours::accent.withAlpha (0.12f) : colours::background.withAlpha (empty ? 0.25f : 0.55f));
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (aimed ? colours::accent : colours::panelEdge.withAlpha (empty && k != Before ? 0.55f : 1.0f));
        g.drawRoundedRectangle (area, 6.0f, aimed ? 1.6f : 1.0f);
        g.setFont (font (10.0f, true));
        g.setColour (colours::textMuted);
        g.drawText (names[k], area.reduced (8.0f, 4.0f), juce::Justification::topLeft);
        if (empty)
        {
            g.setFont (font (11.0f));
            g.drawFittedText (k == Before ? "Switch a module on in the rack" : "Drag a module here", area.reduced (8.0f).toNearestInt(), juce::Justification::centred, 2);
        }
    }

    const auto draw = [&] (ModuleId m, juce::Rectangle<float> area, bool floating, bool bright) {
        const auto colour = colourOf (m);
        const bool quiet = value (commonParam (m, Common::Bypass)) > 0;
        g.setColour (colours::panelRaised.brighter (bright ? 0.18f : 0.05f).withAlpha (floating ? 0.9f : 1.0f));
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (quiet ? colours::metalDark : colour);
        g.fillRoundedRectangle (area.withWidth (4.0f).translated (3.0f, 0.0f).reduced (0.0f, 5.0f), 2.0f);
        g.drawRoundedRectangle (area, 5.0f, 1.0f);
        g.setColour (quiet ? colours::textMuted : colours::textPrimary);
        g.setFont (font (12.0f, true));
        auto text = area.withTrimmedLeft (13.0f).withTrimmedRight (6.0f);
        const auto i = (std::size_t) m;
        if (t.active[i] && area.getWidth() > 120.0f)
        {
            g.setFont (font (10.0f));
            g.setColour (colours::textMuted);
            g.drawText (t.spectral[i] ? juce::String ("shared") : juce::String (1000.0 * t.moduleLatency[i] / rate, 1) + " ms", text.removeFromRight (42.0f), juce::Justification::centredRight);
            g.setColour (quiet ? colours::textMuted : colours::textPrimary);
            g.setFont (font (12.0f, true));
        }
        g.drawFittedText (repair::moduleName (m), text.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    };
    for (const auto& c : chips)
        if (! (dragged.has_value() && moved && *dragged == c.module))
            draw (c.module, c.area, false, &c == hovered);
    if (dragged.has_value() && moved)
        draw (*dragged, juce::Rectangle<float> (150.0f, 28.0f).withCentre (dragPoint), true, true);
}

} // namespace zygote::ui
