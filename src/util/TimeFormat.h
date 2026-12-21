#pragma once

#include <juce_core/juce_core.h>

namespace pointwave
{
// "hh:mm:ss.mmm" (LCD style, always full width).
inline juce::String formatTimeLcd (double seconds)
{
    const auto totalMs = (juce::int64) std::llround (juce::jmax (0.0, seconds) * 1000.0);
    const auto ms = (int) (totalMs % 1000);
    const auto s  = (int) ((totalMs / 1000) % 60);
    const auto m  = (int) ((totalMs / 60000) % 60);
    const auto h  = (int) (totalMs / 3600000);
    return juce::String::formatted ("%02d:%02d:%02d.%03d", h, m, s, ms);
}

// Compact "m:ss.d" style used in lists, rulers and the status bar.
inline juce::String formatTimeShort (double seconds, int decimals = 1)
{
    seconds = juce::jmax (0.0, seconds);
    const double scale = std::pow (10.0, decimals);
    const double rounded = std::round (seconds * scale) / scale;
    const auto whole = (juce::int64) rounded;
    const auto h = whole / 3600;
    const auto m = (whole / 60) % 60;
    const double s = rounded - (double) (whole - whole % 60);

    const auto secText = decimals > 0
        ? juce::String (s, decimals).paddedLeft ('0', decimals + 3)
        : juce::String ((int) s).paddedLeft ('0', 2);

    if (h > 0)
        return juce::String (h) + ":" + juce::String (m).paddedLeft ('0', 2) + ":" + secText;
    return juce::String (m) + ":" + secText;
}
} // namespace pointwave

namespace pointwave
{
// Reads a typed time: "83.5", "1:23.5" or "0:01:23.500" (a comma works as the decimal point).
// Returns a negative number if it isn't a time.
inline double parseTime (juce::String text)
{
    text = text.trim().replaceCharacter (',', '.');
    if (text.isEmpty())
        return -1.0;
    const auto parts = juce::StringArray::fromTokens (text, ":", "");
    if (parts.size() > 3)
        return -1.0;
    double total = 0.0;
    for (int i = 0; i < parts.size(); ++i)
    {
        const auto p = parts[i].trim();
        if (p.isEmpty() || ! p.containsOnly ("0123456789.") || p.indexOfChar ('.') != p.lastIndexOfChar ('.')
            || (i < parts.size() - 1 && p.containsChar ('.')))
            return -1.0;
        total = total * 60.0 + p.getDoubleValue();
    }
    return total;
}
} // namespace pointwave
