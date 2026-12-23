#include "UI/Displays.h"

namespace zygote::ui
{
using repair::DefectType;
using repair::ModuleId;

namespace
{
constexpr float kTopDb = 0.0f, kBottomDb = -100.0f;

float xOfHz (double hz, juce::Rectangle<float> r)
{
    return r.getX() + r.getWidth() * (float) (std::log (hz / SignalFeed::kLowHz) / std::log (SignalFeed::kHighHz / SignalFeed::kLowHz));
}
float yOfDb (float db, juce::Rectangle<float> r) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, (kTopDb - db) / (kTopDb - kBottomDb)); }

/** Dark blue, violet, orange, pale yellow: rising brightness, readable without colour vision. */
juce::Colour heat (float v)
{
    static const std::array<juce::Colour, 256> table = [] {
        const std::array<std::pair<float, juce::Colour>, 6> stops { { { 0.0f, juce::Colour (0xff101216) }, { 0.25f, juce::Colour (0xff1f2a5a) }, { 0.45f, juce::Colour (0xff6b3a8c) },
                                                                     { 0.65f, juce::Colour (0xffd0526a) }, { 0.82f, juce::Colour (0xfff5a24a) }, { 1.0f, juce::Colour (0xfffdf3c8) } } };
        std::array<juce::Colour, 256> t;
        for (int i = 0; i < 256; ++i)
        {
            const float x = (float) i / 255.0f;
            std::size_t k = 0;
            while (k + 2 < stops.size() && x > stops[k + 1].first)
                ++k;
            t[(std::size_t) i] = stops[k].second.interpolatedWith (stops[k + 1].second, juce::jlimit (0.0f, 1.0f, (x - stops[k].first) / (stops[k + 1].first - stops[k].first)));
        }
        return t;
    }();
    return table[(std::size_t) juce::jlimit (0, 255, juce::roundToInt (v * 255.0f))];
}
} // namespace

ModuleId moduleOf (DefectType t) noexcept
{
    switch (t)
    {
        case DefectType::Clip: return ModuleId::DeClip;
        case DefectType::Click: return ModuleId::DeClick;
        case DefectType::Crackle: return ModuleId::DeCrackle;
        case DefectType::Hum: return ModuleId::DeHum;
        case DefectType::Plosive: return ModuleId::DePlosive;
        case DefectType::Wind: return ModuleId::DeWind;
        case DefectType::Bleed: return ModuleId::DeBleed;
        case DefectType::Noise: return ModuleId::DeNoise;
        case DefectType::Reverb: return ModuleId::DeReverb;
        case DefectType::Mouth: return ModuleId::MouthDeClick;
        case DefectType::Breath: return ModuleId::DeBreath;
        case DefectType::Sibilance: return ModuleId::DeEss;
    }
    return ModuleId::DeNoise;
}

// ---- meter ------------------------------------------------------------------------------------------------

void LevelMeter::push (float rmsDb, float peakLinear)
{
    level = juce::jmax (rmsDb, level - 1.6f);
    peak = juce::jmax (juce::Decibels::gainToDecibels (peakLinear, -120.0f), peak - 0.5f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (colours::textMuted);
    g.setFont (font (11.0f, true));
    g.drawText (title, r.removeFromTop (16.0f), juce::Justification::centred);
    r.removeFromTop (2.0f);
    auto scale = r.removeFromLeft (20.0f);
    const auto y = [&r] (float db) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, (6.0f - db) / 66.0f); };
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 3.0f);
    g.setFont (font (9.5f));
    for (const int db : { 6, 0, -6, -12, -18, -24, -36, -48, -60 })
    {
        g.setColour (colours::panelEdge);
        g.drawHorizontalLine (juce::roundToInt (y ((float) db)), r.getX(), r.getRight());
        g.setColour (colours::textMuted);
        g.drawText (juce::String (db), scale.withY (y ((float) db) - 6.0f).withHeight (12.0f).withTrimmedRight (3.0f), juce::Justification::centredRight);
    }
    if (level > -60.0f)
    {
        juce::ColourGradient grad (colours::meterHigh, 0.0f, y (0.0f), colours::meterLow, 0.0f, y (-40.0f), false);
        grad.addColour (0.35, colours::meterMid);
        g.setGradientFill (grad);
        g.fillRect (juce::Rectangle<float> (r.getX() + 2.0f, y (level), r.getWidth() - 4.0f, r.getBottom() - y (level)));
    }
    if (peak > -60.0f)
    {
        g.setColour (peak > -0.1f ? colours::warning : colours::textPrimary);
        g.fillRect (juce::Rectangle<float> (r.getX() + 2.0f, y (peak) - 0.75f, r.getWidth() - 4.0f, 1.5f));
    }
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

