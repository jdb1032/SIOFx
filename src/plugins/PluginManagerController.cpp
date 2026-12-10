#include "plugins/PluginManagerController.h"
#include <stdexcept>

namespace siofx
{
namespace
{
bool applyRouteLayout(juce::AudioPluginInstance& instance, int channels)
{
    auto layout = instance.getBusesLayout();
    for (const bool isInput : { true, false })
    {
        auto& buses = isInput ? layout.inputBuses : layout.outputBuses;
        if (buses.isEmpty())
            return false;
        const auto declared = instance.getBus(isInput, 0)->getDefaultLayout();
        const auto requested = channels == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
        buses.set(0, declared.size() == channels ? declared : requested);
        for (int i = 1; i < buses.size(); ++i)
            buses.set(i, juce::AudioChannelSet::disabled());
    }
    return instance.setBusesLayout(layout) && instance.getTotalNumInputChannels() == channels
        && instance.getTotalNumOutputChannels() == channels;
}
}

PluginManagerController::Plugin::~Plugin()
{
    release();
}

void PluginManagerController::Plugin::prepare(double rate, int block, int channels)
{
    error.clear();
    try
    {
        if (! applyRouteLayout(*instance, channels))
            throw std::runtime_error("VST3 rejected the selected route layout.");
        instance->setRateAndBufferSizeDetails(rate, block);
        instance->prepareToPlay(rate, block);
        preparedChannels = channels;
        prepared = true;
    }
    catch (const std::exception& failure)
    {
        error = failure.what();
        try { instance->releaseResources(); } catch (...) {}
    }
    catch (...)
    {
        error = "VST3 preparation failed.";
        try { instance->releaseResources(); } catch (...) {}
    }
}

void PluginManagerController::Plugin::release() noexcept
{
    if (! std::exchange(prepared, false))
        return;
    try { instance->releaseResources(); } catch (...) {}
}

void PluginManagerController::Plugin::capture()
{
    juce::MemoryBlock captured;
    instance->getStateInformation(captured);

    juce::Array<float> values;
    for (const auto* parameter : instance->getParameters())
        values.add(parameter->getValue());

    config.state = std::move(captured);
    config.parameters = std::move(values);
}

void PluginManagerController::Plugin::process(void* self, float* const* samples, int channels, int count)
{
    auto& plugin = *static_cast<Plugin*>(self);
    juce::AudioBuffer<float> view(samples, channels, count);
    plugin.instance->processBlock(view, plugin.noMidi);
}

PluginManagerController::PluginManagerController(RealtimeState& realtime) : state(realtime)
{
    auto format = std::make_unique<juce::VST3PluginFormat>();
    vst3 = format.get();
    formats.addFormat(std::move(format));
}

juce::StringArray PluginManagerController::discover()
{
    juce::VST3PluginFormat format;
    auto files = format.searchPathsForPlugins(format.getDefaultLocationsToSearch(), true, false);
    files.removeDuplicates(true);
    files.sortNatural();
    return files;
}

juce::Array<juce::PluginDescription> PluginManagerController::describe(const juce::String& path)
{
    juce::OwnedArray<juce::PluginDescription> descriptions;
    vst3->findAllTypesForFile(descriptions, path);
    juce::Array<juce::PluginDescription> effects;
    for (const auto* description : descriptions)
        if (! description->isInstrument)
            effects.add(*description);
    std::stable_sort(effects.begin(), effects.end(), [](const auto& a, const auto& b)
    {
        return a.name.compareNatural(b.name) < 0;
    });
    return effects;
}

juce::Array<juce::PluginDescription> PluginManagerController::describeWaves(
    const juce::StringArray& paths, juce::StringArray& results)
{
    juce::Array<juce::PluginDescription> effects;
    for (const auto& path : paths)
    {
        if (! isWavesShell(path))
            continue;
        const auto shell = juce::File(path).getFileName();
        try
        {
            const auto entries = describe(path);
            results.add(shell + ": " + juce::String(entries.size()) + " effects");
            effects.addArray(entries);
        }
        catch (...)
        {
            results.add(shell + ": scan failed");
        }
    }
    std::stable_sort(effects.begin(), effects.end(), [](const auto& a, const auto& b)
    {
        return a.name.compareNatural(b.name) < 0;
    });
    return effects;
}

std::unique_ptr<PluginManagerController::Plugin> PluginManagerController::load(
    SlotConfig config, double rate, int block, juce::String& error, int channels)
{
    try
    {
        if (! vst3->doesPluginStillExist(config.description))
        {
            error = "Missing VST3: " + config.description.name;
            return {};
        }

        auto instance = formats.createPluginInstance(config.description, rate, block, error);
        if (instance == nullptr)
            return {};

        if (instance->getBusCount(true) == 0 || instance->getBusCount(false) == 0)
            throw std::runtime_error("VST3 requires a main input and output.");

        if (! applyRouteLayout(*instance, channels))
        {
            juce::StringArray layouts;
            for (const bool isInput : { true, false })
            {
                juce::StringArray sizes;
                for (int i = 0; i < instance->getBusCount(isInput); ++i)
                {
                    const auto* bus = instance->getBus(isInput, i);
                    sizes.add(juce::String(bus->getDefaultLayout().size()) + (bus->isEnabled() ? " on" : " off"));
                }
                layouts.add((isInput ? "input " : "output ") + sizes.joinIntoString(", "));
            }
            throw std::runtime_error(("VST3 rejected " + juce::String(channels == 2 ? "stereo" : "mono")
                + " routing (" + layouts.joinIntoString(" / ") + ").").toStdString());
        }

        if (config.state.getSize() > 0 && config.state.getSize() <= static_cast<std::size_t>(INT_MAX))
            instance->setStateInformation(config.state.getData(), static_cast<int>(config.state.getSize()));
        else if (const auto& parameters = instance->getParameters();
                 parameters.size() == config.parameters.size())
            for (int i = 0; i < parameters.size(); ++i)
                parameters[i]->setValue(config.parameters[i]);

        if (! applyRouteLayout(*instance, channels))
            throw std::runtime_error("VST3 state could not be restored on the selected route.");

        auto plugin = std::make_unique<Plugin>();
        plugin->instance = std::move(instance);
        plugin->config = std::move(config);
        plugin->prepare(rate, block, channels);
        if (! plugin->prepared)
        {
            error = plugin->error;
            return {};
        }
        return plugin;
    }
    catch (const std::exception& failure)
    {
        error = failure.what();
    }
    catch (...)
    {
        error = "VST3 load failed.";
    }
    return {};
}

std::unique_ptr<PluginManagerController::Plugin> PluginManagerController::replace(
    std::size_t slot, std::unique_ptr<Plugin> plugin)
{
    state.bypass[slot].store(plugin != nullptr && plugin->config.bypass);
    state.fault[slot].store(false);
    return std::exchange(plugins[slot], std::move(plugin));
}

PluginChain PluginManagerController::prepare(double rate, int block, int channels)
{
    PluginChain chain {};
    for (std::size_t i = 0; i < plugins.size(); ++i)
    {
        if (auto* plugin = get(i))
        {
            if (plugin->instance->getSampleRate() != rate || plugin->instance->getBlockSize() != block
                || plugin->preparedChannels != channels)
                plugin->release();
            if (! plugin->prepared)
                plugin->prepare(rate, block, channels);
            state.fault[i].store(! plugin->prepared);
            if (plugin->prepared)
                chain[i] = { plugin, &Plugin::process };
        }
    }
    return chain;
}

void PluginManagerController::release() noexcept
{
    for (auto& plugin : plugins)
        if (plugin != nullptr)
            plugin->release();
}

int PluginManagerController::latency() const
{
    int samples = 0;
    for (std::size_t i = 0; i < plugins.size(); ++i)
        if (const auto* plugin = get(i); plugin != nullptr && plugin->prepared
            && ! state.bypass[i].load() && ! state.fault[i].load())
            samples += plugin->instance->getLatencySamples();
    return samples;
}
}
