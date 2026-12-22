#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// PointWave's own look: rounded, roomy controls with one accent colour.
// Call refreshColours() after theme::setDark.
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
        scheme.setUIColour (UI::defaultFill, theme::accent);
        scheme.setUIColour (UI::highlightedText, theme::text);
        scheme.setUIColour (UI::highlightedFill, theme::rowSelected);
        scheme.setUIColour (UI::menuText, theme::text);
        setColourScheme (scheme);

        setColour (juce::ResizableWindow::backgroundColourId, theme::windowBg);
        setColour (juce::DocumentWindow::textColourId, theme::text);
        setColour (juce::PopupMenu::backgroundColourId, theme::menuBg);
        setColour (juce::PopupMenu::textColourId, theme::text);
        setColour (juce::PopupMenu::headerTextColourId, theme::textDim);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::hover);
        setColour (juce::PopupMenu::highlightedTextColourId, theme::text);
        setColour (juce::TextButton::buttonColourId, theme::controlBg);
        setColour (juce::TextButton::buttonOnColourId, theme::accent);
        setColour (juce::TextButton::textColourOffId, theme::text);
        setColour (juce::TextButton::textColourOnId, theme::accentText);
        setColour (juce::ToggleButton::textColourId, theme::text);
        setColour (juce::ToggleButton::tickColourId, theme::accent);
        setColour (juce::ToggleButton::tickDisabledColourId, theme::iconDisabled);
        setColour (juce::Label::textColourId, theme::text);
        setColour (juce::ComboBox::backgroundColourId, theme::controlBg);
        setColour (juce::ComboBox::textColourId, theme::text);
        setColour (juce::ComboBox::outlineColourId, theme::border);
        setColour (juce::ComboBox::arrowColourId, theme::textDim);
        setColour (juce::ComboBox::focusedOutlineColourId, theme::accent);
        setColour (juce::ListBox::backgroundColourId, theme::panelBg);
        setColour (juce::ListBox::textColourId, theme::text);
        setColour (juce::TextEditor::backgroundColourId, theme::controlBg);
        setColour (juce::TextEditor::textColourId, theme::text);
        setColour (juce::TextEditor::outlineColourId, theme::border);
        setColour (juce::TextEditor::focusedOutlineColourId, theme::accent);
        setColour (juce::TextEditor::highlightColourId, theme::accent.withAlpha (0.35f));
        setColour (juce::CaretComponent::caretColourId, theme::accent);
        setColour (juce::ScrollBar::thumbColourId, theme::scrollThumb);
        setColour (juce::Slider::trackColourId, theme::accent);
        setColour (juce::Slider::backgroundColourId, theme::border);
        setColour (juce::Slider::thumbColourId, theme::accent);
        setColour (juce::Slider::textBoxTextColourId, theme::text);
        setColour (juce::Slider::textBoxBackgroundColourId, theme::controlBg);
        setColour (juce::Slider::textBoxOutlineColourId, theme::border);
        setColour (juce::Slider::textBoxHighlightColourId, theme::accent.withAlpha (0.35f));
        setColour (juce::TabbedButtonBar::tabTextColourId, theme::textDim);
        setColour (juce::TabbedButtonBar::frontTextColourId, theme::text);
        setColour (juce::TabbedButtonBar::tabOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TabbedButtonBar::frontOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TabbedComponent::outlineColourId, theme::border);
        setColour (juce::TabbedComponent::backgroundColourId, theme::panelBg);
        setColour (juce::HyperlinkButton::textColourId, theme::accent);
        setColour (juce::TooltipWindow::backgroundColourId, theme::menuBg);
        setColour (juce::TooltipWindow::textColourId, theme::text);
        setColour (juce::TooltipWindow::outlineColourId, theme::border);
        setColour (juce::AlertWindow::backgroundColourId, theme::panelBg);
        setColour (juce::AlertWindow::textColourId, theme::text);
        setColour (juce::AlertWindow::outlineColourId, theme::border);
        setColour (juce::ProgressBar::foregroundColourId, theme::accent);
        setColour (juce::ProgressBar::backgroundColourId, theme::controlBg);
        setColour (juce::GroupComponent::outlineColourId, theme::border);
        setColour (juce::GroupComponent::textColourId, theme::textDim);
        setColour (juce::BubbleComponent::backgroundColourId, theme::menuBg);
        setColour (juce::BubbleComponent::outlineColourId, theme::border);
        setColour (juce::TableHeaderComponent::backgroundColourId, theme::controlBg);
        setColour (juce::TableHeaderComponent::textColourId, theme::text);
        setColour (juce::TableHeaderComponent::outlineColourId, theme::border);
        setColour (juce::TableHeaderComponent::highlightColourId, theme::hover);
    }

    // --- Buttons -------------------------------------------------------------------------

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const bool primary = b.getProperties().getWithDefault ("primary", false);

        auto fill = theme::controlBg;
        auto edge = theme::border;
        if (on || primary)
        {
            fill = on && ! primary ? b.findColour (juce::TextButton::buttonOnColourId) : theme::accent;
            edge = fill;
        }
        if (b.isEnabled() && down)
            fill = (on || primary) ? fill.darker (0.15f) : theme::pressed;
        else if (b.isEnabled() && highlighted)
            fill = (on || primary) ? fill.brighter (0.12f) : theme::hover;

        const auto corner = b.getProperties().getWithDefault ("pill", false) ? r.getHeight() * 0.5f : theme::radiusSmall;
        // Segmented buttons: square the joined edges.
        const bool joinLeft = b.isConnectedOnLeft(), joinRight = b.isConnectedOnRight();

        juce::Path p;
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), corner, corner,
                               ! joinLeft, ! joinRight, ! joinLeft, ! joinRight);
        g.setColour (fill.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.fillPath (p);
        g.setColour (edge);
        g.strokePath (p, juce::PathStrokeType (1.0f));
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const bool on = b.getToggleState() || (bool) b.getProperties().getWithDefault ("primary", false);
        auto colour = on ? theme::accentText : theme::text;
        if (b.findColour (juce::TextButton::buttonOnColourId) != theme::accent && b.getToggleState())
            colour = juce::Colours::black.withAlpha (0.85f);
        g.setColour (colour.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), juce::Justification::centred, 1);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return theme::semiboldFont (juce::jlimit (12.0f, 15.0f, (float) height * 0.48f));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        const auto h = (float) b.getHeight();
        const auto box = juce::Rectangle<float> (2.0f, (h - 18.0f) * 0.5f, 18.0f, 18.0f);
        const bool on = b.getToggleState();
        const bool radio = b.getRadioGroupId() != 0;

        if (radio)
        {
            g.setColour (on ? theme::accent : (highlighted ? theme::hover : theme::controlBg));
            g.fillEllipse (box);
            g.setColour (on ? theme::accent : theme::border.brighter (0.2f));
            g.drawEllipse (box.reduced (0.5f), 1.2f);
            if (on)
            {
                g.setColour (theme::accentText);
                g.fillEllipse (box.reduced (5.5f));
            }
        }
        else
        {
            g.setColour (on ? theme::accent : (highlighted ? theme::hover : theme::controlBg));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (on ? theme::accent : theme::border.brighter (0.2f));
            g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.2f);
            if (on)
            {
                juce::Path tick;
                tick.startNewSubPath (box.getX() + 4.5f, box.getCentreY());
                tick.lineTo (box.getX() + 7.8f, box.getBottom() - 5.0f);
                tick.lineTo (box.getRight() - 4.2f, box.getY() + 5.0f);
                g.setColour (theme::accentText);
                g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        g.setColour (theme::text.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
        g.setFont (theme::uiFont (14.0f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (28), juce::Justification::centredLeft, 2);
    }

    // --- Menus ---------------------------------------------------------------------------

    juce::Font getPopupMenuFont() override                               { return theme::uiFont (14.0f); }
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override { return theme::uiFont (14.0f); }

    int getMenuWindowFlags() override                                    { return juce::ComponentPeer::windowHasDropShadow; }
    int getPopupMenuBorderSize() override                                { return 6; }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (theme::menuBg);
        g.setColour (theme::border);
        g.drawRect (0, 0, width, height);
    }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                    int& idealWidth, int& idealHeight) override
    {
        juce::LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardMenuItemHeight, idealWidth, idealHeight);
        idealHeight = isSeparator ? 11 : juce::jmax (idealHeight, 30);
        idealWidth += 18;
    }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour) override
    {
        if (isSeparator)
        {
            g.setColour (theme::border);
            g.fillRect (area.reduced (8, 0).withHeight (1).withCentre (area.getCentre()));
            return;
        }

        auto r = area.reduced (4, 1);
        if (isHighlighted && isActive)
        {
            g.setColour (theme::hover);
            g.fillRoundedRectangle (r.toFloat(), theme::radiusSmall);
        }

        auto colour = textColour != nullptr ? *textColour : theme::text;
        if (! isActive)
            colour = theme::iconDisabled;

        auto tickArea = r.removeFromLeft (26);
        if (isTicked)
        {
            juce::Path tick;
            const auto t = tickArea.toFloat().withSizeKeepingCentre (12.0f, 12.0f);
            tick.startNewSubPath (t.getX(), t.getCentreY());
            tick.lineTo (t.getX() + 4.0f, t.getBottom() - 2.0f);
            tick.lineTo (t.getRight(), t.getY() + 1.0f);
            g.setColour (isActive ? theme::accent : colour);
            g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (icon != nullptr)
        {
            icon->drawWithin (g, tickArea.toFloat().reduced (5.0f), juce::RectanglePlacement::centred, 1.0f);
        }

        r.removeFromRight (8);
        if (hasSubMenu)
        {
            const auto a = r.removeFromRight (12).toFloat().withSizeKeepingCentre (6.0f, 10.0f);
            juce::Path arrow;
            arrow.startNewSubPath (a.getX(), a.getY());
            arrow.lineTo (a.getRight(), a.getCentreY());
            arrow.lineTo (a.getX(), a.getBottom());
            g.setColour (colour.withMultipliedAlpha (0.8f));
            g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setFont (getPopupMenuFont());
        g.setColour (colour);
        g.drawFittedText (text, r, juce::Justification::centredLeft, 1);

        if (shortcutKeyText.isNotEmpty())
        {
            g.setFont (theme::uiFont (12.5f));
            g.setColour (isActive ? theme::textDim : theme::iconDisabled);
            g.drawText (prettyShortcut (shortcutKeyText), r, juce::Justification::centredRight, true);
        }
    }

    // JUCE writes shortcuts as "ctrl + shift + N", "shortcut: 'S'", "F2, alt + return": tidy them
    // to "Ctrl+Shift+N", "S", "F2".
    static juce::String prettyShortcut (juce::String text)
    {
        // The first key is enough. Keys are separated by ", "; a comma key itself reads "ctrl + ,".
        for (int i = text.indexOf (", "); i > 0; i = text.indexOf (i + 1, ", "))
            if (text[i - 1] != ' ')
            {
                text = text.substring (0, i);
                break;
            }
        text = text.trim();
        if (text.startsWith ("shortcut:"))
            text = text.fromFirstOccurrenceOf ("'", false, false).upToLastOccurrenceOf ("'", false, false);
        juce::StringArray parts;
        parts.addTokens (text, "+", "");
        parts.trim();
        parts.removeEmptyStrings();
        if (text.endsWith ("+"))   // the plus key: "ctrl + +", "ctrl + numpad +"
        {
            if (parts.size() > 0 && parts[parts.size() - 1].endsWithIgnoreCase ("numpad"))
                parts.getReference (parts.size() - 1) << " +";
            else
                parts.add ("+");
        }
        for (auto& p : parts)
        {
            if (p.startsWithIgnoreCase ("cursor "))   // "cursor up" -> "Up"
                p = p.fromFirstOccurrenceOf (" ", false, false);
            p = p.length() > 1 ? p.substring (0, 1).toUpperCase() + p.substring (1) : p.toUpperCase();
        }
        return parts.joinIntoString ("+");
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
    {
        g.setFont (theme::semiboldFont (12.0f));
        g.setColour (theme::textDim);
        g.drawFittedText (name.toUpperCase(), area.reduced (12, 0), juce::Justification::bottomLeft, 1);
    }

    int getDefaultMenuBarHeight() override { return 32; }

    void drawMenuBarBackground (juce::Graphics& g, int, int, bool, juce::MenuBarComponent&) override
    {
        g.fillAll (theme::windowBg);
    }

    int getMenuBarItemWidth (juce::MenuBarComponent& bar, int itemIndex, const juce::String& text) override
    {
        return juce::LookAndFeel_V4::getMenuBarItemWidth (bar, itemIndex, text) + 10;
    }

    void drawMenuBarItem (juce::Graphics& g, int width, int height, int itemIndex, const juce::String& itemText,
                          bool isMouseOverItem, bool isMenuOpen, bool, juce::MenuBarComponent& menuBar) override
    {
        if (isMenuOpen || isMouseOverItem)
        {
            g.setColour (isMenuOpen ? theme::pressed : theme::hover);
            g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.0f, 4.0f), theme::radiusSmall);
        }

        g.setColour (menuBar.isEnabled() ? theme::text : theme::iconDisabled);
        g.setFont (getMenuBarFont (menuBar, itemIndex, itemText));
        g.drawFittedText (itemText, 0, 0, width, height, juce::Justification::centred, 1);
    }

    // --- Scrollbars ----------------------------------------------------------------------

    int getDefaultScrollbarWidth() override { return 12; }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool isVertical,
                        int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown) override
    {
        auto thumb = isVertical ? juce::Rectangle<int> (x, thumbStart, width, thumbSize)
                                : juce::Rectangle<int> (thumbStart, y, thumbSize, height);
        const auto inset = (isMouseOver || isMouseDown) ? 2.0f : 3.0f;
        auto t = thumb.toFloat().reduced (inset);
        g.setColour (isMouseDown ? theme::accent.withAlpha (0.8f)
                                 : (isMouseOver ? theme::scrollThumb.brighter (0.25f) : theme::scrollThumb));
        g.fillRoundedRectangle (t, juce::jmin (t.getWidth(), t.getHeight()) * 0.5f);
    }

    // --- Sliders -------------------------------------------------------------------------

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, s);
            return;
        }

        const bool horizontal = style == juce::Slider::LinearHorizontal;
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        const float trackThickness = 4.0f;
        auto track = horizontal ? bounds.withSizeKeepingCentre (bounds.getWidth() - 8.0f, trackThickness)
                                : bounds.withSizeKeepingCentre (trackThickness, bounds.getHeight() - 8.0f);

        g.setColour (s.findColour (juce::Slider::backgroundColourId));
        g.fillRoundedRectangle (track, trackThickness * 0.5f);

        // Fill from the "zero" point (the middle for pan) to the thumb.
        const auto zeroValue = juce::jlimit (s.getMinimum(), s.getMaximum(), (double) s.getProperties().getWithDefault ("fillFrom", s.getMinimum()));
        const auto zeroPos = (float) s.getPositionOfValue (zeroValue) + (horizontal ? (float) x : (float) y);
        auto fill = horizontal ? juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zeroPos, sliderPos), track.getY(),
                                                                             juce::jmax (zeroPos, sliderPos), track.getBottom())
                               : juce::Rectangle<float>::leftTopRightBottom (track.getX(), juce::jmin (zeroPos, sliderPos),
                                                                             track.getRight(), juce::jmax (zeroPos, sliderPos));
        g.setColour (s.findColour (juce::Slider::trackColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f));
        g.fillRoundedRectangle (fill, trackThickness * 0.5f);

        const float d = 14.0f;
        const auto c = horizontal ? juce::Point<float> (sliderPos, bounds.getCentreY()) : juce::Point<float> (bounds.getCentreX(), sliderPos);
        auto thumb = juce::Rectangle<float> (d, d).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillEllipse (thumb.translated (0.0f, 1.0f));
        g.setColour (theme::isDark() ? juce::Colour (0xfff4f5f9) : juce::Colours::white);
        g.fillEllipse (thumb);
        g.setColour (s.findColour (juce::Slider::thumbColourId));
        g.drawEllipse (thumb.reduced (1.0f), 2.0f);
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = juce::LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (theme::uiFont (13.0f));
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    // --- Combo boxes and text fields -----------------------------------------------------

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        g.setColour (box.isMouseOver (true) ? theme::hover : theme::controlBg);
        g.fillRoundedRectangle (r, theme::radiusSmall);
        g.setColour (box.hasKeyboardFocus (true) ? theme::accent : theme::border);
        g.drawRoundedRectangle (r, theme::radiusSmall, 1.0f);

        const auto a = juce::Rectangle<float> ((float) width - 22.0f, 0.0f, 10.0f, (float) height).withSizeKeepingCentre (9.0f, 5.0f);
        juce::Path arrow;
        arrow.startNewSubPath (a.getX(), a.getY());
        arrow.lineTo (a.getCentreX(), a.getBottom());
        arrow.lineTo (a.getRight(), a.getY());
        g.setColour (theme::textDim);
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return theme::uiFont (14.0f); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor) override
    {
        g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
        g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height), theme::radiusSmall);
    }

    void drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor) override
    {
        if (! editor.isEnabled())
            return;
        const bool focused = editor.hasKeyboardFocus (true) && ! editor.isReadOnly();
        g.setColour (focused ? theme::accent : theme::border);
        g.drawRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f),
                                theme::radiusSmall, focused ? 1.6f : 1.0f);
    }

    // --- Tabs ----------------------------------------------------------------------------

    int getTabButtonBestWidth (juce::TabBarButton& b, int tabDepth) override
    {
        return juce::LookAndFeel_V4::getTabButtonBestWidth (b, tabDepth) + 16;
    }

    void drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const bool front = b.isFrontTab();

        if (isMouseOver && ! front)
        {
            g.setColour (theme::hover);
            g.fillRoundedRectangle (r.reduced (3.0f, 5.0f), theme::radiusSmall);
        }

        g.setColour (front ? theme::text : theme::textDim);
        g.setFont (front ? theme::semiboldFont (14.0f) : theme::uiFont (14.0f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, 1);

        if (front)
        {
            g.setColour (theme::accent);
            g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() - 3.0f).reduced (12.0f, 0.0f), 1.5f);
        }
    }

    void drawTabAreaBehindFrontButton (juce::TabbedButtonBar& bar, juce::Graphics& g, int w, int h) override
    {
        juce::ignoreUnused (bar);
        g.setColour (theme::border);
        g.fillRect (0, h - 1, w, 1);
    }

    // --- Tooltips ------------------------------------------------------------------------

    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        const auto tl = layoutTooltip (tipText);
        const auto w = (int) (tl.getWidth() + 20.0f), h = (int) (tl.getHeight() + 12.0f);
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
            .constrainedWithin (parentArea);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
        g.setColour (theme::menuBg);
        g.fillRoundedRectangle (r, theme::radiusSmall);
        g.setColour (theme::border);
        g.drawRoundedRectangle (r.reduced (0.5f), theme::radiusSmall, 1.0f);
        layoutTooltip (text).draw (g, r.reduced (10.0f, 6.0f));
    }

    // --- Alert windows -------------------------------------------------------------------

    juce::Font getAlertWindowTitleFont() override   { return theme::semiboldFont (17.0f); }
    juce::Font getAlertWindowMessageFont() override { return theme::uiFont (14.0f); }
    juce::Font getAlertWindowFont() override        { return theme::uiFont (14.0f); }

private:
    static juce::TextLayout layoutTooltip (const juce::String& text)
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, theme::uiFont (13.0f), theme::text);
        juce::TextLayout tl;
        tl.createLayoutWithBalancedLineLengths (s, 360.0f);
        return tl;
    }
};
} // namespace pointwave
