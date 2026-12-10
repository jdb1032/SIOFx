#include <juce_audio_processors/juce_audio_processors.h>
#include <limits>

namespace
{
class Fixture final : public juce::AudioProcessor
{
public:
    Fixture() : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::mono(), true)
        .withOutput("Output", juce::AudioChannelSet::mono(), true))
    {
        addParameter(gain = new juce::AudioParameterFloat({ "gain", 1 }, "Gain", 0.0f, 4.0f, 1.0f));
        addParameter(bias = new juce::AudioParameterFloat({ "bias", 1 }, "Bias", 0.0f, 1.0f, 0.0f));
        addParameter(fault = new juce::AudioParameterBool({ "fault", 1 }, "Fault", false));
    }

    const juce::String getName() const override { return "SIOFx Test Effect"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override
    {
        return new juce::GenericAudioProcessorEditor(*this);
    }
    bool isBusesLayoutSupported(const BusesLayout& layout) const override
    {
        const auto input = layout.getMainInputChannelSet();
        return (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
            && layout.getMainOutputChannelSet() == input;
    }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override
    {
        if (fault->get() && audio.getNumSamples() > 0)
        {
            audio.setSample(0, 0, std::numeric_limits<float>::quiet_NaN());
            return;
        }
        const auto multiplier = gain->get(), offset = bias->get();
        for (int c = 0; c < audio.getNumChannels(); ++c)
        {
            auto* samples = audio.getWritePointer(c);
            for (int i = 0; i < audio.getNumSamples(); ++i)
                samples[i] = samples[i] * multiplier + offset;
        }
    }

    void getStateInformation(juce::MemoryBlock& state) override
    {
        juce::XmlElement xml("Fixture");
        xml.setAttribute("gain", gain->getNormalisableRange().convertTo0to1(gain->get()));
        xml.setAttribute("bias", bias->get());
        xml.setAttribute("fault", fault->get());
        copyXmlToBinary(xml, state);
    }

    void setStateInformation(const void* data, int size) override
    {
        if (const auto xml = getXmlFromBinary(data, size))
        {
            gain->setValueNotifyingHost(static_cast<float>(xml->getDoubleAttribute("gain")));
            bias->setValueNotifyingHost(static_cast<float>(xml->getDoubleAttribute("bias")));
            fault->setValueNotifyingHost(static_cast<float>(xml->getDoubleAttribute("fault")));
        }
    }

private:
    juce::AudioParameterFloat* gain = nullptr;
    juce::AudioParameterFloat* bias = nullptr;
    juce::AudioParameterBool* fault = nullptr;
};
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Fixture(); }
