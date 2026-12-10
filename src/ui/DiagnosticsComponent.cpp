#include "ui/DiagnosticsComponent.h"

namespace siofx
{
namespace
{
juce::String ms(double ns) { return juce::String(ns / 1.0e6, 3); }
juce::String number(std::uint64_t value) { return juce::String(static_cast<juce::int64>(value)); }
}

DiagnosticsComponent::DiagnosticsComponent()
{
    for (auto* line : { &stream, &timing, &distribution, &latency, &status })
    {
        line->setMinimumHorizontalScale(0.75f);
        addAndMakeVisible(*line);
    }
    status.setColour(juce::Label::textColourId, juce::Colour(0xff60d5c4));
}

void DiagnosticsComponent::resized()
{
    auto content = getLocalBounds();
    for (auto* line : { &stream, &timing, &distribution, &latency })
        line->setBounds(content.removeFromTop(21));
    status.setBounds(content);
}

void DiagnosticsComponent::update(const RealtimeState& state, StreamInfo device, int pluginLatency,
                                  const juce::String& message)
{
    const auto count = state.count.load(std::memory_order_acquire);
    const auto max = state.maximum.load(std::memory_order_relaxed);
    const auto budget = device.rate > 0 ? 1.0e9 * device.block / device.rate : 0.0;
    const auto average = [count](const auto& metric)
    {
        return count > 0 ? static_cast<double>(metric.load(std::memory_order_relaxed)) / count : 0.0;
    };
    stream.setText((device.rate > 0 ? juce::String(device.rate, 0) + " Hz  /  "
                        + juce::String(device.block) + " samples" : juce::String("ASIO stopped"))
                       + "     Callbacks " + number(count) + "     Overruns " + number(state.overruns.load())
                       + "     ASIO xruns " + (device.xruns < 0 ? juce::String("n/a") : juce::String(device.xruns))
                       + "     Invalid blocks " + number(state.invalidBlocks.load()), juce::dontSendNotification);
    timing.setText("Callback ms   Latest " + ms(static_cast<double>(state.duration.load())) + "   Mean "
                   + ms(average(state.total)) + "   Max " + ms(static_cast<double>(max))
                   + (budget > 0 ? "   Peak " + juce::String(100.0 * max / budget, 1) + "%" : juce::String())
                   + "   Copy " + ms(average(state.copyTime)) + "   FX " + ms(average(state.pluginTime)),
                   juce::dontSendNotification);

    juce::String buckets;
    for (const auto& bucket : state.histogram)
        buckets += (buckets.isEmpty() ? "" : " / ") + number(bucket.load());
    distribution.setText("Budget buckets (25 / 50 / 75 / 100 / >100%)   " + buckets, juce::dontSendNotification);
    latency.setText(budget > 0
        ? "Block " + ms(budget) + " ms     ASIO in/out " + juce::String(device.inputLatency) + " / "
            + juce::String(device.outputLatency) + " samples     VST3 " + juce::String(pluginLatency)
            + " samples (" + ms(1.0e9 * pluginLatency / device.rate) + " ms)"
        : "Latency available when ASIO is running", juce::dontSendNotification);
    status.setText(message, juce::dontSendNotification);
    status.setTooltip(message);
}
}
