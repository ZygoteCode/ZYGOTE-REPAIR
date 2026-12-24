#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace zygote::repair
{
/** The last spectra of up to two channels. */
class SpectrumRing
{
public:
    void prepare (int maxBinsIn, int framesIn)
    {
        maxBins = maxBinsIn;
        frames = framesIn;
        data.assign ((std::size_t) (4 * maxBins * frames), 0.0f);
        at = 0;
    }
    void reset() noexcept { std::fill (data.begin(), data.end(), 0.0f); }
    /** Starts a new frame. */
    void advance() noexcept { at = (at + 1) % frames; }
    [[nodiscard]] float* re (int channel, int back = 0) noexcept { return data.data() + (std::ptrdiff_t) (4 * ((at + frames - back) % frames) + 2 * channel) * maxBins; }
    [[nodiscard]] float* im (int channel, int back = 0) noexcept { return re (channel, back) + maxBins; }

private:
    std::vector<float> data;
    int maxBins = 0, frames = 1, at = 0;
};
} // namespace zygote::repair
