#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Bottom status bar: a row of text sections separated by thin dividers.
class StatusBar final : public juce::Component
{
public:
    void setSections (juce::StringArray newSections)
    {
        if (newSections != sections)
        {
            sections = std::move (newSections);
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::border);
        g.drawHorizontalLine (0, 0.0f, (float) getWidth());

        g.setFont (theme::uiFont (12.0f));
        auto r = getLocalBounds().reduced (8, 0);

        for (int i = 0; i < sections.size(); ++i)
        {
            const bool last = i == sections.size() - 1;
            const auto w = last ? r.getWidth()
                                : juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), sections[i])) + 24;
            auto cell = r.removeFromLeft (w);

            g.setColour (theme::text);
            g.drawText (sections[i], cell.withTrimmedRight (12), last ? juce::Justification::centredRight
                                                                     : juce::Justification::centredLeft, true);
            if (! last)
            {
                g.setColour (theme::border);
                g.drawVerticalLine (cell.getRight() - 6, 5.0f, (float) getHeight() - 5.0f);
            }
        }
    }

private:
    juce::StringArray sections;
};
} // namespace pointwave
