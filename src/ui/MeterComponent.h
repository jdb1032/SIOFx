#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace siofx
{
class MeterComponent final : public juce::Component
{
public:
    explicit MeterComponent(juce::String label);
    void setPeak(float peak);
    void paint(juce::Graphics&) override;
private:
    juce::String name;
    float level = 0;
};
}
