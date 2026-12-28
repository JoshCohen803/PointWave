#pragma once

#include "audio/AudioData.h"
#include "edit/Markers.h"
#include "audio/RenderSource.h"

namespace pointwave
{
struct SaveOptions
{
    int bitsPerSample = 16;   // 16, 24 or 32 (32 = float for WAV)
    bool dither = false;      // TPDF dither when reducing to 16-bit
    MarkerList markers;       // written as cue points (WAV only)
};

// Writes audio to a WAV or FLAC file (chosen by extension). Writes a temporary file
// next to the target first and then swaps it in, so a failed save never destroys the
// original. Runs on a background thread. Returns an error message, or empty on success.
juce::String saveAudioFile (const AudioData& data, const juce::File& target, const SaveOptions& options,
                            std::atomic<float>& progress, const std::function<bool()>& shouldCancel);
// The same from a source read in pieces (a render streamed to disk).
juce::String saveAudioFile (const RenderSource& source, const juce::File& target, const SaveOptions& options,
                            std::atomic<float>& progress, const std::function<bool()>& shouldCancel);

// Extensions PointWave can save to.
inline bool canSaveTo (const juce::File& f) { return f.hasFileExtension ("wav;flac"); }
} // namespace pointwave
