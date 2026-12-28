#pragma once

#include "audio/AudioData.h"
#include "audio/ScotChunk.h"
#include "multitrack/Session.h"
#include "audio/RenderSource.h"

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

// Rough seconds per hour of audio for each step (one-hour file on a 2026 desktop, PointWaveTests bench):
// levelling to a loudness about 11, writing WAV about 1, FLAC about 5, MP3 (LAME) about 52 on one core,
// shared across the cores. Used to share out the progress bar and for the first time estimate.
inline float renderCores() { return (float) juce::jlimit (1, 16, juce::SystemStats::getNumCpus()); }
inline float renderWriteCost (const RenderSettings& s)
{
    return s.format == RenderSettings::Format::mp3 ? 1.0f + 52.0f / renderCores() : s.format == RenderSettings::Format::flac ? 5.0f : 1.0f;
}
constexpr float renderLevelCost = 11.0f;
// The first guess at a render's time, before it can be measured.
inline double renderEstimateSeconds (const RenderSettings& s, double hours, bool mix)
{
    const bool held = s.loudness < 0.0f || s.format == RenderSettings::Format::woAutomation;
    return hours * (renderWriteCost (s) + (held ? 1.0f + (s.loudness < 0.0f ? renderLevelCost : 0.0f) : 0.0f) + (mix ? 1.0f : 0.0f));
}

// Progress through a render made of steps (mix, level, encode...), for the time-left estimate.
// Each step reports 0..1 in `step`; the step covers [base, base + span] of the whole.
struct RenderProgress
{
    std::atomic<float> step { 0.0f }, base { 0.0f }, span { 1.0f };

    void begin (float newBase, float newSpan) noexcept
    {
        step.store (0.0f);
        base.store (newBase);
        span.store (newSpan);
    }
    float overall() const noexcept { return juce::jlimit (0.0f, 1.0f, base.load() + span.load() * juce::jlimit (0.0f, 1.0f, step.load())); }
    std::atomic<int> part { 0 }, parts { 0 };   // when split at markers: the file being written (1-based) of how many
};

// Mixes a session snapshot to stereo at its own rate (background thread; may throw bad_alloc).
std::shared_ptr<AudioData> renderSnapshot (const MixSnapshot&, std::atomic<float>& progress,
                                           const std::function<bool()>& shouldCancel);
std::shared_ptr<AudioData> renderSnapshot (const MixSnapshot&, RenderProgress& progress,
                                           const std::function<bool()>& shouldCancel);

// Converts the rate if needed and writes the file. Background thread. Returns an error, or empty.
juce::String renderToFile (const AudioData& audio, const RenderSettings&, const juce::File& target,
                           std::atomic<float>& progress, const std::function<bool()>& shouldCancel);
// The same, reporting through the step of the whole render it was given (progress.begin).
juce::String renderToFile (const AudioData& audio, const RenderSettings&, const juce::File& target,
                           RenderProgress& progress, const std::function<bool()>& shouldCancel);
// The same from a source read in pieces (see RenderSource): streamed into the file when there is
// no loudness target, rate change or WO tagging, so a long mix needs no memory of its own.
juce::String renderToFile (const RenderSource& source, const RenderSettings&, const juce::File& target,
                           RenderProgress& progress, const std::function<bool()>& shouldCancel);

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

// "Report.mp3" with "-001", "-002"... added (n = 0 gives the target itself). A name that already
// ends in "-NNN" is renumbered rather than numbered twice.
juce::File numberedRenderName (const juce::File& target, int n);

// Renders never overwrite (like Reaper): the target if it's free, else the first free
// "<name>-001", "<name>-002"... taken() says whether a name is in use (default: the file exists).
juce::File freeRenderName (const juce::File& target, const std::function<bool (const juce::File&)>& taken = {});
} // namespace pointwave
