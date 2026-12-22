#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace zygote
{
class ZygoteRepairProcessor;

/** Plain parameter list; the real interface replaces it. */
class ZygoteRepairEditor final : public juce::GenericAudioProcessorEditor
{
public:
    explicit ZygoteRepairEditor (ZygoteRepairProcessor& p);
};

} // namespace zygote
