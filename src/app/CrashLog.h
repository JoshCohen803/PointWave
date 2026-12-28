#pragma once

#include <juce_core/juce_core.h>

// Crash reports: if PointWave crashes, a text file with the version, Windows version, the
// recent actions and a stack trace goes in %APPDATA%\PointWave\Crash Reports, for the user to
// send (Help > Report a Problem).
namespace pointwave::crashlog
{
void install (const juce::String& appVersion);   // first thing at startup
void noteAction (const juce::String& action);    // remembered for the report (message thread)

juce::File folder();
juce::File latestReport();                       // the newest report, or a nonexistent file
juce::String systemSummary();                    // version, Windows, CPU, memory
juce::String recentActions();

// Problems that aren't crashes (a file that won't open...), appended to "Problems.log" in folder(),
// with the version and time, so Josh can send it. Message thread.
void logProblem (const juce::String& text);
juce::File problemLog();
} // namespace pointwave::crashlog
