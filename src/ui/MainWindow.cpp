#include "ui/MainWindow.h"
#include <functional>

namespace siofx
{
namespace
{
class FloatingWindow final : public juce::DocumentWindow
{
public:
    FloatingWindow(juce::String title, std::function<void()> onClose)
        : DocumentWindow(std::move(title), juce::Colour(0xff151d28), closeButton),
          close(std::move(onClose))
    {
        setUsingNativeTitleBar(true);
    }

    void closeButtonPressed() override { close(); }

private:
    std::function<void()> close;
};

class Browser final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    using WaveScan = std::function<juce::Array<juce::PluginDescription>(const juce::String&, juce::StringArray&)>;

    Browser(std::function<void(juce::String)> select,
            std::function<void(const juce::PluginDescription&)> selectEffect,
            std::function<void()> browse, WaveScan scan, WavesCatalog& storedCatalog,
            std::function<juce::Result()> save)
        : open(std::move(select)), openEffect(std::move(selectEffect)),
          scanWaves(std::move(scan)), catalog(storedCatalog), saveCatalog(std::move(save)), list("VST3 bundles", this)
    {
        search.setTextToShowWhenEmpty("Search installed VST3 bundles", juce::Colours::grey);
        search.setTitle("Search installed VST3 bundles");
        search.onTextChange = [this] { filter(); };
        search.onReturnKey = [this] { openRow(juce::jmax(0, list.getSelectedRow())); };
        load.onClick = [this] { openRow(list.getSelectedRow()); };
        browseFiles.onClick = std::move(browse);
        waves.onClick = [this]
        {
            if (! wavesView && ! catalog.effects.isEmpty())
            {
                showSavedWaves();
                return;
            }
            if (shells.isEmpty())
                return;
            pendingEffects.clear();
            reports.clear();
            shellIndex = 0;
            waves.setEnabled(false);
            back.setEnabled(false);
            browseFiles.setEnabled(false);
            list.setEnabled(false);
            load.setEnabled(false);
            notice.setText("Scanning Waves shells…", juce::dontSendNotification);
            startTimer(20);
        };
        back.onClick = [this]
        {
            effects.clear();
            wavesView = false;
            scanSummary.clear();
            search.setTextToShowWhenEmpty("Search installed VST3 bundles", juce::Colours::grey);
            search.setText(bundleSearch, false);
            back.setVisible(false);
            updateWavesButton();
            load.setButtonText("Select");
            resized();
            filter();
        };
        notice.setText("Searching VST3 folders…", juce::dontSendNotification);
        for (juce::Component* control : std::initializer_list<juce::Component*>{
                 &search, &list, &load, &browseFiles, &notice })
            addAndMakeVisible(*control);
        addChildComponent(back);
        addChildComponent(waves);
        load.setEnabled(false);
        setSize(590, 415);
    }

    void showEffects(const juce::String& title, juce::Array<juce::PluginDescription> entries,
                     juce::String summary = {}, bool isWaves = false)
    {
        if (effects.isEmpty())
            bundleSearch = search.getText();
        effects = std::move(entries);
        scanSummary = std::move(summary);
        wavesView = isWaves;
        search.setTextToShowWhenEmpty("Search " + title, juce::Colours::grey);
        search.clear();
        back.setVisible(true);
        updateWavesButton();
        load.setButtonText("Load");
        resized();
        filter();
        if (isShowing())
            search.grabKeyboardFocus();
    }

    void showSavedWaves()
    {
        if (! catalog.effects.isEmpty())
            showEffects("Waves effects", catalog.effects, catalog.summary, true);
    }

    void setBundles(juce::StringArray files)
    {
        bundles = std::move(files);
        shells.clear();
        for (const auto& path : bundles)
            if (isWavesShell(path))
                shells.add(path);
        updateWavesButton();
        scanning = false;
        resized();
        filter();
    }

    void showError(const juce::String& text)
    {
        notice.setText(text, juce::dontSendNotification);
        notice.setTooltip(text);
    }

