#pragma once

#include <juce_core/juce_core.h>
#include <array>

namespace pointwave
{
// Semantic version "X.Y.Z" (a leading "v" is ignored).
struct Version
{
    std::array<int, 3> parts { 0, 0, 0 };
    bool valid = false;

    static Version parse (juce::String text)
    {
        Version v;
        text = text.trim();
        if (text.startsWithIgnoreCase ("v"))
            text = text.substring (1);

        auto tokens = juce::StringArray::fromTokens (text.upToFirstOccurrenceOf ("-", false, false), ".", {});
        if (tokens.size() < 1 || tokens.size() > 3)
            return v;

        for (int i = 0; i < tokens.size(); ++i)
        {
            if (! tokens[i].containsOnly ("0123456789") || tokens[i].isEmpty())
                return v;
            v.parts[(size_t) i] = tokens[i].getIntValue();
        }
        v.valid = true;
        return v;
    }

    bool operator> (const Version& other) const { return parts > other.parts; }
    bool operator== (const Version& other) const { return parts == other.parts; }

    juce::String toString() const
    {
        return juce::String (parts[0]) + "." + juce::String (parts[1]) + "." + juce::String (parts[2]);
    }
};
} // namespace pointwave
