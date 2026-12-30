#pragma once

#include "DSP/Core/FastMath.h"
#include "DSP/Core/Simd.h"
#include "DSP/Core/Tune.h"
#include "DSP/Modules/MouthSmack.h"

#include <algorithm>
#include <array>

namespace zygote::repair
{
/** Z-SmackNet: where does a mouth make a noise, and where is it over again? (ML/zygote_ml/smack.py)

    Clicks of a few milliseconds are the work of Z-WhereNet. A smack of the lips is another thing: 74 ms in the median, two or more bursts, and in most cases the breath that follows runs into
    it. This network learned from 6 200 smacks of 48 people, those that somebody marked by hand and those it found beside them. Every 2.7 ms the levels of nine bands up to 9 kHz, the loudest and the
    mean of four frames, go through six layers of 48 units; it remembers 340 ms. The answer is for the step ahead() steps before the newest one. Nothing is allocated. */
class SmackFinder
{
public:
    static constexpr int kPool = mouthsmack::kPool, kLevels = 12;

    void use (bool live) noexcept { quick = live; }
    [[nodiscard]] int ahead() const noexcept { return quick ? mouthsmack::kLiveAhead : mouthsmack::kFullAhead; }
    void reset() noexcept
    {
        for (auto& f : input)
            f.fill (-3.0f);
        for (auto& l : hidden)
            for (auto& f : l)
                f.fill (0.0f);
        most.fill (0.0f);
        sum.fill (0.0f);
        at = count = 0;
        loud = -200.0f;
        odds = -20.0f;
    }

    /** levels: of the twelve bands of the newest frame, dB; seconds: length of a frame. True when a step is complete: then answer() is new. */
    bool push (const float* levels, double seconds) noexcept
    {
        for (std::size_t b = 0; b < kUsed; ++b)
        {
            const float p = fastDbToPower (levels[mouthsmack::kBand[b]]);
            most[b] = count == 0 ? p : std::max (most[b], p);
            sum[b] = count == 0 ? p : sum[b] + p;
        }
        if (++count < kPool)
            return false;
        count = 0;
        float whole = 0.0f;
        for (const float s : sum)
            whole += s / (float) kPool;
        loud = std::max (loud - (float) (5.0 * seconds * kPool), fastPowerToDb (whole));
        const float top = std::max (loud, -90.0f);
        // It learned from recordings with a room in them. Behind a gate, between two regions or in front of a take there is none, and there it missed two smacks of three: so it hears a faint one
        // under everything. Nothing of it reaches the recording.
        const float room = fastDbToPower (top - (float) ZR_TUNED (msFill, 35.0)) / (float) kLevels;
        auto& now = input[(std::size_t) (at & kMask)];
        for (std::size_t b = 0; b < kUsed; ++b)
        {
            now[b] = std::clamp ((fastPowerToDb (most[b] + room) - top) / 20.0f, -4.0f, 1.5f);
            now[kUsed + b] = std::clamp ((fastPowerToDb (sum[b] / (float) kPool + room) - top) / 20.0f, -4.0f, 1.5f);
        }
        const auto& w = quick ? kQuick : kFull;
        layer<mouthsmack::kInputs> (w[0], mouthsmack::kDilation[0], input, hidden[0], false);
        for (std::size_t i = 1; i < (std::size_t) mouthsmack::kLayers; ++i)
            layer<kUnits> (w[i], mouthsmack::kDilation[i], hidden[i - 1], hidden[i], true);
        const auto& out = hidden[(std::size_t) mouthsmack::kLayers - 1][(std::size_t) (at & kMask)];
        ++at;
        odds = dot (quick ? mouthsmack::kLiveLast : mouthsmack::kFullLast, out.data(), kUnits) + (quick ? mouthsmack::kLiveLastBias : mouthsmack::kFullLastBias)[0];
        return true;
    }
    /** Log-odds of a smack; above zero is where one event a minute is wrong with people it has never heard. */
    [[nodiscard]] float answer() const noexcept { return odds; }

private:
    static constexpr int kUnits = mouthsmack::kUnits, kMask = 127;
    static constexpr std::size_t kUsed = std::size (mouthsmack::kBand);
    static_assert ((int) (2 * kUsed) == mouthsmack::kInputs);
    static_assert (kMask >= (mouthsmack::kKernel - 1) * mouthsmack::kDilation[mouthsmack::kLayers - 1]);
    struct Weights
    {
        const float* matrix;
        const float* bias;
    };
#define ZR_SMACK(tag)                                                                                                                                                                              \
    {                                                                                                                                                                                              \
        {                                                                                                                                                                                          \
            { mouthsmack::k##tag##0, mouthsmack::k##tag##0Bias }, { mouthsmack::k##tag##1, mouthsmack::k##tag##1Bias }, { mouthsmack::k##tag##2, mouthsmack::k##tag##2Bias },                      \
                { mouthsmack::k##tag##3, mouthsmack::k##tag##3Bias }, { mouthsmack::k##tag##4, mouthsmack::k##tag##4Bias }, { mouthsmack::k##tag##5, mouthsmack::k##tag##5Bias }                   \
        }                                                                                                                                                                                          \
    }
    static constexpr std::array<Weights, (std::size_t) mouthsmack::kLayers> kFull ZR_SMACK (Full);
    static constexpr std::array<Weights, (std::size_t) mouthsmack::kLayers> kQuick ZR_SMACK (Live);
#undef ZR_SMACK

    /** One step of a layer: units x steps (the oldest first) x inputs. adds: the layer adds to what it hears. */
    template <int Inputs, typename Past, typename Out>
    void layer (const Weights& w, int apart, const Past& past, Out& out, bool adds) noexcept
    {
        std::array<const float*, (std::size_t) mouthsmack::kKernel> from;
        for (int k = 0; k < mouthsmack::kKernel; ++k)
            from[(std::size_t) k] = past[(std::size_t) ((at - (mouthsmack::kKernel - 1 - k) * apart) & kMask)].data();
        auto& y = out[(std::size_t) (at & kMask)];
        const float* m = w.matrix;
        for (int u = 0; u < kUnits; ++u)
        {
            float s = w.bias[u];
            for (int k = 0; k < mouthsmack::kKernel; ++k, m += Inputs)
                s += dot (m, from[(std::size_t) k], Inputs);
            y[(std::size_t) u] = std::max (0.0f, s) + (adds ? from.back()[u] : 0.0f);
        }
    }

    std::array<std::array<float, (std::size_t) mouthsmack::kInputs>, kMask + 1> input {};
    std::array<std::array<std::array<float, (std::size_t) kUnits>, kMask + 1>, (std::size_t) mouthsmack::kLayers> hidden {};
    std::array<float, kUsed> most {}, sum {};
    int at = 0, count = 0;
    float loud = -200.0f, odds = -20.0f;
    bool quick = false;
};
} // namespace zygote::repair
