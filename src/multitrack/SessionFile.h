#pragma once

#include "multitrack/Session.h"

namespace pointwave
{
// Multitrack sessions on disk (.pwsession): an XML file that refers to the audio files the
// clips came from. Clips whose audio exists only in PointWave (an unsaved edit, a mixdown,
// a file that has changed since) are written as WAV files into a "<session> Audio" folder
// next to the session file.
inline const char* sessionExtension = ".pwsession";

// Writes the session. Message thread (may write audio, so it can take a moment).
// Returns an error message, or empty on success. Clips written out are re-pointed at
// their new files in 'session'.
juce::String saveSessionFile (Session& session, const juce::File& target);

struct LoadedSession
{
    Session session;
    juce::StringArray missing;   // files that couldn't be found or read
    juce::String error;          // the session file itself couldn't be read
};

// Reads a session and decodes the audio it refers to. Background thread.
LoadedSession loadSessionFile (const juce::File& file, const std::function<bool()>& shouldCancel);
} // namespace pointwave
