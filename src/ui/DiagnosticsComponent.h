#pragma once

#include "audio/DeviceManagerController.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace siofx
{
class DiagnosticsComponent final : public juce::Component
{
public:
    DiagnosticsComponent();
    void resized() override;
    void update(const RealtimeState&, StreamInfo, int pluginLatency, const juce::String& message);
private:
    juce::Label stream, timing, distribution, latency, status;
};
}
