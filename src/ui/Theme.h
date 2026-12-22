#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// PointWave's look: neutral studio grays (dark) or light grays, The Point's logo blue as
// the accent and its red for the cursor, and a blue waveform on deep navy cards. Every colour
// switches between the dark and light palette (setDark); components read them at paint time,
// so a repaint is all a theme switch needs. Text is never smaller than minFontSize.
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
                    playingDot, envelope, marker;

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
        // Neutral studio grays (not black) so panels separate clearly, with The Point's
        // blue as the accent and its red for the cursor and record.
        windowBg     = C (0xff2b2d31);   // app chrome
        panelBg      = C (0xff36393e);   // side panels, cards
        controlBg    = C (0xff44484e);   // buttons, fields
        menuBg       = C (0xff3a3d42);
        border       = C (0xff565a61);
        text         = C (0xfff4f5f7);
        textDim      = C (0xffc4c8ce);   // secondary text: still easy to read
        icon         = C (0xffeceef1);
        iconDisabled = C (0xff7a7f87);
        hover        = C (0xff4c5057);
        pressed      = C (0xff575c64);
        accent       = C (0xff2f74c9);   // logo blue, brightened for gray
        accentText   = C (0xffffffff);
        toggledBg    = C (0xff2a4a6e);
        toggledEdge  = C (0xff4a90e2);
        rowSelected  = C (0xff2f5279);
        error        = C (0xffff6b6f);
        scrollThumb  = C (0xff6a6f77);
        infoBarFill  = C (0xff4a4026);
        infoBarEdge  = C (0xff7a6630);
        infoGlyph    = C (0xffffc04d);

        waveBg       = C (0xff1c2836);   // deep navy card: the waveform stands out
        waveBgSel    = C (0xff35577f);   // selection: clearly lighter blue
        wave         = C (0xff4aa3f0);   // outer edge of the waveform
        waveCore     = C (0xffa8d5ff);   // centre of the waveform
        waveSel      = C (0xffe6f1ff);
        waveSelCore  = C (0xffffffff);
        overviewBg   = C (0xff223142);
        playhead     = C (0xffffffff);
        cursor       = C (0xffff5a5f);   // logo red
        grid         = C (0x1fffffff);
        gridStrong   = C (0x47ffffff);

        lcdBg        = C (0xff1c2836);
        lcdText      = C (0xffffffff);
        lcdLabel     = C (0xffaebccc);

        meterTrack   = C (0xff26282c);
        playingDot   = C (0xff3ddc84);
        envelope     = C (0xffffc14d);
        marker       = C (0xff3ee0b4); // mint: apart from the blue wave, red cursor and amber envelope
    }
    else
    {
        windowBg     = C (0xffe3e5e8);
        panelBg      = C (0xfff7f8f9);
        controlBg    = C (0xffffffff);
        menuBg       = C (0xffffffff);
        border       = C (0xffc3c7cd);
        text         = C (0xff15181d);
        textDim      = C (0xff4a505a);
        icon         = C (0xff2a2e36);
        iconDisabled = C (0xffa9aeb6);
        hover        = C (0xffe6ebf2);
        pressed      = C (0xffd5dce6);
        accent       = C (0xff1e5ba8);   // logo blue
        accentText   = C (0xffffffff);
        toggledBg    = C (0xffd8e5f6);
        toggledEdge  = C (0xff1e5ba8);
        rowSelected  = C (0xffd8e5f6);
        error        = C (0xffc8202e);   // logo red
        scrollThumb  = C (0xffb2b7bf);
        infoBarFill  = C (0xfffff3d1);
        infoBarEdge  = C (0xffe6cf8a);
        infoGlyph    = C (0xff9a6200);

        waveBg       = C (0xffffffff);
        waveBgSel    = C (0xffcfe0f5);
        wave         = C (0xff1e5ba8);
        waveCore     = C (0xff3f86d8);
        waveSel      = C (0xff0c2f5c);
        waveSelCore  = C (0xff17467f);
        overviewBg   = C (0xffeef1f5);
        playhead     = C (0xff15181d);
        cursor       = C (0xffc8202e);
        grid         = C (0x14000000);
        gridStrong   = C (0x33000000);

        lcdBg        = C (0xff1c2836);   // the time readout stays a dark "display" in both themes
        lcdText      = C (0xffffffff);
        lcdLabel     = C (0xffaebccc);

        meterTrack   = C (0xffdde0e5);
        playingDot   = C (0xff1fae5c);
        envelope     = C (0xffd98200);
        marker       = C (0xff0b8a68);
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
    static const juce::uint32 colours[] = { 0xff4a9fea, 0xfff0a03c, 0xff2fbfa8, 0xffa58bff, 0xff5cc46a, 0xffe5484d };
    return juce::Colour (colours[(size_t) juce::jmax (0, index) % std::size (colours)]);
}

inline constexpr float minFontSize = 12.5f;   // smallest text anywhere, for everyday readability

inline juce::Font uiFont (float size = 14.0f, bool bold = false)
{
    size = juce::jmax (minFontSize, size);
    return juce::FontOptions ("Segoe UI", size, bold ? juce::Font::bold : juce::Font::plain);
}

inline juce::Font semiboldFont (float size)
{
    size = juce::jmax (minFontSize, size);
    return juce::FontOptions ("Segoe UI Semibold", size, juce::Font::plain);
}

inline juce::Font monoFont (float size, bool bold = false)
{
    return juce::FontOptions ("Consolas", size, bold ? juce::Font::bold : juce::Font::plain);
}
} // namespace pointwave::theme
