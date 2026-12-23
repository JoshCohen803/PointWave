#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// The row of open multitrack projects above the multitrack view: click a tab to switch,
// its X to close it, + for a new project. Middle-click also closes a tab.
class ProjectTabs final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    static constexpr int preferredHeight = 34;

    struct Tab
    {
        juce::String name;
        bool modified = false;
    };

    std::function<void (int)> onSelect, onClose;
    std::function<void()> onAdd;

    void setTabs (std::vector<Tab> newTabs, int newActive)
    {
        tabs = std::move (newTabs);
        active = newActive;
        layoutTabs();
        repaint();
    }

    void resized() override { layoutTabs(); }

    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            const auto r = tabRects[i].toFloat();
            const bool isActive = (int) i == active, isHover = (int) i == hoverTab;
            g.setColour (isActive ? theme::panelBg : (isHover ? theme::hover : theme::controlBg));
            g.fillRoundedRectangle (r, theme::radiusSmall);
            if (isActive)
            {
                g.setColour (theme::accent);
                g.fillRoundedRectangle (r.withHeight (3.0f).reduced (6.0f, 0.0f), 1.5f);
            }

            auto text = tabRects[i].reduced (12, 0);
            text.removeFromRight (closeSize + 4);
            g.setColour (isActive ? theme::text : theme::textDim);
            g.setFont (isActive ? theme::semiboldFont (14.0f) : theme::uiFont (14.0f));
            g.drawFittedText (tabs[i].name + (tabs[i].modified ? " *" : ""), text, juce::Justification::centredLeft, 1, 0.9f);

            // The X: always on the active tab, on hover for the others.
            if (isActive || isHover)
            {
                const auto x = closeRect ((int) i).toFloat();
                if ((int) i == hoverClose)
                {
                    g.setColour (theme::pressed);
                    g.fillRoundedRectangle (x, 4.0f);
                }
                g.setColour ((int) i == hoverClose ? theme::text : theme::textDim);
                const auto c = x.reduced (5.5f);
                g.drawLine ({ c.getTopLeft(), c.getBottomRight() }, 1.6f);
                g.drawLine ({ c.getTopRight(), c.getBottomLeft() }, 1.6f);
            }
        }

        // + New project
        const auto a = addRect.toFloat();
        g.setColour (hoverAdd ? theme::hover : theme::controlBg);
        g.fillRoundedRectangle (a, theme::radiusSmall);
        g.setColour (hoverAdd ? theme::text : theme::textDim);
        const auto c = a.getCentre();
        g.drawLine (c.x - 6.0f, c.y, c.x + 6.0f, c.y, 1.8f);
        g.drawLine (c.x, c.y - 6.0f, c.x, c.y + 6.0f, 1.8f);
    }

    void mouseMove (const juce::MouseEvent& e) override { updateHover (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { updateHover ({ -1, -1 }); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.getPosition();
        if (addRect.contains (p))
        {
            if (onAdd) onAdd();
            return;
        }
        for (int i = 0; i < (int) tabs.size(); ++i)
        {
            if (! tabRects[(size_t) i].contains (p))
                continue;
            if (e.mods.isMiddleButtonDown() || closeRect (i).contains (p))
            {
                if (onClose) onClose (i);
            }
            else if (i != active && onSelect)
            {
                onSelect (i);
            }
            return;
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        // Double-click the empty strip for a new project, like a browser.
        if (! addRect.contains (e.getPosition())
            && std::none_of (tabRects.begin(), tabRects.end(), [&] (auto& r) { return r.contains (e.getPosition()); })
            && onAdd)
            onAdd();
    }

private:
    static constexpr int closeSize = 20, maxTabWidth = 240, minTabWidth = 110, gap = 4;

    std::vector<Tab> tabs;
    std::vector<juce::Rectangle<int>> tabRects;
    juce::Rectangle<int> addRect;
    int active = 0, hoverTab = -1, hoverClose = -1;
    bool hoverAdd = false;

    juce::Rectangle<int> closeRect (int i) const
    {
        const auto& r = tabRects[(size_t) i];
        return { r.getRight() - closeSize - 6, r.getCentreY() - closeSize / 2, closeSize, closeSize };
    }

    void layoutTabs()
    {
        auto area = getLocalBounds().withTrimmedBottom (4);
        const int count = juce::jmax (1, (int) tabs.size());
        const int addW = area.getHeight();
        const int width = juce::jlimit (minTabWidth, maxTabWidth, (area.getWidth() - addW - gap * count) / count);
        tabRects.clear();
        int x = area.getX();
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            tabRects.push_back ({ x, area.getY(), width, area.getHeight() });
            x += width + gap;
        }
        addRect = { x, area.getY(), addW, area.getHeight() };
    }

    void updateHover (juce::Point<int> p)
    {
        int tab = -1, close = -1;
        for (int i = 0; i < (int) tabs.size(); ++i)
            if (tabRects[(size_t) i].contains (p))
            {
                tab = i;
                if (closeRect (i).contains (p))
                    close = i;
            }
        const bool add = addRect.contains (p);
        if (tab != hoverTab || close != hoverClose || add != hoverAdd)
        {
            hoverTab = tab;
            hoverClose = close;
            hoverAdd = add;
            setTooltip (add ? "New project (Ctrl+N)" : (close >= 0 ? "Close this project" : juce::String()));
            repaint();
        }
    }
};
} // namespace pointwave
