#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// PointWave's look: dark-first, soft rounded surfaces, one violet accent, and a
// cyan-teal waveform on deep "studio glass" cards. Every colour switches between the dark
// and light palette (setDark); components read them at paint time, so a repaint is all a
// theme switch needs.
namespace pointwave::theme
{
inline juce::Colour windowBg, panelBg, controlBg, menuBg, border, text, textDim, icon, iconDisabled,
                    hover, pressed, toggledBg, toggledEdge, rowSelected, error, scrollThumb,
                    infoBarFill, infoBarEdge, infoGlyph, accent, accentText,
                    // Waveform cards
                    waveBg, waveBgSel, wave, waveCore, waveSel, waveSelCore, overviewBg, playhead, cursor, grid, gridStrong,
                    // Time readout
                    lcdBg, lcdText, lcdLabel,
                    // Meter
                    meterLow, meterMid, meterHigh, meterTrack,
                    playingDot, envelope;

inline bool darkMode = true;
inline bool isDark() { return darkMode; }

// Corner radii
inline constexpr float radiusSmall = 5.0f, radius = 8.0f, radiusLarge = 12.0f;

inline void setDark (bool dark)
{
    darkMode = dark;
    using C = juce::Colour;

    if (dark)
    {
        windowBg     = C (0xff101217);   // app chrome
        panelBg      = C (0xff171a21);   // side panels, cards
        controlBg    = C (0xff20242d);   // buttons, fields
        menuBg       = C (0xff1c1f27);
        border       = C (0xff2a2f3a);
        text         = C (0xffe9ebf1);
        textDim      = C (0xff8b92a3);
        icon         = C (0xffd5d9e3);
        iconDisabled = C (0xff4c5262);
        hover        = C (0xff272c37);
        pressed      = C (0xff313745);
        accent       = C (0xff7c6cff);
        accentText   = C (0xffffffff);
        toggledBg    = C (0xff2c2754);
        toggledEdge  = C (0xff7c6cff);
        rowSelected  = C (0xff242036);
        error        = C (0xffff6b6b);
        scrollThumb  = C (0xff3a4050);
        infoBarFill  = C (0xff2a2418);
        infoBarEdge  = C (0xff4a3d1f);
        infoGlyph    = C (0xfff5b544);

        waveBg       = C (0xff0b0d12);
        waveBgSel    = C (0xff1d1a38);
        wave         = C (0xff1fb6c9);   // outer edge of the waveform
        waveCore     = C (0xff6ff0d6);   // centre of the waveform
        waveSel      = C (0xff9d8cff);
        waveSelCore  = C (0xffe2dcff);
        overviewBg   = C (0xff0f1218);
        playhead     = C (0xffffffff);
        cursor       = C (0xffb3a8ff);
        grid         = C (0x0fffffff);
        gridStrong   = C (0x24ffffff);

        lcdBg        = C (0xff0b0d12);
        lcdText      = C (0xffeef0f6);
        lcdLabel     = C (0xff6d7486);

        meterTrack   = C (0xff1d2129);
        playingDot   = C (0xff3ddc84);
        envelope     = C (0xffffc14d);
    }
    else
    {
        windowBg     = C (0xffeef0f4);
        panelBg      = C (0xfffbfbfd);
        controlBg    = C (0xffffffff);
        menuBg       = C (0xffffffff);
        border       = C (0xffdde0e8);
        text         = C (0xff1a1d24);
        textDim      = C (0xff697080);
        icon         = C (0xff323744);
        iconDisabled = C (0xffb6bac5);
        hover        = C (0xffe8eaf1);
        pressed      = C (0xffdcdfe8);
        accent       = C (0xff5f4cf0);
        accentText   = C (0xffffffff);
        toggledBg    = C (0xffe9e6ff);
        toggledEdge  = C (0xff5f4cf0);
        rowSelected  = C (0xffeceaff);
        error        = C (0xffd64545);
        scrollThumb  = C (0xffc5c9d3);
        infoBarFill  = C (0xfffff6dc);
        infoBarEdge  = C (0xffefdca4);
        infoGlyph    = C (0xffa86a00);

        waveBg       = C (0xffffffff);
        waveBgSel    = C (0xffece9ff);
        wave         = C (0xff0b8fb0);
        waveCore     = C (0xff12b8a6);
        waveSel      = C (0xff5f4cf0);
        waveSelCore  = C (0xff8f80ff);
        overviewBg   = C (0xfff5f6fa);
        playhead     = C (0xff1a1d24);
        cursor       = C (0xff5f4cf0);
        grid         = C (0x0d000000);
        gridStrong   = C (0x1f000000);

        lcdBg        = C (0xffffffff);
        lcdText      = C (0xff1a1d24);
        lcdLabel     = C (0xff8a90a0);

        meterTrack   = C (0xffe6e8ee);
        playingDot   = C (0xff1fae5c);
        envelope     = C (0xffd98200);
    }

    meterLow  = C (0xff2fd27a);
    meterMid  = C (0xfff2c94c);
    meterHigh = C (0xffff5a5a);
}

// Dark palette until setDark is called.
inline const bool paletteInitialised = (setDark (true), true);

// The waveform's vertical gradient for a lane centred on centreY: core colour in the
// middle, edge colour at the peaks.
inline juce::ColourGradient waveGradient (float centreY, float halfHeight, bool selected)
{
    const auto edge = selected ? waveSel : wave;
    const auto core = selected ? waveSelCore : waveCore;
    juce::ColourGradient grad (edge, 0.0f, centreY - halfHeight, edge, 0.0f, centreY + halfHeight, false);
    grad.addColour (0.5, core);
    return grad;
}

// A distinct colour per multitrack track, cycling.
inline juce::Colour trackColour (int index)
{
    static const juce::uint32 colours[] = { 0xff7c6cff, 0xff1fb6c9, 0xfff0a03c, 0xffef5d8f, 0xff3cc47c, 0xff5b9cf5 };
    return juce::Colour (colours[(size_t) juce::jmax (0, index) % std::size (colours)]);
}

inline juce::Font uiFont (float size = 14.0f, bool bold = false)
{
    return juce::FontOptions ("Segoe UI", size, bold ? juce::Font::bold : juce::Font::plain);
}

inline juce::Font semiboldFont (float size)
{
    return juce::FontOptions ("Segoe UI Semibold", size, juce::Font::plain);
}

inline juce::Font monoFont (float size, bool bold = false)
{
    return juce::FontOptions ("Consolas", size, bold ? juce::Font::bold : juce::Font::plain);
}
} // namespace pointwave::theme
