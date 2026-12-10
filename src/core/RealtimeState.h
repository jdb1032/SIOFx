#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace siofx
{
inline constexpr std::size_t slotCount = 4;
inline constexpr std::array timingLimits { 25, 50, 75, 100 };

static_assert(std::atomic<float>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

struct RealtimeState
{
    std::atomic<float> gain { 1.0f };
    std::atomic<bool> mute { false };
    std::array<std::atomic<bool>, slotCount> bypass {};
    std::array<std::atomic<bool>, slotCount> fault {};
    std::atomic<float> inputPeak {}, outputPeak {};
    std::atomic<std::uint64_t> count {}, duration {}, maximum {}, total {}, overruns {};
    std::atomic<std::uint64_t> copyTime {}, pluginTime {}, invalidBlocks {};
    std::array<std::atomic<std::uint64_t>, timingLimits.size() + 1> histogram {};
    std::uint64_t budget = 0; // Nanoseconds, set while the stream is stopped.

    void resetDiagnostics(std::uint64_t budgetNs) noexcept
    {
        budget = budgetNs;
        inputPeak.store(0, std::memory_order_relaxed);
        outputPeak.store(0, std::memory_order_relaxed);
        for (auto* metric : { &count, &duration, &maximum, &total, &overruns,
                              &copyTime, &pluginTime, &invalidBlocks })
            metric->store(0, std::memory_order_relaxed);
        for (auto& bucket : histogram)
            bucket.store(0, std::memory_order_relaxed);
    }

    void record(std::uint64_t ns, std::uint64_t copyNs, std::uint64_t pluginNs) noexcept
    {
        duration.store(ns, std::memory_order_relaxed);
        total.fetch_add(ns, std::memory_order_relaxed);
        copyTime.fetch_add(copyNs, std::memory_order_relaxed);
        pluginTime.fetch_add(pluginNs, std::memory_order_relaxed);
        if (ns > maximum.load(std::memory_order_relaxed))
            maximum.store(ns, std::memory_order_relaxed);
        if (ns > budget)
            overruns.fetch_add(1, std::memory_order_relaxed);

        std::size_t bucket = 0;
        while (bucket < timingLimits.size() && ns * 100 > budget * timingLimits[bucket])
            ++bucket;
        histogram[bucket].fetch_add(1, std::memory_order_relaxed);
        count.fetch_add(1, std::memory_order_release);
    }
};
}
