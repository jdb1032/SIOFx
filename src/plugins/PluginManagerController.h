#pragma once

#include "core/AppConfig.h"
#include "plugins/PluginChain.h"

namespace siofx
{
class PluginManagerController
{
public:
    struct Plugin
    {
        std::unique_ptr<juce::AudioPluginInstance> instance;
        SlotConfig config;
        int preparedChannels = 0;
        bool prepared = false;
        juce::String error;
        juce::MidiBuffer noMidi;

        ~Plugin();
        void prepare(double rate, int block, int channels = 1);
        void release() noexcept;
        void capture();
        static void process(void*, float* const*, int, int);

    };

    explicit PluginManagerController(RealtimeState& realtime);
    static juce::StringArray discover();
    juce::Array<juce::PluginDescription> describeWaves(const juce::StringArray& paths, juce::StringArray& results);
    juce::Array<juce::PluginDescription> describe(const juce::String& path);
    std::unique_ptr<Plugin> load(SlotConfig config, double rate, int block, juce::String& error, int channels = 1);

    std::unique_ptr<Plugin> replace(std::size_t slot, std::unique_ptr<Plugin> plugin);
    Plugin* get(std::size_t slot) const { return plugins[slot].get(); }
    PluginChain prepare(double rate, int block, int channels = 1);
    void release() noexcept;
    int latency() const;

private:
    RealtimeState& state;
    juce::AudioPluginFormatManager formats;
    juce::VST3PluginFormat* vst3 = nullptr;
    std::array<std::unique_ptr<Plugin>, slotCount> plugins;
};
}
