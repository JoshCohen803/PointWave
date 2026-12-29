#pragma once

#include "audio/AudioData.h"
#include "analysis/Loudness.h"
#include "edit/UndoHistory.h"
#include "edit/Markers.h"
#include <algorithm>
#include <optional>
#include <vector>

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
    void clearSelection() noexcept        { selStart = selEnd = 0; extraSel.clear(); }

    // More selected parts besides selStart..selEnd (Ctrl+drag, Edit > Select > Silences), like
    // ocenaudio. Delete and effects work on all of them; other edits use selStart..selEnd.
    struct Range
    {
        juce::int64 start = 0, end = 0;
        bool operator== (const Range&) const = default;
    };
    std::vector<Range> extraSel;
    bool hasMultipleSelections() const noexcept { return hasSelection() && ! extraSel.empty(); }

    // Every selected part, sorted, with overlapping parts merged.
    std::vector<Range> selections() const
    {
        std::vector<Range> all;
        if (! hasSelection())
            return all;
        all = extraSel;
        all.push_back ({ selStart, selEnd });
        std::sort (all.begin(), all.end(), [] (const Range& a, const Range& b) { return a.start < b.start; });
        std::vector<Range> merged;
        for (const auto& r : all)
        {
            if (r.end <= r.start)
                continue;
            if (! merged.empty() && r.start <= merged.back().end)
                merged.back().end = juce::jmax (merged.back().end, r.end);
            else
                merged.push_back (r);
        }
        return merged;
    }

    // Selects these parts (the first becomes selStart..selEnd); an empty list clears the selection.
    void setSelections (const std::vector<Range>& parts)
    {
        clearSelection();
        if (parts.empty())
            return;
        selStart = parts.front().start;
        selEnd = parts.front().end;
        extraSel.assign (parts.begin() + 1, parts.end());
    }
    // A volume change for the selection from the gain bar over the waveform (like ocenaudio's):
    // heard and drawn live, but not in the audio until it is applied (as Effects > Gain). It only
    // counts while the selection and the audio are what they were when it was set, so selecting
    // elsewhere or editing drops it by itself. Never saved or rendered.
    float selectionGainDb = 0.0f;
    std::vector<Range> selectionGainParts;
    std::shared_ptr<const AudioData> selectionGainData;

    void setSelectionGain (float db)
    {
        selectionGainDb = db;
        selectionGainParts = selections();
        selectionGainData = data;
    }
    void clearSelectionGain()
    {
        selectionGainDb = 0.0f;
        selectionGainParts.clear();
        selectionGainData = nullptr;
    }
    bool hasSelectionGain() const
    {
        return selectionGainDb != 0.0f && data != nullptr && selectionGainData == data && ! selectionGainParts.empty()
               && selectionGainParts == selections();
    }
    // The envelope as heard: the file's envelope, with the pending selection gain if there is one.
    Envelope heardEnvelope() const
    {
        if (! hasSelectionGain())
            return envelope;
        std::vector<std::pair<juce::int64, juce::int64>> ranges;
        for (const auto& r : selectionGainParts)
            ranges.emplace_back (r.start, r.end);
        return envelope.withGainOver (ranges, juce::Decibels::decibelsToGain (selectionGainDb, -100.0f));
    }

    juce::int64 getNumSamples() const     { return data ? data->numSamples : 0; }
    double getSampleRate() const          { return data ? data->sampleRate : 44100.0; }
};
} // namespace pointwave