    void resized() override
    {
        auto content = getLocalBounds().reduced(12);
        search.setBounds(content.removeFromTop(30));
        auto buttons = content.removeFromBottom(34);
        load.setBounds(buttons.removeFromRight(86));
        browseFiles.setBounds(buttons.removeFromRight(130).reduced(5, 0));
        if (back.isVisible())
            back.setBounds(buttons.removeFromLeft(86).reduced(3, 0));
        if (waves.isVisible())
            waves.setBounds(buttons.removeFromLeft(110).reduced(3, 0));
        notice.setBounds(buttons);
        list.setBounds(content.reduced(0, 8));
    }

private:
    void updateWavesButton()
    {
        waves.setButtonText(wavesView ? "Rescan Waves" : "All Waves");
        waves.setVisible((wavesView && ! shells.isEmpty())
            || (effects.isEmpty() && (! shells.isEmpty() || ! catalog.effects.isEmpty())));
    }

    void timerCallback() override
    {
        stopTimer();
        const auto path = shells[shellIndex++];
        const auto scan = scanWaves;
        juce::Component::SafePointer<Browser> safe(this);
        juce::StringArray shellReport;
        auto entries = scan(path, shellReport);
        if (safe == nullptr)
            return;

        pendingEffects.addArray(entries);
        reports.addArray(shellReport);
        if (shellIndex < shells.size())
        {
            notice.setText("Scanned " + juce::String(shellIndex) + " of " + juce::String(shells.size())
                               + " Waves shells", juce::dontSendNotification);
            startTimer(20);
            return;
        }

        list.setEnabled(true);
        waves.setEnabled(true);
        back.setEnabled(true);
        browseFiles.setEnabled(true);
        const auto summary = reports.joinIntoString("\n");
        if (pendingEffects.isEmpty())
        {
            notice.setText("No Waves effects found", juce::dontSendNotification);
            notice.setTooltip(summary);
            return;
        }
        std::stable_sort(pendingEffects.begin(), pendingEffects.end(), [](const auto& a, const auto& b)
        {
            return a.name.compareNatural(b.name) < 0;
        });
        catalog = { std::move(pendingEffects), summary };
        const auto result = saveCatalog();
        showSavedWaves();
        if (result.failed())
            showError(result.getErrorMessage());
    }

    int getNumRows() override { return filtered.size(); }

    std::pair<juce::String, juce::String> rowText(int index) const
    {
        if (! effects.isEmpty())
        {
            const auto& effect = effects.getReference(index);
            return { effect.name, effect.manufacturerName + "  /  "
                + juce::File(effect.fileOrIdentifier).getFileNameWithoutExtension() };
        }
        const juce::File file(bundles[index]);
        return { file.getFileNameWithoutExtension(), file.getParentDirectory().getFullPathName() };
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow(row, filtered.size()))
            return;
        if (selected)
            g.fillAll(juce::Colour(0xff314e63));
        g.setColour(juce::Colour(0xffedf3f8));
        const auto [title, detail] = rowText(filtered[row]);
        g.drawFittedText(title, 8, 1, width - 16, height / 2,
                         juce::Justification::centredLeft, 1);
        g.setColour(juce::Colour(0xff9fb1c6));
        g.setFont(12);
        g.drawFittedText(detail, 8, height / 2, width - 16,
                         height / 2, juce::Justification::centredLeft, 1);
    }

    void selectedRowsChanged(int row) override { load.setEnabled(row >= 0 && list.isEnabled()); }
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override { openRow(row); }
    void returnKeyPressed(int row) override { openRow(row); }

    void openRow(int row)
    {
        if (! list.isEnabled() || ! juce::isPositiveAndBelow(row, filtered.size()))
            return;
        const auto index = filtered[row];
        if (effects.isEmpty())
            open(bundles[index]);
        else
            openEffect(effects[index]);
    }

    void filter()
    {
        const auto term = search.getText().trim();
        filtered.clear();
        const bool showingEffects = ! effects.isEmpty();
        const int count = showingEffects ? effects.size() : bundles.size();
        for (int i = 0; i < count; ++i)
        {
            const auto [title, detail] = rowText(i);
            if (term.isEmpty() || title.containsIgnoreCase(term) || detail.containsIgnoreCase(term))
                filtered.add(i);
        }
        list.deselectAllRows();
        list.updateContent();
        load.setEnabled(false);
        if (showingEffects || (! scanning && list.isEnabled()))
        {
            notice.setText(juce::String(filtered.size()) + (showingEffects ? " effects" : " bundles"),
                           juce::dontSendNotification);
            notice.setTooltip(showingEffects ? scanSummary : juce::String{});
        }
    }

