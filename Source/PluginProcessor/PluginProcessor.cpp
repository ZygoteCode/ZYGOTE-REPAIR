#include "PluginProcessor/PluginProcessor.h"

#include "PluginEditor/PluginEditor.h"

namespace zygote
{
namespace
{
    const juce::Identifier kNoiseType { "NOISE_PROFILE" }, kBleedType { "BLEED_PROFILE" };

    /** Copies base64 data into a float array when size and values are sound. */
    bool readFloats (const juce::ValueTree& tree, float* out, std::size_t count)
    {
        juce::MemoryBlock block;
        if (! tree.isValid() || ! block.fromBase64Encoding (tree.getProperty ("data").toString()) || block.getSize() != count * sizeof (float))
            return false;
        std::memcpy (out, block.getData(), block.getSize());
        return std::all_of (out, out + count, [] (float v) { return std::isfinite (v) && v >= 0.0f; });
    }

    juce::ValueTree writeFloats (const juce::Identifier& type, const float* data, std::size_t count)
    {
        juce::ValueTree tree (type);
        tree.setProperty ("data", juce::MemoryBlock (data, count * sizeof (float)).toBase64Encoding(), nullptr);
        return tree;
    }
}

ZygoteRepairProcessor::ZygoteRepairProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Side-chain", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "ZYGOTE_REPAIR_STATE", params::createParameterLayout()),
      history (*this, [] (const juce::String& pid) { return params::isMonitoringParameter (pid); },
               [] (const juce::String& pid) { return params::isExcludedFromPresets (pid); }),
      reader (state)
{
    networksWanted = state.getRawParameterValue (params::idOf (repair::Param::Networks));
    bypassParameter = dynamic_cast<juce::AudioParameterBool*> (state.getParameter (params::idOf (repair::Param::Bypass)));
    jassert (bypassParameter != nullptr);
    history.getContext = [this] { return getPresetManager().getCurrentName(); };
    history.setContext = [this] (const juce::String& name) { getPresetManager().setCurrentName (name); };
    audioIn.assign ((std::size_t) kAudioCapacity, 0.0f);
    audioOut.assign ((std::size_t) kAudioCapacity, 0.0f);
    eventBuffer.resize ((std::size_t) kEventCapacity);
    startTimerHz (15);
}

ZygoteRepairProcessor::~ZygoteRepairProcessor() { stopTimer(); }

bool ZygoteRepairProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (! ((in == stereo && out == stereo) || (in == mono && (out == mono || out == stereo))))
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto& side = layouts.inputBuses.getReference (1);
        if (! side.isDisabled() && side != mono && side != stereo)
            return false;
    }
    return true;
}

void ZygoteRepairProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    const int block = juce::jmax (1, maximumExpectedSamplesPerBlock);
    monoInput.assign ((std::size_t) block, 0.0f);
    reader.read (current);
    engine.setParameters (current);
    engine.prepare (sampleRate, block);
    giveNetworks (takeNetworks());
    {
        const std::scoped_lock guard (learnedLock);
        refreshLearned();
        giveToEngine (stored);
    }
    wasLearning = false;
    eventsSent = 0;
    audioFifo.reset();
    eventFifo.reset();
    assistant.prepare (sampleRate);
    engineLatency.store (engine.latency());
    setLatencySamples (engine.latency());
}

void ZygoteRepairProcessor::reset() { engine.reset(); }

void ZygoteRepairProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
    if (n <= 0 || numIn <= 0 || numOut <= 0)
        return;
    const int step = (int) monoInput.size();
    if (n > step)
    {
        // A host that exceeds its announced block size: process in pieces of the prepared size.
        for (int offset = 0; offset < n && step > 0; offset += step)
        {
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), offset, juce::jmin (step, n - offset));
            juce::MidiBuffer none;
            processBlock (view, none);
        }
        return;
    }

    const int channels = juce::jmin (numIn, numOut, 2);
    const bool display = displayWanted.load (std::memory_order_relaxed);
    if (display)
    {
        juce::FloatVectorOperations::copy (monoInput.data(), buffer.getReadPointer (0), n);
        if (channels == 2)
        {
            juce::FloatVectorOperations::add (monoInput.data(), buffer.getReadPointer (1), n);
            juce::FloatVectorOperations::multiply (monoInput.data(), 0.5f, n);
        }
    }

    const float* side[2] { nullptr, nullptr };
    bool hasSide = false;
    if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
    {
        const auto view = getBusBuffer (buffer, true, 1);
        if (view.getNumChannels() > 0)
        {
            side[0] = view.getReadPointer (0);
            side[1] = view.getReadPointer (juce::jmin (1, view.getNumChannels() - 1));
            hasSide = true;
        }
    }

    if (learnedIn.read (audioLearned))
        giveToEngine (audioLearned);
    reader.read (current);
    engine.setParameters (current);

    float* io[2] { buffer.getWritePointer (0), channels == 2 ? buffer.getWritePointer (1) : nullptr };
    assistant.push (io, channels, hasSide ? side : nullptr, n);
    engine.process (io, channels, hasSide ? side : nullptr, n);
    if (channels == 1 && numOut == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);
    engineLatency.store (engine.latency(), std::memory_order_relaxed);

    const bool learning = (current.on (repair::Param::NoiseLearn) && current.on (repair::Param::NoiseOn))
                          || (current.on (repair::Param::BleedLearn) && current.on (repair::Param::BleedOn));
    if (wasLearning && ! learning)
    {
        engine.denoise().exportProfile (learnedOut.back().noise);
        learnedOut.back().bleed = engine.debleed().profile();
        learnedOut.publish();
    }
    wasLearning = learning;

    telemetry.back() = engine.telemetry();
    telemetry.publish();
    if (display)
        publishDisplay (monoInput.data(), buffer, channels, n);
}

