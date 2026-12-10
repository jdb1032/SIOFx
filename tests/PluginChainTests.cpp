#include "Test.h"
#include "audio/RouteProcessor.h"
#include <limits>

namespace
{
void multiply(void* multiplier, float* const* audio, int, int size)
{
    auto* samples = audio[0];
    for (int i = 0; i < size; ++i)
        samples[i] *= *static_cast<float*>(multiplier);
}

void add(void*, float* const* audio, int, int size)
{
    auto* samples = audio[0];
    for (int i = 0; i < size; ++i)
        samples[i] += 1;
}

void invalid(void*, float* const* audio, int, int)
{
    auto* samples = audio[0];
    samples[0] = std::numeric_limits<float>::quiet_NaN();
}

void throwing(void* invocations, float* const* audio, int, int)
{
    auto* samples = audio[0];
    ++*static_cast<int*>(invocations);
    samples[0] = 100;
    throw 1;
}
}

void testPluginChain()
{
    siofx::RealtimeState state;
    siofx::RouteProcessor processor(state);
    float two = 2, four = 4;
    siofx::PluginChain stages { {{ &two, multiply }, { nullptr, add },
                                  { &four, multiply }, { nullptr, invalid }} };
    processor.prepare(1, 48000, stages);

    float input = 1, output = 0;
    const float* inputs[] { &input };
    float* outputs[] { &output };
    processor.process(inputs, 1, outputs, 1, 1);
    check(output == 12 && state.fault[3].load(), "Serial order or non-finite rollback failed");
    state.bypass[1].store(true);
    processor.process(inputs, 1, outputs, 1, 1);
    check(output == 8, "Bypass failed");

    int invocations = 0;
    stages[1] = { &invocations, throwing };
    state.bypass[1].store(false);
    processor.prepare(1, 48000, stages);
    processor.process(inputs, 1, outputs, 1, 1);
    processor.process(inputs, 1, outputs, 1, 1);
    check(output == 8 && invocations == 1 && state.fault[1].load(), "Thrown plugin fault escaped or was retried");
}