    std::function<void(juce::String)> open;
    std::function<void(const juce::PluginDescription&)> openEffect;
    WaveScan scanWaves;
    WavesCatalog& catalog;
    std::function<juce::Result()> saveCatalog;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton load { "Select" }, browseFiles { "Browse file…" };
    juce::TextButton back { "Bundles" };
    juce::TextButton waves { "All Waves" };
    juce::Label notice;
    juce::StringArray bundles, shells, reports;
    juce::Array<int> filtered;
    juce::Array<juce::PluginDescription> effects, pendingEffects;
    juce::String bundleSearch;
    juce::String scanSummary;
    int shellIndex = 0;
    bool scanning = true, wavesView = false;
};

template <typename Values>
void populate(juce::ComboBox& combo, const Values& values, int index)
{
    combo.clear(juce::dontSendNotification);
    int item = 1;
    for (const auto& value : values)
        combo.addItem(juce::String(value), item++);
    combo.setSelectedItemIndex(index, juce::dontSendNotification);
}
}

MainContent::MainContent(juce::File configFile) : store(configFile),
      wavesCacheFile(configFile.getSiblingFile("waves-catalog.xml"))
{
    const std::array labels { "ASIO device", "Format", "Input", "Output", "Sample rate", "Block size" };
    const std::array combos { &device, &format, &input, &output, &rate, &block };
    for (std::size_t i = 0; i < combos.size(); ++i)
    {
        routeLabels[i].setText(labels[i], juce::dontSendNotification);
        routeLabels[i].attachToComponent(combos[i], false);
        combos[i]->setTitle(labels[i]);
        addAndMakeVisible(*combos[i]);
        addAndMakeVisible(routeLabels[i]);
    }
    device.setTextWhenNothingSelected("Select ASIO device");
    for (auto* combo : { &input, &output, &rate, &block })
        combo->setTextWhenNothingSelected("Select");

    for (juce::Component* control : std::initializer_list<juce::Component*>{
             &startStop, &refresh, &gain, &mute, &inputMeter, &outputMeter, &diagnostics })
        addAndMakeVisible(*control);

    gain.setTitle("Master gain");
    gain.setRange(-60, 12, 0.1);
    gain.setDoubleClickReturnValue(true, 0);
    gain.setTextValueSuffix(" dB");
    gain.setTextBoxStyle(juce::Slider::TextBoxRight, false, 84, 24);
    gain.onValueChange = [this]
    {
        config.gainDb = static_cast<float>(gain.getValue());
        engine.state.gain.store(juce::Decibels::decibelsToGain(config.gainDb, -100.0f));
    };
    gain.onDragEnd = [this] { saveSettings(); };
    mute.onClick = [this]
    {
        config.mute = mute.getToggleState();
        engine.state.mute.store(config.mute);
        saveSettings();
    };

    format.addItem("Mono", 1);
    format.addItem("Stereo", 2);
    format.setSelectedId(route.channels, juce::dontSendNotification);
    format.onChange = [this]
    {
        route.channels = format.getSelectedId();
        populateRouteChannels();
        updateControls();
    };
    device.onChange = [this]
    {
        const auto channels = route.channels;
        route = {};
        route.channels = channels;
        route.name = deviceNames[device.getSelectedItemIndex()];
        selectDevice(false);
    };
    for (auto* combo : { &input, &output, &rate, &block })
        combo->onChange = [this] { readRoute(); updateControls(); };
    refresh.onClick = [this]
    {
        deviceNames = devices.scan();
        populate(device, deviceNames, deviceNames.indexOf(route.name));
        selectDevice(true);
    };
    startStop.onClick = [this]
    {
        if (streaming)
        {
            message = "ASIO stopped.";
            stopStream(true);
        }
        else
        {
            startStream();
            saveSettings();
        }
        updateControls();
    };
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        auto& row = rows[i];
        addAndMakeVisible(row);
        row.load.onClick = [this, i] { browse(i); };
        row.remove.onClick = [this, i] { replace(i, {}); };
        row.editor.onClick = [this, i] { editors[i] ? closeEditor(i) : openEditor(i); };
        row.bypass.onClick = [this, i]
        {
            if (auto* plugin = plugins.get(i))
            {
                plugin->config.bypass = rows[i].bypass.getToggleState();
                engine.state.bypass[i].store(plugin->config.bypass);
                saveSettings();
            }
        };
    }
    setSize(710, 443);
    updateControls();
}

