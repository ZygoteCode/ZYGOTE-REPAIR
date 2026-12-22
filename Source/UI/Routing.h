#pragma once

#include "UI/Controls.h"
#include "UI/SignalFeed.h"

namespace zygote::ui
{
/** Signal flow of the active modules: main line, two parallel lanes, main line. Modules are moved by dragging. */
class RoutingView final : public juce::Component, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    RoutingView (State& state, const SignalFeed& feed);
    ~RoutingView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void (repair::ModuleId)> onSelect;
    /** Brackets a move as one step for undo. */
    std::function<void()> onEditBegin, onEditEnd;

    enum Zone
    {
        Before = 0,
        LaneA,
        LaneB,
        After,
        Zones
    };
    /** Active modules by zone in processing order (public for the tests). */
    [[nodiscard]] std::array<std::vector<repair::ModuleId>, Zones> arrangement() const;
    /** Puts a module at a position of a zone and renumbers the chain. */
    void move (repair::ModuleId module, Zone zone, int position);

private:
    struct Chip
    {
        repair::ModuleId module;
        Zone zone;
        int index;
        juce::Rectangle<float> area;
    };
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;
    void layOut();
    [[nodiscard]] int value (repair::Param p) const;
    void set (repair::Param p, float v);
    [[nodiscard]] const Chip* chipAt (juce::Point<float> p) const;
    [[nodiscard]] std::pair<Zone, int> targetAt (juce::Point<float> p) const;

    State& state;
    const SignalFeed& feed;
    std::vector<Chip> chips;
    std::array<juce::Rectangle<float>, Zones> zones;
    juce::Rectangle<float> split, merge, input, output;
    const Chip* hovered = nullptr;
    std::optional<repair::ModuleId> dragged;
    juce::Point<float> dragPoint;
    bool moved = false;
    ChoiceBox splitMode, mergeMode;
    Knob splitFrequency, blend;
};

} // namespace zygote::ui
