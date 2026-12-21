#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// The gap between two panels, dragged to resize them. A grip shows on hover; double-click
// puts the default size back.
class Splitter final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    // horizontal: dragged left and right (a vertical gap between side-by-side panels).
    explicit Splitter (bool horizontal) : dragsHorizontally (horizontal)
    {
        setMouseCursor (horizontal ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
        setRepaintsOnMouseActivity (true);
        setTooltip ("Drag to resize, double-click for the default size");
    }

    std::function<void()> onDragStart, onDragEnd, onReset;
    std::function<void (int pixels)> onDrag; // distance from where the drag began

    void paint (juce::Graphics& g) override
    {
        const bool active = dragging || isMouseOver();
        if (! active)
            return;
        const auto b = getLocalBounds().toFloat();
        const auto grip = dragsHorizontally ? juce::Rectangle<float> (3.0f, juce::jmin (64.0f, b.getHeight())).withCentre (b.getCentre())
                                            : juce::Rectangle<float> (juce::jmin (64.0f, b.getWidth()), 3.0f).withCentre (b.getCentre());
        g.setColour (dragging ? theme::accent : theme::accent.withAlpha (0.6f));
        g.fillRoundedRectangle (grip, 1.5f);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        dragging = true;
        if (onDragStart) onDragStart();
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (onDrag)
            onDrag (dragsHorizontally ? e.getDistanceFromDragStartX() : e.getDistanceFromDragStartY());
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragging = false;
        if (onDragEnd) onDragEnd();
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (onReset) onReset();
    }

private:
    bool dragsHorizontally;
    bool dragging = false;
};
} // namespace pointwave
