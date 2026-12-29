#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace pointwave
{
enum class Icon
{
    open, save, undo, redo, play, pause, stop, rewind, fastForward, toStart, toEnd, loop,
    zoomIn, zoomOut, zoomFit, settings, spectrogram, waveform, multitrack, close, plus, envelope, render, record,
    check, volume
};

// Draws a line icon (rounded strokes, PointWave style) centred in 'area'.
void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour);
} // namespace pointwave
