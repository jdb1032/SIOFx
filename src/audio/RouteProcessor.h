#pragma once

#include "plugins/PluginChain.h"
#include <chrono>
#include <vector>

namespace siofx
{
class RouteProcessor
{
public:
    explicit RouteProcessor(RealtimeState& stateToUse) : state(stateToUse) {}

    void prepare(int capacity, double rate, PluginChain prepared, int channelsToUse = 1)
    {
        channels = channelsToUse;
        for (int i = 0; i < channels; ++i)
        {
            signal[i].resize(static_cast<std::size_t>(capacity));
            candidate[i].resize(static_cast<std::size_t>(capacity));
        }
        chain = prepared;
        state.resetDiagnostics(static_cast<std::uint64_t>(1.0e9 * capacity / rate));
    }

    void discard() noexcept { chain = {}; }

    // ASIO presents only the selected channel or pair, in physical order.
    void process(const float* const* inputs, int inputCount, float* const* outputs,
                 int outputCount, int samples) noexcept
    {
        if (samples <= 0)
            return;

        const auto start = Clock::now();
        bool valid = samples <= static_cast<int>(signal[0].size())
            && inputCount >= channels && outputCount >= channels;
        for (int i = 0; valid && i < channels; ++i)
            valid = inputs[i] != nullptr && outputs[i] != nullptr;
        if (! valid)
        {
            clearOutputs(outputs, 0, outputCount, samples);
            state.inputPeak.store(0, std::memory_order_relaxed);
            state.outputPeak.store(0, std::memory_order_relaxed);
            state.invalidBlocks.fetch_add(1, std::memory_order_relaxed);
            state.record(elapsed(start, Clock::now()), 0, 0);
            return;
        }

        ChannelPointers audio {}, scratch {};
        for (int i = 0; i < channels; ++i)
        {
            audio[i] = signal[i].data();
            scratch[i] = candidate[i].data();
            std::copy_n(inputs[i], samples, audio[i]);
        }
        const auto afterInput = Clock::now();
        float inputPeak = 0;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
            {
                auto& sample = audio[c][i];
                if (! std::isfinite(sample))
                    sample = 0;
                inputPeak = std::max(inputPeak, std::abs(sample));
            }

        const auto beforePlugins = Clock::now();
        processChain(chain, state, audio, scratch, channels, samples);
        const auto afterPlugins = Clock::now();
        const auto gain = state.mute.load(std::memory_order_relaxed)
            ? 0.0f : state.gain.load(std::memory_order_relaxed);
        float outputPeak = 0;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
            {
                auto& sample = audio[c][i];
                sample *= gain;
                if (! std::isfinite(sample))
                    sample = 0;
                outputPeak = std::max(outputPeak, std::abs(sample));
            }

        const auto beforeOutput = Clock::now();
        for (int i = 0; i < channels; ++i)
            std::copy_n(audio[i], samples, outputs[i]);
        clearOutputs(outputs, channels, outputCount, samples);
        const auto end = Clock::now();

        state.inputPeak.store(inputPeak, std::memory_order_relaxed);
        state.outputPeak.store(outputPeak, std::memory_order_relaxed);
        state.record(elapsed(start, end),
                     elapsed(start, afterInput) + elapsed(beforeOutput, end),
                     elapsed(beforePlugins, afterPlugins));
    }

private:
    using Clock = std::chrono::steady_clock;
    static std::uint64_t elapsed(Clock::time_point start, Clock::time_point end) noexcept
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count());
    }

    static void clearOutputs(float* const* outputs, int first, int count, int samples) noexcept
    {
        for (int i = first; i < count; ++i)
            if (outputs[i] != nullptr)
                std::fill_n(outputs[i], samples, 0.0f);
    }

    RealtimeState& state;
    std::array<std::vector<float>, 2> signal, candidate;
    int channels = 1;
    PluginChain chain {};
};
}
