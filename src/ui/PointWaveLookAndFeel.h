#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Flat, square-cornered Windows look. Call refreshColours() after theme::setDark.
class PointWaveLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PointWaveLookAndFeel()
    {
        setDefaultSansSerifTypefaceName ("Segoe UI");
        refreshColours();
    }

    void refreshColours()
    {
        using UI = juce::LookAndFeel_V4::ColourScheme::UIColour;
        auto scheme = theme::isDark() ? getDarkColourScheme() : getLightColourScheme();
        scheme.setUIColour (UI::windowBackground, theme::windowBg);
        scheme.setUIColour (UI::widgetBackground, theme::controlBg);
        scheme.setUIColour (UI::menuBackground, theme::menuBg);
        scheme.setUIColour (UI::outline, theme::border);
        scheme.setUIColour (UI::defaultText, theme::text);
        scheme.setUIColour (UI::defaultFill, theme::isDark() ? juce::Colour (0xff3a6f9c) : juce::Colour (0xff8db8dc));
        scheme.setUIColour (UI::highlightedText, theme::text);
        scheme.setUIColour (UI::highlightedFill, theme::rowSelected);
        scheme.setUIColour (UI::menuText, theme::text);
        setColourScheme (scheme);

        setColour (juce::ResizableWindow::backgroundColourId, theme::windowBg);
        setColour (juce::DocumentWindow::textColourId, theme::text);
        setColour (juce::PopupMenu::backgroundColourId, theme::menuBg);
        setColour (juce::PopupMenu::textColourId, theme::text);
        setColour (juce::PopupMenu::headerTextColourId, theme::textDim);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::rowSelected);
        setColour (juce::PopupMenu::highlightedTextColourId, theme::text);
        setColour (juce::TextButton::buttonColourId, theme::controlBg);
        setColour (juce::TextButton::textColourOffId, theme::text);
        setColour (juce::TextButton::textColourOnId, theme::text);
        setColour (juce::ToggleButton::textColourId, theme::text);
        setColour (juce::ToggleButton::tickColourId, theme::text);
        setColour (juce::ToggleButton::tickDisabledColourId, theme::iconDisabled);
        setColour (juce::Label::textColourId, theme::text);
        setColour (juce::ComboBox::backgroundColourId, theme::controlBg);
        setColour (juce::ComboBox::textColourId, theme::text);
        setColour (juce::ComboBox::outlineColourId, theme::border);
        setColour (juce::ComboBox::arrowColourId, theme::icon);
        setColour (juce::ListBox::backgroundColourId, theme::panelBg);
        setColour (juce::ListBox::textColourId, theme::text);
        setColour (juce::TextEditor::backgroundColourId, theme::controlBg);
        setColour (juce::TextEditor::textColourId, theme::text);
        setColour (juce::TextEditor::outlineColourId, theme::border);
        setColour (juce::ScrollBar::thumbColourId, theme::scrollThumb);
        setColour (juce::TabbedButtonBar::tabTextColourId, theme::textDim);
        setColour (juce::TabbedButtonBar::frontTextColourId, theme::text);
        setColour (juce::TabbedButtonBar::tabOutlineColourId, theme::border);
        setColour (juce::TabbedButtonBar::frontOutlineColourId, theme::border);
        setColour (juce::HyperlinkButton::textColourId, theme::accent);
        setColour (juce::TooltipWindow::backgroundColourId, theme::menuBg);
        setColour (juce::TooltipWindow::textColourId, theme::text);
        setColour (juce::TooltipWindow::outlineColourId, theme::border);
        setColour (juce::AlertWindow::backgroundColourId, theme::windowBg);
        setColour (juce::AlertWindow::textColourId, theme::text);
        setColour (juce::AlertWindow::outlineColourId, theme::border);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat();
        auto fill = theme::controlBg;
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

    void drawMenuBarItem (juce::Graphics& g, int width, int height, int itemIndex, const juce::String& itemText,
                          bool isMouseOverItem, bool isMenuOpen, bool, juce::MenuBarComponent& menuBar) override
    {
        if (! menuBar.isEnabled())
            g.setColour (theme::iconDisabled);
        else
        {
            if (isMenuOpen || isMouseOverItem)
                g.fillAll (isMenuOpen ? theme::pressed : theme::hover);
            g.setColour (theme::text);
        }

        g.setFont (getMenuBarFont (menuBar, itemIndex, itemText));
        g.drawFittedText (itemText, 0, 0, width, height, juce::Justification::centred, 1);
    }
};
} // namespace pointwave
