#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <deque>
#include "edit/Envelope.h"
#include "edit/Markers.h"

namespace pointwave
{
// One edit, stored as "the samples at 'start' that were replaced, and what replaced them".
// Only the affected range is kept, so undo on a long show edit stays affordable.
struct EditStep
{
    juce::String name;
    juce::int64 start = 0;
    juce::AudioBuffer<float> removed, inserted;

    // The volume envelope before and after (audio edits move it along with the samples).
    Envelope envelopeBefore, envelopeAfter;
    bool envelopeOnly = false; // only the envelope changed: no samples to swap

    // Markers before and after (audio edits move them with the samples).
    MarkerList markersBefore, markersAfter;

    juce::int64 cursorBefore = 0, selStartBefore = 0, selEndBefore = 0;
    juce::int64 cursorAfter = 0, selStartAfter = 0, selEndAfter = 0;

    int id = 0; // identifies the document state this step leads to

    size_t bytes() const
    {
        return sizeof (float) * ((size_t) removed.getNumChannels() * (size_t) removed.getNumSamples()
                                 + (size_t) inserted.getNumChannels() * (size_t) inserted.getNumSamples());
    }
};

// Undo/redo stacks for one document. The state id after the last applied step
// lets the document tell whether it differs from what was last saved.
class UndoHistory
{
public:
    static constexpr size_t maxBytes = (size_t) 1536 * 1024 * 1024; // 1.5 GB of undo audio
    static constexpr size_t maxSteps = 200;

    void push (EditStep step)
    {
        step.id = ++lastId;
        redoStack.clear();
        undoStack.push_back (std::move (step));

        // Drop the oldest steps when over budget, always keeping the newest.
        while (undoStack.size() > 1 && (undoStack.size() > maxSteps || totalBytes() > maxBytes))
        {
            baseId = undoStack.front().id; // undoing everything now stops at this state
            undoStack.pop_front();
        }
    }

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    juce::String undoName() const { return canUndo() ? undoStack.back().name : juce::String(); }
    juce::String redoName() const { return canRedo() ? redoStack.back().name : juce::String(); }

    const EditStep& nextUndo() const { return undoStack.back(); }
    const EditStep& nextRedo() const { return redoStack.back(); }

    // Moves the newest step to the redo stack and returns it (to be reverted).
    const EditStep& undo()
    {
        redoStack.push_back (std::move (undoStack.back()));
        undoStack.pop_back();
        return redoStack.back();
    }

    // Moves the newest undone step back and returns it (to be re-applied).
    const EditStep& redo()
    {
        undoStack.push_back (std::move (redoStack.back()));
        redoStack.pop_back();
        return undoStack.back();
    }

    int currentId() const noexcept { return undoStack.empty() ? baseId : undoStack.back().id; }
    void markSaved (int stateId) noexcept { savedId = stateId; }
    bool isModified() const noexcept { return currentId() != savedId; }

    void clear() { undoStack.clear(); redoStack.clear(); baseId = ++lastId; savedId = baseId; }

private:
    size_t totalBytes() const
    {
        size_t total = 0;
        for (const auto& s : undoStack)
            total += s.bytes();
        for (const auto& s : redoStack)
            total += s.bytes();
        return total;
    }

    std::deque<EditStep> undoStack, redoStack;
    int lastId = 0, baseId = 0, savedId = 0;
};
} // namespace pointwave
