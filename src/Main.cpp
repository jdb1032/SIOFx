#include "ui/MainWindow.h"

namespace siofx
{
#ifdef SIOFX_INTEGRATION_TEST
int runIntegrationTest(const juce::String& bundle, const juce::String& report);
int inspectVst3(const juce::String& bundle, const juce::String& report, const juce::String& effect);
int runAsioSmoke(const juce::String& device, const juce::String& report, int cycles,
                 const juce::String& fixture, int channels);
#endif

class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "SIOFx"; }
    const juce::String getApplicationVersion() override { return SIOFX_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override
    {
#ifdef SIOFX_INTEGRATION_TEST
        const auto args = getCommandLineParameterArray();
        if (args.size() >= 3 && args[0] == "--inspect-vst3")
        {
            setApplicationReturnValue(inspectVst3(args[1], args[2], args[3]));
            quit();
            return;
        }
        const bool vst3Test = args.size() == 3 && args[0] == "--verify-vst3";
        const bool stereoTest = args[0] == "--verify-asio-stereo";
        const bool asioTest = args.size() >= 3 && args.size() <= 5
            && (args[0] == "--verify-asio" || stereoTest);
        if (vst3Test || asioTest)
        {
            setApplicationReturnValue(vst3Test ? runIntegrationTest(args[1], args[2])
                : runAsioSmoke(args[1], args[2], args.size() >= 4 ? args[3].getIntValue() : 8,
                               args[4], stereoTest ? 2 : 1));
            quit();
            return;
        }
#endif
        const auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
        const auto directory = appData.getChildFile(getApplicationName());
        const auto migration = importLegacyAppData(appData.getChildFile("MonoIO"), directory);
        juce::StringArray warnings;
        if (migration.failed())
            warnings.add(migration.getErrorMessage());
        window = std::make_unique<MainWindow>(directory.getChildFile("config.xml"), std::move(warnings));
    }

    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<MainWindow> window;
};
}

START_JUCE_APPLICATION(siofx::Application)
