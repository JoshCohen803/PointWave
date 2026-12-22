#pragma once

#include "audio/AudioData.h"
#include "audio/ScotChunk.h"
#include "multitrack/Session.h"

namespace pointwave
{
// How to write a rendered file.
struct RenderSettings
{
    enum class Format { wav, flac, mp3, woAutomation };   // woAutomation: 16-bit 44.1 kHz stereo WAV + scot chunk

    Format format = Format::wav;
    int bitsPerSample = 24;   // WAV: 16, 24 or 32 (float); FLAC: 16 or 24
    int mp3Kbps = 192;
    double sampleRate = 0.0;  // 0 = keep the source's rate (MP3 falls back to 44.1 kHz if it can't carry it)
    float loudness = 0.0f;    // LUFS target (e.g. -16), true peaks kept under -1 dBTP; 0 = leave the level alone
    bool splitAtMarkers = false; // one file per section between markers
    ScotInfo scot;            // WO Automation tags (not saved with the settings)

    juce::String extension() const
    {
        return format == Format::mp3 ? ".mp3" : format == Format::flac ? ".flac" : ".wav";
    }

    juce::String describe() const;   // e.g. "MP3, 192 kbps, 44.1 kHz"

    juce::String toString() const;   // for settings
    static RenderSettings fromString (const juce::String&);
};

// Mixes a session snapshot to stereo at its own rate (background thread; may throw bad_alloc).
std::shared_ptr<AudioData> renderSnapshot (const MixSnapshot&, std::atomic<float>& progress,
                                           const std::function<bool()>& shouldCancel);

// Converts the rate if needed and writes the file. Background thread. Returns an error, or empty.
juce::String renderToFile (const AudioData& audio, const RenderSettings&, const juce::File& target,
                           std::atomic<float>& progress, const std::function<bool()>& shouldCancel);

// One file of a render split at markers: samples [start, end) of the source.
struct RenderPart
{
    juce::int64 start = 0, end = 0;
    juce::File file;
    juce::String title; // "Show 02 - Intro"
};

// The parts of a render split at markers: the audio before the first marker (if it isn't at the
// start), then from each marker to the next. Files are "<name> 01", "<name> 02 - <marker name>"...
// in the target's folder, with its extension.
std::vector<RenderPart> splitRender (const MarkerList& markers, juce::int64 length, const juce::File& target);
} // namespace pointwave
