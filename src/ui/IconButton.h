#pragma once

#include "ui/Icons.h"
#include "ui/Theme.h"

namespace pointwave
{
// Toolbar button with a drawn icon. Normal buttons are flat with a rounded hover;
// a "hero" button (Play) is a filled accent circle.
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

    void setIcon (Icon newIcon)
    {
        if (newIcon != icon)
        {
            icon = newIcon;
            repaint();
        }
    }

    void setHero (bool shouldBeHero) { hero = shouldBeHero; repaint(); }

    // How much of the button the icon fills.
    void setIconScale (float scale) { iconScale = scale; repaint(); }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto r = getLocalBounds().toFloat();

        if (hero)
        {
            const auto d = juce::jmin (r.getWidth(), r.getHeight());
            auto circle = r.withSizeKeepingCentre (d, d).reduced (1.0f);
            auto fill = theme::accent;
            if (! isEnabled())          fill = theme::controlBg;
            else if (down)              fill = fill.darker (0.2f);
            else if (highlighted)       fill = fill.brighter (0.15f);

            if (isEnabled())
            {
                g.setColour (theme::accent.withAlpha (getToggleState() ? 0.35f : 0.18f));
                g.fillEllipse (circle.expanded (3.0f));
            }
            g.setColour (fill);
            g.fillEllipse (circle);

            auto iconArea = circle.reduced (d * 0.27f);
            if (icon == Icon::play)
                iconArea = iconArea.translated (d * 0.03f, 0.0f); // optical centring
            drawIcon (g, icon, iconArea, isEnabled() ? theme::accentText : theme::iconDisabled);
            return;
        }

        if (getToggleState())
        {
            g.setColour (theme::toggledBg);
            g.fillRoundedRectangle (r.reduced (1.0f), theme::radius);
        }
        else if (isEnabled() && (down || highlighted))
        {
            g.setColour (down ? theme::pressed : theme::hover);
            g.fillRoundedRectangle (r.reduced (1.0f), theme::radius);
        }

        auto colour = ! isEnabled() ? theme::iconDisabled : (getToggleState() ? theme::accent : theme::icon);
        if (icon == Icon::record && isEnabled())
            colour = theme::cursor;   // record is always red (logo red)
        const auto size = juce::jmin (r.getWidth(), r.getHeight()) * iconScale;
        drawIcon (g, icon, r.withSizeKeepingCentre (size, size), colour);
    }

private:
    Icon icon;
    bool hero = false;
    float iconScale = 0.5f;
};
} // namespace pointwave