// ---- overview ---------------------------------------------------------------------------------------------

OverviewView::OverviewView (const SignalFeed& f) : feed (f)
{
    setTitle ("Overview");
    setTooltip ("Left: input (grey) and output (blue) of the last eight seconds; below, the defects each module has found. Right: spectrum of input and output, "
                "noise estimate (dashed) and attenuation (filled from the top).");
}

void OverviewView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    auto right = r.removeFromRight (r.getWidth() * 0.40f);
    r.removeFromRight (14.0f);
    auto lanes = r.removeFromBottom (12.0f * 7.0f);
    r.removeFromBottom (6.0f);
    paintWave (g, r);
    paintLanes (g, lanes);
    paintSpectrum (g, right);
}

void OverviewView::paintWave (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (colours::background.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 4.0f);
    const float mid = r.getCentreY(), half = r.getHeight() * 0.48f, w = r.getWidth() / (float) SignalFeed::kColumns;
    // Compressed amplitude scale: quiet defects stay visible.
    const auto y = [&] (float v) { return mid - half * (v >= 0.0f ? 1.0f : -1.0f) * std::pow (juce::jmin (1.0f, std::abs (v)), 0.6f); };
    g.setColour (colours::panelEdge);
    g.drawHorizontalLine (juce::roundToInt (mid), r.getX(), r.getRight());
    juce::Path in, out;
    for (int age = 0; age < SignalFeed::kColumns; ++age)
    {
        const auto& c = feed.column (age);
        const float x = r.getRight() - (float) (age + 1) * w;
        if (c.inHigh > c.inLow)
            in.addRectangle (x, y (c.inHigh), w + 0.3f, juce::jmax (0.6f, y (c.inLow) - y (c.inHigh)));
        if (c.outHigh > c.outLow)
            out.addRectangle (x, y (c.outHigh), w + 0.3f, juce::jmax (0.6f, y (c.outLow) - y (c.outHigh)));
    }
    g.setColour (colours::textMuted.withAlpha (0.55f));
    g.fillPath (in);
    g.setColour (colours::accent.withAlpha (0.85f));
    g.fillPath (out);
    g.setFont (font (10.5f, true));
    g.setColour (colours::textSecondary);
    g.drawText ("INPUT", r.reduced (6.0f, 3.0f), juce::Justification::topLeft);
    g.setColour (colours::accent);
    g.drawText ("OUTPUT", r.reduced (6.0f, 3.0f).withTrimmedLeft (44.0f), juce::Justification::topLeft);
}

void OverviewView::paintLanes (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float h = r.getHeight() / 12.0f;
    const double perSecond = r.getWidth() / SignalFeed::kSeconds, rate = feed.sampleRate();
    const auto newest = feed.column (0).time;
    const auto& tele = feed.telemetry();
    for (int m = 0; m < repair::kNumModules; ++m)
    {
        auto lane = r.withY (r.getY() + h * (float) m).withHeight (h);
        const bool on = tele.active[(std::size_t) m];
        g.setColour (colourOf ((ModuleId) m).withAlpha (on ? 0.16f : 0.05f));
        g.fillRect (lane.reduced (0.0f, 0.75f));
    }
    if (newest <= 0)
        return;
    for (const auto& e : feed.events())
    {
        const auto m = moduleOf (e.type);
        const float x1 = r.getRight() - (float) ((double) (newest - e.start) / rate * perSecond);
        const float x0 = juce::jmax (r.getX(), x1), len = (float) (e.length / rate * perSecond);
        const float x2 = juce::jmin (r.getRight(), x1 + juce::jmax (2.0f, len));
        if (x2 <= r.getX() || x0 >= r.getRight())
            continue;
        g.setColour (colourOf (m).withAlpha (0.45f + 0.55f * juce::jlimit (0.0f, 1.0f, e.severity)));
        g.fillRect (juce::Rectangle<float> (x0, r.getY() + h * (float) (int) m + 0.75f, x2 - x0, h - 1.5f));
    }
}

