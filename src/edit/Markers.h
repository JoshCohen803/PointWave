#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>

namespace pointwave
{
// A named point in a file (or a session, where 'position' is in session samples).
// Saved in WAV files as cue points with labels, which ocenaudio, Audition and Reaper read.
struct Marker
{
    juce::int64 position = 0;
    juce::String name;

    bool operator== (const Marker&) const = default;
};

struct MarkerList
{
    std::vector<Marker> items; // sorted by position

    bool isEmpty() const noexcept { return items.empty(); }
    int size() const noexcept     { return (int) items.size(); }
    bool operator== (const MarkerList&) const = default;

    // Inserts a marker, keeping the order; returns its index.
    int add (juce::int64 position, const juce::String& name)
    {
        auto it = std::upper_bound (items.begin(), items.end(), position,
                                    [] (juce::int64 p, const Marker& m) { return p < m.position; });
        it = items.insert (it, { position, name });
        return (int) (it - items.begin());
    }

    // Moves marker 'index' and keeps the order; returns its new index.
    int move (int index, juce::int64 position)
    {
        if (! juce::isPositiveAndBelow (index, size()))
            return -1;
        auto m = items[(size_t) index];
        items.erase (items.begin() + index);
        return add (position, m.name);
    }

    void remove (int index)
    {
        if (juce::isPositiveAndBelow (index, size()))
            items.erase (items.begin() + index);
    }

    // "Marker 1", "Marker 2"...: one more than the highest number used so far.
    juce::String nextName() const
    {
        int highest = 0;
        for (auto& m : items)
            if (m.name.startsWith ("Marker ") && m.name.substring (7).containsOnly ("0123456789"))
                highest = std::max (highest, m.name.substring (7).getIntValue());
        return "Marker " + juce::String (highest + 1);
    }

    // The first marker after / the last marker before 'position' (-1 if none).
    int nextAfter (juce::int64 position) const
    {
        for (int i = 0; i < size(); ++i)
            if (items[(size_t) i].position > position)
                return i;
        return -1;
    }

    int lastBefore (juce::int64 position) const
    {
        for (int i = size(); --i >= 0;)
            if (items[(size_t) i].position < position)
                return i;
        return -1;
    }

    // Keeps markers on the audio after samples [start, start + removed) were replaced by
    // 'inserted' new samples: markers inside a removed range go, later ones move. A marker
    // exactly where audio is pasted stays put, at the start of the pasted audio.
    void replaceRange (juce::int64 start, juce::int64 removed, juce::int64 inserted)
    {
        if (items.empty() || removed == inserted)
            return;
        const auto end = start + removed;
        if (removed > 0)
            std::erase_if (items, [&] (const Marker& m) { return m.position > start && m.position < end; });
        for (auto& m : items)
            if (removed > 0 ? m.position >= end : m.position > start)
                m.position += inserted - removed;
    }

    // Drops markers past the end (after a trim or a shorter file).
    void clampTo (juce::int64 length)
    {
        std::erase_if (items, [&] (const Marker& m) { return m.position > length; });
    }

    // WAV cue points and labels, in the metadata form JUCE's WAV reader and writer use.
    void writeTo (std::unordered_map<juce::String, juce::String>& metadata) const
    {
        metadata["NumCuePoints"] = juce::String (size());
        metadata["NumCueLabels"] = juce::String (size());
        for (int i = 0; i < size(); ++i)
        {
            const auto id = juce::String (i + 1);
            metadata["Cue" + juce::String (i) + "Identifier"] = id;
            metadata["Cue" + juce::String (i) + "Offset"] = juce::String (items[(size_t) i].position);
            metadata["Cue" + juce::String (i) + "Order"] = juce::String (items[(size_t) i].position); // dwPosition: older readers use it
            metadata["CueLabel" + juce::String (i) + "Identifier"] = id;
            metadata["CueLabel" + juce::String (i) + "Text"] = items[(size_t) i].name;
        }
    }

    static MarkerList readFrom (const juce::StringPairArray& metadata, juce::int64 length)
    {
        MarkerList list;
        std::map<int, juce::String> labels;
        const int numLabels = metadata.getValue ("NumCueLabels", "0").getIntValue();
        for (int i = 0; i < numLabels; ++i)
            labels[metadata.getValue ("CueLabel" + juce::String (i) + "Identifier", "-1").getIntValue()]
                = metadata.getValue ("CueLabel" + juce::String (i) + "Text", {});

        const int numCues = metadata.getValue ("NumCuePoints", "0").getIntValue();
        for (int i = 0; i < numCues; ++i)
        {
            const auto prefix = "Cue" + juce::String (i);
            const int id = metadata.getValue (prefix + "Identifier", "-1").getIntValue();
            // Offset is the sample position in the data chunk (as ocenaudio, Audition and Reaper write it).
            const auto position = (juce::int64) (juce::uint32) metadata.getValue (prefix + "Offset", "0").getLargeIntValue();
            if (position > length)
                continue;
            auto name = labels.count (id) > 0 ? labels[id] : juce::String();
            list.add (position, name.isNotEmpty() ? name : list.nextName());
        }
        return list;
    }
};
} // namespace pointwave
