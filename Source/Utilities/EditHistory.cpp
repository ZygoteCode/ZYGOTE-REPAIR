#include "Utilities/EditHistory.h"

namespace zygote
{
const juce::Identifier EditHistory::kCompareType { "ABCompare" };

namespace
{
    constexpr float kTolerance = 1.0e-6f;
    const juce::Identifier kSlotType { "Slot" };
    const juce::Identifier kActiveProperty { "active" };
    const juce::Identifier kPresetProperty { "_preset" }; // parameter IDs never start with '_'

    juce::String idOf (const juce::AudioProcessorParameter* p)
    {
        if (auto* ranged = dynamic_cast<const juce::RangedAudioParameter*> (p))
            return ranged->getParameterID();
        return {};
    }
} // namespace

EditHistory::EditHistory (juce::AudioProcessor& processor, std::function<bool (const juce::String&)> isMonitoring,
                          std::function<bool (const juce::String&)> isSessionSetting, size_t max)
    : parameters (processor.getParameters()), maxSteps (juce::jmax ((size_t) 1, max))
{
    for (auto* p : parameters)
    {
        const auto pid = idOf (p);
        monitoring.push_back (pid.isEmpty() || (isMonitoring != nullptr && isMonitoring (pid)));
        sessionSetting.push_back (isSessionSetting != nullptr && isSessionSetting (pid));
        p->addListener (this);
    }
    touched.assign ((size_t) parameters.size(), false);
    openGestures.assign ((size_t) parameters.size(), 0);
}

EditHistory::~EditHistory()
{
    for (auto* p : parameters)
        p->removeListener (this);
}

std::vector<float> EditHistory::capture() const
{
    std::vector<float> values;
    values.reserve ((size_t) parameters.size());
    for (auto* p : parameters)
        values.push_back (p->getValue());
    return values;
}

void EditHistory::applyValue (int index, float value)
{
    auto* p = parameters[index];
    if (std::abs (p->getValue() - value) <= kTolerance)
        return;
    // A gesture lets a host in automation-write mode record the change; the history ignores it.
    p->beginChangeGesture();
    p->setValueNotifyingHost (value);
    p->endChangeGesture();
}

//==============================================================================
void EditHistory::open()
{
    if (depth++ > 0)
        return;
    pending = capture();
    std::fill (touched.begin(), touched.end(), false);
    allParameters = false;
    pendingContext = getContext != nullptr ? getContext() : juce::String();
    std::lock_guard<std::mutex> guard (lock);
    pendingSlot = activeSlot;
}

void EditHistory::close()
{
    if (depth == 0 || --depth > 0)
        return;
    const auto now = capture();
    Step step;
    for (size_t i = 0; i < now.size(); ++i)
        if (! monitoring[i] && (allParameters || touched[i]) && std::abs (now[i] - pending[i]) > kTolerance)
            step.changes.push_back ({ (int) i, pending[i], now[i] });
    step.contextBefore = pendingContext;
    step.contextAfter = getContext != nullptr ? getContext() : juce::String();

    std::lock_guard<std::mutex> guard (lock);
    step.slotBefore = pendingSlot;
    step.slotAfter = activeSlot;
    if (step.changes.empty() && step.slotBefore == step.slotAfter && step.contextBefore == step.contextAfter)
        return;
    steps.resize (position);
    steps.push_back (std::move (step));
    if (steps.size() > maxSteps)
        steps.erase (steps.begin());
    position = steps.size();
    changeCount.fetch_add (1, std::memory_order_relaxed);
}

void EditHistory::beginAction()
{
    if (applying)
        return;
    open();
    allParameters = true;
    ++explicitDepth;
}

void EditHistory::endAction()
{
    if (applying || explicitDepth == 0)
        return;
    --explicitDepth;
    close();
}

void EditHistory::commitOpenActions()
{
    std::fill (openGestures.begin(), openGestures.end(), 0);
    explicitDepth = 0;
    if (depth > 0)
    {
        depth = 1;
        close();
    }
}

void EditHistory::parameterGestureChanged (int parameterIndex, bool gestureIsStarting)
{
    // Gestures come from the editor's controls on the message thread; those of the AUTO
    // adaptation and of undo / redo / A/B themselves are not recorded.
    if (applying || ignoreDepth > 0 || ! juce::MessageManager::existsAndIsCurrentThread())
        return;
    if (parameterIndex < 0 || parameterIndex >= parameters.size())
        return;
    const auto i = (size_t) parameterIndex;
    if (gestureIsStarting)
    {
        if (openGestures[i]++ == 0)
        {
            open();
            touched[i] = true;
        }
    }
    else if (openGestures[i] > 0 && --openGestures[i] == 0)
    {
        close();
    }
}

//==============================================================================
bool EditHistory::canUndo() const
{
    std::lock_guard<std::mutex> guard (lock);
    return position > 0;
}

bool EditHistory::canRedo() const
{
    std::lock_guard<std::mutex> guard (lock);
    return position < steps.size();
}

int EditHistory::getNumUndoSteps() const
{
    std::lock_guard<std::mutex> guard (lock);
    return (int) position;
}

bool EditHistory::undo()
{
    return undoOrRedo (true);
}

bool EditHistory::redo()
{
    return undoOrRedo (false);
}

bool EditHistory::undoOrRedo (bool isUndo)
{
    if (depth > 0 || applying)
        return false; // not in the middle of an edit
    Step step;
    {
        std::lock_guard<std::mutex> guard (lock);
        if (isUndo ? position == 0 : position >= steps.size())
            return false;
        step = isUndo ? steps[position - 1] : steps[position];
        position = isUndo ? position - 1 : position + 1;
        // Undoing or redoing an A/B switch swaps the live state with the stored slot again.
        const int targetSlot = isUndo ? step.slotBefore : step.slotAfter;
        if (targetSlot != activeSlot)
        {
            otherSlot = capture();
            otherContext = getContext != nullptr ? getContext() : juce::String();
            activeSlot = targetSlot;
        }
    }
    applying = true;
    for (const auto& c : step.changes)
        applyValue (c.index, isUndo ? c.before : c.after);
    if (setContext != nullptr)
        setContext (isUndo ? step.contextBefore : step.contextAfter);
    applying = false;
    changeCount.fetch_add (1, std::memory_order_relaxed);
    return true;
}

void EditHistory::clear()
{
    std::lock_guard<std::mutex> guard (lock);
    steps.clear();
    position = 0;
    changeCount.fetch_add (1, std::memory_order_relaxed);
}

//==============================================================================
int EditHistory::getActiveSlot() const
{
    std::lock_guard<std::mutex> guard (lock);
    return activeSlot;
}

void EditHistory::selectSlot (int slot)
{
    slot = slot != 0 ? 1 : 0;
    if (depth > 0 || applying || getActiveSlot() == slot)
        return;
    beginAction();
    const auto live = capture();
    const auto liveContext = getContext != nullptr ? getContext() : juce::String();
    std::vector<float> load;
    juce::String loadContext;
    {
        std::lock_guard<std::mutex> guard (lock);
        load = otherSlot.empty() ? live : otherSlot;
        loadContext = otherSlot.empty() ? liveContext : otherContext;
        otherSlot = live;
        otherContext = liveContext;
        activeSlot = slot;
    }
    applying = true;
    for (size_t i = 0; i < live.size(); ++i)
        if (! monitoring[i] && ! sessionSetting[i])
            applyValue ((int) i, load[i]);
    if (setContext != nullptr)
        setContext (loadContext);
    applying = false;
    endAction();
    changeCount.fetch_add (1, std::memory_order_relaxed);
}

void EditHistory::copyToOtherSlot()
{
    const auto live = capture();
    const auto liveContext = getContext != nullptr ? getContext() : juce::String();
    std::lock_guard<std::mutex> guard (lock);
    otherSlot = live;
    otherContext = liveContext;
    changeCount.fetch_add (1, std::memory_order_relaxed);
}

juce::ValueTree EditHistory::saveCompareState() const
{
    juce::ValueTree tree (kCompareType);
    std::lock_guard<std::mutex> guard (lock);
    tree.setProperty (kActiveProperty, activeSlot, nullptr);
    if (! otherSlot.empty())
    {
        juce::ValueTree slot (kSlotType);
        for (size_t i = 0; i < otherSlot.size(); ++i)
            if (! monitoring[i] && ! sessionSetting[i])
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameters[(int) i]))
                    slot.setProperty (ranged->getParameterID(), ranged->convertFrom0to1 (otherSlot[i]), nullptr);
        if (otherContext.isNotEmpty())
            slot.setProperty (kPresetProperty, otherContext, nullptr);
        tree.appendChild (slot, nullptr);
    }
    return tree;
}

void EditHistory::restoreCompareState (const juce::ValueTree& tree)
{
    const auto live = capture();
    std::lock_guard<std::mutex> guard (lock);
    steps.clear();
    position = 0;
    activeSlot = 0;
    otherSlot.clear();
    otherContext = {};
    if (tree.isValid() && tree.hasType (kCompareType))
    {
        activeSlot = (int) tree.getProperty (kActiveProperty, 0) != 0 ? 1 : 0;
        const auto slot = tree.getChildWithName (kSlotType);
        if (slot.isValid())
        {
            // Parameters the slot does not hold (a later version added them) follow the live state.
            otherSlot = live;
            for (size_t i = 0; i < live.size(); ++i)
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameters[(int) i]))
                    if (! monitoring[i] && ! sessionSetting[i] && slot.hasProperty (ranged->getParameterID()))
                        otherSlot[i] = ranged->convertTo0to1 ((float) slot.getProperty (ranged->getParameterID()));
            otherContext = slot.getProperty (kPresetProperty).toString();
        }
    }
    changeCount.fetch_add (1, std::memory_order_relaxed);
}

} // namespace zygote
