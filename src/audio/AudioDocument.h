#pragma once

#include "audio/AudioData.h"
#include "analysis/Loudness.h"
#include "edit/UndoHistory.h"
#include "edit/Markers.h"
#include <optional>

namespace pointwave
{
// One open file: its audio plus the per-file view and selection state.
// Lives on the message thread; only loadProgress is touched by the loader thread.
struct AudioDocument
{
    explicit AudioDocument (juce::File f) : file (std::move (f)) {}

    juce::File file;
    juce::String formatName;
    int bitsPerSample = 0;
    bool isCompressed = false;

    std::shared_ptr<const AudioData> data; // null while loading or if loading failed
    std::atomic<float> loadProgress { 0.0f };
    bool loading = true;
    juce::String error;

    std::optional<LoudnessStats> loudness; // whole-file loudness, once analysed

    Envelope envelope;               // volume envelope: heard live, written into the file on save
    MarkerList markers;              // named points (M); saved as WAV cue points
    juce::String recoveryId;         // name of its autosave copy in the Recovery folder
    int autosavedState = -1;         // history state of that copy (-1: none)
    bool autosaving = false;

    UndoHistory history;
    bool untitled = false;           // made in PointWave (a mixdown): never saved, so Save asks for a name
    bool processed = false;          // samples changed by processing (fades etc.): dither when saving to 16-bit
    bool saving = false;
    std::atomic<float> saveProgress { 0.0f };
    juce::String processing;         // name of the effect being applied in the background, if any
    std::atomic<float> processProgress { 0.0f };
    std::atomic<bool> cancelProcessing { false };

    // View state, kept per file so switching files restores it.
    bool fitToWindow = true;
    double viewStart = 0.0;       // first visible sample
    double samplesPerPixel = 1.0;

    juce::int64 cursor = 0;
    juce::int64 selStart = 0, selEnd = 0;

    bool isReady() const noexcept         { return data != nullptr; }
    bool isModified() const noexcept      { return untitled || history.isModified(); }
    bool hasSelection() const noexcept    { return selEnd > selStart; }
    void clearSelection() noexcept        { selStart = selEnd = 0; }
    juce::int64 getNumSamples() const     { return data ? data->numSamples : 0; }
    double getSampleRate() const          { return data ? data->sampleRate : 44100.0; }
};
} // namespace pointwave
