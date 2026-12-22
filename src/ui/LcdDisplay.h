#pragma once

#include "ui/Theme.h"
#include "util/TimeFormat.h"

namespace pointwave
{
// The time readout in the toolbar: a large position, with the remaining time (countdown)
// and the selection length beside it. Leading zeros are dimmed so the live digits stand out.
class LcdDisplay final : public juce::Component,
                         private juce::Timer
{
public:
    LcdDisplay() { startTimer (250); } // the end time follows the clock

    // Playback speed changes how long the remaining time takes in real time.
    void setPlayback (bool isPlaying, double playbackSpeed)
    {
        if (isPlaying == playing && playbackSpeed == speed)
            return;
        playing = isPlaying;
        speed = playbackSpeed;
        repaint();
    }

    // The clock time playback will end (now plus the remaining time), e.g. "3:42:17 PM".
    juce::String endTime() const
    {
        if (pos <= 0.0 && rem <= 0.0)
            return "--";  // nothing open
        const auto end = juce::Time::getCurrentTime() + juce::RelativeTime::seconds (rem / juce::jmax (0.1, speed));
        auto text = end.formatted ("%I:%M:%S %p");
        return text.startsWithChar ('0') ? text.substring (1) : text;
    }

    // selectionLength < 0 hides the selection readout.
    void setTimes (double position, double remaining, double selectionLength)
    {
        if (position == pos && remaining == rem && selectionLength == sel)
            return;
        pos = position; rem = remaining; sel = selectionLength;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (theme::lcdBg);
        g.fillRoundedRectangle (bounds, theme::radiusLarge);
        g.setColour (theme::border);
        g.drawRoundedRectangle (bounds, theme::radiusLarge, 1.0f);

        auto r = getLocalBounds().reduced (16, 6);
        const bool wide = r.getWidth() > 280;
        auto main = r.removeFromLeft (wide ? juce::roundToInt (r.getWidth() * 0.5f) : r.getWidth());

        drawLabel (g, main.removeFromTop (14), "POSITION");
        drawTime (g, main, formatTimeLcd (pos), "", theme::semiboldFont (juce::jlimit (20.0f, 32.0f, (float) main.getHeight() * 0.95f)), theme::lcdText);

        if (! wide)
            return;

        // Divider
        g.setColour (theme::border);
        g.fillRect (r.getX(), r.getY() + 4, 1, r.getHeight() - 8);
        r.removeFromLeft (14);

        // Remaining time, the clock time it ends, and the selection length. When there is no room
        // for a third column, the selection takes the end time's place while stopped.
        const bool threeColumns = r.getWidth() >= 330;
        auto selectionColumn = threeColumns ? r.removeFromRight (r.getWidth() / 2) : juce::Rectangle<int>();
        auto top = r.removeFromTop (r.getHeight() / 2);
        auto bottom = r;
        drawSmall (g, top, "REMAINING", formatTimeLcd (rem), "-");
        if (threeColumns)
        {
            drawSmall (g, bottom, "ENDS AT", endTime(), "");
            if (sel >= 0.0)
                drawSmall (g, selectionColumn.removeFromTop (selectionColumn.getHeight() / 2), "SELECTION", formatTimeLcd (sel), "");
        }
        else if (sel >= 0.0 && ! playing)
            drawSmall (g, bottom, "SELECTION", formatTimeLcd (sel), "");
        else
            drawSmall (g, bottom, "ENDS AT", endTime(), "");
    }

private:
    static void drawLabel (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label)
    {
        g.setColour (theme::lcdLabel);
        g.setFont (theme::semiboldFont (10.5f));
        g.drawText (label, area, juce::Justification::centredLeft);
    }

    static void drawSmall (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label,
                           const juce::String& value, const juce::String& prefix)
    {
        auto labelArea = area.removeFromLeft (70);
        drawLabel (g, labelArea, label);
        drawTime (g, area, value, prefix, theme::semiboldFont (16.0f), theme::lcdText.withAlpha (0.88f));
    }

    // Draws hh:mm:ss.mmm with the leading zeros (up to the seconds) dimmed.
    static void drawTime (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& time,
                          const juce::String& prefix, const juce::Font& font, juce::Colour colour)
    {
        const int secondsStart = juce::jmax (0, time.length() - 6);
        int split = 0;
        while (split < secondsStart && (time[split] == '0' || time[split] == ':'))
            ++split;

        const auto dimPart = prefix + time.substring (0, split);
        const auto brightPart = time.substring (split);

        g.setFont (font);
        const auto dimWidth = juce::GlyphArrangement::getStringWidth (font, dimPart);
        auto r = area.toFloat();
        g.setColour (colour.withMultipliedAlpha (0.55f));
        g.drawText (dimPart, r.removeFromLeft (dimWidth), juce::Justification::centredLeft, false);
        g.setColour (colour);
        g.drawText (brightPart, r, juce::Justification::centredLeft, false);
    }

    void timerCallback() override
    {
        const auto text = endTime();
        if (text != shownEnd)
        {
            shownEnd = text;
            repaint();
        }
    }

    double pos = 0.0, rem = 0.0, sel = -1.0, speed = 1.0;
    bool playing = false;
    juce::String shownEnd;
};
} // namespace pointwave
