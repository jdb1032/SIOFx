#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace siofx
{
class PluginSlotComponent final : public juce::Component
{
public:
    explicit PluginSlotComponent(int slot);
    void resized() override;
    void update(const juce::String& text, bool occupied, bool canEdit, bool editorOpen, bool fault);
    juce::TextButton load { "Load" }, editor { "Open editor" }, remove { "Remove" };
    juce::ToggleButton bypass { "Bypass" };

private:
    juce::Label number, plugin;
};
}
