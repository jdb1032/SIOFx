#include "audio/DeviceManagerController.h"
#include <cmath>

namespace siofx
{
DeviceManagerController::DeviceManagerController()
    : type(juce::AudioIODeviceType::createAudioIODeviceType_ASIO())
{
}

juce::StringArray DeviceManagerController::scan()
{
    if (type == nullptr)
        return {};
    type->scanForDevices();
    return type->getDeviceNames();
}

juce::Result DeviceManagerController::select(const juce::String& name)
{
    stop();
    device.reset();
    if (type == nullptr || name.isEmpty())
        return juce::Result::fail("Select an ASIO device.");
    device.reset(type->createDevice(name, name));
    if (device == nullptr)
        return juce::Result::fail("ASIO device is unavailable: " + name);
    if (const auto error = device->getLastError(); error.isNotEmpty())
        return juce::Result::fail(name + ": " + error);
    if (inputs().isEmpty() || outputs().isEmpty() || rates().isEmpty() || blocks().isEmpty())
        return juce::Result::fail(name + " needs input and output channels (reported "
            + juce::String(inputs().size()) + " inputs, " + juce::String(outputs().size()) + " outputs, "
            + juce::String(rates().size()) + " rates, " + juce::String(blocks().size()) + " block sizes).");
    return juce::Result::ok();
}

juce::StringArray DeviceManagerController::inputs() const
{
    return device ? device->getInputChannelNames() : juce::StringArray{};
}
juce::StringArray DeviceManagerController::outputs() const
{
    return device ? device->getOutputChannelNames() : juce::StringArray{};
}
juce::Array<double> DeviceManagerController::rates() const
{
    return device ? device->getAvailableSampleRates() : juce::Array<double>{};
}
juce::Array<int> DeviceManagerController::blocks() const
{
    return device ? device->getAvailableBufferSizes() : juce::Array<int>{};
}

double DeviceManagerController::currentRate() const
{
    return device != nullptr ? device->getCurrentSampleRate() : 0;
}
int DeviceManagerController::preferredBlock() const
{
    return device ? device->getDefaultBufferSize() : 0;
}

juce::Result DeviceManagerController::open(const DeviceConfig& config)
{
    if (device == nullptr || device->getName() != config.name)
        return juce::Result::fail("Select an available ASIO device.");
    stop();

    if ((config.channels != 1 && config.channels != 2)
        || config.input < 0 || config.input > inputs().size() - config.channels
        || config.output < 0 || config.output > outputs().size() - config.channels
        || ! rates().contains(config.sampleRate) || ! blocks().contains(config.blockSize))
        return juce::Result::fail("Choose supported ASIO channels, rate and block size.");

    juce::BigInteger in, out;
    in.setRange(config.input, config.channels, true);
    out.setRange(config.output, config.channels, true);
    const auto error = device->open(in, out, config.sampleRate, config.blockSize);
    if (error.isNotEmpty())
        return juce::Result::fail(error);

    const auto stream = info();
    if (! device->isOpen() || device->getActiveInputChannels() != in
        || device->getActiveOutputChannels() != out || ! std::isfinite(stream.rate)
        || stream.rate <= 0 || stream.block <= 0)
    {
        stop();
        return juce::Result::fail("ASIO could not negotiate the requested route.");
    }
    return juce::Result::ok();
}

juce::Result DeviceManagerController::start(AudioEngine& engine)
{
    if (device == nullptr || ! device->isOpen())
        return juce::Result::fail("ASIO device is closed.");
    device->start(&engine);
    if (device->isPlaying())
        return juce::Result::ok();
    const auto error = device->getLastError();
    stop();
    return juce::Result::fail(error.isEmpty() ? "ASIO could not start." : error);
}

void DeviceManagerController::stop()
{
    if (device != nullptr)
        device->close();
}

bool DeviceManagerController::playing() const
{
    return device != nullptr && device->isPlaying();
}

StreamInfo DeviceManagerController::info() const
{
    if (device == nullptr || ! device->isOpen())
        return {};
    return { device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(),
             device->getInputLatencyInSamples(), device->getOutputLatencyInSamples(),
             device->getXRunCount() };
}
}