MainContent::~MainContent()
{
    stopTimer();
    stopStream(ready);
    for (auto& editor : editors)
        editor.reset();
}

void MainContent::restore(juce::StringArray warnings)
{
    config = store.load(warnings);
    route = config.device;
    format.setSelectedId(route.channels, juce::dontSendNotification);
    wavesCatalog = WavesCatalog::load(wavesCacheFile);
    gain.setValue(config.gainDb, juce::dontSendNotification);
    gain.onValueChange();
    mute.setToggleState(config.mute, juce::dontSendNotification);
    engine.state.mute.store(config.mute);
    deviceNames = devices.scan();
    populate(device, deviceNames, deviceNames.indexOf(route.name));
    selectDevice(true);
    if (route.name.isNotEmpty() && (! validDevice || ! startStop.isEnabled()))
        warnings.add(message);

    for (std::size_t i = 0; i < config.slots.size(); ++i)
    {
        const auto& slot = config.slots[i];
        if (slot.description.fileOrIdentifier.isEmpty())
            continue;
        juce::String error;
        auto plugin = plugins.load(slot, validDevice && devices.rates().contains(route.sampleRate) ? route.sampleRate : 48000,
                                   validDevice && devices.blocks().contains(route.blockSize)
                                       ? route.blockSize : 512, error, route.channels);
        if (plugin == nullptr)
        {
            juce::String alternateError;
            plugin = plugins.load(slot, 48000, 512, alternateError, 3 - route.channels);
        }
        if (plugin == nullptr)
            warnings.add(slot.description.name + " — " + error);
        else
        {
            plugin->release();
            plugins.replace(i, std::move(plugin));
            if (slot.editorOpen)
                openEditor(i);
        }
    }
    if (! warnings.isEmpty())
        message = warnings.joinIntoString("  |  ");
    ready = true;
    updateControls();
    startTimerHz(25);
}

void MainContent::selectDevice(bool restoring)
{
    const auto result = devices.select(route.name);
    validDevice = result.wasOk();
    const auto rates = validDevice ? devices.rates() : juce::Array<double>{};
    const auto blocks = validDevice ? devices.blocks() : juce::Array<int>{};
    if (! restoring || route.sampleRate == 0)
        route.sampleRate = rates.contains(48000.0) ? 48000.0 : rates.getFirst();
    if (! restoring || route.blockSize == 0)
        route.blockSize = blocks.contains(devices.preferredBlock())
            ? devices.preferredBlock() : blocks.getFirst();

    populateRouteChannels();
    juce::StringArray rateTitles;
    for (auto item : rates)
        rateTitles.add(juce::String(item, 0) + " Hz");
    populate(rate, rateTitles, rates.indexOf(route.sampleRate));
    populate(block, blocks, blocks.indexOf(route.blockSize));

    message = result.failed() ? result.getErrorMessage() : "ASIO ready. Press Start to enable the route.";
    if (validDevice && (input.getSelectedId() == 0 || output.getSelectedId() == 0
                        || rate.getSelectedId() == 0 || block.getSelectedId() == 0))
        message = "Some saved ASIO settings are unavailable. Select supported settings.";
    updateControls();
}

void MainContent::populateRouteChannels()
{
    const auto choices = [this](juce::StringArray names)
    {
        if (route.channels == 1)
            return names;
        juce::StringArray pairs;
        for (int i = 0; i + 1 < names.size(); ++i)
            pairs.add(names[i] + " + " + names[i + 1]);
        return pairs;
    };
    const auto inputs = validDevice ? choices(devices.inputs()) : juce::StringArray{};
    const auto outputs = validDevice ? choices(devices.outputs()) : juce::StringArray{};
    populate(input, inputs, juce::isPositiveAndBelow(route.input, inputs.size()) ? route.input : -1);
    populate(output, outputs, juce::isPositiveAndBelow(route.output, outputs.size()) ? route.output : -1);
}

void MainContent::readRoute()
{
    route.input = input.getSelectedItemIndex();
    route.output = output.getSelectedItemIndex();
    route.sampleRate = devices.rates()[rate.getSelectedItemIndex()];
    route.blockSize = devices.blocks()[block.getSelectedItemIndex()];
}

