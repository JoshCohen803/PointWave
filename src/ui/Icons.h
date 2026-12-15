#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace pointwave
{
enum class Icon
{
    open, play, stop, rewind, fastForward, toStart, toEnd, loop,
    zoomIn, zoomOut, zoomFit, settings, spectrogram, close
};

// Draws a flat toolbar icon centred in 'area'.
void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour);
} // namespace pointwave
