#include "core/AppConfig.h"
#include <algorithm>
#include <cmath>

namespace siofx
{
juce::Result importLegacyAppData(const juce::File& legacyDirectory, const juce::File& currentDirectory)
{
    for (const auto* name : { "config.xml", "waves-catalog.xml" })
    {
        const auto existing = legacyDirectory.getChildFile(name);
        const auto destination = currentDirectory.getChildFile(name);
        if (! existing.existsAsFile() || destination.exists())
            continue;

        if (const auto result = currentDirectory.createDirectory(); result.failed())
            return result;
        juce::TemporaryFile copy(destination);
        if (! existing.copyFileTo(copy.getFile()) || ! copy.overwriteTargetFileWithTemporary())
            return juce::Result::fail("Could not import " + juce::String(name) + " from the previous app.");
    }
    return juce::Result::ok();
}

AppConfig ConfigStore::load(juce::StringArray& messages) const
{
    AppConfig config;
    needsLegacyBackup = false;
    if (! file.existsAsFile())
        return config;

    const auto xml = juce::XmlDocument::parse(file);
    const auto version = xml ? xml->getIntAttribute("version") : 0;
    if (! xml || (! xml->hasTagName("SIOFx") && ! xml->hasTagName("MonoIO"))
        || (version != 1 && version != 2))
    {
        messages.add("Configuration could not be read. Defaults loaded.");
        return config;
    }

    if (auto* device = xml->getChildByName("Device"))
    {
        config.device.name = device->getStringAttribute("name");
        config.device.input = device->getIntAttribute("input");
        config.device.output = device->getIntAttribute("output");
        config.device.sampleRate = device->getDoubleAttribute("rate");
        config.device.blockSize = device->getIntAttribute("block");
        config.device.channels = device->getIntAttribute("channels") == 2 ? 2 : 1;
    }
    const auto gain = xml->getDoubleAttribute("gainDb");
    config.gainDb = std::isfinite(gain) ? static_cast<float>(std::clamp(gain, -60.0, 12.0)) : 0;
    config.mute = xml->getBoolAttribute("mute");

    std::array<bool, slotCount> seen {};
    for (auto* node : xml->getChildWithTagNameIterator("Slot"))
    {
        const auto index = node->getIntAttribute("index", -1);
        if (index < 0 || index >= static_cast<int>(slotCount) || seen[index])
            continue;
        seen[index] = true;

        auto& slot = config.slots[index];
        auto* plugin = node->getChildByName("PLUGIN");
        if (plugin == nullptr || ! slot.description.loadFromXml(*plugin)
            || slot.description.pluginFormatName != "VST3")
            continue;

        slot.bypass = node->getBoolAttribute("bypass");
        slot.editorOpen = node->getBoolAttribute("editorOpen");
        slot.editorPosition = node->getStringAttribute("editorPosition");
        if (version == 1 && isWavesShell(slot.description.fileOrIdentifier)
            && (node->getChildByName("State") != nullptr || node->getChildByName("Parameters") != nullptr))
        {
            needsLegacyBackup = true;
            messages.add("Reset unverified Waves settings for " + slot.description.name);
            continue;
        }
        if (auto* state = node->getChildByName("State"))
        {
            if (! slot.state.fromBase64Encoding(state->getAllSubText()))
            {
                slot.state.reset();
                messages.add("Invalid state for " + slot.description.name);
            }
        }
        if (auto* parameters = node->getChildByName("Parameters"))
        {
            for (auto* value : parameters->getChildWithTagNameIterator("Param"))
            {
                const auto normalized = value->getDoubleAttribute("value");
                slot.parameters.add(std::isfinite(normalized)
                    ? static_cast<float>(std::clamp(normalized, 0.0, 1.0)) : 0.0f);
            }
        }
    }
    return config;
}

juce::Result ConfigStore::save(const AppConfig& config) const
{
    juce::XmlElement xml("SIOFx");
    xml.setAttribute("version", 2);
    xml.setAttribute("gainDb", config.gainDb);
    xml.setAttribute("mute", config.mute);

    auto* device = xml.createNewChildElement("Device");
    device->setAttribute("name", config.device.name);
    device->setAttribute("input", config.device.input);
    device->setAttribute("output", config.device.output);
    device->setAttribute("rate", config.device.sampleRate);
    device->setAttribute("block", config.device.blockSize);
    device->setAttribute("channels", config.device.channels);

    for (std::size_t i = 0; i < config.slots.size(); ++i)
    {
        const auto& slot = config.slots[i];
        if (slot.description.fileOrIdentifier.isEmpty())
            continue;
        auto* node = xml.createNewChildElement("Slot");
        node->setAttribute("index", static_cast<int>(i));
        node->setAttribute("bypass", slot.bypass);
        node->setAttribute("editorOpen", slot.editorOpen);
        node->setAttribute("editorPosition", slot.editorPosition);
        node->addChildElement(slot.description.createXml().release());
        if (slot.state.getSize() > 0)
            node->createNewChildElement("State")->addTextElement(slot.state.toBase64Encoding());
        if (! slot.parameters.isEmpty())
        {
            auto* parameters = node->createNewChildElement("Parameters");
            for (auto value : slot.parameters)
                parameters->createNewChildElement("Param")->setAttribute("value", value);
        }
    }

    if (auto result = file.getParentDirectory().createDirectory(); result.failed())
        return result;

    if (needsLegacyBackup && file.existsAsFile())
    {
        const auto backup = file.getParentDirectory().getNonexistentChildFile(
            file.getFileNameWithoutExtension() + ".before-waves-identity", ".xml");
        if (! file.copyFileTo(backup))
            return juce::Result::fail("Could not back up the previous Waves settings.");
        needsLegacyBackup = false;
    }

    juce::TemporaryFile temporary(file);
    if (! xml.writeTo(temporary.getFile()) || ! temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not save " + file.getFullPathName());
    return juce::Result::ok();
}
}
