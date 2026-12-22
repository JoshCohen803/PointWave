#pragma once

#include "edit/Markers.h"
#include "ui/IconButton.h"
#include "ui/Theme.h"
#include "util/TimeFormat.h"

namespace pointwave
{
// The Markers list (View > Markers): a card under Files. Click a marker to go to it,
// double-click to rename it, right-click for Rename and Delete.
class MarkerPanel final : public juce::Component,
                          private juce::ListBoxModel
{
public:
    std::function<MarkerList*()> getMarkers;   // the current file's or session's markers (or null)
    std::function<double()> getRate;
    std::function<void (int)> onGoTo, onRename, onDelete;
    std::function<void()> onClose;

    MarkerPanel()
    {
        list.setModel (this);
        list.setRowHeight (rowHeight);
        list.setOutlineThickness (0);
        list.setWantsKeyboardFocus (false);
        list.setMouseClickGrabsKeyboardFocus (false);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);
        list.addMouseListener (this, true); // for the hover highlight

        close.setIconScale (0.5f);
        close.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (close);
    }

    void refresh()
    {
        list.updateContent();
        list.repaint();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto card = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (theme::panelBg);
        g.fillRoundedRectangle (card, theme::radiusLarge);
        g.setColour (theme::border);
        g.drawRoundedRectangle (card, theme::radiusLarge, 1.0f);

        auto header = getLocalBounds().removeFromTop (headerHeight).reduced (16, 0);
        g.setColour (theme::text);
        g.setFont (theme::semiboldFont (15.0f));
        const juce::String title ("Markers");
        g.drawText (title, header, juce::Justification::centredLeft);

        const auto* markers = getMarkers ? getMarkers() : nullptr;
        if (markers != nullptr && ! markers->isEmpty())
        {
            const auto titleWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
            const juce::String count (markers->size());
            g.setFont (theme::semiboldFont (12.5f));
            const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), count) + 12.0f;
            auto badge = juce::Rectangle<float> ((float) header.getX() + titleWidth + 8.0f, (float) header.getCentreY() - 9.0f, w, 18.0f);
            g.setColour (theme::controlBg);
            g.fillRoundedRectangle (badge, 9.0f);
            g.setColour (theme::textDim);
            g.drawText (count, badge, juce::Justification::centred);
        }
        else
        {
            auto area = getLocalBounds().withTrimmedTop (headerHeight + 6).reduced (18, 0).removeFromTop (60);
            g.setColour (theme::textDim);
            g.setFont (theme::uiFont (14.0f));
            g.drawFittedText ("Press M to add a marker at the cursor (or where you are listening).", area,
                              juce::Justification::centredTop, 3);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto header = r.removeFromTop (headerHeight);
        close.setBounds (header.removeFromRight (headerHeight).withSizeKeepingCentre (28, 28).translated (-6, 0));
        list.setBounds (r.reduced (8, 0).withTrimmedBottom (8));
    }

private:
    static constexpr int headerHeight = 44;
    static constexpr int rowHeight = 34;

    int getNumRows() override
    {
        const auto* markers = getMarkers ? getMarkers() : nullptr;
        return markers != nullptr ? markers->size() : 0;
    }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
    {
        const auto* markers = getMarkers ? getMarkers() : nullptr;
        if (markers == nullptr || ! juce::isPositiveAndBelow (row, markers->size()))
            return;
        const auto& m = markers->items[(size_t) row];
        auto r = juce::Rectangle<int> (0, 0, width, height).reduced (4, 3);

        if (row == hoverRow)
        {
            g.setColour (theme::rowSelected.withAlpha (0.6f));
            g.fillRoundedRectangle (r.toFloat(), theme::radius);
        }

        // Number pill in the marker colour, then the name, then the time.
        auto pill = r.removeFromLeft (30).withSizeKeepingCentre (26, 20).toFloat();
        g.setColour (theme::marker);
        g.fillRoundedRectangle (pill, 4.0f);
        g.setColour (juce::Colour (0xff10261f));
        g.setFont (theme::semiboldFont (12.5f));
        g.drawText (juce::String (row + 1), pill, juce::Justification::centred);

        const auto time = formatTimeShort ((double) m.position / (getRate ? getRate() : 44100.0), 2);
        g.setFont (theme::uiFont (13.0f));
        const auto timeWidth = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), time) + 8;
        g.setColour (theme::textDim);
        g.drawText (time, r.removeFromRight (timeWidth), juce::Justification::centredRight);

        r.removeFromLeft (8);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (14.0f));
        g.drawText (m.name, r, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addItem (1, "Go to Marker");
            menu.addItem (2, "Rename Marker...");
            menu.addItem (3, "Delete Marker");
            juce::Component::SafePointer<MarkerPanel> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                                [safe, row] (int result)
                                {
                                    auto* self = safe.getComponent();
                                    if (self == nullptr)
                                        return;
                                    if (result == 1 && self->onGoTo) self->onGoTo (row);
                                    if (result == 2 && self->onRename) self->onRename (row);
                                    if (result == 3 && self->onDelete) self->onDelete (row);
                                });
            return;
        }
        if (onGoTo)
            onGoTo (row);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (onRename)
            onRename (row);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.getEventRelativeTo (&list)); }
    void mouseExit (const juce::MouseEvent&) override   { hoverRow = -1; list.repaint(); }

    void setHover (const juce::MouseEvent& e)
    {
        const int row = list.getRowContainingPosition (e.x, e.y);
        if (row != hoverRow)
        {
            hoverRow = row;
            list.repaint();
        }
    }

    juce::ListBox list;
    IconButton close { "Hide the markers list (View > Markers)", Icon::close };
    int hoverRow = -1;
};
} // namespace pointwave
