#pragma once

#include "audio/DeviceManagerController.h"
#include "core/WavesCatalog.h"
#include "plugins/PluginManagerController.h"
#include "ui/DiagnosticsComponent.h"
#include "ui/MeterComponent.h"
#include "ui/PluginSlotComponent.h"

namespace siofx
{
class MainContent final : public juce::Component, private juce::Timer
{
public:
    explicit MainContent(juce::File configFile);
    ~MainContent() override;
    void restore(juce::StringArray warnings);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectDevice(bool restoring);
    void readRoute();
    void populateRouteChannels();
    bool startStream(int requiredSlot = -1);
    void stopStream(bool persist = false);
    void browse(std::size_t slot);
    void chooseBundle(std::size_t slot);
    void selectBundle(std::size_t slot, const juce::String& path);
    void install(std::size_t slot, const juce::PluginDescription&);
    void replace(std::size_t slot, std::unique_ptr<PluginManagerController::Plugin>);
    void openEditor(std::size_t slot);
    void closeEditor(std::size_t slot);
    void captureAndSave();
    void saveSettings();
    void updateControls();

    AudioEngine engine;
    DeviceManagerController devices;
    PluginManagerController plugins { engine.state };
    ConfigStore store;
    juce::File wavesCacheFile;
    WavesCatalog wavesCatalog;
    AppConfig config;
    DeviceConfig route;
    juce::String message { "Select an ASIO device to begin." };
    juce::StringArray deviceNames;
    juce::ComboBox device, format, input, output, rate, block;
    std::array<juce::Label, 6> routeLabels;
    juce::TextButton startStop { "Start" }, refresh { "Rescan" };
    juce::Slider gain;
    juce::ToggleButton mute { "Mute" };
    std::array<PluginSlotComponent, slotCount> rows {
        PluginSlotComponent{1}, PluginSlotComponent{2}, PluginSlotComponent{3}, PluginSlotComponent{4}
    };
    MeterComponent inputMeter { "Input" }, outputMeter { "Output" };
    DiagnosticsComponent diagnostics;
    std::array<std::unique_ptr<juce::DocumentWindow>, slotCount> editors;
    std::unique_ptr<juce::DocumentWindow> browser;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ThreadPool scanner { 1 };
    bool ready = false, streaming = false, validDevice = false;
};

class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow(juce::File configFile, juce::StringArray warnings = {});
    void closeButtonPressed() override;
};
}
