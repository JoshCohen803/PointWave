#pragma once

#include "ui/Icons.h"
#include "ui/Theme.h"

namespace pointwave
{
// Flat, square toolbar button with a drawn icon (Windows toolbar style).
class IconButton final : public juce::Button
{
public:
    IconButton (const juce::String& tooltip, Icon iconToUse)
        : juce::Button (tooltip), icon (iconToUse)
    {
        setTooltip (tooltip);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto r = getLocalBounds().toFloat();

        if (getToggleState())
        {
            g.setColour (theme::toggledBg);
            g.fillRect (r);
            g.setColour (theme::toggledEdge);
            g.drawRect (r, 1.0f);
        }
        else if (isEnabled() && (down || highlighted))
        {
            g.setColour (down ? theme::pressed : theme::hover);
            g.fillRect (r);
        }

        drawIcon (g, icon, r.reduced (r.getHeight() * 0.27f),
                  isEnabled() ? theme::icon : theme::iconDisabled);
    }

private:
    Icon icon;
};
} // namespace pointwave
