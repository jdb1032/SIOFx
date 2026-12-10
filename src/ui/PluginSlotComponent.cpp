#include "ui/PluginSlotComponent.h"

namespace siofx
{
PluginSlotComponent::PluginSlotComponent(int slot)
{
    number.setText(juce::String(slot), juce::dontSendNotification);
    number.setJustificationType(juce::Justification::centred);
    plugin.setMinimumHorizontalScale(0.8f);
    for (juce::Component* child : std::initializer_list<juce::Component*>{
             &number, &plugin, &load, &editor, &remove, &bypass })
        addAndMakeVisible(*child);
}

void PluginSlotComponent::resized()
{
    auto row = getLocalBounds().reduced(0, 3);
    number.setBounds(row.removeFromLeft(28));
    load.setBounds(row.removeFromRight(62).reduced(3, 0));
    remove.setBounds(row.removeFromRight(76).reduced(3, 0));
    editor.setBounds(row.removeFromRight(98).reduced(3, 0));
    bypass.setBounds(row.removeFromRight(76));
    plugin.setBounds(row);
}

void PluginSlotComponent::update(const juce::String& text, bool occupied, bool canEdit,
                                bool editorOpen, bool fault)
{
    if (plugin.getText() != text)
    {
        plugin.setText(text, juce::dontSendNotification);
        plugin.setTooltip(text);
    }
    plugin.setColour(juce::Label::textColourId, fault ? juce::Colour(0xffffa175) : juce::Colour(0xffe5ecf3));
    bypass.setEnabled(occupied);
    remove.setEnabled(occupied);
    editor.setEnabled(canEdit);
    editor.setButtonText(editorOpen ? "Close editor" : "Open editor");
}
}
