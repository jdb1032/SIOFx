#pragma once

#include "core/RealtimeState.h"
#include <algorithm>
#include <cmath>

namespace siofx
{
using ChannelPointers = std::array<float*, 2>;

struct PluginStage
{
    void* instance = nullptr;
    void (*process)(void*, float* const*, int, int) = nullptr;
};

using PluginChain = std::array<PluginStage, slotCount>;

inline void processChain(const PluginChain& chain, RealtimeState& state,
                         const ChannelPointers& signal, const ChannelPointers& candidate,
                         int channels, int samples) noexcept
{
    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const auto& stage = chain[i];
        if (stage.process == nullptr || state.bypass[i].load(std::memory_order_relaxed)
            || state.fault[i].load(std::memory_order_relaxed))
            continue;

        for (int c = 0; c < channels; ++c)
            std::copy_n(signal[c], samples, candidate[c]);
        try
        {
            stage.process(stage.instance, candidate.data(), channels, samples);
            bool finite = true;
            for (int c = 0; finite && c < channels; ++c)
                finite = std::all_of(candidate[c], candidate[c] + samples,
                                     [](float sample) { return std::isfinite(sample); });
            if (finite)
            {
                for (int c = 0; c < channels; ++c)
                    std::copy_n(candidate[c], samples, signal[c]);
                continue;
            }
        }
        catch (...)
        {
            // Keep the input to this stage and skip it on subsequent blocks.
        }
        state.fault[i].store(true, std::memory_order_relaxed);
    }
}
}
