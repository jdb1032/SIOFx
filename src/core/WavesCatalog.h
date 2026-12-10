#pragma once

#include "core/AppConfig.h"

namespace siofx
{
struct WavesCatalog
{
    juce::Array<juce::PluginDescription> effects;
    juce::String summary;

    static WavesCatalog load(const juce::File& file)
    {
        WavesCatalog catalog;
        const auto xml = juce::XmlDocument::parse(file);
        if (xml != nullptr && xml->hasTagName("WavesCatalog") && xml->getIntAttribute("version") == 1)
        {
            if (auto* report = xml->getChildByName("Summary"))
                catalog.summary = report->getAllSubText();
            for (auto* child : xml->getChildWithTagNameIterator("PLUGIN"))
            {
                juce::PluginDescription effect;
                if (effect.loadFromXml(*child) && effect.pluginFormatName == "VST3"
                    && ! effect.isInstrument && isWavesShell(effect.fileOrIdentifier))
                    catalog.effects.add(effect);
            }
        }
        return catalog;
    }

    juce::Result save(const juce::File& file) const
    {
        juce::XmlElement xml("WavesCatalog");
        xml.setAttribute("version", 1);
        xml.createNewChildElement("Summary")->addTextElement(summary);
        for (const auto& effect : effects)
            xml.addChildElement(effect.createXml().release());

        if (const auto result = file.getParentDirectory().createDirectory(); result.failed())
            return result;
        juce::TemporaryFile temporary(file);
        if (! xml.writeTo(temporary.getFile()) || ! temporary.overwriteTargetFileWithTemporary())
            return juce::Result::fail("Could not save the Waves catalog.");
        return juce::Result::ok();
    }
};
}
