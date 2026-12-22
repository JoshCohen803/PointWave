#include "app/MainWindow.h"
#include "app/CrashLog.h"

namespace pointwave
{
namespace
{
// Files passed on the command line, e.g. from "Open with" or a double-click.
juce::Array<juce::File> filesFromCommandLine (const juce::String& commandLine)
{
    juce::Array<juce::File> files;
    for (auto arg : juce::StringArray::fromTokens (commandLine, true))
    {
        arg = arg.unquoted();
        if (juce::File::isAbsolutePath (arg) && juce::File (arg).existsAsFile())
            files.add (juce::File (arg));
    }
    return files;
}
} // namespace

class PointWaveApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return POINTWAVE_VERSION; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String& commandLine) override
    {
        crashlog::install (getApplicationVersion());
        mainWindow = std::make_unique<MainWindow> (getApplicationName());
        mainWindow->openFiles (filesFromCommandLine (commandLine));

        // PointWave.exe --test-crash: crash on purpose, to check that crash reports are written.
        if (commandLine.contains ("--test-crash"))
            juce::Timer::callAfterDelay (1500, [] { crashlog::noteAction ("Test crash (--test-crash)"); volatile int* p = nullptr; *p = 1; });
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    // Closing the window, Alt+F4 or File > Exit: ask about unsaved changes first.
    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr)
            mainWindow->requestQuit();
        else
            quit();
    }

    // A second launch (e.g. double-clicking another file) opens its files here instead.
    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (mainWindow != nullptr)
            mainWindow->openFiles (filesFromCommandLine (commandLine));
    }

private:
    std::unique_ptr<MainWindow> mainWindow;
};
} // namespace pointwave

START_JUCE_APPLICATION (pointwave::PointWaveApplication)
