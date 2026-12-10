#include "Test.h"
#include "audio/RouteProcessor.h"
#include <thread>

void testRealtimeState()
{
    siofx::RealtimeState state;
    state.resetDiagnostics(100);
    for (std::uint64_t ns : { 25, 50, 75, 100, 101 })
        state.record(ns, 2, 3);
    check(state.count.load() == 5 && state.maximum.load() == 101
          && state.total.load() == 351 && state.overruns.load() == 1,
          "Timing counters are incorrect");
    check(state.copyTime.load() == 10 && state.pluginTime.load() == 15, "Timing subtotals are incorrect");
    for (const auto& bucket : state.histogram)
        check(bucket.load() == 1, "Timing distribution boundaries are incorrect");

    siofx::RouteProcessor processor(state);
    for (int reconfiguration = 0; reconfiguration < 128; ++reconfiguration)
    {
        const int block = 16 << (reconfiguration % 6);
        const double rate = reconfiguration % 2 == 0 ? 44100 : 48000;
        const int channels = 1 + reconfiguration % 2;
        std::array<float, 512> in {}, out {}, rightIn {}, rightOut {};
        in.fill(0.5f);
        rightIn.fill(-0.25f);
        const float* inputs[] { in.data(), rightIn.data() };
        float* outputs[] { out.data(), rightOut.data() };
        siofx::PluginChain stages {};
        for (auto& stage : stages)
            stage.process = [](void*, float* const*, int, int) {};
        processor.prepare(block, rate, stages, channels);
        std::size_t detected = 0;
        std::jthread callback([&]
        {
            allocations = 0;
            countAllocations = true;
            for (int index = 0; index < 128; ++index)
                processor.process(inputs, channels, outputs, channels, block);
            countAllocations = false;
            detected = allocations;
        });
        for (int index = 0; index < 128; ++index)
        {
            state.bypass[index % siofx::slotCount].store(index % 2 == 0);
            state.gain.store(index % 2 == 0 ? 1.0f : 0.5f);
            (void) state.outputPeak.load();
        }
        callback.join();
        check(detected == 0, "The real-time engine allocated");
        check(state.count.load() == 128 && state.invalidBlocks.load() == 0,
              "Reconfiguration or concurrent control updates failed");
        check(out.front() == out[block - 1], "Gain changed mid-block");
        if (channels == 2)
            check(rightOut.front() == -0.5f * out.front() && rightOut.front() == rightOut[block - 1],
                  "The stereo callback applied a different gain or mixed channels");
        processor.discard();
    }
}
