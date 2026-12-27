#include "DSP/Analysis/VoiceAnalyzer.h"

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Tune.h"

namespace zygote::repair
{
namespace
{
    constexpr float kEdges[VoiceFrame::kBands + 1] = { 20, 80, 160, 300, 500, 800, 1200, 1800, 2600, 3600, 5000, 7000, 10000, 14000, 20000 };
    // Mean of stationary noise against the minimum over 1.6 s of its 43 ms averages, measured per band with white noise.
    constexpr double kFloorBias[VoiceFrame::kBands] = { 5.6, 4.6, 3.1, 2.4, 2.1, 1.88, 1.74, 1.58, 1.50, 1.40, 1.33, 1.25, 1.21, 1.17 };
}

float VoiceAnalyzer::bandEdge (int i) noexcept { return kEdges[std::clamp (i, 0, kBands)]; }

void VoiceAnalyzer::prepare (double sampleRate)
{
    fs = sampleRate;
    size = 1024;
    while (size * 48000.0 < 1024.0 * fs * 0.75)
        size *= 2;
    hop = size / 4;
    centreOffset = size / 2;
    fft.prepare (size);
    const int pitchSize = size * 2;
    pitchFft.prepare (pitchSize * 2);
    mono.prepare (pitchSize, hop);
    leftWindow.prepare (size, hop);
    rightWindow.prepare (size, hop);
    window.resize ((std::size_t) size);
    for (int i = 0; i < size; ++i)
        window[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (kTwoPi * (i + 0.5) / size));
    pitchWindow.resize ((std::size_t) pitchSize);
    for (int i = 0; i < pitchSize; ++i)
        pitchWindow[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (kTwoPi * (i + 0.5) / pitchSize));
    scratch.assign ((std::size_t) (pitchSize * 2), 0.0f);
    re.assign ((std::size_t) (pitchSize + 1), 0.0f);
    im.assign ((std::size_t) (pitchSize + 1), 0.0f);
    re2.assign ((std::size_t) (size / 2 + 1), 0.0f);
    im2.assign ((std::size_t) (size / 2 + 1), 0.0f);
    power.assign ((std::size_t) (size / 2 + 1), 0.0f);
    acf.assign ((std::size_t) (pitchSize * 2), 0.0f);
    pre.assign ((std::size_t) hop, 0.0f);
    for (int b = 0; b <= kBands; ++b)
        bandBins[(std::size_t) b] = std::clamp ((int) std::lround (kEdges[b] * size / fs), 1, size / 2);
    // Autocorrelation of the analysis window, to normalise the measured one.
    std::fill (scratch.begin(), scratch.end(), 0.0f);
    std::copy (pitchWindow.begin(), pitchWindow.end(), scratch.begin());
    pitchFft.forward (scratch.data(), re.data(), im.data());
    for (int k = 0; k <= pitchSize; ++k)
    {
        re[(std::size_t) k] = re[(std::size_t) k] * re[(std::size_t) k] + im[(std::size_t) k] * im[(std::size_t) k];
        im[(std::size_t) k] = 0.0f;
    }
    pitchFft.inverse (re.data(), im.data(), acf.data());
    acfWindow.assign (acf.begin(), acf.begin() + pitchSize);
    ring.assign ((std::size_t) kHistory, VoiceFrame {});
    subLength = std::max (4, (int) std::lround (0.2 * fs / hop));
    usual.assign ((std::size_t) size / 2 + 1, 0.0f);
    highest.assign ((std::size_t) size / 2 + 1, 0.0f);
    levels.assign ((std::size_t) size / 2 + 1, 0.0f);
    reset();
}

void VoiceAnalyzer::reset() noexcept
{
    mono.reset();
    leftWindow.reset();
    rightWindow.reset();
    std::fill (ring.begin(), ring.end(), VoiceFrame {});
    fill = 0;
    frames = 0;
    smooth.fill (0.0);
    currentMin.fill (1.0e30);
    floorPower.fill (1.0e-12);
    for (auto& s : subMin)
        s.fill (1.0e30);
    subIndex = subCount = warm = voicedFrames = gatedFrames = spokenFrames = 0;
    speechLevel = -22.0; // assumed until a voice has been heard
    firstLevel = voicedLevel = -120.0;
    speechHold = 0.0;
    activeTime = voicedTime = 0.0;
    std::fill (usual.begin(), usual.end(), 0.0f);
    std::fill (highest.begin(), highest.end(), 0.0f);
    spectra = 0;
    edgeHz = 0.0f;
    cohXX = cohYY = cohXY = 0.0;
    stereo = false;
}

/** Where does the recording end? Below the edge counts the mean spectrum, beyond it the loudest moment of the last seconds: after a
    vowel there is little above 3 kHz, but with the next S there is; after the filter of a converter or an encoder there never is.
    Old records end at 5 kHz as well, but their clicks do not: what lies further up has to be empty at all times. */
void VoiceAnalyzer::findBandwidth (double whole) noexcept
{
    if (whole < 1.0e-9)
        return; // silence has no spectrum
    const int bins = size / 2 + 1;
    const float a = std::max (1.0f / (float) (spectra + 1), (float) (hop / fs / 3.0)), decay = (float) std::exp (-hop / fs / 6.0);
    for (int k = 0; k < bins; ++k)
    {
        const auto i = (std::size_t) k;
        usual[i] += a * (power[i] - usual[i]);
        highest[i] = std::max (power[i], highest[i] * decay);
    }
    if (++spectra % 48 != 0)
        return;
    const double hz = fs / size;
    const auto bin = [&] (double f) { return std::clamp ((int) std::lround (f / hz), 1, bins - 2); };
    const int under = bin (800.0), past = bin (1000.0), last = bins - 2 - past;
    double sum = 0.0;
    for (int k = 0; k < bins; ++k)
        levels[(std::size_t) k] = 3.0103f * fastLog2 (usual[(std::size_t) k] + 1.0e-17f);
    for (int k = last; k > last - under; --k)
        sum += levels[(std::size_t) k];
    float beyond = 1.0e-17f, deepest = 0.0f;
    int where = 0, top = bins - 2;
    for (int k = last; k > bin (3050.0); --k)
    {
        for (; top >= k + past; --top)
            beyond = std::max (beyond, highest[(std::size_t) top]);
        if (const float cliff = (float) (sum / under) - 3.0103f * fastLog2 (beyond); cliff > deepest)
        {
            deepest = cliff;
            where = k;
        }
        sum += levels[(std::size_t) (k - under)] - levels[(std::size_t) k];
    }
    if (where > 0)
    {
        double below = 0.0;
        for (int k = where - under + 1; k <= where; ++k)
            below += levels[(std::size_t) k] / under;
        float far = 1.0e-17f;
        for (int k = std::min (where + past + where / 4, bins - 8); k < bins - 1; ++k)
            far = std::max (far, highest[(std::size_t) k]);
        if (below - 3.0103 * fastLog2 (far) < ZR_TUNED (bandEmpty, 20.0) - (edgeHz > 0.0f ? 4.0 : 0.0))
            deepest = 0.0f;
    }
    if (deepest > (float) ZR_TUNED (bandCliff, 10.0))
        edgeHz = (float) (where * hz);
    else if (deepest < (float) ZR_TUNED (bandCliff, 10.0) - 5.0f)
        edgeHz = 0.0f;
}

void VoiceAnalyzer::process (const float* left, const float* right, int n) noexcept
{
    int done = 0;
    while (done < n)
    {
        const int m = std::min (n - done, hop - fill);
        if (right != nullptr)
        {
            for (int i = 0; i < m; ++i)
                pre[(std::size_t) i] = 0.5f * (left[done + i] + right[done + i]);
            mono.push (pre.data(), m);
            leftWindow.push (left + done, m);
            rightWindow.push (right + done, m);
        }
        else
            mono.push (left + done, m);
        stereo = right != nullptr;
        fill += m;
        done += m;
        if (fill == hop)
        {
            fill = 0;
            analyse();
        }
    }
}

void VoiceAnalyzer::analyse() noexcept
{
    const VoiceFrame previous = newest();
    VoiceFrame f;
    const float* x = mono.last (size);
    for (int i = 0; i < size; ++i)
        scratch[(std::size_t) i] = x[i] * window[(std::size_t) i];
    fft.forward (scratch.data(), re.data(), im.data());
    const int bins = size / 2 + 1;
    const float norm = 8.0f / (3.0f * (float) size * (float) size); // mean square of the frame when summed over bins >= 1
    for (int k = 0; k < bins; ++k)
        power[(std::size_t) k] = (re[(std::size_t) k] * re[(std::size_t) k] + im[(std::size_t) k] * im[(std::size_t) k]) * norm * 2.0f;

    // A cut or a gate is no floor: the noise that was there comes back with the next word. Digital silence never counts, a
    // level far below the known floor only when it lasts for three seconds.
    bool gone = false;
    {
        double whole = 0.0, known = 0.0;
        for (int k = 1; k < bins; ++k)
            whole += power[(std::size_t) k];
        for (const double p : floorPower)
            known += p;
        findBandwidth (whole);
        const bool under = warm > 60 && whole < 1.0e-3 * known;
        gatedFrames = under ? gatedFrames + 1 : 0;
        gone = whole < 1.0e-12 || (under && gatedFrames < (int) (3.0 * fs / hop));
    }

    // Band powers and floors.
    warm += gone ? 0 : 1;
    double total = 0.0, floorTotal = 0.0;
    std::array<double, kBands> clean {};
    for (int b = 0; b < kBands; ++b)
    {
        double s = 0.0;
        const int hi = std::max (bandBins[(std::size_t) b] + 1, bandBins[(std::size_t) (b + 1)]);
        for (int k = bandBins[(std::size_t) b]; k < std::min (hi, bins); ++k)
            s += power[(std::size_t) k];
        s += 1.0e-13;
        if (gone)
        {
            f.bandDb[(std::size_t) b] = fastPowerToDb ((float) s);
            f.bandFloorDb[(std::size_t) b] = fastPowerToDb ((float) floorPower[(std::size_t) b]);
            total += s;
            floorTotal += floorPower[(std::size_t) b];
            continue;
        }
        // Average with a finite memory: a recursive one would remember a voice for a third of a second after its end.
        auto& past = recent[(std::size_t) b];
        past[(std::size_t) (warm & (kAverage - 1))] = s;
        double sm = 0.0;
        for (int j = 0; j < std::min (warm, kAverage); ++j)
            sm += past[(std::size_t) ((warm - j) & (kAverage - 1))];
        sm /= std::min (warm, kAverage);
        smooth[(std::size_t) b] = sm;
        currentMin[(std::size_t) b] = std::min (currentMin[(std::size_t) b], sm);
        double lowest = currentMin[(std::size_t) b];
        for (const double m : subMin[(std::size_t) b])
            lowest = std::min (lowest, m);
        floorPower[(std::size_t) b] = std::min (lowest * kFloorBias[b], 2.0 * sm);
        f.bandDb[(std::size_t) b] = fastPowerToDb ((float) s);
        f.bandFloorDb[(std::size_t) b] = fastPowerToDb ((float) floorPower[(std::size_t) b]);
        total += s;
        floorTotal += floorPower[(std::size_t) b];
        clean[(std::size_t) b] = std::max (0.0, s - 1.6 * floorPower[(std::size_t) b]);
    }
    if (! gone && ++subCount >= subLength)
    {
        subCount = 0;
        // A stretch voiced from end to end shows no floor: a held note would pass for it. The floor may then rise by a
        // quarter of a decibel only (1.2 dB per second).
        const bool held = voicedFrames > (int) (0.92 * subLength);
        voicedFrames = 0;
        for (int b = 0; b < kBands; ++b)
        {
            double lowest = 1.0e29;
            for (const double m : subMin[(std::size_t) b])
                lowest = std::min (lowest, m);
            if (held && lowest < 1.0e28)
                currentMin[(std::size_t) b] = std::min (currentMin[(std::size_t) b], 1.0593 * lowest);
            subMin[(std::size_t) b][(std::size_t) subIndex] = currentMin[(std::size_t) b];
            currentMin[(std::size_t) b] = smooth[(std::size_t) b];
        }
        subIndex = (subIndex + 1) % kSubWindows;
    }

    f.levelDb = fastPowerToDb ((float) total);
    f.noiseDb = fastPowerToDb ((float) floorTotal);
    f.snrDb = f.levelDb - f.noiseDb;
    f.active = (float) smoothstep (f.snrDb, 3.0, 10.0) * (float) smoothstep (f.levelDb, -85.0, -75.0);

    // Low band against the voice band.
    const double low = clean[0] + clean[1];
    const double mid = clean[3] + clean[4] + clean[5] + clean[6] + clean[7] + 0.5 * clean[2];
    const double high = clean[9] + clean[10] + clean[11] + clean[12];
    f.lowRatioDb = (float) (powerToDb (low + 1.0e-12) - powerToDb (mid + 1.0e-12));

    // Spectral centroid and flatness of what exceeds the floor (300 Hz and up).
    double weighted = 0.0, sum = 1.0e-14;
    for (int b = 3; b < kBands; ++b)
    {
        const double centre = std::sqrt ((double) kEdges[b] * kEdges[b + 1]);
        weighted += centre * clean[(std::size_t) b];
        sum += clean[(std::size_t) b];
    }
    f.centroid = (float) (weighted > 0.0 ? weighted / sum : previous.centroid);
    {
        double logSum = 0.0, linear = 0.0;
        int count = 0;
        for (int k = bandBins[4]; k < bandBins[11]; k += 2)
        {
            const float p = power[(std::size_t) k] + power[(std::size_t) k + 1] + 1.0e-13f;
            logSum += fastLog2 (p);
            linear += p;
            ++count;
        }
        f.flatness = (float) std::clamp (std::exp2 (logSum / count) / (linear / count) * 1.35, 0.0, 1.0);
    }

    estimatePitch (f, total);
    voicedFrames += f.voicing > 0.5f && f.partials > 1.5f ? 1 : 0;

    // Whispering: something speaks, but hardly ever with a pitch (share 0; other voices have a fifth to nine tenths). Only active
    // time counts, so that pauses say nothing.
    if (f.active > 0.5f)
    {
        const double step = hop / fs, keep = std::exp (-step / 8.0);
        activeTime = activeTime * keep + step;
        voicedTime = voicedTime * keep + (f.voicing > 0.5f && f.partials > 1.3f ? step : 0.0);
    }
    f.whisper = (float) (smoothstep (activeTime, 1.0, 2.0) * (1.0 - smoothstep (voicedTime / std::max (activeTime, 0.1), 0.04, 0.15)));

    // Onset of the voice range against the frames 16 .. 32 ms earlier.
    {
        const auto voiceRange = [] (const VoiceFrame& v) {
            double s = 0.0;
            for (int b = 3; b <= 9; ++b)
                s += fastDbToPower (v.bandDb[(std::size_t) b]);
            return s;
        };
        double before = 1.0e-12;
        for (int j = 3; j <= 5; ++j)
            before = std::max (before, voiceRange (ring[(std::size_t) ((frames - j) & (kHistory - 1))]));
        f.onset = (float) std::clamp (powerToDb (voiceRange (f)) - powerToDb (before), -60.0, 60.0);
    }

    // Slow level of the voiced speech.
    const double voicedActive = f.voicing * f.active * smoothstep (f.partials, 1.02, 1.3); // a drum has one partial
    // The rumble of a studio has a pitch of its own, 60 to 80 Hz, 30 dB below any voice and almost nothing above it (voices: -15 to 4 dB). Before the first word it
    // passed for a quiet voice, and the breath that follows for something louder than the voice.
    const int enough = (int) (0.1 * fs / hop);
    const bool rumble = ! earlier && spokenFrames < enough && f.levelDb < speechLevel - 20.0 && f.lowRatioDb > 8.0f;
    if (voicedActive > 0.45 && ! rumble)
    {
        const double rate = 1.0 - std::exp (-(double) hop / ((f.levelDb > speechLevel ? 0.4 : 3.0) * fs));
        speechLevel += rate * voicedActive * (f.levelDb - speechLevel);
        // The level is assumed until a tenth of a second of voice has been heard. A quiet recording corrects it at once, not
        // over the first sentences.
        if (spokenFrames < enough)
        {
            firstLevel = spokenFrames == 0 ? (double) f.levelDb : std::max (firstLevel, (double) f.levelDb);
            if (++spokenFrames == enough && firstLevel < speechLevel - 6.0)
                speechLevel = firstLevel;
        }
        voicedLevel = speechLevel;
        speechHold = 1.0;
    }
    else if (f.whisper > 0.5f && f.active > 0.5f)
    {
        const double rate = 1.0 - std::exp (-(double) hop / ((f.levelDb > speechLevel ? 0.4 : 3.0) * fs));
        speechLevel += rate * f.whisper * (f.levelDb - speechLevel);
        if (spokenFrames > 0) // it may as well be a noise in a long pause
            speechLevel = std::max (speechLevel, voicedLevel - 20.0);
    }
    f.speechLevelDb = (float) speechLevel;
    f.heard = (float) std::min (1.0, spokenFrames / (0.1 * fs / hop));

    // Sibilance: unvoiced or weakly voiced, dominated by 3.6 .. 14 kHz.
    const double hissRatio = powerToDb (high + 1.0e-12) - powerToDb (mid + 1.0e-12);
    const double highSnr = powerToDb (high + 1.0e-13) - powerToDb (floorPower[9] + floorPower[10] + floorPower[11] + floorPower[12] + 1.0e-13);
    f.sibilance = (float) (smoothstep (hissRatio, -2.0, 7.0) * smoothstep (highSnr, 6.0, 14.0) * (1.0 - 0.75 * smoothstep (f.voicing, 0.55, 0.85))
                           * smoothstep (f.centroid, 2600.0, 3900.0));

    // Breath evidence: noise-like, unvoiced, below the speech level but above the floor, energy spread
    // from a few hundred Hz to several kHz without the high-frequency dominance of a sibilant.
    const double under = speechLevel - f.levelDb;
    const double body = powerToDb (clean[5] + clean[6] + clean[7] + clean[8] + 1.0e-13) - powerToDb (clean[2] + clean[3] + 1.0e-13);
    f.breath = (float) (f.active * (1.0 - smoothstep (f.voicing, 0.35, 0.6)) * smoothstep (under, ZR_TUNED (brUnder, 2.0), ZR_TUNED (brUnder, 2.0) + 7.0) * (1.0 - smoothstep (under, 48.0, 58.0))
                        * smoothstep (f.flatness, ZR_TUNED (brFlat, 0.05), ZR_TUNED (brFlat, 0.05) + 0.12) * (1.0 - 0.9 * f.sibilance) * smoothstep (body, ZR_TUNED (brBody, -12.0), ZR_TUNED (brBody, -12.0) + 8.0)
                        * (0.7 + 0.3 * speechHold));

    // Low-frequency coherence between the channels (wind is incoherent).
    if (stereo)
    {
        const float* l = leftWindow.last (size);
        const float* r = rightWindow.last (size);
        for (int i = 0; i < size; ++i)
            scratch[(std::size_t) i] = l[i] * window[(std::size_t) i];
        fft.forward (scratch.data(), re.data(), im.data());
        for (int i = 0; i < size; ++i)
            scratch[(std::size_t) i] = r[i] * window[(std::size_t) i];
        fft.forward (scratch.data(), re2.data(), im2.data());
        double xx = 1.0e-14, yy = 1.0e-14, xy = 0.0;
        for (int k = bandBins[0]; k <= bandBins[3]; ++k)
        {
            const auto i = (std::size_t) k;
            xx += re[i] * re[i] + im[i] * im[i];
            yy += re2[i] * re2[i] + im2[i] * im2[i];
            xy += re[i] * re2[i] + im[i] * im2[i];
        }
        const double a = std::exp (-(double) hop / (0.08 * fs));
        cohXX = a * cohXX + (1.0 - a) * xx;
        cohYY = a * cohYY + (1.0 - a) * yy;
        cohXY = a * cohXY + (1.0 - a) * xy;
        f.coherenceLow = (float) std::clamp (std::abs (cohXY) / std::sqrt (cohXX * cohYY + 1.0e-20), 0.0, 1.0);
    }

    ring[(std::size_t) (frames & (kHistory - 1))] = f;
    ++frames;
}

/** Fundamental and voicing from the autocorrelation of a 43 ms window whose spectrum is compressed
    (magnitude to the power 0.67) and limited to 60 Hz .. 3.4 kHz. */
void VoiceAnalyzer::estimatePitch (VoiceFrame& f, double broadbandPower) noexcept
{
    f.voicing = 0.0f;
    f.f0 = 0.0f;
    if (broadbandPower < 1.0e-9 || f.active < 0.02f)
        return;
    const int pitchSize = size * 2, fftSize = pitchSize * 2;
    const float* x = mono.last (pitchSize);
    for (int i = 0; i < pitchSize; ++i)
        scratch[(std::size_t) i] = x[i] * pitchWindow[(std::size_t) i];
    std::fill (scratch.begin() + pitchSize, scratch.begin() + fftSize, 0.0f);
    pitchFft.forward (scratch.data(), re.data(), im.data());
    const int lowBin = std::max (1, (int) (60.0 * fftSize / fs)), highBin = std::min (pitchSize, (int) (3400.0 * fftSize / fs));
    for (int k = 0; k <= pitchSize; ++k)
    {
        const auto i = (std::size_t) k;
        if (k < lowBin || k > highBin)
            re[i] = 0.0f;
        else
            re[i] = fastPow (re[i] * re[i] + im[i] * im[i] + 1.0e-20f, 0.67f);
        im[i] = 0.0f;
    }
    pitchFft.inverse (re.data(), im.data(), acf.data());
    const double zero = acf[0];
    if (zero <= 0.0)
        return;
    const int minLag = (int) (fs / 500.0), maxLag = std::min (pitchSize - 2, (int) (fs / 60.0));
    const auto value = [&] (int lag) { return acf[(std::size_t) lag] / zero * (acfWindow[0] / std::max (acfWindow[(std::size_t) lag], 0.05f * acfWindow[0])); };
    double best = 0.0;
    int bestLag = 0;
    double prev = value (minLag - 1), here = value (minLag);
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        const double next = value (lag + 1);
        if (here > prev && here >= next)
        {
            // Mild preference for the shorter period: avoids sub-octave errors.
            const double score = here * (1.0 - 0.12 * lag / maxLag);
            if (score > best)
            {
                best = score;
                bestLag = lag;
            }
        }
        prev = here;
        here = next;
    }
    if (bestLag == 0)
        return;
    const double peak = value (bestLag);
    f.voicing = (float) smoothstep (peak, 0.30, 0.72);
    if (f.voicing <= 0.05f)
        return;
    f.f0 = (float) (fs / bestLag);

    // Participation number of the harmonics: how far they stand above the gaps between them (compressed spectrum).
    const double spacing = (double) fftSize / bestLag;
    const auto level = [&] (double bin) {
        const int k = std::clamp ((int) std::lround (bin), 1, pitchSize - 1);
        return std::max (re[(std::size_t) k], std::max (re[(std::size_t) k - 1], re[(std::size_t) k + 1]));
    };
    const auto gap = [&] (double bin) {
        const int k = std::clamp ((int) std::lround (bin), 1, pitchSize - 1);
        return std::min (re[(std::size_t) k], std::min (re[(std::size_t) k - 1], re[(std::size_t) k + 1]));
    };
    double sum = 0.0, squares = 1.0e-30;
    for (int h = 1; h <= 40 && (h + 0.5) * spacing < highBin; ++h)
    {
        const double a = std::max (0.0, (double) level (h * spacing) - 0.5 * (gap ((h - 0.5) * spacing) + gap ((h + 0.5) * spacing)));
        sum += a;
        squares += a * a;
    }
    f.partials = (float) (sum * sum / squares);
}

} // namespace zygote::repair
