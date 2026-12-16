#pragma once

#include <juce_core/juce_core.h>

namespace pointwave
{
// How much one wheel movement changes the zoom (scale applied to samples- or seconds-per-pixel).
// A mouse wheel notch is about 0.14 in JUCE's units and zooms by 25%; touchpads send smaller
// steps and zoom smoothly.
inline double zoomFactorForWheel (float deltaY)
{
    const auto notches = juce::jlimit (-4.0, 4.0, (double) deltaY / 0.14);
    return std::pow (1.25, -notches);
}
} // namespace pointwave
