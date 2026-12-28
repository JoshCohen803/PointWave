#include "app/CrashLog.h"
#include <array>
#include <atomic>
#include <algorithm>
#include <cstring>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

namespace pointwave::crashlog
{
namespace
{
// A fixed ring of recent actions, so the crash handler reads memory that is already there.
constexpr int maxActions = 30;
constexpr size_t actionLength = 120;
std::array<std::array<char, actionLength>, maxActions> actions {};
std::atomic<int> nextAction { 0 };
juce::String summary;

void onCrash (void* info)
{
    juce::String text;
    text << "PointWave crash report\n"
         << "Time: " << juce::Time::getCurrentTime().toString (true, true, true, true) << "\n"
         << summary << "\n";

   #if JUCE_WINDOWS
    if (auto* pointers = static_cast<EXCEPTION_POINTERS*> (info); pointers != nullptr && pointers->ExceptionRecord != nullptr)
        text << "Exception: 0x" << juce::String::toHexString ((juce::int64) pointers->ExceptionRecord->ExceptionCode)
             << " at 0x" << juce::String::toHexString ((juce::pointer_sized_int) pointers->ExceptionRecord->ExceptionAddress) << "\n";
   #else
    juce::ignoreUnused (info);
   #endif

    text << "\nRecent actions (oldest first):\n" << recentActions()
         << "\nStack:\n" << juce::SystemStats::getStackBacktrace();

    const auto dir = folder();
    dir.createDirectory();
    dir.getChildFile ("Crash " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".txt").replaceWithText (text);
}
} // namespace

juce::File folder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("PointWave").getChildFile ("Crash Reports");
}

void install (const juce::String& appVersion)
{
    summary.clear();
    summary << "PointWave " << appVersion << "\n"
            << "Windows: " << juce::SystemStats::getOperatingSystemName() << "\n"
            << "CPU: " << juce::SystemStats::getCpuModel() << " (" << juce::SystemStats::getNumCpus() << " cores)\n"
            << "Memory: " << juce::String (juce::SystemStats::getMemorySizeInMegabytes() / 1024.0, 1) << " GB\n";
    juce::SystemStats::setApplicationCrashHandler (onCrash);
}

void noteAction (const juce::String& action)
{
    const auto stamp = juce::Time::getCurrentTime().formatted ("%H:%M:%S ");
    const auto line = stamp + action; // kept alive while its bytes are copied
    const auto* utf8 = line.toRawUTF8();
    auto& slot = actions[(size_t) (nextAction.load() % maxActions)];
    const auto length = std::min (std::strlen (utf8), actionLength - 1);
    std::memcpy (slot.data(), utf8, length);
    slot[length] = 0;
    nextAction.store (nextAction.load() + 1);
}

juce::String recentActions()
{
    juce::String text;
    const int count = nextAction.load();
    for (int i = juce::jmax (0, count - maxActions); i < count; ++i)
        text << "  " << juce::String::fromUTF8 (actions[(size_t) (i % maxActions)].data()) << "\n";
    return text.isEmpty() ? juce::String ("  (none)\n") : text;
}

juce::String systemSummary() { return summary; }

juce::File latestReport()
{
    juce::File newest;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "Crash *.txt"))
        if (newest == juce::File() || f.getLastModificationTime() > newest.getLastModificationTime())
            newest = f;
    return newest;
}
} // namespace pointwave::crashlog

namespace pointwave::crashlog
{
juce::File problemLog()
{
    return folder().getChildFile ("Problems.log");
}

void logProblem (const juce::String& text)
{
    auto log = problemLog();
    log.getParentDirectory().createDirectory();
    if (log.getSize() > 1024 * 1024) // keep it small: start again past 1 MB
        log.deleteFile();
    log.appendText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S") + "  PointWave " + juce::String (POINTWAVE_VERSION)
                    + "\n" + text.trimEnd() + "\n\n");
}
} // namespace pointwave::crashlog
