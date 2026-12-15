#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours and fonts in one place. Light theme for now; dark theme comes later.
namespace pointwave::theme
{
inline const juce::Colour windowBg     { 0xfff0f0f0 };
inline const juce::Colour panelBg      { 0xfffbfbfb };
inline const juce::Colour border       { 0xffcfcfcf };
inline const juce::Colour text         { 0xff1f1f1f };
inline const juce::Colour textDim      { 0xff6b6b6b };
inline const juce::Colour icon         { 0xff3a3a3a };
inline const juce::Colour iconDisabled { 0xffb0b0b0 };
inline const juce::Colour hover        { 0xffe3e3e3 };
inline const juce::Colour pressed      { 0xffcfcfcf };
inline const juce::Colour toggledBg    { 0xffcce4f7 };
inline const juce::Colour toggledEdge  { 0xff99c9ef };
inline const juce::Colour rowSelected  { 0xffcce4f7 };
inline const juce::Colour error        { 0xffc42b1c };

// Waveform (ocenaudio style)
inline const juce::Colour waveBg       { 0xff0e5a5f };
inline const juce::Colour waveBgSel    { 0xff3f8e92 };
inline const juce::Colour wave         { 0xffe89a10 };
inline const juce::Colour waveSel      { 0xffffc85a };
inline const juce::Colour overviewBg   { 0xff0a4549 };
inline const juce::Colour playhead     { 0xffffffff };

// LCD
inline const juce::Colour lcdBg        { 0xff101c1e };
inline const juce::Colour lcdText      { 0xff8fe3ff };
inline const juce::Colour lcdLabel     { 0xff5f8c96 };

inline juce::Font uiFont (float size = 13.0f, bool bold = false)
{
    return juce::FontOptions ("Segoe UI", size, bold ? juce::Font::bold : juce::Font::plain);
}

inline juce::Font monoFont (float size, bool bold = false)
{
    return juce::FontOptions ("Consolas", size, bold ? juce::Font::bold : juce::Font::plain);
}
} // namespace pointwave::theme
