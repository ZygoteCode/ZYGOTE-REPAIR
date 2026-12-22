#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "DSP/Engine/Parameters.h"

#include <array>

namespace zygote::params
{
/** Version of the saved state layout (stored as an attribute; used to migrate old sessions). */
inline constexpr int kStateVersion = 1;

/** Identifier, host name ("De-Noise Reduction") and value text of a parameter. Identifiers come from
    ParameterTable.def and never change: hosts store automation and sessions by identifier. */
[[nodiscard]] juce::String idOf (repair::Param p);
[[nodiscard]] juce::String hostName (repair::Param p);
[[nodiscard]] juce::String valueText (repair::Param p, float value);

/** Monitoring switches (bypass, delta, gain match, solo, listen) and the momentary LEARN button: not part of
    presets, undo steps or the A/B comparison. */
[[nodiscard]] bool isMonitoringParameter (const juce::String& parameterId);
/** Parameters presets neither store nor apply (the monitoring switches). */
[[nodiscard]] bool isExcludedFromPresets (const juce::String& parameterId);

[[nodiscard]] juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** Cached raw-value pointers, read once per audio block into the engine parameters (RT-safe). */
class ParameterReader
{
public:
    explicit ParameterReader (juce::AudioProcessorValueTreeState& state);
    void read (repair::ParamSet& p) const noexcept;

private:
    std::array<std::atomic<float>*, (std::size_t) repair::kNumParams> values {};
};

} // namespace zygote::params
