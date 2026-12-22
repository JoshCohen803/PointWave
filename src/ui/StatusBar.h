#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Bottom status bar. The first section is the playback state, shown with a coloured dot;
// the last is right-aligned (the output device). The rest are separated by thin dots.
class StatusBar final : public juce::Component
{
public:
    static constexpr int preferredHeight = 30;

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

        const auto font = theme::uiFont (13.0f);
        g.setFont (font);
        auto r = getLocalBounds().reduced (14, 0);

        for (int i = 0; i < sections.size(); ++i)
        {
            const bool first = i == 0, last = i == sections.size() - 1 && sections.size() > 1;
            const auto& text = sections[i];

            if (last)
            {
                g.setColour (theme::textDim);
                g.drawText (text, r, juce::Justification::centredRight, true);
                break;
            }

            if (first)
            {
                const auto state = text.toLowerCase();
                auto dot = theme::textDim;
                if (state.startsWith ("recording"))
                    dot = theme::cursor;
                else if (state.startsWith ("playing") || state.startsWith ("previewing"))
                    dot = theme::playingDot;
                else if (state.contains ("saving") || state.contains ("applying") || state.contains ("loading") || state.contains ("opening"))
                    dot = theme::infoGlyph;
                g.setColour (dot);
                g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ (float) r.getX() + 4.0f, (float) r.getCentreY() }));
                r.removeFromLeft (16);
            }

            const auto w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, text)) + 2;
            g.setColour (first ? theme::text : theme::textDim);
            g.drawText (text, r.removeFromLeft (w), juce::Justification::centredLeft, true);

            if (i < sections.size() - 2)
            {
                auto sep = r.removeFromLeft (22);
                g.setColour (theme::border.brighter (0.3f));
                g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (sep.getCentre().toFloat()));
            }
        }
    }

private:
    juce::StringArray sections;
};
} // namespace pointwave
