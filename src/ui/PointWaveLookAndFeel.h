#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Flat, square-cornered Windows look on top of JUCE's light scheme.
class PointWaveLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PointWaveLookAndFeel()
    {
        setColourScheme (getLightColourScheme());
        setDefaultSansSerifTypefaceName ("Segoe UI");

        setColour (juce::ResizableWindow::backgroundColourId, theme::windowBg);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colours::white);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::rowSelected);
        setColour (juce::PopupMenu::highlightedTextColourId, theme::text);
        setColour (juce::TextButton::textColourOffId, theme::text);
        setColour (juce::TextButton::textColourOnId, theme::text);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xffc2c2c2));
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::textColourId, theme::text);
        setColour (juce::TooltipWindow::outlineColourId, theme::border);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat();
        auto fill = juce::Colours::white;
        if (b.getToggleState())           fill = theme::toggledBg;
        else if (down && b.isEnabled())   fill = theme::pressed;
        else if (highlighted && b.isEnabled()) fill = theme::hover;

        g.setColour (fill);
        g.fillRect (r);
        g.setColour (b.getToggleState() ? theme::toggledEdge : theme::border);
        g.drawRect (r, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override       { return theme::uiFont (12.5f); }
    juce::Font getPopupMenuFont() override                               { return theme::uiFont (13.5f); }
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override { return theme::uiFont (13.5f); }

    void drawMenuBarBackground (juce::Graphics& g, int width, int height, bool, juce::MenuBarComponent&) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::border.withAlpha (0.6f));
        g.drawHorizontalLine (height - 1, 0.0f, (float) width);
    }
};
} // namespace pointwave
