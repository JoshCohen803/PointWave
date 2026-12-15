#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours and fonts in one place. The UI colours switch between a light and a dark palette
// (setDark); the waveform, LCD and meter colours are the same in both, like ocenaudio.
// Components read these at paint time, so after a switch a repaint is all they need.
namespace pointwave::theme
{
inline juce::Colour windowBg, panelBg, controlBg, menuBg, border, text, textDim, icon, iconDisabled,
                    hover, pressed, toggledBg, toggledEdge, rowSelected, error, scrollThumb,
                    infoBarFill, infoBarEdge, infoGlyph, accent;

inline bool darkMode = false;

inline bool isDark() { return darkMode; }

inline void setDark (bool dark)
{
    darkMode = dark;
    using C = juce::Colour;

    if (dark)
    {
        windowBg     = C (0xff202020);
        panelBg      = C (0xff272727);
        controlBg    = C (0xff2d2d2d);
        menuBg       = C (0xff2b2b2b);
        border       = C (0xff3c3c3c);
        text         = C (0xffe6e6e6);
        textDim      = C (0xff9b9b9b);
        icon         = C (0xffd8d8d8);
        iconDisabled = C (0xff5e5e5e);
        hover        = C (0xff383838);
        pressed      = C (0xff464646);
        toggledBg    = C (0xff1d3f5e);
        toggledEdge  = C (0xff2f6ea6);
        rowSelected  = C (0xff1d3f5e);
        error        = C (0xffff7466);
        scrollThumb  = C (0xff5a5a5a);
        infoBarFill  = C (0xff3b3420);
        infoBarEdge  = C (0xff5c4d25);
        infoGlyph    = C (0xffe3a33a);
        accent       = C (0xff4ca3e6);
    }
    else
    {
        windowBg     = C (0xfff0f0f0);
        panelBg      = C (0xfffbfbfb);
        controlBg    = C (0xffffffff);
        menuBg       = C (0xffffffff);
        border       = C (0xffcfcfcf);
        text         = C (0xff1f1f1f);
        textDim      = C (0xff6b6b6b);
        icon         = C (0xff3a3a3a);
        iconDisabled = C (0xffb0b0b0);
        hover        = C (0xffe3e3e3);
        pressed      = C (0xffcfcfcf);
        toggledBg    = C (0xffcce4f7);
        toggledEdge  = C (0xff99c9ef);
        rowSelected  = C (0xffcce4f7);
        error        = C (0xffc42b1c);
        scrollThumb  = C (0xffc2c2c2);
        infoBarFill  = C (0xfffff4ce);
        infoBarEdge  = C (0xffe6d7a3);
        infoGlyph    = C (0xff9d5d00);
        accent       = C (0xff0078d4);
    }
}

// Light palette until setDark is called.
inline const bool paletteInitialised = (setDark (false), true);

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
