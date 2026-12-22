#pragma once

#include "DSP/Engine/RepairEngine.h"

#include <initializer_list>
#include <utility>
#include <vector>

namespace zygote::test
{
using repair::Param;
using repair::ParamSet;

inline ParamSet with (std::initializer_list<std::pair<Param, double>> values)
{
    ParamSet p;
    for (const auto& [k, v] : values)
        p.set (k, v);
    return p;
}

struct Rendered
{
    std::vector<float> left, right;
    int latency = 0;
};

/** Renders a stereo signal; the output is shifted by the reported latency, so it lines up with the input. */
inline Rendered render (const ParamSet& p, const std::vector<float>& l, const std::vector<float>& r, double fs, int block = 512,
                        repair::RepairEngine* reuse = nullptr, const std::vector<float>* side = nullptr)
{
    repair::RepairEngine own;
    auto& e = reuse != nullptr ? *reuse : own;
    if (reuse == nullptr)
    {
        e.setParameters (p);
        e.prepare (fs, block);
    }
    else
    {
        e.setParameters (p);
        e.applyNow();
    }
    Rendered out;
    out.latency = e.latency();
    out.left = l;
    out.right = r;
    out.left.resize (l.size() + (size_t) out.latency, 0.0f);
    out.right.resize (l.size() + (size_t) out.latency, 0.0f);
    std::vector<float> sc;
    if (side != nullptr)
    {
        sc = *side;
        sc.resize (out.left.size(), 0.0f);
    }
    for (int at = 0; at < (int) out.left.size(); at += block)
    {
        const int n = std::min (block, (int) out.left.size() - at);
        float* io[2] = { out.left.data() + at, out.right.data() + at };
        const float* s[2] = { side != nullptr ? sc.data() + at : nullptr, side != nullptr ? sc.data() + at : nullptr };
        e.process (io, 2, side != nullptr ? s : nullptr, n);
    }
    out.left.erase (out.left.begin(), out.left.begin() + out.latency);
    out.right.erase (out.right.begin(), out.right.begin() + out.latency);
    return out;
}

} // namespace zygote::test
