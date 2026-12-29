#pragma once

#include "DSP/Modules/Module.h"
#include "DSP/Analysis/EventLog.h"
#include "DSP/Engine/Parameters.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace zygote::repair
{
struct NetworkModel;

/** What the detector of one module finds in a recording. */
struct DefectReading
{
    bool measured = false;
    float severity = 0.0f;     // 0 nothing, 0.33 light, 0.66 clear, 1 strong; the decisions use this number
    float removedDb = -120.0f; // power the repair takes out, against the power of the voice
    float busy = 0.0f;         // share of the time inside a found defect
    float perMinute = 0.0f;    // events
    float strong = 0.0f;       // events per minute that stand far above the threshold
    float strength = 0.0f;     // mean severity of the stronger half of the events, 0..1
    float eventDb = -120.0f;   // level of the recording inside the events, against the voice
    float spread = 100.0f;     // clip: distance between the loudest samples, dB; small when a saturation has pressed them together
    float crest = 0.0f;        // wind: how far the loudest gusts stand above the median of what was removed, dB
    bool blurred = false;      // clip: the recording was resampled or encoded after it had been cut
    bool heard = false;        // clip: there is no flat top, but the network of the module (since 0.3) hears that something was cut or bent; removedDb is what it would change; mouth: counted by the detectors of 0.4, whole smacks included
    float raised = 0.0f;       // clip: by how much that lifts the loudest samples, dB
    float value = 0.0f;        // hum: Hz, reverb: decay in seconds, clip: level in dBFS, noise: dB below the voice, S: dB too strong
};
using DefectReadings = std::array<DefectReading, kNumModules>;

/** The voice itself. */
struct VoiceSummary
{
    float voiceDb = -120.0f, noiseDb = -120.0f; // level while somebody speaks, and in the pauses
    float spoken = 0.0f;                        // share of the time with a voice
    float pitch = 0.0f;                         // median, Hz
    float still = 0.0f;                         // share of the voiced time in which the pitch does not move: below 0.55 for people, above 0.8 for strings
    bool whispered = false;                     // speaks without a pitch
    bool music = false;                         // nobody speaks or sings: levels are those of the whole recording
    bool separate = false;                      // two sides that have nothing to do with each other: two people, two microphones
};

/** One proposal: a module and the settings that suit what was measured. */
struct Suggestion
{
    ModuleId module = ModuleId::DeNoise;
    bool shown = false; // something was found
    bool use = false;   // and it is worth a repair
    std::vector<std::pair<Param, float>> settings;
    std::string found, reason; // what was measured, and what the settings do about it
};

struct AssistantReport
{
    bool valid = false;
    double seconds = 0.0;
    VoiceSummary voice, voiceAfter;
    DefectReadings before, after; // after: the repaired recording, measured in the same way
    std::vector<Suggestion> suggestions; // one per module that was measured, in the order of the chain
    int latency = 0;              // samples, of the proposed chain
    double load = 0.0;            // measured on this computer: processing time over playing time
};

/** Z-ARA, the repair assistant. It goes through a recording the way an engineer would: one kind of defect after the other,
    each measured by the detector of its own module after the earlier ones have been repaired, so that crackle does not count
    as clicks or rumble as noise. Then it runs the whole proposed chain and measures again, to report what really changes.

    It works on a copy in engines of its own, away from the audio thread, and never touches the settings of the plug-in:
    applying a proposal is the user's decision. */
class RepairAssistant
{
public:
    using KeepGoing = std::function<bool (float progress)>; // false: stop

    /** Networks the proposed chain may use (null: none). */
    std::array<NetworkSet, kNumModules> networks {};
    int threads = 3; // of the second measurement

    /** x: 1 or 2 channels of n samples; side: two channels of reference for De-Bleed, or null. base: present settings;
        quality and content are taken from there. */
    [[nodiscard]] AssistantReport run (const float* const* x, int channels, int n, double sampleRate, const float* const* side,
                                       const ParamSet& base, const KeepGoing& keepGoing = {}) const;

    /** The settings of base with the proposals in use; modules without a proposal are switched off. */
    [[nodiscard]] static ParamSet applied (const ParamSet& base, const std::vector<Suggestion>& suggestions);
    /** Severity of a reading, 0..1. */
    [[nodiscard]] static float severityOf (ModuleId m, const DefectReading& r) noexcept;
};

} // namespace zygote::repair
