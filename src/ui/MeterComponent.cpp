#include "ui/MeterComponent.h"
#include <cmath>

namespace siofx
{
MeterComponent::MeterComponent(juce::String label) : name(std::move(label))
{
    setTitle(name + " peak meter");
}

void MeterComponent::setPeak(float peak)
{
    const auto next = juce::jmax(peak, level * 0.86f);
    if (next != level)
    {
        level = next < 0.00001f ? 0.0f : next;
        repaint();
    }
}

void MeterComponent::paint(juce::Graphics& g)
{
    auto row = getLocalBounds();
    const auto db = level > 0 ? 20.0f * std::log10(level) : -60.0f;
    g.setColour(juce::Colour(0xffd8e3ef));
    g.drawText(name, row.removeFromLeft(54), juce::Justification::centredLeft);
    g.drawText(level > 0 ? juce::String(db, 1) + " dBFS" : "-inf dBFS",
               row.removeFromRight(86), juce::Justification::centredRight);
    auto track = row.reduced(4, 5).toFloat();
    g.setColour(juce::Colour(0xff293646));
    g.fillRoundedRectangle(track, 3);
    const auto proportion = juce::jlimit(0.0f, 1.0f, (db + 60) / 60);
    g.setColour(level >= 1 ? juce::Colour(0xffffa175) : juce::Colour(0xff60d5c4));
    g.fillRoundedRectangle(track.withWidth(track.getWidth() * proportion), 3);
}
}