void ZygoteRepairProcessor::publishDisplay (const float* in, const juce::AudioBuffer<float>& out, int channels, int n) noexcept
{
    int s1, n1, s2, n2;
    audioFifo.prepareToWrite (n, s1, n1, s2, n2);
    const float* l = out.getReadPointer (0);
    const float* r = channels == 2 ? out.getReadPointer (1) : l;
    const auto copy = [&] (int start, int count, int offset) {
        for (int i = 0; i < count; ++i)
        {
            audioIn[(std::size_t) (start + i)] = in[offset + i];
            audioOut[(std::size_t) (start + i)] = 0.5f * (l[offset + i] + r[offset + i]);
        }
    };
    copy (s1, n1, 0);
    copy (s2, n2, n1);
    audioFifo.finishedWrite (n1 + n2); // a full FIFO drops the rest of the block

    const auto total = engine.events().total();
    eventsSent = juce::jmax (eventsSent, total > (std::uint64_t) kEventCapacity ? total - (std::uint64_t) kEventCapacity : 0);
    while (eventsSent < total)
    {
        eventFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 < 1)
            break;
        eventBuffer[(std::size_t) (n1 > 0 ? s1 : s2)] = engine.events().at (eventsSent++);
        eventFifo.finishedWrite (1);
    }
}

int ZygoteRepairProcessor::readAudio (float* input, float* output, int maxSamples) noexcept
{
    int s1, n1, s2, n2;
    audioFifo.prepareToRead (maxSamples, s1, n1, s2, n2);
    std::copy_n (audioIn.begin() + s1, n1, input);
    std::copy_n (audioIn.begin() + s2, n2, input + n1);
    std::copy_n (audioOut.begin() + s1, n1, output);
    std::copy_n (audioOut.begin() + s2, n2, output + n1);
    audioFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

int ZygoteRepairProcessor::readEvents (repair::DefectEvent* out, int maxEvents) noexcept
{
    int s1, n1, s2, n2;
    eventFifo.prepareToRead (maxEvents, s1, n1, s2, n2);
    std::copy_n (eventBuffer.begin() + s1, n1, out);
    std::copy_n (eventBuffer.begin() + s2, n2, out + n1);
    eventFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void ZygoteRepairProcessor::timerCallback()
{
    // The engine changes its latency on the audio thread, behind a crossfade; the host is told from here.
    const int now = engineLatency.load (std::memory_order_relaxed);
    if (now != getLatencySamples())
        setLatencySamples (now);
    exchangeNetworks();
}

/** Another model was installed, or those of another version are wanted: the engine takes them while the host gets silence for a moment. */
void ZygoteRepairProcessor::exchangeNetworks()
{
    if (modelsSeen < 0 || (models->generation() == modelsSeen && versionGiven == wantedVersion()))
        return;
    const auto networks = takeNetworks(); // those nobody has used yet are read here, while the audio still runs
    suspendProcessing (true);
    {
        const juce::ScopedLock guard (getCallbackLock());
        giveNetworks (networks);
    }
    suspendProcessing (false);
}

ZygoteRepairProcessor::Networks ZygoteRepairProcessor::takeNetworks() const
{
    Networks n;
    n.seen = models->generation(); // before the lists are looked at: whatever changes meanwhile is a change
    n.version = wantedVersion();
    n.weights = models->networks (n.version);
    return n;
}

void ZygoteRepairProcessor::giveNetworks (const Networks& n)
{
    versionGiven = n.version;
    for (int m = 0; m < repair::kNumModules; ++m)
        engine.setNetworks ((repair::ModuleId) m, n.weights[(std::size_t) m]);
    engine.applyNow(); // a module with a network may have another latency
    engineLatency.store (engine.latency(), std::memory_order_relaxed);
    modelsSeen = n.seen;
}

repair::ParamSet ZygoteRepairProcessor::readSettings() const
{
    repair::ParamSet p;
    for (int i = 0; i < repair::kNumParams; ++i)
        p[(repair::Param) i] = state.getRawParameterValue (repair::paramInfo ((repair::Param) i).id)->load();
    return p;
}

void ZygoteRepairProcessor::applyProposal (const std::vector<repair::Suggestion>& suggestions)
{
    const EditHistory::ScopedAction step (&history);
    history.copyToOtherSlot();
    const auto now = readSettings(), wanted = repair::RepairAssistant::applied (now, suggestions);
    for (int i = 0; i < repair::kNumParams; ++i)
    {
        const auto p = (repair::Param) i;
        if (juce::approximatelyEqual (now[p], wanted[p]))
            continue;
        if (auto* parameter = state.getParameter (params::idOf (p)))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (wanted[p]));
            parameter->endChangeGesture();
        }
    }
}

