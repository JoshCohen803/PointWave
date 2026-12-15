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