void OverviewView::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (colours::background.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setFont (font (9.5f));
    for (const int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        const float x = xOfHz (hz, r);
        g.setColour (colours::panelEdge.withAlpha (0.7f));
        g.drawVerticalLine (juce::roundToInt (x), r.getY(), r.getBottom() - 12.0f);
        g.setColour (colours::textMuted);
        g.drawText (hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), juce::Rectangle<float> (x - 16.0f, r.getBottom() - 12.0f, 32.0f, 11.0f), juce::Justification::centred);
    }
    const auto area = r.withTrimmedBottom (13.0f);
    for (int db = -20; db > -100; db -= 20)
    {
        g.setColour (colours::panelEdge.withAlpha (0.7f));
        g.drawHorizontalLine (juce::roundToInt (yOfDb ((float) db, area)), area.getX(), area.getRight());
        g.setColour (colours::textMuted);
        g.drawText (juce::String (db), juce::Rectangle<float> (area.getX() + 3.0f, yOfDb ((float) db, area) - 11.0f, 30.0f, 11.0f), juce::Justification::centredLeft);
    }
    const auto line = [&] (const auto& values, int count, bool close) {
        juce::Path p;
        for (int i = 0; i < count; ++i)
        {
            const float x = area.getX() + area.getWidth() * (float) i / (float) (count - 1), y = yOfDb (values[(std::size_t) i], area);
            i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        if (close)
        {
            p.lineTo (area.getBottomRight());
            p.lineTo (area.getBottomLeft());
            p.closeSubPath();
        }
        return p;
    };
    g.setColour (colours::textMuted.withAlpha (0.35f));
    g.fillPath (line (feed.inputDb, SignalFeed::kPoints, true));
    g.setColour (colours::accent);
    g.strokePath (line (feed.outputDb, SignalFeed::kPoints, false), juce::PathStrokeType (1.6f));

    const auto& t = feed.telemetry();
    if (t.curvesValid)
    {
        juce::Path noise, dashed, gain;
        const int n = repair::RepairEngine::kCurvePoints;
        gain.startNewSubPath (area.getTopLeft());
        for (int i = 0; i < n; ++i)
        {
            const float x = area.getX() + area.getWidth() * (float) i / (float) (n - 1);
            const float y = yOfDb (t.noiseCurve[(std::size_t) i], area);
            i == 0 ? noise.startNewSubPath (x, y) : noise.lineTo (x, y);
            gain.lineTo (x, area.getY() + juce::jlimit (0.0f, area.getHeight(), -t.gainCurve[(std::size_t) i] / 60.0f * area.getHeight()));
        }
        gain.lineTo (area.getTopRight());
        gain.closeSubPath();
        g.setColour (colourOf (ModuleId::DeNoise).withAlpha (0.22f));
        g.fillPath (gain);
        const float dash[2] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, noise, dash, 2);
        g.setColour (colours::meterMid.withAlpha (0.9f));
        g.fillPath (dashed);
    }
}

// ---- spectrogram ------------------------------------------------------------------------------------------

