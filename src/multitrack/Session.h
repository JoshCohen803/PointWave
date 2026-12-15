#pragma once

#include "audio/AudioData.h"

namespace pointwave
{
// Multitrack session model. Lives on the message thread; the audio thread only
// ever sees an immutable MixSnapshot built from it.

struct Clip
{
    std::shared_ptr<const AudioData> data; // immutable: later edits to the file don't change the clip
    juce::String name;
    double start = 0.0;                    // seconds on the timeline

    // Where the audio came from, for saving sessions: samples [fileOffset, fileOffset + length) of
    // this file, as long as the file hasn't changed since (fileTime). Empty if it only exists in memory.
    juce::File file;
    juce::int64 fileOffset = 0;
    juce::Time fileTime;

    bool isBackedByFile() const { return file.existsAsFile() && file.getLastModificationTime() == fileTime; }

    double length() const noexcept { return data != nullptr ? data->getLengthSeconds() : 0.0; }
    double end() const noexcept    { return start + length(); }
};

struct Track
{
    juce::String name;
    std::vector<Clip> clips;
    float gainDb = 0.0f;   // minGainDb and below is silence
    float pan = 0.0f;      // -1 (left) .. +1 (right)
    bool mute = false, solo = false;

    static constexpr float minGainDb = -60.0f, maxGainDb = 12.0f;
};

struct Session
{
    std::vector<Track> tracks;
    double sampleRate = 0.0; // set by the first clip added; the mix runs at this rate

    double lengthSeconds() const noexcept;
    bool hasClips() const noexcept;
    juce::int64 lengthInSamples() const noexcept { return (juce::int64) std::ceil (lengthSeconds() * sampleRate); }
    juce::String newTrackName() const;
};

// What the audio thread plays: every audible clip with its gains worked out.
struct MixSnapshot
{
    struct Source
    {
        std::shared_ptr<const AudioData> data;
        double start = 0.0;   // in session samples
        double length = 0.0;  // in session samples
        double ratio = 1.0;   // source samples per session sample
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
