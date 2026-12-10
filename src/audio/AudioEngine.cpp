#include "audio/AudioEngine.h"

namespace siofx
{
void AudioEngine::prepare(int blockSize, double rate, PluginChain chain, int channels)
{
    processor.prepare(blockSize, rate, chain, channels);
}

void AudioEngine::discard() noexcept
{
    processor.discard();
    state.inputPeak.store(0, std::memory_order_relaxed);
    state.outputPeak.store(0, std::memory_order_relaxed);
}

void AudioEngine::audioDeviceIOCallbackWithContext(const float* const* inputs, int inputCount,
                                                    float* const* outputs, int outputCount, int samples,
                                                    const juce::AudioIODeviceCallbackContext&) noexcept
{
    processor.process(inputs, inputCount, outputs, outputCount, samples);
}
}