bool MainContent::startStream(int requiredSlot)
{
    auto result = devices.open(route);
    if (result.wasOk())
    {
        const auto info = devices.info();
        try
        {
            const auto chain = plugins.prepare(info.rate, info.block, route.channels);
            if (requiredSlot >= 0 && plugins.get(requiredSlot) != nullptr
                && engine.state.fault[requiredSlot].load())
                result = juce::Result::fail(plugins.get(requiredSlot)->error);
            else
            {
                engine.prepare(info.block, info.rate, chain, route.channels);
                result = devices.start(engine);
            }
        }
        catch (const std::exception& failure)
        {
            result = juce::Result::fail(failure.what());
        }
    }

    if (result.failed())
    {
        stopStream();
        message = result.getErrorMessage();
        return false;
    }

    streaming = true;
    const auto info = devices.info();
    message = info.rate == route.sampleRate && info.block == route.blockSize
        ? "ASIO running." : "ASIO running with the driver's negotiated settings.";
    route.sampleRate = info.rate;
    route.blockSize = info.block;
    config.device = route;
    populate(rate, [&]
    {
        juce::StringArray titles;
        for (const auto item : devices.rates())
            titles.add(juce::String(item, 0) + " Hz");
        return titles;
    }(), devices.rates().indexOf(info.rate));
    populate(block, devices.blocks(), devices.blocks().indexOf(info.block));
    return true;
}

void MainContent::stopStream(bool persist)
{
    devices.stop();
    engine.discard();
    if (persist)
        captureAndSave();
    plugins.release();
    streaming = false;
}

void MainContent::browse(std::size_t slot)
{
    if (browser != nullptr && browser->isVisible())
    {
        browser->toFront(true);
        return;
    }
    browser.reset();
    auto window = std::make_unique<FloatingWindow>("Load VST3 into slot " + juce::String(static_cast<int>(slot + 1)),
        [this] { browser->setVisible(false); });
    juce::Component::SafePointer<MainContent> safe(this);
    auto* contents = new Browser([safe, slot](juce::String path)
        { if (safe != nullptr) safe->selectBundle(slot, path); },
        [safe, slot](const juce::PluginDescription& effect)
        { if (safe != nullptr) safe->install(slot, effect); },
        [safe, slot] { if (safe != nullptr) safe->chooseBundle(slot); },
        [safe](const juce::String& path, juce::StringArray& reports)
        {
            return safe != nullptr ? safe->plugins.describeWaves({ path }, reports)
                                   : juce::Array<juce::PluginDescription>{};
        }, wavesCatalog, [this] { return wavesCatalog.save(wavesCacheFile); });
    window->setContentOwned(contents, true);
    window->centreAroundComponent(this, window->getWidth(), window->getHeight());
    window->setResizable(true, false);
    browser = std::move(window);
    browser->setVisible(true);
    contents->showSavedWaves();

    juce::Component::SafePointer<Browser> target(contents);
    scanner.addJob([target]
    {
        auto files = PluginManagerController::discover();
        juce::MessageManager::callAsync([target, files = std::move(files)]() mutable
        {
            if (target != nullptr)
                target->setBundles(std::move(files));
        });
    });
}

void MainContent::chooseBundle(std::size_t slot)
{
    if (chooser != nullptr)
        return;
    chooser = std::make_unique<juce::FileChooser>("Select a .vst3 file or bundle",
                                                juce::File{}, "*.vst3", false);
    juce::Component::SafePointer<MainContent> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode
        | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectDirectories,
        [safe, slot](const juce::FileChooser& dialog)
        {
            const auto path = dialog.getResult();
            juce::MessageManager::callAsync([safe, slot, path]
            {
                if (safe == nullptr)
                    return;
                safe->chooser.reset();
                if (path.hasFileExtension("vst3"))
                    safe->selectBundle(slot, path.getFullPathName());
                else if (path != juce::File{})
                    safe->message = "Select a .vst3 file or bundle.";
            });
        });
}

void MainContent::selectBundle(std::size_t slot, const juce::String& path)
{
    juce::Array<juce::PluginDescription> descriptions;
    try { descriptions = plugins.describe(path); }
    catch (...)
    {
        message = "VST3 discovery failed for " + juce::File(path).getFileName();
        if (browser != nullptr)
            static_cast<Browser*>(browser->getContentComponent())->showError(message);
        return;
    }

    if (descriptions.isEmpty())
    {
        message = "No VST3 effects found in " + juce::File(path).getFileName();
        if (browser != nullptr)
            static_cast<Browser*>(browser->getContentComponent())->showError(message);
        return;
    }
    if (descriptions.size() == 1)
    {
        install(slot, descriptions[0]);
        return;
    }
    if (browser != nullptr)
        static_cast<Browser*>(browser->getContentComponent())->showEffects(
            juce::File(path).getFileNameWithoutExtension(), std::move(descriptions));
}

