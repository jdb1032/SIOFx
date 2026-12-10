#pragma once

#include "audio/AudioEngine.h"
#include "core/AppConfig.h"

namespace siofx
{
struct StreamInfo
{
    double rate = 0;
    int block = 0, inputLatency = 0, outputLatency = 0, xruns = -1;
};

class DeviceManagerController
{
public:
    DeviceManagerController();
    juce::StringArray scan();
    juce::Result select(const juce::String& name);
    juce::StringArray inputs() const;
    juce::StringArray outputs() const;
    juce::Array<double> rates() const;
    juce::Array<int> blocks() const;
    double currentRate() const;
    int preferredBlock() const;

    // Open negotiates the device geometry. The patched backend starts only once
    // the engine and plugins have been prepared for that geometry.
    juce::Result open(const DeviceConfig& config);
    juce::Result start(AudioEngine& engine);
    void stop();
    bool playing() const;
    StreamInfo info() const;

private:
    std::unique_ptr<juce::AudioIODeviceType> type;
    std::unique_ptr<juce::AudioIODevice> device;
};
}
