#include "Parameters/ParameterHelp.h"

#include <array>

namespace zygote::params
{
using repair::Common;
using repair::ModuleId;
using repair::Param;

namespace
{
struct Entry
{
    Param param;
    const char* text;
};

constexpr Entry kHelp[] = {
    // ---- global
    { Param::InputGain, "Level into the repair chain." },
    { Param::OutputGain, "Level after the repair chain." },
    { Param::GlobalMix, "Balance between the original (0 %, aligned in time) and the repaired sound." },
    { Param::Quality, "Size of the shared transform. Live: 5.3 ms. Balanced: 21 ms. Studio: 43 ms, finest frequency resolution. All spectral modules share it, so the latency counts once. Networks add nothing in Live and 11 ms each in Balanced. In Studio those of De-Noise, De-Reverb and De-Wind are deeper: they look 64 ms ahead and need more of the processor, for mixing and rendering." },
    { Param::Bypass, "Click-free bypass, aligned in time." },
    { Param::Delta, "Listen to everything the chain takes out. Words you can understand in here are words you are losing." },
    { Param::GainMatch, "Brings the loud passages of the repaired sound to the level of the original, for a fair comparison." },
    { Param::SplitMode, "What the two parallel lanes receive: the full signal, low and high band, mid and side, or left and right." },
    { Param::SplitFrequency, "Crossover between the lanes in Low / High mode (linear phase, perfect sum)." },
    { Param::MergeMode, "Blend: a balance of both lanes. Sum Of Repairs: the corrections of both lanes are added to the source." },
    { Param::LaneBlend, "Balance between lane A and lane B in Blend mode." },
    { Param::CeilingOn, "Peak limiter at the output: rebuilt peaks can exceed the original level." },
    { Param::Ceiling, "Highest output level when the ceiling is on." },
    { Param::Content, "What is being repaired. The networks know voices: with Music or Mixed the signal processing works in their place, except in De-Reverb, which has a network for instruments. Voice allows faster noise tracking. With Music and Mixed held notes count neither as noise nor as reverberation. De-Wind, De-Plosive and De-Breath listen for a voice: they take a kick drum for wind." },
    { Param::Networks, "Current: what this version can do. Version 0.3, 0.2 and 0.1: the networks and the rules of those versions, for sessions that have to sound exactly as they did. Sessions saved with them keep them until you switch." },

    // ---- De-Clip
    { Param::ClipShape, "Flat Peaks: cut off at one level (converters, digital overload). Rounded Peaks: pressed together by tape, tubes or a soft limiter; the curve is undone without latency." },
    { Param::ClipMethod, "Smooth: a curve through the neighbours, very light. Autoregressive: good on everything, 8 ms of latency. Sparse: long frames, more latency. Hybrid: both check each other, 0.1 s. Neural: a network corrects the autoregressive result, best on voices, 45 ms, in Live 13; for music Autoregressive works in its place." },
    { Param::ClipAuto, "Finds the clipping level by itself, separately for both halves of the wave." },
    { Param::ClipThreshold, "Level above which samples count as clipped when Auto Threshold is off." },
    { Param::ClipSeverity, "Flat peaks: how far below the clipping level samples are still rebuilt. Rounded peaks: how far the loudest samples are spread again." },
    { Param::ClipStrength, "Share of the rebuilt peaks that is used." },
    { Param::ClipTransient, "Shorter memory for the model: better on attacks, slightly worse on held notes." },
    { Param::ClipHarmonic, "Order of the model: higher follows more harmonics and costs more." },
    { Param::ClipLookahead, "How much of the sound after a clipped peak is used. Longer is slightly better and adds latency." },
    { Param::ClipOutput, "Room for the rebuilt peaks, which are louder than the clipped ones." },

    // ---- De-Click
    { Param::ClickMode, "Standard: clicks up to some milliseconds. Digital: single bad samples and dropouts. Vinyl: ticks and pops. Thump: low-frequency bumps." },
    { Param::ClickSensitivity, "How small a click may be to be found." },
    { Param::ClickThreshold, "Fine adjustment of the detection, in dB." },
    { Param::ClickSize, "Longest event that is repaired. Longer events need more latency." },
    { Param::ClickFocusLow, "Clicks are looked for above this frequency." },
    { Param::ClickFocusHigh, "Clicks are looked for below this frequency." },
    { Param::ClickWidth, "Extends the repaired region at both ends." },
    { Param::ClickReduction, "Share of the click that is taken off." },
    { Param::ClickInterpolation, "Subtract: only the disturbance is estimated and taken off. Replace: the samples are predicted anew. Textured: with a little natural noise added back." },
    { Param::ClickTransient, "Protects drum hits and consonant attacks." },
    { Param::ClickLink, "A click found in one channel lowers the threshold in the other." },

    // ---- De-Crackle
    { Param::CrackleMode, "Material the crackle sits on: vinyl surface, voice or music." },
    { Param::CrackleSensitivity, "How small an impulse may be to be found." },
    { Param::CrackleDensity, "How large a share of the signal may be repaired." },
    { Param::CrackleLow, "Crackle is looked for above this frequency." },
    { Param::CrackleHigh, "Crackle is looked for below this frequency." },
    { Param::CrackleReduction, "Share of the crackle that is taken off." },
    { Param::CrackleSmoothing, "Steadier detection over time: less sensitive to single loud passages." },
    { Param::CrackleRebuild, "0 %: only the disturbance is taken off. 100 %: the affected samples are predicted anew." },
    { Param::CrackleTransient, "Protects cymbals and consonants." },

    // ---- De-Hum
    { Param::HumMode, "Auto finds and follows the hum. 50 Hz, 60 Hz and Manual start from a known frequency." },
    { Param::HumFrequency, "Fundamental of the hum in Manual mode." },
    { Param::HumHarmonics, "Number of harmonics that are modelled and subtracted." },
    { Param::HumTracking, "How quickly the frequency is followed. Mains is steady; old tapes are not." },
    { Param::HumWidth, "How fast the level of each harmonic may change. Narrow: only what is really constant is taken off." },
    { Param::HumReduction, "Depth of the subtraction." },
    { Param::HumDynamic, "Learns the hum in the gaps of the voice. At 0 % every moment counts the same." },
    { Param::HumTilt, "Depth for the harmonics above the fourth." },

    // ---- De-Plosive
    { Param::PlosiveEngine, "Neural: the network that also lowers wind; best with voices. Spectral: works out the burst at every frequency, also under the voice. Filter: four bands, lowest latency." },
    { Param::PlosiveDetection, "Fine adjustment of the detection, in dB. Higher finds fewer bursts." },
    { Param::PlosiveSensitivity, "How strong a burst has to be against the usual low end of the voice." },
    { Param::PlosiveFocus, "Bursts are looked for and lowered below this frequency." },
    { Param::PlosiveReduction, "Largest reduction of a burst." },
    { Param::PlosiveAttack, "Filter: how quickly the low bands go down." },
    { Param::PlosiveRelease, "How quickly it comes back." },
    { Param::PlosiveLookahead, "Filter: time to act before the burst arrives. From 6 ms on the phase is linear." },
    { Param::PlosiveDuration, "Longest burst. Longer rises are wind or music and are left alone." },
    { Param::PlosiveVoice, "Keeps the low end the voice itself has during a burst." },
    { Param::PlosiveRebuild, "Filter: 100 % goes down to the level before the burst, less goes deeper." },

    // ---- De-Wind
    { Param::WindEngine, "Neural: a network that knows voices keeps them and lowers everything that is moving air, also under them. DSP: level times shape of the turbulence, below the voice. Hybrid: both, the careful choice for sounds that are neither." },
    { Param::WindDetection, "How weak the wind may be against the voice to be treated." },
    { Param::WindFocus, "Treatment up to this frequency, fading out over the octave above. Lower it when only the rumble disturbs." },
    { Param::WindReduction, "Largest reduction." },
    { Param::WindAdaptive, "Speed at which gusts are followed." },
    { Param::WindTransient, "Lets attacks pass." },
    { Param::WindBass, "Extra protection for steady tones below 180 Hz. Notes are recognised by their phase and mostly safe without it." },
    { Param::WindVoice, "Protects the harmonics of the voice." },
    { Param::WindStereo, "Uses the difference between the capsules: two microphones hear the same voice and different wind." },

    // ---- De-Bleed
    { Param::BleedModel, "Reference + Neural: the leaking source feeds the side-chain and is subtracted; then a network, which hears the side-chain as well, takes the rest. Feed it the band, not a mix with this voice in it. Reference: the subtraction and a gain behind it. Neural: without a side-chain, with a network of its own; the voice in front stays, also in a room. Learned Profile: learns the spectra of the bleed first. Blind Gate: lowers what is far below the usual level of the wanted source." },
    { Param::BleedTarget, "The source you want to keep." },
    { Param::BleedAmount, "Corrects the estimated level of the bleed." },
    { Param::BleedStrength, "How firmly the remaining bleed is lowered. Higher takes a little of the wanted source as well." },
    { Param::BleedPreserve, "Protects the wanted source where it is clearly louder than the bleed." },
    { Param::BleedLeakage, "Largest reduction of what the cancellation leaves." },
    { Param::BleedCoherence, "Reference: share of the bleed that is subtracted with its phase. Lower it only if the path changes all the time." },
    { Param::BleedStereo, "Moves both channels towards one common gain, so the image stays still." },
    { Param::BleedArtifact, "Smoother gains: fewer chirps, slightly more bleed." },
    { Param::BleedLearn, "Hold while only the bleed is heard (Learned Profile)." },

    // ---- De-Noise
    { Param::NoiseMode, "Neural: a network that knows voices takes everything else away, also noise that changes. Hybrid: the same with the signal processing beside it; laughter, effects and music are lowered less. Without a network: Voice for speech and singing, Spectral neutral, Broadband for hiss (keeps every tone), Adaptive for changing noise." },
    { Param::NoiseReduction, "Largest reduction. With a network the end of the range means everything; turn it down to keep some of the place. The signal processing works best at 20 to 30." },
    { Param::NoiseThreshold, "Moves the decision between noise and signal, in dB." },
    { Param::NoiseSensitivity, "How firmly everything near the noise level is lowered." },
    { Param::NoiseProfile, "Automatic: the noise is estimated all the time. Learned: a stored profile. Learned + Automatic: its shape at the current level." },
    { Param::NoiseLearn, "Hold while only the noise is heard. The profile is saved with the session." },
    { Param::NoiseAdaptive, "How fast the estimate follows changing noise. Slow is right for steady noise and for rooms: a fast estimate takes the tail of a room for noise." },
    { Param::NoiseAttack, "Time to open when the signal returns." },
    { Param::NoiseRelease, "Time to close when the signal ends." },
    { Param::NoiseSmoothing, "Memory of the estimate: higher is steadier, lower is quicker." },
    { Param::NoiseLow, "Nothing is reduced below this frequency." },
    { Param::NoiseHigh, "Nothing is reduced above this frequency." },
    { Param::NoiseTransient, "Lets attacks pass untouched." },
    { Param::NoiseVoice, "Noise that the voice hides anyway stays: less processing where it would not be heard." },
    { Param::NoiseMusic, "Keeps sustained tones out of the noise estimate." },
    { Param::NoiseArtifact, "Averages the gain where little signal is left: no musical noise." },

    // ---- De-Reverb
    { Param::ReverbMode, "Voice: default. Music: gentle, without prediction. Room: early reflections too. Ambience: what the channels do not share. Hybrid: all together. Extreme Repair: longest filters, deepest reduction." },
    { Param::ReverbEngine, "Hybrid: a linear prediction takes out what follows from the past, with its phase, then a network cleans the rest. Neural: the network alone. DSP: the prediction with a bank of room models, also for music." },
    { Param::ReverbAmount, "How firmly the reverberation is lowered." },
    { Param::ReverbEarly, "How soon after the direct sound the treatment begins: from about 66 ms (0 %) to 22 ms (100 %)." },
    { Param::ReverbTail, "Largest reduction of the tail." },
    { Param::ReverbCharacter, "Moves the treatment towards the lows (-) or the highs (+)." },
    { Param::ReverbDirect, "Protects attacks and clearly direct sound." },
    { Param::ReverbAuto, "Finds the decay time by itself, in 40 bands." },
    { Param::ReverbDecay, "Decay time of the room when Auto Decay is off." },
    { Param::ReverbLowShape, "Treatment of the lows against the average." },
    { Param::ReverbHighShape, "Treatment of the highs against the average." },
    { Param::ReverbVoice, "Protects the harmonics of the voice." },
    { Param::ReverbWidth, "Narrows the stereo image after the treatment; much of a room sits in the sides." },
    { Param::ReverbLevel, "Without its room a voice is quieter, 5 dB from two metres away. This gives back what is missing, up to 9 dB, so that it stays as loud as it came." },
    { Param::ReverbArtifact, "Smoother gains: less watery, slightly more room." },

    // ---- Mouth De-Click
    { Param::MouthEngine, "Neural Repair: two small networks. One finds clicks, whose samples are rebuilt from the voice around them; the other one whole smacks of the lips, which go down to the level of the room. 24 ms, in Live 14. Neural: the clicks are only made quieter, some ms of latency. DSP: rules on level and duration, no network." },
    { Param::MouthSensitivity, "How weak a smack of the lips or the tongue may be to be found." },
    { Param::MouthClicks, "How weak the shortest clicks may be to be found." },
    { Param::MouthSize, "Longest event that is treated." },
    { Param::MouthReduction, "Largest reduction of an event." },
    { Param::MouthConsonant, "Protects consonants, which rise and stay up." },
    { Param::MouthBreath, "Clicks inside a breath have to be clearer to be treated." },
    { Param::MouthTexture, "Leaves a little of the event so the place does not sound empty." },
    { Param::MouthRepair, "Share of the repair that is used." },
    { Param::MouthAdaptive, "Raises the threshold where the voice itself is full of small impulses." },

    // ---- De-Breath
    { Param::BreathMode, "Natural: loud breaths come down to a set level below the voice. Controlled: all go down by the same amount. Remove: replaced by the tone of the room." },
    { Param::BreathEngine, "Neural: a small network trained on real breaths tells them from consonants. DSP: rules on level, noise and pitch." },
    { Param::BreathThreshold, "Quieter breaths are left alone." },
    { Param::BreathSensitivity, "How clearly a sound has to be a breath." },
    { Param::BreathReduction, "Largest reduction (Natural and Controlled)." },
    { Param::BreathMinimum, "Shorter sounds are consonants, not breaths." },
    { Param::BreathMaximum, "Longer sounds are noise, not breaths." },
    { Param::BreathAttack, "Fade down at the start of a breath." },
    { Param::BreathRelease, "Fade back at its end." },
    { Param::BreathHold, "Time before the fade back begins." },
    { Param::BreathLevel, "Natural: level of a breath below the voice." },
    { Param::BreathNatural, "Keeps breaths that far above the tone of the room, so the phrase still breathes." },
    { Param::BreathVoice, "Longer proof before a hiss next to a loud voice counts as a breath." },

    // ---- De-Ess
    { Param::EssMode, "Leveler: every sibilant gets one gain and lands on the same level, as with clip gain by hand. Adaptive: a threshold that protects t, f and th. Wide: the whole signal goes down for a moment. Split: dynamic filters. Spectral: only the peaks. Hybrid: filters and peaks." },
    { Param::EssEngine, "Leveler and Adaptive: who finds the sibilants. Neural: a network that knows within milliseconds how loud the whole S will be, so its beginning is treated like the rest; no more latency than Classic. Studio: a larger one that hears every S to its end, 0.17 s of latency. Classic: the small classifier of versions 0.1 to 0.3." },
    { Param::EssTarget, "Leveler: how loud the sibilants should be against the voice." },
    { Param::EssEvenness, "Leveler: 100 % brings every sibilant to the same level, 0 % moves all of them by the same amount." },
    { Param::EssLift, "Leveler: how much a sibilant that is too soft may be raised." },
    { Param::EssAhead, "Leveler: hears each sibilant to its end before setting its gain. Adds 0.3 s of latency: for mixing, not for recording." },
    { Param::EssWhistle, "Leveler and Adaptive: narrow cuts that follow the whistle inside a sibilant." },
    { Param::EssFrequency, "Wide, Split, Spectral and Hybrid: where the sibilants of this voice begin. Leveler and Adaptive find it themselves." },
    { Param::EssFocus, "Low: a wide band. High: only the strongest region." },
    { Param::EssThreshold, "Highest level of a sibilant against the vowels around it, for every function but the Leveler. The level of the recording does not matter." },
    { Param::EssRange, "Largest reduction." },
    { Param::EssRatio, "How firmly sibilants above the threshold are lowered." },
    { Param::EssAttack, "How quickly the reduction starts." },
    { Param::EssRelease, "How quickly it ends." },
    { Param::EssLookahead, "Time to act before the sibilant arrives." },
    { Param::EssSensitivity, "How clearly a sound has to be a sibilant." },
    { Param::EssBrightness, "Spares the air above the sibilant." },
    { Param::EssGuard, "Protects the short bursts of t and k, which carry the words." },
    { Param::EssLink, "Same reduction in both channels." },
};

constexpr const char* kCommon[(std::size_t) Common::Count] = {
    "Switches the module on. An unused module costs neither time nor latency.",
    "The module stays in place, aligned in time, without acting.",
    "Only the soloed modules act.",
    "Removed: hear what this module takes out. Detector: hear what it listens to.",
    "Balance between the input of the module and its repair.",
    "Level into the module.",
    "Level out of the module.",
    "Linked: one decision for both channels. Dual Mono: each on its own. Mid / Side, or only one of them.",
    "Main: in line with the others. A and B: two lanes side by side, aligned and merged.",
    "Position in the chain, 1 to 12.",
};

} // namespace

const char* helpFor (Param p) noexcept
{
    static const auto table = [] {
        std::array<const char*, (std::size_t) repair::kNumParams> t {};
        t.fill ("");
        for (const auto& e : kHelp)
            t[(std::size_t) e.param] = e.text;
        for (int m = 0; m < repair::kNumModules; ++m)
            for (int c = 0; c < (int) Common::Count; ++c)
                t[(std::size_t) repair::commonParam ((ModuleId) m, (Common) c)] = kCommon[(std::size_t) c];
        return t;
    }();
    return (int) p >= 0 && (int) p < repair::kNumParams ? table[(std::size_t) p] : "";
}

const char* helpFor (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::DeClip: return "Rebuilds peaks that a converter or a gain stage cut off or bent. Where nothing was damaged the recording passes as it came.";
        case ModuleId::DeClick: return "Takes out clicks, digital glitches, vinyl ticks and thumps.";
        case ModuleId::DeCrackle: return "Takes out dense small impulses: vinyl surface, electrical crackle.";
        case ModuleId::DeHum: return "Models mains hum and its harmonics and subtracts them. No notches, no latency.";
        case ModuleId::DePlosive: return "Lowers the air blasts of P, B and T, and only while they last.";
        case ModuleId::DeWind: return "Takes the wind at the microphone out from under a voice; the network takes the noise around it as well.";
        case ModuleId::DeBleed: return "Lowers another source that leaks into this microphone, best with that source on the side-chain.";
        case ModuleId::DeNoise: return "Lowers noise around and under a voice; under music, steady noise.";
        case ModuleId::DeReverb: return "Lowers the room behind the recording.";
        case ModuleId::MouthDeClick: return "Takes out lip smacks, saliva and tongue clicks without eating consonants.";
        case ModuleId::DeBreath: return "Finds breaths and lowers, levels or replaces them.";
        case ModuleId::DeEss: return "Tames sibilants that are too strong for the vowels around them.";
        default: break;
    }
    return "";
}

} // namespace zygote::params
