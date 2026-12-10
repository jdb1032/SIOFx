#include "Test.h"
#include "audio/RouteProcessor.h"

void testAudioBuffers()
{
    siofx::RealtimeState state;
    siofx::RouteProcessor processor(state);
    processor.prepare(5, 48000, {});
    std::array signal { 0.5f, -0.75f, 1.0f, -1.0f, 0.0f };
    std::array<float, 5> left {}, right {}, spare {};
    spare.fill(0.5f);
    const float* inputs[] { signal.data(), spare.data() };
    float* outputs[] { left.data(), right.data() };
    right.fill(1);
    processor.process(inputs, 2, outputs, 2, 5);
    check(left == signal, "Unity passthrough changed samples");
    check(right == std::array<float, 5>{}, "Unselected output was not silent");
    check(state.inputPeak.load() == 1 && state.outputPeak.load() == 1, "Incorrect peaks");

    state.gain.store(0.5f);
    processor.process(inputs, 2, outputs, 2, 3);
    check(left[0] == 0.25f && left[1] == -0.375f && left[2] == 0.5f,
          "Master gain or variable block size failed");
    state.mute.store(true);
    processor.process(inputs, 2, outputs, 2, 5);
    check(left == right, "Mute failed");
    state.mute.store(false);
    left.fill(1);
    processor.process(nullptr, 0, outputs, 2, 5);
    check(left == right && state.invalidBlocks.load() == 1, "Missing input needs silence");
    processor.prepare(3, 48000, {});
    left.fill(1);
    processor.process(inputs, 2, outputs, 2, 5);
    check(left == right && state.invalidBlocks.load() == 1, "Oversized block needs silence");
}
