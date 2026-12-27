#pragma once

#include "DSP/Core/Simd.h"
#include "DSP/Modules/MouthWhere.h"

#include <algorithm>
#include <array>

namespace zygote::repair
{
/** Z-WhereNet: where are the clicks of a mouth? (ML/zygote_ml/where.py)

    Every 0.67 ms the levels of twelve bands, against the loudest moment of the last seconds, go through five layers of 32 units; each hears five frames of the one
    before it, up to sixteen frames apart: 83 ms in all, enough to know that a spike comes after the closure of a consonant, or that the pulses of a rough voice return. The
    answer is for the frame ahead() frames before the newest one. Nothing is allocated. */
class MouthFinder
{
public:
    static constexpr int kInputs = 12;

    void use (bool live) noexcept { quick = live; }
    [[nodiscard]] int ahead() const noexcept { return quick ? mouthwhere::kLiveAhead : mouthwhere::kWhereAhead; }
    void reset() noexcept
    {
        for (auto& f : input)
            f.fill (-4.0f);
        for (auto& l : hidden)
            for (auto& f : l)
                f.fill (0.0f);
        at = 0;
        loud = -200.0f;
    }

    /** levels: of the newest frame in dB; whole: of all bands together; seconds: length of a step. Log-odds of a click. */
    float push (const float* levels, float whole, double seconds) noexcept
    {
        loud = std::max (loud - (float) (5.0 * seconds), whole);
        const float top = std::max (loud, -90.0f);
        auto& now = input[(std::size_t) (at & kMask)];
        for (int b = 0; b < kInputs; ++b)
            now[(std::size_t) b] = std::clamp ((levels[b] - top) / 20.0f, -4.0f, 1.0f);
        const auto& w = quick ? kQuick : kFull;
        layer<kInputs> (w[0], mouthwhere::kDilation[0], input, hidden[0]);
        for (int i = 1; i < mouthwhere::kLayers; ++i)
            layer<kUnits> (w[(std::size_t) i], mouthwhere::kDilation[i], hidden[(std::size_t) i - 1], hidden[(std::size_t) i]);
        const auto& out = hidden[(std::size_t) mouthwhere::kLayers - 1][(std::size_t) (at & kMask)];
        ++at;
        return dot (quick ? mouthwhere::kLiveLast : mouthwhere::kWhereLast, out.data(), kUnits) + (quick ? mouthwhere::kLiveLastBias : mouthwhere::kWhereLastBias)[0];
    }

private:
    static constexpr int kUnits = mouthwhere::kUnits, kMask = 127; // frames kept: more than the longest layer reaches back
    static_assert (kMask >= (mouthwhere::kKernel - 1) * mouthwhere::kDilation[mouthwhere::kLayers - 1]);
    struct Weights
    {
        const float* matrix;
        const float* bias;
    };
    static constexpr std::array<Weights, (std::size_t) mouthwhere::kLayers> kFull { { { mouthwhere::kWhere0, mouthwhere::kWhere0Bias }, { mouthwhere::kWhere1, mouthwhere::kWhere1Bias },
                                                                                      { mouthwhere::kWhere2, mouthwhere::kWhere2Bias }, { mouthwhere::kWhere3, mouthwhere::kWhere3Bias },
                                                                                      { mouthwhere::kWhere4, mouthwhere::kWhere4Bias } } };
    static constexpr std::array<Weights, (std::size_t) mouthwhere::kLayers> kQuick { { { mouthwhere::kLive0, mouthwhere::kLive0Bias }, { mouthwhere::kLive1, mouthwhere::kLive1Bias },
                                                                                       { mouthwhere::kLive2, mouthwhere::kLive2Bias }, { mouthwhere::kLive3, mouthwhere::kLive3Bias },
                                                                                       { mouthwhere::kLive4, mouthwhere::kLive4Bias } } };

    /** One frame of a layer: units x frames (the oldest first) x inputs. */
    template <int Inputs, typename Past, typename Out>
    void layer (const Weights& w, int apart, const Past& past, Out& out) noexcept
    {
        std::array<const float*, (std::size_t) mouthwhere::kKernel> from;
        for (int k = 0; k < mouthwhere::kKernel; ++k)
            from[(std::size_t) k] = past[(std::size_t) ((at - (mouthwhere::kKernel - 1 - k) * apart) & kMask)].data();
        auto& y = out[(std::size_t) (at & kMask)];
        const float* m = w.matrix;
        for (int u = 0; u < kUnits; ++u)
        {
            float s = w.bias[u];
            for (int k = 0; k < mouthwhere::kKernel; ++k, m += Inputs)
                s += dot (m, from[(std::size_t) k], Inputs);
            y[(std::size_t) u] = std::max (0.0f, s);
        }
    }

    std::array<std::array<float, kInputs>, kMask + 1> input {};
    std::array<std::array<std::array<float, (std::size_t) kUnits>, kMask + 1>, (std::size_t) mouthwhere::kLayers> hidden {};
    int at = 0;
    float loud = -200.0f;
    bool quick = false;
};
} // namespace zygote::repair
