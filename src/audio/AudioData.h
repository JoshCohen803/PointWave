#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include "edit/Markers.h"

namespace pointwave
{
struct MinMax
{
    float lo = 0.0f, hi = 0.0f;
};

// Decoded audio, fully in memory. Immutable once loading has finished, so the
// audio thread and the UI can read it at the same time without locks.
struct AudioData
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 44100.0;
    juce::int64 numSamples = 0;
    int numChannels = 0;

    // Waveform overview cache: min/max per block, at increasing block sizes.
    struct PeakLevel
    {
        int blockSize = 0;
        std::vector<std::vector<MinMax>> channels;
    };
    std::vector<PeakLevel> peaks;

    double getLengthSeconds() const noexcept { return (double) numSamples / sampleRate; }

    // Min/max of one channel over samples [start, end).
    MinMax getMinMax (int channel, juce::int64 start, juce::int64 end) const noexcept;

    void buildPeaks();
};

struct LoadResult
{
    std::shared_ptr<AudioData> data;
    juce::String formatName;
    int bitsPerSample = 0;
    bool isCompressed = false;
    juce::String error;
    MarkerList markers; // WAV cue points
    juce::String details; // when it failed: what the file looks like and what was tried (for the log)
};

// Files PointWave opens beyond JUCE's own formats (through its fallbacks and Windows' decoders).
inline const char* extraAudioExtensions() { return "m4a;aac;wma;mp2;mpa;bwf"; }
inline juce::String extraAudioWildcard() { return "*.m4a;*.aac;*.wma;*.mp2;*.mpa;*.bwf"; }

// Reads all of a reader into memory (with its markers). Background thread.
LoadResult readWholeFile (juce::AudioFormatReader& reader, std::atomic<float>& progress,
                          const std::function<bool()>& shouldCancel);

// Decodes a whole file into memory, trying every way PointWave knows (see AudioData.cpp).
// Runs on a background thread.
LoadResult loadAudioFile (const juce::File& file,
                          std::atomic<float>& progress,
                          const std::function<bool()>& shouldCancel);
} // namespace pointwave
