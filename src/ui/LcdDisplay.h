#pragma once

#include "ui/Theme.h"
#include "util/TimeFormat.h"

namespace pointwave
{
// LCD-style time readout: position, remaining (countdown) and selection length.
class LcdDisplay final : public juce::Component
{
public:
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
        auto r = getLocalBounds();
        g.setColour (theme::lcdBg);
        g.fillRect (r);
        g.setColour (theme::border.darker (0.5f));
        g.drawRect (r);

        r.reduce (10, 3);
        auto posArea = r.removeFromLeft (juce::roundToInt (r.getWidth() * 0.40f));
        auto remArea = r.removeFromLeft (juce::roundToInt (r.getWidth() * 0.50f));
        auto selArea = r;

        drawField (g, posArea, "POSITION", formatTimeLcd (pos), 23.0f, theme::lcdText);
        drawField (g, remArea, "REMAINING", "-" + formatTimeLcd (rem), 16.0f, theme::lcdText.withAlpha (0.85f));
        if (sel >= 0.0)
            drawField (g, selArea, "SELECTION", formatTimeLcd (sel), 16.0f, theme::lcdText.withAlpha (0.85f));
    }

private:
    static void drawField (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label,
                           const juce::String& value, float size, juce::Colour colour)
    {
        g.setColour (theme::lcdLabel);
        g.setFont (theme::uiFont (9.0f, true));
        g.drawText (label, area.removeFromTop (11), juce::Justification::centredLeft);
        g.setColour (colour);
        g.setFont (theme::monoFont (size, true));
        g.drawText (value, area, juce::Justification::centredLeft);
    }

    double pos = 0.0, rem = 0.0, sel = -1.0;
};
} // namespace pointwave
