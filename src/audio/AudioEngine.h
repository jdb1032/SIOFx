#pragma once

#include "audio/RouteProcessor.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace siofx
{
class AudioEngine final : public juce::AudioIODeviceCallback
{
public:
    RealtimeState state;
    void prepare(int blockSize, double rate, PluginChain chain, int channels = 1);
    void discard() noexcept;
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int,
                                          int, const juce::AudioIODeviceCallbackContext&) noexcept override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

private:
    RouteProcessor processor { state };
};
}