void MainContent::install(std::size_t slot, const juce::PluginDescription& description)
{
    SlotConfig settings;
    settings.description = description;
    const auto stream = devices.info();
    const auto sampleRate = stream.rate > 0 ? stream.rate
        : (validDevice && devices.rates().contains(route.sampleRate) ? route.sampleRate : 48000.0);
    const auto blockSize = stream.block > 0 ? stream.block
        : (validDevice && route.blockSize > 0 ? route.blockSize : 512);
    juce::String error;
    auto plugin = plugins.load(std::move(settings), sampleRate, blockSize, error, route.channels);
    if (plugin == nullptr)
    {
        message = description.name + " — " + error;
        if (browser != nullptr)
            static_cast<Browser*>(browser->getContentComponent())->showError(message);
        return;
    }
    if (! streaming)
        plugin->release();
    if (browser != nullptr)
        browser->setVisible(false);
    replace(slot, std::move(plugin));
}

void MainContent::replace(std::size_t slot, std::unique_ptr<PluginManagerController::Plugin> plugin)
{
    const bool resume = streaming;
    const bool reopen = editors[slot] != nullptr;
    stopStream();
    closeEditor(slot);
    auto previous = plugins.replace(slot, std::move(plugin));

    if (resume && ! startStream(static_cast<int>(slot)))
    {
        const auto failure = message;
        plugins.replace(slot, std::move(previous));
        if (reopen)
            openEditor(slot);
        if (startStream())
            message = "Previous chain restored. " + failure;
        else
            message = failure + "  |  Previous chain saved. " + message;
    }
    else
    {
        config.slots[slot] = plugins.get(slot) ? plugins.get(slot)->config : SlotConfig{};
        if (! resume)
            message = plugins.get(slot) ? "VST3 loaded." : "VST3 removed.";
    }

    saveSettings();
    updateControls();
}

void MainContent::openEditor(std::size_t slot)
{
    auto* plugin = plugins.get(slot);
    if (plugin == nullptr || editors[slot] != nullptr)
        return;

    try
    {
        std::unique_ptr<juce::AudioProcessorEditor> view(plugin->instance->createEditorAndMakeActive());
        if (view == nullptr || view->getWidth() <= 0 || view->getHeight() <= 0)
        {
            message = "Could not open the VST3 editor.";
            return;
        }
        const bool resizable = view->isResizable();
        juce::Component::SafePointer<MainContent> safe(this);
        auto window = std::make_unique<FloatingWindow>(plugin->config.description.name, [safe, slot]
        {
            if (safe == nullptr)
                return;
            juce::Component::SafePointer<juce::DocumentWindow> closing(safe->editors[slot].get());
            juce::MessageManager::callAsync([safe, slot, closing]
            {
                if (safe != nullptr && closing != nullptr && safe->editors[slot].get() == closing.getComponent())
                    safe->closeEditor(slot);
            });
        });
        window->setContentOwned(view.release(), true);
        window->setResizable(resizable, false);
        window->centreAroundComponent(this, window->getWidth(), window->getHeight());
        if (plugin->config.editorPosition.isNotEmpty())
            window->restoreWindowStateFromString(plugin->config.editorPosition);
        window->setVisible(true);
        editors[slot] = std::move(window);
        plugin->config.editorOpen = true;
        saveSettings();
    }
    catch (...)
    {
        message = "VST3 editor failed for " + plugin->config.description.name;
    }
    updateControls();
}

void MainContent::closeEditor(std::size_t slot)
{
    if (editors[slot] == nullptr)
        return;
    if (auto* plugin = plugins.get(slot))
    {
        plugin->config.editorPosition = editors[slot]->getWindowStateAsString();
        plugin->config.editorOpen = false;
    }
    editors[slot].reset();
    saveSettings();
    updateControls();
}

void MainContent::captureAndSave()
{
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (auto* plugin = plugins.get(i))
        {
            try { plugin->capture(); }
            catch (...) { message = "Could not save state for " + plugin->config.description.name; }
        }
    saveSettings();
}

