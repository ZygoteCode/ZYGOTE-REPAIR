#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <mutex>
#include <vector>

namespace zygote
{
/** Undo / redo of the user's edits and A/B compare (v0.4).

    One step is one finished user action: a gesture of an editor control (a knob drag, a click on
    a button or a menu entry) or a compound action bracketed with beginAction() / endAction() (a
    preset, a mode, APPLY RECOMMENDED, an A/B switch), however many parameters it changes. A step
    stores, for each parameter the action changed, the value before and after it, so undo and redo
    touch only those parameters: a gesture records only the parameters it touched, a compound
    action every parameter that changed while it ran. Parameter changes without a gesture (host
    automation, the host's own controls) and the AUTO adaptation (bracketed with ScopedIgnore) are
    not steps. The monitoring switches (bypass, delta, bypass match) are never part of a step.

    A/B compare keeps two complete sets of the sound parameters; the live state belongs to the
    active slot. It leaves alone the monitoring switches and the parameters presets do not store
    (lookahead, true peak, external side-chain), which are engineering choices for the session. A
    switch is one undoable step. The inactive slot is saved with the session.

    Every method runs on the message thread, except saveCompareState() and restoreCompareState(),
    which the host may call from another (non-audio) thread. */
class EditHistory final : private juce::AudioProcessorParameter::Listener
{
public:
    /** isMonitoring: the parameter is never recorded; isSessionSetting: A/B leaves it alone. */
    EditHistory (juce::AudioProcessor& processor, std::function<bool (const juce::String&)> isMonitoring,
                 std::function<bool (const juce::String&)> isSessionSetting, size_t maxSteps = 200);
    ~EditHistory() override;

    /** Brackets a compound user action (nestable). */
    void beginAction();
    void endAction();

    /** While one exists, parameter gestures are not recorded (the AUTO adaptation). */
    class ScopedIgnore
    {
    public:
        explicit ScopedIgnore (EditHistory* h) : history (h) { if (history != nullptr) ++history->ignoreDepth; }
        ~ScopedIgnore() { if (history != nullptr) --history->ignoreDepth; }
    private:
        EditHistory* history;
        JUCE_DECLARE_NON_COPYABLE (ScopedIgnore)
    };

    /** RAII form of beginAction() / endAction(); a null history makes it a no-op. */
    class ScopedAction
    {
    public:
        explicit ScopedAction (EditHistory* h) : history (h) { if (history != nullptr) history->beginAction(); }
        ~ScopedAction() { if (history != nullptr) history->endAction(); }
    private:
        EditHistory* history;
        JUCE_DECLARE_NON_COPYABLE (ScopedAction)
    };

    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;
    bool undo();
    bool redo();
    /** Forgets every step (the host loaded another state). */
    void clear();
    /** Closes any edit still open (an editor closed in the middle of a drag) and records it. */
    void commitOpenActions();
    [[nodiscard]] int getNumUndoSteps() const;

    /** Optional context saved with each step (the preset name), restored by undo and redo. */
    std::function<juce::String()> getContext;
    std::function<void (const juce::String&)> setContext;

    //==============================================================================
    /** 0 = A, 1 = B. */
    [[nodiscard]] int getActiveSlot() const;
    /** Stores the live state in the active slot and loads the other one (one undoable step). */
    void selectSlot (int slot);
    /** Copies the live state to the inactive slot. */
    void copyToOtherSlot();

    static const juce::Identifier kCompareType;
    /** The A/B state as a child for the saved session (the inactive slot by parameter ID, plain values). */
    [[nodiscard]] juce::ValueTree saveCompareState() const;
    /** Restores the A/B state of a session (an invalid tree resets it) and clears the undo steps. */
    void restoreCompareState (const juce::ValueTree& tree);

    /** Bumped whenever steps or slots change (the editor polls it to refresh its buttons). */
    [[nodiscard]] int getChangeCount() const noexcept { return changeCount.load (std::memory_order_relaxed); }

private:
    struct Change
    {
        int index;
        float before, after;
    };
    struct Step
    {
        std::vector<Change> changes;
        int slotBefore = 0, slotAfter = 0;
        juce::String contextBefore, contextAfter;
    };

    [[nodiscard]] std::vector<float> capture() const;
    void applyValue (int index, float value);
    bool undoOrRedo (bool isUndo);
    void open();
    void close();
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int parameterIndex, bool gestureIsStarting) override;

    juce::Array<juce::AudioProcessorParameter*> parameters;
    std::vector<bool> monitoring, sessionSetting;
    const size_t maxSteps;

    // Message thread only.
    int depth = 0, explicitDepth = 0, ignoreDepth = 0;
    bool applying = false, allParameters = false;
    std::vector<float> pending;
    std::vector<bool> touched;
    std::vector<int> openGestures;
    int pendingSlot = 0;
    juce::String pendingContext;

    // Shared with the host's state calls.
    mutable std::mutex lock;
    std::vector<Step> steps;
    size_t position = 0;          // steps[0, position) are applied
    int activeSlot = 0;
    std::vector<float> otherSlot; // normalised values of the inactive slot (empty: same as the live state)
    juce::String otherContext;
    std::atomic<int> changeCount { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EditHistory)
};

} // namespace zygote