SpectrogramView::SpectrogramView (const SignalFeed& f) : feed (f)
{
    const char* names[] = { "INPUT", "OUTPUT", "REMOVED" };
    const char* tips[] = { "What arrives.", "What leaves.", "How far each point has gone down." };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = buttons[(std::size_t) i];
        b.setButtonText (names[i]);
        b.setTooltip (tips[i]);
        b.setClickingTogglesState (true);
        b.setRadioGroupId (0x5350);
        b.setColour (juce::TextButton::buttonOnColourId, colours::accent.withAlpha (0.6f));
        b.onClick = [this, i] { if (buttons[(std::size_t) i].getToggleState()) setSource (i); };
        addAndMakeVisible (b);
    }
    buttons[1].setToggleState (true, juce::dontSendNotification);
    setTitle ("Spectrogram");
}

void SpectrogramView::setSource (int s)
{
    source = s;
    drawn = 0;
    refresh();
}

void SpectrogramView::resized()
{
    auto r = getLocalBounds().reduced (12, 10).removeFromTop (22);
    for (auto& b : buttons)
        b.setBounds (r.removeFromLeft (78).reduced (2, 0));
}

void SpectrogramView::refresh()
{
    const int total = feed.columnsWritten();
    int count = juce::jmin (total - drawn, SignalFeed::kColumns);
    if (count <= 0)
        return;
    image.moveImageSection (0, 0, count, 0, SignalFeed::kColumns - count, SignalFeed::kRows);
    juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
    for (int i = 0; i < count; ++i)
    {
        const auto& c = feed.column (count - 1 - i);
        const int x = SignalFeed::kColumns - count + i;
        for (int row = 0; row < SignalFeed::kRows; ++row)
        {
            const float in = c.inDb[(std::size_t) row], out = c.outDb[(std::size_t) row];
            const float v = source == 0 ? (in + 105.0f) / 95.0f : (source == 1 ? (out + 105.0f) / 95.0f : (in > -100.0f ? juce::jlimit (0.0f, 1.0f, (in - out) / 30.0f) * juce::jlimit (0.0f, 1.0f, (in + 100.0f) / 30.0f) : 0.0f));
            data.setPixelColour (x, SignalFeed::kRows - 1 - row, heat (juce::jlimit (0.0f, 1.0f, v)));
        }
    }
    drawn = total;
    repaint();
}

void SpectrogramView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    r.removeFromTop (26.0f);
    auto axis = r.removeFromLeft (30.0f);
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
    g.drawImage (image, r, juce::RectanglePlacement::stretchToFit);
    const auto y = [&r] (double hz) {
        return r.getBottom() - r.getHeight() * (float) (std::log (juce::jlimit (SignalFeed::kLowHz, SignalFeed::kHighHz, hz) / SignalFeed::kLowHz) / std::log (SignalFeed::kHighHz / SignalFeed::kLowHz));
    };
    g.setFont (font (9.5f));
    g.setColour (colours::textMuted);
    for (const int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
        g.drawText (hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), axis.withY (y (hz) - 6.0f).withHeight (12.0f).withTrimmedRight (4.0f), juce::Justification::centredRight);
    const auto newest = feed.column (0).time;
    if (newest <= 0)
        return;
    const double perSample = r.getWidth() / (SignalFeed::kSeconds * feed.sampleRate());
    for (const auto& e : feed.events())
    {
        if (e.type == DefectType::Reverb || e.type == DefectType::Noise || e.type == DefectType::Hum)
            continue; // everywhere, not somewhere
        const float x1 = r.getRight() - (float) ((double) (newest - e.start) * perSample), x2 = x1 + juce::jmax (3.0f, (float) (e.length * perSample));
        const auto box = juce::Rectangle<float>::leftTopRightBottom (x1, y (juce::jmax (30.0f, e.highHz)), x2, y (juce::jmax (20.0f, e.lowHz))).getIntersection (r);
        if (box.isEmpty())
            continue;
        g.setColour (colourOf (moduleOf (e.type)).withAlpha (0.8f));
        g.drawRect (box, 1.0f);
    }
}

// ---- performance ------------------------------------------------------------------------------------------

