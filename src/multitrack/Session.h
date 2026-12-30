#pragma once

#include "audio/AudioData.h"
#include "edit/Envelope.h"
#include "audio/RecordInput.h"
#include <atomic>
#include <cstdint>

namespace pointwave
{
// Multitrack session model. Lives on the message thread; the audio thread only
// ever sees an immutable MixSnapshot built from it.

// Fade curves. For a fade-in the gain rises from 0 to 1; a fade-out is its mirror image.
enum class FadeShape
{
    linear,
    fast,        // rises quickly, then levels off
    slow,        // starts gently, then rises
    sCurve,
    equalPower   // constant power: the usual choice for crossfades
};

juce::StringArray fadeShapeNames();
float fadeGain (FadeShape, float x) noexcept; // x in 0..1

struct Clip
{
    std::shared_ptr<const AudioData> data; // immutable: later edits to the file don't change the clip
    juce::String name;
    double start = 0.0;                    // seconds on the timeline

    // Trimming: the clip plays samples [sourceStart, sourceStart + sourceLength) of 'data'.
    // sourceLength < 0 means "to the end of the data".
    juce::int64 sourceStart = 0;
    juce::int64 sourceLength = -1;

    double fadeIn = 0.0, fadeOut = 0.0;    // seconds
    FadeShape fadeInShape = FadeShape::linear, fadeOutShape = FadeShape::linear;
    bool fadeInAuto = false, fadeOutAuto = false; // made by an overlap (auto crossfade), not by hand

    float gainDb = 0.0f;                   // clip volume, on top of the track's
    Envelope envelope;                     // volume points, at positions in 'data' (so trims and splits keep them on the audio)
    bool mute = false, locked = false;

    // Where the audio came from, for saving sessions: 'data' is samples [fileOffset, fileOffset + data length)
    // of this file, as long as the file hasn't changed since (fileTime). Empty if it only exists in memory.
    juce::File file;
    juce::int64 fileOffset = 0;
    juce::Time fileTime;

    // Identifies the clip while it is selected or dragged (clip indexes change as clips move and
    // are sorted). Not saved. A copy keeps it (undo snapshots rely on that), so a copy that becomes
    // a new clip in the session (paste, duplicate, split) gets a new one with renewId().
    std::uint64_t id = newId();
    static std::uint64_t newId() noexcept
    {
        static std::atomic<std::uint64_t> next { 1 };
        return next++;
    }
    void renewId() noexcept { id = newId(); }

    static constexpr float minGainDb = -60.0f, maxGainDb = 24.0f;
    static constexpr double minLength = 0.01; // seconds: trimming stops here

    bool isBackedByFile() const { return file.existsAsFile() && file.getLastModificationTime() == fileTime; }

    double rate() const noexcept { return data != nullptr ? data->sampleRate : 44100.0; }
    juce::int64 playSamples() const noexcept
    {
        if (data == nullptr)
            return 0;
        const auto available = juce::jmax<juce::int64> (0, data->numSamples - sourceStart);
        return sourceLength < 0 ? available : juce::jmin (sourceLength, available);
    }
    double length() const noexcept        { return data != nullptr ? (double) playSamples() / data->sampleRate : 0.0; }
    double end() const noexcept           { return start + length(); }
    double sourceOffset() const noexcept  { return (double) sourceStart / rate(); } // seconds trimmed off the front
    double sourceSeconds() const noexcept { return data != nullptr ? data->getLengthSeconds() : 0.0; }
    float gain() const noexcept { return gainDb <= minGainDb ? 0.0f : juce::Decibels::decibelsToGain (gainDb); }
};

struct Track
{
    juce::String name;
    std::vector<Clip> clips;
    float gainDb = 0.0f;   // minGainDb and below is silence
    float pan = 0.0f;      // -1 (left) .. +1 (right)
    bool mute = false, solo = false;
    bool armed = false;    // records when Record is pressed in multitrack
    RecordInput input;     // which input it records

    static constexpr float minGainDb = -60.0f, maxGainDb = 12.0f;
};

struct Session
{
    std::vector<Track> tracks;
    double sampleRate = 0.0; // set by the first clip added; the mix runs at this rate
    MarkerList markers;      // positions in session samples (at sampleRate)

    double lengthSeconds() const noexcept;
    bool hasClips() const noexcept;
    juce::int64 lengthInSamples() const noexcept { return (juce::int64) std::ceil (lengthSeconds() * sampleRate); }
    juce::String newTrackName() const;
};

// Editing helpers (message thread).
void sortClips (Track&);
// Overlapping clips on a track fade into each other: the later clip fades in and the earlier one
// fades out over the overlap. Fades made this way go again when the overlap does; fades set by
// hand are left alone.
void updateAutoCrossfades (Track&);
// Splits the clip at 'seconds' (timeline). Returns the index of the right-hand part, or -1 if
// that time isn't inside the clip.
int splitClip (Track&, int clipIndex, double seconds);
// Empties [from, to) on the track: clips inside go, clips across an edge are trimmed or split.
// Recording uses it so a take replaces what was under it (a punch-in).
void clearRange (Track&, double from, double to);
// Moves the clip's start or end to 'seconds' (timeline), within the audio it has.
void trimClipStart (Clip&, double seconds);
void trimClipEnd (Clip&, double seconds);
// Highest sample level in the part of the audio the clip plays (before its volume).
float clipPeak (const Clip&);
// Index of the clip in the track with the same audio, position and trim, or -1.
int findClip (const Track&, const Clip&);

// What the audio thread plays: every audible clip with its gains worked out.
struct MixSnapshot
{
    struct Source
    {
        std::shared_ptr<const AudioData> data;
        double start = 0.0;   // in session samples
        double length = 0.0;  // in session samples
        double ratio = 1.0;   // source samples per session sample
        double offset = 0.0;  // first source sample played
        double fadeIn = 0.0, fadeOut = 0.0; // in session samples
        FadeShape fadeInShape = FadeShape::linear, fadeOutShape = FadeShape::linear;
        std::shared_ptr<const Envelope> envelope; // clip volume points (null: none), in source samples
        float gainL = 1.0f, gainR = 1.0f;
    };

    std::vector<Source> sources;
    double sampleRate = 44100.0;
    juce::int64 numSamples = 0;
};

std::shared_ptr<const MixSnapshot> makeMixSnapshot (const Session&);

// Adds n stereo samples of the mix, starting at session sample 'position' and stepping by
// 'advance' session samples per output sample, into left/right. Real-time safe.
void renderMix (const MixSnapshot&, double position, double advance, float* left, float* right, int n) noexcept;

// Offline mixdown of the whole session at its own rate (stereo). Message thread.
std::shared_ptr<AudioData> renderMixdown (const Session&);
} // namespace pointwave
