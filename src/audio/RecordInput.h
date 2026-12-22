#pragma once

#include <juce_core/juce_core.h>

namespace pointwave
{
// Which input a recording takes: one channel (mono) or a pair (stereo). Stored as text:
// "1" (input 1), "2", "1+2" (inputs 1 and 2, stereo).
struct RecordInput
{
    int first = 0;   // 0 = input 1
    int count = 1;   // 1 or 2

    juce::String toString() const { return count == 2 ? juce::String (first + 1) + "+" + juce::String (first + 2) : juce::String (first + 1); }

    juce::String describe() const
    {
        return count == 2 ? "Inputs " + juce::String (first + 1) + " + " + juce::String (first + 2) + " (stereo)"
                          : "Input " + juce::String (first + 1) + " (mono)";
    }

    static RecordInput fromString (const juce::String& text)
    {
        RecordInput in;
        const auto t = text.trim();
        if (t.isEmpty())
            return in;
        in.first = juce::jlimit (0, 63, t.upToFirstOccurrenceOf ("+", false, false).getIntValue() - 1);
        in.count = t.contains ("+") ? 2 : 1;
        return in;
    }

    // The choices offered in menus: input 1, input 2, inputs 1+2, input 3, ... for this many channels.
    static std::vector<RecordInput> choices (int numChannels)
    {
        std::vector<RecordInput> list;
        for (int pair = 0; pair < juce::jmax (2, numChannels); pair += 2)
        {
            list.push_back ({ pair, 1 });
            list.push_back ({ pair + 1, 1 });
            list.push_back ({ pair, 2 });
        }
        return list;
    }

    bool operator== (const RecordInput& o) const { return first == o.first && count == o.count; }
};
} // namespace pointwave
