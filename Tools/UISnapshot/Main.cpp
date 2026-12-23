// zyrepair_ui_snapshot - draws the editor off-screen after processing a WAV file, so the interface can be reviewed and
// documented without a host.
//
//   zyrepair_ui_snapshot out.png [--in file.wav] [--size WxH] [--view overview|spectrogram|routing|performance|assistant|models]
//                        [--module index] [--set key=value]...

#include "PluginEditor/PluginEditor.h"
#include "PluginProcessor/PluginProcessor.h"
#include "RenderTool/WavFile.h"

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf ("usage: zyrepair_ui_snapshot out.png [--in file.wav] [--size WxH] [--view name] [--module index] [--set key=value]...\n");
        return 2;
    }
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    juce::ScopedJuceInitialiser_GUI juceInit;
    zygote::ZygoteRepairProcessor processor;
    juce::String view ("overview"), in, size ("1280x820");
    int module = -1;
    for (int i = 2; i + 1 < argc; i += 2)
    {
        const juce::String key (argv[i]), value (argv[i + 1]);
        if (key == "--in") in = value;
        else if (key == "--size") size = value;
        else if (key == "--view") view = value;
        else if (key == "--module") module = value.getIntValue();
        else if (key == "--set")
        {
            const auto id = value.upToFirstOccurrenceOf ("=", false, false);
            if (auto* prm = processor.getValueTreeState().getParameter (id))
                prm->setValueNotifyingHost (prm->convertTo0to1 (value.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
            else
            {
                std::fprintf (stderr, "unknown parameter %s\n", id.toRawUTF8());
                return 2;
            }
        }
    }
    zygote::tools::AudioData audio;
    std::string error;
    if (in.isNotEmpty() && ! zygote::tools::readWav (in.toStdString(), audio, error))
    {
        std::fprintf (stderr, "error: %s\n", error.c_str());
        return 1;
    }
    const double fs = in.isNotEmpty() ? audio.sampleRate : 48000.0;
    const int block = 512;
    processor.setPlayConfigDetails (2, 2, fs, block);
    processor.prepareToPlay (fs, block);

    std::unique_ptr<juce::AudioProcessorEditor> base (processor.createEditorAndMakeActive());
    auto* editor = dynamic_cast<zygote::ZygoteRepairEditor*> (base.get());
    if (editor == nullptr)
        return 1;
    editor->setSize (size.upToFirstOccurrenceOf ("x", false, true).getIntValue(), size.fromFirstOccurrenceOf ("x", false, true).getIntValue());
    const char* views[] = { "overview", "spectrogram", "routing", "performance", "assistant", "models" };
    for (int i = 0; i < (int) zygote::ZygoteRepairEditor::View::Count; ++i)
        if (view == views[i])
            editor->showView ((zygote::ZygoteRepairEditor::View) i);
    if (module >= 0 && module < zygote::repair::kNumModules)
        editor->selectModule ((zygote::repair::ModuleId) module);

    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    const int total = in.isNotEmpty() ? audio.numSamples() : (int) (4.0 * fs);
    for (int at = 0; at + block <= total; at += block)
    {
        buffer.clear();
        if (in.isNotEmpty())
            for (int ch = 0; ch < 2; ++ch)
                buffer.copyFrom (ch, 0, audio.channels[(std::size_t) juce::jmin (ch, audio.numChannels() - 1)].data() + at, block);
        processor.processBlock (buffer, midi);
        if ((at / block) % 3 == 0)
            editor->refreshFromProcessor();
    }
    for (int k = 0; k < 12; ++k)
        editor->refreshFromProcessor();
    if (view == "assistant" && processor.startAssistant())
    {
        while (processor.getAssistant().isRunning())
            juce::Thread::sleep (50);
        for (int k = 0; k < 12; ++k)
            editor->refreshFromProcessor();
    }
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    if (! stream.openedOk() || ! juce::PNGImageFormat().writeImageToStream (image, stream))
        return 1;
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
    return 0;
}
