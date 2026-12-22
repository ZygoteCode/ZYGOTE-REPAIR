#pragma once

#include "UI/SignalFeed.h"
#include "UI/Theme.h"

namespace zygote::ui
{
/** Level of input or output: RMS bar, peak line, scale in dBFS. */
class LevelMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LevelMeter (const juce::String& name) : title (name) { setTooltip (name + " level: bar RMS, line peak, dBFS."); }
    void push (float rmsDb, float peakLinear);
    void paint (juce::Graphics&) override;

private:
    juce::String title;
    float level = -120.0f, peak = -120.0f;
};

/** What defect type belongs to which module. */
[[nodiscard]] repair::ModuleId moduleOf (repair::DefectType t) noexcept;

/** Waveform of input and output with the found defects as lanes below, and the spectrum with noise and attenuation. */
class OverviewView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OverviewView (const SignalFeed& f);
    void paint (juce::Graphics&) override;

private:
    void paintWave (juce::Graphics&, juce::Rectangle<float>);
    void paintLanes (juce::Graphics&, juce::Rectangle<float>);
    void paintSpectrum (juce::Graphics&, juce::Rectangle<float>);
    const SignalFeed& feed;
};

/** Spectrogram of input, output or the difference, with the defects framed. */
class SpectrogramView final : public juce::Component
{
public:
    explicit SpectrogramView (const SignalFeed& f);
    void resized() override;
    void paint (juce::Graphics&) override;
    /** Draws the columns that have arrived since the last call. */
    void refresh();
    void setSource (int s);

private:
    const SignalFeed& feed;
    juce::Image image { juce::Image::RGB, SignalFeed::kColumns, SignalFeed::kRows, true, juce::SoftwareImageType() }; // scrolled pixel by pixel
    int drawn = 0, source = 1;
    std::array<juce::TextButton, 3> buttons;
};

/** Latency and processor load of every active stage. */
class PerformanceView final : public juce::Component
{
public:
    explicit PerformanceView (const SignalFeed& f) : feed (f) {}
    void paint (juce::Graphics&) override;

private:
    const SignalFeed& feed;
};

} // namespace zygote::ui
