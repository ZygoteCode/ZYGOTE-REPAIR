#include "PluginEditor/PluginEditor.h"

#include "PluginProcessor/PluginProcessor.h"

namespace zygote
{
ZygoteRepairEditor::ZygoteRepairEditor (ZygoteRepairProcessor& p) : GenericAudioProcessorEditor (p) { setSize (560, 720); }
} // namespace zygote