void PerformanceView::paint (juce::Graphics& g)
{
    const auto& t = feed.telemetry();
    auto r = getLocalBounds().toFloat().reduced (16.0f, 10.0f);
    const double rate = feed.sampleRate();
    g.setFont (font (12.0f, true));
    auto head = r.removeFromTop (20.0f);
    const std::array<float, 5> tab { 0.0f, 0.24f, 0.40f, 0.56f, 0.74f };
    const auto cell = [&tab] (juce::Rectangle<float> row, int i) {
        const float x = row.getX() + row.getWidth() * tab[(std::size_t) i], end = i + 1 < 5 ? row.getX() + row.getWidth() * tab[(std::size_t) i + 1] : row.getRight();
        return juce::Rectangle<float> (x, row.getY(), end - x - 6.0f, row.getHeight());
    };
    g.setColour (colours::textMuted);
    const char* titles[] = { "MODULE", "LATENCY", "UPSTREAM", "REDUCTION", "PROCESSOR LOAD" };
    for (int i = 0; i < 5; ++i)
        g.drawText (titles[i], cell (head, i), juce::Justification::centredLeft);
    int active = 0;
    float load = 0.0f;
    for (int m = 0; m < repair::kNumModules; ++m)
    {
        active += t.active[(std::size_t) m] ? 1 : 0;
        load += t.load[(std::size_t) m];
    }
    auto foot = r.removeFromBottom (24.0f);
    const float h = juce::jmin (24.0f, r.getHeight() / (float) juce::jmax (1, active));
    for (int m = 0; m < repair::kNumModules; ++m)
    {
        const auto i = (std::size_t) m;
        if (! t.active[i])
            continue;
        auto row = r.removeFromTop (h);
        const auto colour = colourOf ((ModuleId) m);
        g.setColour (colour);
        g.fillEllipse (row.getX(), row.getCentreY() - 3.5f, 7.0f, 7.0f);
        g.setFont (font (12.5f));
        g.setColour (colours::textPrimary);
        g.drawText (repair::moduleName ((ModuleId) m), cell (row, 0).withTrimmedLeft (14.0f), juce::Justification::centredLeft);
        g.setColour (colours::textSecondary);
        const auto ms = [rate] (int samples) { return juce::String (samples) + "  (" + juce::String (1000.0 * samples / rate, 1) + " ms)"; };
        g.drawText (t.moduleLatency[i] > 0 ? ms (t.moduleLatency[i]) : (t.spectral[i] ? juce::String ("shared transform") : juce::String ("none")), cell (row, 1), juce::Justification::centredLeft);
        g.drawText (ms (t.upstream[i]), cell (row, 2), juce::Justification::centredLeft);
        g.drawText (juce::String (t.reductionDb[i], 1) + " dB", cell (row, 3), juce::Justification::centredLeft);
        auto bar = cell (row, 4).reduced (0.0f, h * 0.3f);
        const auto text = bar.removeFromRight (52.0f);
        g.setColour (colours::panelRaised);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (2.0f, bar.getWidth() * juce::jlimit (0.0f, 1.0f, t.load[i] * 5.0f))), 3.0f);
        g.setColour (colours::textSecondary);
        g.drawText (juce::String (100.0f * t.load[i], 1) + " %", text.expanded (0.0f, 6.0f), juce::Justification::centredRight);
    }
    if (active == 0)
    {
        g.setColour (colours::textMuted);
        g.setFont (font (13.0f));
        g.drawText ("No module is on: the plug-in passes audio through, without latency.", r, juce::Justification::centred);
    }
    g.setColour (colours::textPrimary);
    g.setFont (font (12.5f, true));
    g.drawText ("TOTAL   " + juce::String (t.latency) + " samples, " + juce::String (1000.0 * t.latency / rate, 1) + " ms   |   " + juce::String (100.0f * load, 1) + " % of one core   |   "
                    + juce::String (rate / 1000.0, 1) + " kHz" + (t.restarts > 0 ? "   |   chain restarted " + juce::String (t.restarts) + " times" : juce::String()),
                foot, juce::Justification::centredLeft);
}

} // namespace zygote::ui