void MainContent::saveSettings()
{
    if (! ready)
        return;
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (auto* plugin = plugins.get(i))
        {
            if (editors[i] != nullptr)
                plugin->config.editorPosition = editors[i]->getWindowStateAsString();
            config.slots[i] = plugin->config;
        }
    if (const auto result = store.save(config); result.failed())
        message = result.getErrorMessage();
}

void MainContent::updateControls()
{
    const bool stopped = ! streaming;
    device.setEnabled(stopped);
    format.setEnabled(stopped);
    refresh.setEnabled(stopped);
    for (auto* combo : { &input, &output, &rate, &block })
        combo->setEnabled(stopped && validDevice);
    startStop.setEnabled(! stopped || (validDevice && input.getSelectedId() > 0
        && output.getSelectedId() > 0 && rate.getSelectedId() > 0 && block.getSelectedId() > 0));
    startStop.setButtonText(stopped ? "Start" : "Stop");
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto* plugin = plugins.get(i);
        const bool fault = engine.state.fault[i].load();
        const auto text = plugin != nullptr
            ? plugin->config.description.name + "  /  " + plugin->config.description.manufacturerName
                  + (fault ? "  •  " + (plugin->error.isEmpty() ? juce::String("Processing fault") : plugin->error) : "")
            : (config.slots[i].description.name.isEmpty() ? juce::String("Empty")
                : "Unavailable: " + config.slots[i].description.name);
        rows[i].update(text, plugin != nullptr || config.slots[i].description.name.isNotEmpty(),
                       plugin != nullptr, editors[i] != nullptr, fault);
        rows[i].bypass.setEnabled(plugin != nullptr);
        rows[i].bypass.setToggleState(engine.state.bypass[i].load(), juce::dontSendNotification);
    }
}

void MainContent::timerCallback()
{
    if (streaming && ! devices.playing())
    {
        stopStream();
        message = "The ASIO driver reset. Review the device settings and press Start.";
        selectDevice(true);
        if (validDevice)
            message = "The ASIO driver reset. Review the device settings and press Start.";
    }
    inputMeter.setPeak(engine.state.inputPeak.load(std::memory_order_relaxed));
    outputMeter.setPeak(engine.state.outputPeak.load(std::memory_order_relaxed));
    updateControls();
    diagnostics.update(engine.state, devices.info(), plugins.latency(), message);
}

void MainContent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff151d28));
    g.setColour(juce::Colour(0xffd8e3ef));
    g.drawText("Master gain", 20, 243, 84, 30, juce::Justification::centredLeft);
}

void MainContent::resized()
{
    auto content = getLocalBounds().reduced(16, 12);
    content.removeFromTop(22);
    auto top = content.removeFromTop(30);
    device.setBounds(top.removeFromLeft(top.getWidth() - 256));
    top.removeFromLeft(6);
    format.setBounds(top.removeFromLeft(88));
    top.removeFromLeft(6);
    refresh.setBounds(top.removeFromLeft(76));
    top.removeFromLeft(6);
    startStop.setBounds(top);
    content.removeFromTop(25);
    auto settings = content.removeFromTop(26);
    const int channelWidth = (settings.getWidth() - 24 - 220) / 2;
    for (auto* combo : { &input, &output })
    {
        combo->setBounds(settings.removeFromLeft(channelWidth));
        settings.removeFromLeft(8);
    }
    rate.setBounds(settings.removeFromLeft(112));
    settings.removeFromLeft(8);
    block.setBounds(settings);
    content.removeFromTop(10);
    for (auto& row : rows)
        row.setBounds(content.removeFromTop(29));
    content.removeFromTop(2);
    auto master = content.removeFromTop(30);
    master.removeFromLeft(88);
    mute.setBounds(master.removeFromRight(76));
    gain.setBounds(master);
    inputMeter.setBounds(content.removeFromTop(22));
    outputMeter.setBounds(content.removeFromTop(22));
    content.removeFromTop(5);
    diagnostics.setBounds(content);
}

MainWindow::MainWindow(juce::File configFile, juce::StringArray warnings)
    : DocumentWindow("SIOFx " + juce::JUCEApplication::getInstance()->getApplicationVersion(),
                     juce::Colour(0xff151d28), allButtons)
{
    setUsingNativeTitleBar(true);
    auto* content = new MainContent(std::move(configFile));
    setContentOwned(content, true);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
    content->restore(std::move(warnings));
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}
}