presets::PresetManager& ZygoteRepairProcessor::getPresetManager()
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (presetManager == nullptr)
        presetManager = std::make_unique<presets::PresetManager> (state);
    return *presetManager;
}

//==================================================================================================
void ZygoteRepairProcessor::giveToEngine (const Learned& l) noexcept
{
    engine.denoise().importProfile (l.noise);
    engine.debleed().importProfile (l.bleed);
}

/** Takes what the audio thread finished learning (learnedLock held). */
void ZygoteRepairProcessor::refreshLearned() { (void) learnedOut.read (stored); }

void ZygoteRepairProcessor::sendLearned()
{
    learnedIn.back() = stored;
    learnedIn.publish();
}

bool ZygoteRepairProcessor::hasNoiseProfile()
{
    const std::scoped_lock guard (learnedLock);
    refreshLearned();
    return stored.noise.valid;
}

void ZygoteRepairProcessor::clearNoiseProfile()
{
    const std::scoped_lock guard (learnedLock);
    refreshLearned();
    stored.noise.valid = false;
    sendLearned();
}

bool ZygoteRepairProcessor::hasBleedProfile()
{
    const std::scoped_lock guard (learnedLock);
    refreshLearned();
    return stored.bleed.count > 0;
}

void ZygoteRepairProcessor::clearBleedProfile()
{
    const std::scoped_lock guard (learnedLock);
    refreshLearned();
    stored.bleed = {};
    sendLearned();
}

void ZygoteRepairProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("stateVersion", params::kStateVersion, nullptr);
    tree.removeChild (tree.getChildWithName (EditHistory::kCompareType), nullptr);
    tree.appendChild (history.saveCompareState(), nullptr);
    for (const auto& type : { kNoiseType, kBleedType })
        tree.removeChild (tree.getChildWithName (type), nullptr);
    {
        const std::scoped_lock guard (learnedLock);
        refreshLearned();
        if (stored.noise.valid)
            tree.appendChild (writeFloats (kNoiseType, stored.noise.power[0].data(), sizeof (stored.noise.power) / sizeof (float)), nullptr);
        if (stored.bleed.count > 0)
            tree.appendChild (writeFloats (kBleedType, stored.bleed.atom[0].data(), (std::size_t) (stored.bleed.count * repair::DeBleed::kBands)), nullptr);
    }
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void ZygoteRepairProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const auto compare = tree.getChildWithName (EditHistory::kCompareType);
    tree.removeChild (compare, nullptr);
    const auto noise = tree.getChildWithName (kNoiseType), bleed = tree.getChildWithName (kBleedType);
    tree.removeChild (noise, nullptr);
    tree.removeChild (bleed, nullptr);

    juce::StringArray present;
    for (const auto& child : tree)
        present.add (child.getProperty ("id").toString());
    state.replaceState (tree);
    // Parameters a session does not contain (saved by an older version) take their defaults. Only the networks and the rules stay those it was
    // made with, so that it sounds the same until somebody decides otherwise (Models page).
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! present.contains (ranged->getParameterID()))
                ranged->setValueNotifyingHost (ranged->getDefaultValue());
    if (const int saved = std::max (1, (int) tree.getProperty ("stateVersion", 1)); saved < params::kStateVersion) // 1 to 3: versions 0.1 to 0.3, like Param::Networks
        if (auto* version = state.getParameter (params::idOf (repair::Param::Networks)); saved < 2 || wantedVersion() == models::ModelStore::kCurrent)
            version->setValueNotifyingHost (version->convertTo0to1 ((float) saved));
    if (juce::MessageManager::existsAndIsCurrentThread())
        exchangeNetworks(); // at once: a host may render before the timer comes round
    history.restoreCompareState (compare);

    const std::scoped_lock guard (learnedLock);
    refreshLearned();
    stored.noise.valid = readFloats (noise, stored.noise.power[0].data(), sizeof (stored.noise.power) / sizeof (float));
    stored.bleed = {};
    for (int n = 1; n <= repair::DeBleed::kAtoms; ++n)
        if (readFloats (bleed, stored.bleed.atom[0].data(), (std::size_t) (n * repair::DeBleed::kBands)))
            stored.bleed.count = n;
    if (stored.bleed.count == 0)
        stored.bleed = {};
    sendLearned();
}

juce::AudioProcessorEditor* ZygoteRepairProcessor::createEditor() { return new ZygoteRepairEditor (*this); }

} // namespace zygote

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new zygote::ZygoteRepairProcessor(); }
