#pragma once

#include "core/RealtimeState.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace siofx
{
inline bool isWavesShell(const juce::String& path)
{
    const juce::File file(path);
    return file.hasFileExtension("vst3") && file.getFileName().startsWithIgnoreCase("WaveShell");
}

struct DeviceConfig
{
    juce::String name;
    int input = 0, output = 0;
    double sampleRate = 0;
    int blockSize = 0;
    int channels = 1;
};

struct SlotConfig
{
    juce::PluginDescription description;
    juce::MemoryBlock state;
    juce::Array<float> parameters;
    juce::String editorPosition;
    bool bypass = false, editorOpen = false;
};

struct AppConfig
{
    DeviceConfig device;
    float gainDb = 0;
    bool mute = false;
    std::array<SlotConfig, slotCount> slots;
};

juce::Result importLegacyAppData(const juce::File& legacyDirectory, const juce::File& currentDirectory);

class ConfigStore
{
public:
    explicit ConfigStore(juce::File path = juce::File::getSpecialLocation(
        juce::File::userApplicationDataDirectory).getChildFile("SIOFx/config.xml"))
        : file(std::move(path)) {}
    AppConfig load(juce::StringArray& messages) const;
    juce::Result save(const AppConfig& config) const;

private:
    juce::File file;
    mutable bool needsLegacyBackup = false;
};
}
