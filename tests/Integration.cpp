#include "Test.h"
#include "audio/DeviceManagerController.h"
#include "audio/RouteProcessor.h"
#include "plugins/PluginManagerController.h"
#include "ui/MainWindow.h"
#include <thread>

namespace siofx
{
namespace
{
class TestEditorWindow final : public juce::DocumentWindow
{
public:
    TestEditorWindow() : DocumentWindow("SIOFx Test Effect", juce::Colours::black, closeButton)
    {
        setUsingNativeTitleBar(true);
    }
    void closeButtonPressed() override { setVisible(false); }
};

void setParameter(PluginManagerController::Plugin& plugin, const juce::String& name, float value)
{
    for (auto* parameter : plugin.instance->getParameters())
    {
        if (parameter->getName(40) == name)
        {
            parameter->setValue(value);
            return;
        }
    }
    throw std::runtime_error("Fixture parameter missing");
}

void cycleEditors(PluginManagerController::Plugin& plugin)
{
    for (int cycle = 0; cycle < 32; ++cycle)
    {
        auto* editor = plugin.instance->createEditorAndMakeActive();
        check(editor != nullptr, "VST3 native editor creation failed");
        TestEditorWindow window;
        window.setContentOwned(editor, true);
        window.setVisible(true);
        check(window.getPeer() != nullptr && window.getPeer()->getNativeHandle() != nullptr,
              "Native editor window has no HWND");
        window.setVisible(false);
    }
}

void verify(const juce::File& fixture)
{
    RealtimeState state;
    RouteProcessor processor(state);
    PluginManagerController plugins(state);

    const auto effects = plugins.describe(fixture.getFullPathName());
    check(effects.size() == 1, "Fixture should expose one VST3 effect");
    SlotConfig settings;
    settings.description = effects.getFirst();
    auto load = [&](const SlotConfig& slot)
    {
        juce::String error;
        auto plugin = plugins.load(slot, 48000, 64, error);
        if (plugin == nullptr)
            throw std::runtime_error(error.toStdString());
        return plugin;
    };

    std::array<float, 64> input {}, output {};
    input.fill(0.25f);
    const float* inputs[] { input.data() };
    float* outputs[] { output.data() };
    const auto process = [&] { processor.process(inputs, 1, outputs, 1, 64); };
    plugins.replace(0, load(settings));
    processor.prepare(64, 48000, plugins.prepare(48000, 64));
    process();
    check(output == input, "A unity VST3 changed the signal");

    processor.discard();
    plugins.replace(1, load(settings));
    plugins.replace(2, load(settings));
    setParameter(*plugins.get(0), "Gain", 0.5f);
    setParameter(*plugins.get(1), "Bias", 0.25f);
    setParameter(*plugins.get(2), "Gain", 0.5f);
    processor.prepare(64, 48000, plugins.prepare(48000, 64));
    process();
    check(output.front() == 1.5f && output.back() == 1.5f, "VST3 serial processing order failed");

    {
        std::size_t audioAllocations = 0;
        std::jthread audio([&](std::stop_token stop)
        {
            allocations = 0;
            while (! stop.stop_requested())
            {
                countAllocations = true;
                process();
                countAllocations = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            audioAllocations = allocations;
        });
        std::jthread discovery([] { (void) PluginManagerController::discover(); });
        cycleEditors(*plugins.get(0));
        discovery.join();
        audio.request_stop();
        audio.join();
        check(audioAllocations == 0, "The real-time VST3 host allocated");
    }
    check(! state.fault[0].load() && state.count.load() > 1, "Editor cycles interrupted VST3 processing");

    setParameter(*plugins.get(1), "Fault", 1);
    process();
    check(output.front() == 1.0f && state.fault[1].load(), "VST3 fault did not preserve dry signal");
    processor.discard();

    plugins.get(2)->capture();
    AppConfig config;
    config.device = { "Example ASIO", 4, 7, 48000, 64 };
    config.device.channels = 2;
    config.gainDb = -6;
    config.mute = true;
    config.slots[2] = plugins.get(2)->config;
    config.slots[2].bypass = true;
    config.slots[2].editorOpen = true;
    config.slots[2].editorPosition = "20 40 300 160";
    const auto target = juce::File::getCurrentWorkingDirectory().getNonexistentChildFile("siofx-test", ".xml");
    juce::TemporaryFile temporary(target);
    ConfigStore store(temporary.getFile());
    check(store.save(config).wasOk(), "Configuration write failed");
    juce::StringArray warnings;
    const auto restored = store.load(warnings);
    check(warnings.isEmpty() && restored.device.name == config.device.name
          && restored.device.input == 4 && restored.device.output == 7
          && restored.device.sampleRate == 48000 && restored.device.blockSize == 64
          && restored.device.channels == 2
          && restored.gainDb == -6 && restored.mute
          && restored.slots[0].description.name.isEmpty()
          && restored.slots[2].state == config.slots[2].state
          && restored.slots[2].parameters == config.slots[2].parameters
          && restored.slots[2].bypass && restored.slots[2].editorOpen
          && restored.slots[2].editorPosition == config.slots[2].editorPosition,
          "Configuration round trip failed");

    juce::TemporaryFile legacy(target.getSiblingFile("legacy-" + target.getFileName()));
    auto legacyXml = juce::XmlDocument::parse(temporary.getFile());
    check(legacyXml != nullptr, "Could not read the configuration test file");
    legacyXml->setAttribute("version", 1);
    const auto* existing = legacyXml->getChildByName("Slot");
    check(existing != nullptr, "No test slot to migrate");
    auto* waveSlot = new juce::XmlElement(*existing);
    waveSlot->setAttribute("index", 1);
    auto* waveIdentity = waveSlot->getChildByName("PLUGIN");
    check(waveIdentity != nullptr, "No test identity to migrate");
    auto waveDescription = config.slots[2].description;
    waveDescription.fileOrIdentifier = fixture.getSiblingFile("WaveShell-test.vst3").getFullPathName();
    waveSlot->replaceChildElement(waveIdentity, waveDescription.createXml().release());
    legacyXml->addChildElement(waveSlot);
    check(legacyXml->writeTo(legacy.getFile()), "Could not write legacy configuration");
    const auto legacyText = legacy.getFile().loadFileAsString();
    ConfigStore legacyStore(legacy.getFile());
    juce::StringArray migrationWarnings;
    const auto migrated = legacyStore.load(migrationWarnings);
    check(migrationWarnings.size() == 1 && migrated.slots[1].state.getSize() == 0
          && migrated.slots[1].parameters.isEmpty() && migrated.slots[1].bypass
          && migrated.slots[2].state == config.slots[2].state,
          "Legacy Waves migration did not isolate the unverified state");
    check(legacyStore.save(migrated).wasOk(), "Could not back up and migrate old settings");
    const auto backup = legacy.getFile().getSiblingFile(
        legacy.getFile().getFileNameWithoutExtension() + ".before-waves-identity.xml");
    const auto backupText = backup.loadFileAsString();
    backup.deleteFile();
    check(backupText == legacyText, "Legacy Waves state backup differs from the original");

    juce::TemporaryFile catalogFile(target.getSiblingFile("waves-" + target.getFileName()));
    WavesCatalog catalog { { waveDescription }, "One test shell" };
    check(catalog.save(catalogFile.getFile()).wasOk(), "Waves catalog could not be saved");
    const auto cached = WavesCatalog::load(catalogFile.getFile());
    check(cached.effects.size() == 1 && cached.summary == catalog.summary
          && cached.effects.getFirst().fileOrIdentifier == waveDescription.fileOrIdentifier
          && cached.effects.getFirst().uniqueId == waveDescription.uniqueId,
          "Waves catalog did not retain the exact effect identity");

    const auto migrationRoot = juce::File::getCurrentWorkingDirectory()
        .getNonexistentChildFile("siofx-app-data", {});
    const auto previousDirectory = migrationRoot.getChildFile("MonoIO");
    const auto currentDirectory = migrationRoot.getChildFile("SIOFx");
    check(previousDirectory.createDirectory().wasOk(), "Could not create migration fixture");
    const auto previousConfig = previousDirectory.getChildFile("config.xml");
    const auto previousCatalog = previousDirectory.getChildFile("waves-catalog.xml");
    const auto currentConfig = currentDirectory.getChildFile("config.xml");
    const auto currentCatalog = currentDirectory.getChildFile("waves-catalog.xml");
    auto oldConfig = juce::XmlDocument::parse(temporary.getFile());
    check(oldConfig != nullptr, "Could not read settings to migrate");
    oldConfig->setTagName("MonoIO");
    check(oldConfig->writeTo(previousConfig) && catalog.save(previousCatalog).wasOk(),
          "Could not write old settings and catalog");
    check(importLegacyAppData(previousDirectory, currentDirectory).wasOk(),
          "Could not import the previous app data");
    juce::StringArray importWarnings;
    const auto imported = ConfigStore(currentConfig).load(importWarnings);
    const auto importedCatalog = WavesCatalog::load(currentCatalog);
    const auto importedText = currentConfig.loadFileAsString();
    check(previousConfig.loadFileAsString() == importedText && previousCatalog.existsAsFile()
          && importWarnings.isEmpty() && imported.device.channels == 2
          && imported.slots[2].state == config.slots[2].state && importedCatalog.effects.size() == 1,
          "Import lost saved routing, plugin state or catalog data");
    check(previousConfig.replaceWithText("<MonoIO version=\"2\"/>")
          && importLegacyAppData(previousDirectory, currentDirectory).wasOk()
          && currentConfig.loadFileAsString() == importedText, "Import overwrote existing app data");
    for (const auto& file : { previousConfig, previousCatalog, currentConfig, currentCatalog,
                              previousDirectory, currentDirectory, migrationRoot })
        file.deleteFile();

    plugins.replace(0, {});
    plugins.replace(1, {});
    plugins.replace(2, load(restored.slots[2]));
    processor.prepare(64, 48000, plugins.prepare(48000, 64));
    process();
    check(output == input, "Restored bypass failed");
    state.bypass[2].store(false);
    process();
    check(output.front() == 0.5f, "Restored VST3 serialized gain failed");

    std::array<float, 64> rightInput {}, rightOutput {};
    rightInput.fill(-0.125f);
    const float* stereoInputs[] { input.data(), rightInput.data() };
    float* stereoOutputs[] { output.data(), rightOutput.data() };
    processor.discard();
    plugins.release();
    processor.prepare(64, 48000, plugins.prepare(48000, 64, 2), 2);
    processor.process(stereoInputs, 2, stereoOutputs, 2, 64);
    if (output.front() != 0.5f || rightOutput.front() != -0.25f || state.fault[2].load())
        throw std::runtime_error(("Unexpected stereo VST3 output " + juce::String(output.front())
            + " / " + juce::String(rightOutput.front()) + " " + plugins.get(2)->error
            + " fault " + juce::String(state.fault[2].load() ? 1 : 0)).toStdString());

    for (int cycle = 0; cycle < 128; ++cycle)
    {
        processor.discard();
        plugins.release();
        const auto rate = cycle % 2 == 0 ? 44100.0 : 48000.0;
        const auto block = 16 << (cycle % 3);
        processor.prepare(block, rate, plugins.prepare(rate, block));
        processor.process(inputs, 1, outputs, 1, block);
        check(output[block - 1] == 0.5f && ! state.fault[2].load()
              && state.invalidBlocks.load() == 0, "VST3 reconfiguration lost the restored state");
    }
    processor.discard();
    plugins.release();

    auto missing = settings;
    missing.description.fileOrIdentifier += ".missing";
    juce::String error;
    check(plugins.load(missing, 48000, 64, error) == nullptr && error.contains("Missing"),
          "Missing plugin was not reported");
    DeviceManagerController devices;
    devices.scan();
    check(devices.select("Nonexistent SIOFx test device").failed() && ! devices.playing(),
          "Missing ASIO device did not remain stopped");

    MainWindow window(temporary.getFile());
    check(window.getPeer() != nullptr && window.getPeer()->getNativeHandle() != nullptr,
          "SIOFx main window has no HWND");
}
}

int runIntegrationTest(const juce::String& bundle, const juce::String& report)
{
    try
    {
        verify(juce::File(bundle));
        const bool written = juce::File(report).replaceWithText(
            "VST3 unity, serial chain, host allocation check, fault recovery, native editor cycles and persistence passed.");
        return written ? 0 : 1;
    }
    catch (const std::exception& failure)
    {
        juce::File(report).replaceWithText(failure.what());
        return 1;
    }
}

int inspectVst3(const juce::String& bundle, const juce::String& report, const juce::String& effect)
{
    RealtimeState state;
    PluginManagerController plugins(state);
    juce::StringArray log;
    try
    {
        const auto entries = juce::File(bundle).isDirectory() && ! juce::File(bundle).hasFileExtension("vst3")
            ? [&]
              {
                  juce::StringArray paths;
                  for (const auto& file : juce::File(bundle).findChildFiles(
                           juce::File::findFilesAndDirectories, true, "*.vst3"))
                      paths.add(file.getFullPathName());
                  return plugins.describeWaves(paths, log);
              }()
            : plugins.describe(bundle);
        log.add(juce::String(entries.size()) + " VST3 effects");
        for (const auto& entry : entries)
            log.add(entry.name + " | " + juce::File(entry.fileOrIdentifier).getFileName());
        check(! entries.isEmpty(), "No VST3 effects found");
        if (effect.isNotEmpty())
        {
            const auto selected = std::find_if(entries.begin(), entries.end(), [&](const auto& entry)
            {
                return entry.name == effect;
            });
            check(selected != entries.end(), "Requested effect is absent from this VST3 bundle");
            SlotConfig settings;
            settings.description = *selected;
            juce::String error;
            auto plugin = plugins.load(settings, 48000, 128, error);
            if (plugin == nullptr)
                throw std::runtime_error(error.toStdString());
            check(plugin->instance->getName() == effect, "Loaded VST3 name differs from the selected class");
            juce::StringArray parameterNames;
            for (const auto* parameter : plugin->instance->getParameters())
            {
                if (parameterNames.size() == 12)
                    break;
                parameterNames.add(parameter->getName(100));
            }
            log.add("Loaded parameters: " + parameterNames.joinIntoString(", "));
            auto* editor = plugin->instance->createEditorAndMakeActive();
            check(editor != nullptr, "VST3 effect has no native editor");
            {
                TestEditorWindow window;
                window.setContentOwned(editor, true);
                window.setVisible(true);
                check(window.getPeer() != nullptr && window.getPeer()->getNativeHandle() != nullptr,
                      "Native editor window has no HWND");
                log.add("Opened native editor at " + juce::String(editor->getWidth()) + " × "
                        + juce::String(editor->getHeight()));
            }
            plugins.replace(0, std::move(plugin));
            RouteProcessor processor(state);
            processor.prepare(128, 48000, plugins.prepare(48000, 128));
            std::array<float, 128> input {}, output {};
            const float* inputs[] { input.data() };
            float* outputs[] { output.data() };
            for (int block = 0; block < 64; ++block)
            {
                for (std::size_t i = 0; i < input.size(); ++i)
                    input[i] = 0.1f * std::sin(static_cast<float>(block * input.size() + i) * 0.0576f);
                processor.process(inputs, 1, outputs, 1, 128);
                check(! state.fault[0].load(), "VST3 effect faulted while processing the test signal");
            }
            log.add("Processed 64 native mono blocks at 48 kHz / 128 samples: " + effect);
        }
    }
    catch (const std::exception& failure)
    {
        log.add(failure.what());
        juce::File(report).replaceWithText(log.joinIntoString("\n"));
        return 1;
    }
    return juce::File(report).replaceWithText(log.joinIntoString("\n")) ? 0 : 1;
}

int runAsioSmoke(const juce::String& device, const juce::String& report, int cycles,
                 const juce::String& fixture, int channels)
{
    AudioEngine engine;
    PluginManagerController plugins(engine.state);
    DeviceManagerController devices;
    std::uint64_t maximum = 0, overruns = 0;
    juce::StringArray log;
    log.add("Registered ASIO devices: " + devices.scan().joinIntoString(", "));
    try
    {
        check(cycles > 0 && cycles <= 1000, "Choose between 1 and 1000 verification cycles.");
        if (const auto result = devices.select(device); result.failed())
            throw std::runtime_error(result.getErrorMessage().toStdString());

        if (fixture.isNotEmpty())
        {
            const auto descriptions = plugins.describe(fixture);
            check(descriptions.size() == 1, "The ASIO fixture must expose one VST3 effect.");
            SlotConfig settings;
            settings.description = descriptions.getFirst();
            for (std::size_t slot = 0; slot < 3; ++slot)
            {
                juce::String error;
                auto plugin = plugins.load(settings, 48000, 128, error, channels);
                if (plugin == nullptr)
                    throw std::runtime_error(error.toStdString());
                plugin->release();
                plugins.replace(slot, std::move(plugin));
            }
        }

        DeviceConfig route;
        route.name = device;
        route.channels = channels;
        route.sampleRate = devices.rates().contains(devices.currentRate())
            ? devices.currentRate() : devices.rates().getFirst();
        route.blockSize = devices.blocks().contains(devices.preferredBlock())
            ? devices.preferredBlock() : devices.blocks().getFirst();

        engine.state.mute.store(true);
        for (int cycle = 0; cycle < cycles; ++cycle)
        {
            if (const auto result = devices.open(route); result.failed())
                throw std::runtime_error(result.getErrorMessage().toStdString());
            const auto info = devices.info();
            engine.prepare(info.block, info.rate, plugins.prepare(info.rate, info.block, channels), channels);
            if (const auto result = devices.start(engine); result.failed())
                throw std::runtime_error(result.getErrorMessage().toStdString());

            if (cycle == 0 && plugins.get(0) != nullptr)
            {
                std::jthread discovery([] { (void) PluginManagerController::discover(); });
                cycleEditors(*plugins.get(0));
                log.add("Cycled the native VST3 editor 32 times during ASIO processing.");
            }
            juce::Thread::sleep(250);
            const auto count = engine.state.count.load();
            const auto outputPeak = engine.state.outputPeak.load();
            const auto xrun = devices.info().xruns;
            devices.stop();
            engine.discard();
            plugins.release();
            const auto stoppedCount = engine.state.count.load();
            maximum = std::max(maximum, engine.state.maximum.load());
            overruns += engine.state.overruns.load();
            juce::Thread::sleep(25);
            check(count >= 2 && count <= stoppedCount && stoppedCount == engine.state.count.load(),
                  "ASIO callbacks did not run or quiesce as expected.");
            check(outputPeak == 0, "Muted hardware test reported output signal.");
            check(std::none_of(engine.state.fault.begin(), engine.state.fault.end(),
                               [](const auto& fault) { return fault.load(); }),
                  "An active VST3 reported a processing fault.");

            log.add("Cycle " + juce::String(cycle + 1) + " | "
                + juce::String(info.rate, 0) + " Hz / " + juce::String(info.block) + " samples | "
                + juce::String(static_cast<juce::int64>(stoppedCount)) + " callbacks | "
                + (xrun < 0 ? juce::String("driver xruns unavailable") : juce::String(xrun) + " driver xruns"));
        }
    }
    catch (const std::exception& failure)
    {
        devices.stop();
        engine.discard();
        plugins.release();
        log.add(failure.what());
        juce::File(report).replaceWithText(log.joinIntoString("\n"));
        return 1;
    }
    log.add("Maximum host callback: " + juce::String(static_cast<double>(maximum) / 1000000, 3)
        + " ms | Host budget overruns: " + juce::String(static_cast<juce::int64>(overruns)));
    return juce::File(report).replaceWithText(log.joinIntoString("\n")) ? 0 : 1;
}
}
