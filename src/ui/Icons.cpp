#include "ui/Icons.h"

namespace pointwave
{
namespace
{
juce::Path triangle (float x, float y, float w, float h, bool pointRight)
{
    juce::Path p;
    if (pointRight)
        p.addTriangle (x, y, x + w, y + h * 0.5f, x, y + h);
    else
        p.addTriangle (x + w, y, x, y + h * 0.5f, x + w, y + h);
    return p;
}

void magnifier (juce::Graphics& g, juce::Rectangle<float> r, float stroke)
{
    const auto d = r.getWidth() * 0.66f;
    g.drawEllipse (r.getX(), r.getY(), d, d, stroke);
    g.drawLine (r.getX() + d * 0.85f, r.getY() + d * 0.85f, r.getRight(), r.getBottom(), stroke * 1.4f);
}
} // namespace

void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour)
{
    const auto s = juce::jmin (area.getWidth(), area.getHeight());
    auto r = area.withSizeKeepingCentre (s, s);
    const float stroke = juce::jmax (1.5f, s / 10.0f);

    g.setColour (colour);

    switch (icon)
    {
        case Icon::play:
            g.fillPath (triangle (r.getX() + s * 0.2f, r.getY() + s * 0.1f, s * 0.7f, s * 0.8f, true));
            break;

        case Icon::stop:
            g.fillRect (r.reduced (s * 0.18f));
            break;

        case Icon::rewind:
            g.fillPath (triangle (r.getX(), r.getY() + s * 0.2f, s * 0.5f, s * 0.6f, false));
            g.fillPath (triangle (r.getX() + s * 0.5f, r.getY() + s * 0.2f, s * 0.5f, s * 0.6f, false));
            break;

        case Icon::fastForward:
            g.fillPath (triangle (r.getX(), r.getY() + s * 0.2f, s * 0.5f, s * 0.6f, true));
            g.fillPath (triangle (r.getX() + s * 0.5f, r.getY() + s * 0.2f, s * 0.5f, s * 0.6f, true));
            break;

        case Icon::toStart:
            g.fillRect (r.getX() + s * 0.1f, r.getY() + s * 0.2f, s * 0.12f, s * 0.6f);
            g.fillPath (triangle (r.getX() + s * 0.25f, r.getY() + s * 0.2f, s * 0.6f, s * 0.6f, false));
            break;

        case Icon::toEnd:
            g.fillPath (triangle (r.getX() + s * 0.15f, r.getY() + s * 0.2f, s * 0.6f, s * 0.6f, true));
            g.fillRect (r.getX() + s * 0.78f, r.getY() + s * 0.2f, s * 0.12f, s * 0.6f);
            break;

        case Icon::loop:
        {
            auto box = r.reduced (s * 0.12f, s * 0.25f);
            juce::Path p;
            p.addRoundedRectangle (box, s * 0.15f);
            g.strokePath (p, juce::PathStrokeType (stroke));
            g.fillPath (triangle (box.getCentreX() - s * 0.05f, box.getY() - s * 0.15f, s * 0.25f, s * 0.3f, true));
            break;
        }

        case Icon::zoomIn:
        case Icon::zoomOut:
        {
            auto glass = r.reduced (s * 0.08f);
            magnifier (g, glass, stroke);
            const auto d = glass.getWidth() * 0.66f;
            const auto cx = glass.getX() + d * 0.5f, cy = glass.getY() + d * 0.5f, arm = d * 0.25f;
            g.drawLine (cx - arm, cy, cx + arm, cy, stroke);
            if (icon == Icon::zoomIn)
                g.drawLine (cx, cy - arm, cx, cy + arm, stroke);
            break;
        }

        case Icon::zoomFit:
        {
            auto box = r.reduced (s * 0.1f, s * 0.2f);
            g.drawLine (box.getX(), box.getY(), box.getX(), box.getBottom(), stroke);
            g.drawLine (box.getRight(), box.getY(), box.getRight(), box.getBottom(), stroke);
            const auto cy = box.getCentreY();
            g.drawLine (box.getX() + s * 0.12f, cy, box.getRight() - s * 0.12f, cy, stroke);
            g.fillPath (triangle (box.getX() + s * 0.1f, cy - s * 0.15f, s * 0.2f, s * 0.3f, false));
            g.fillPath (triangle (box.getRight() - s * 0.3f, cy - s * 0.15f, s * 0.2f, s * 0.3f, true));
            break;
        }

        case Icon::open:
        {
            auto box = r.reduced (s * 0.08f, s * 0.18f);
            juce::Path p;
            p.startNewSubPath (box.getX(), box.getBottom());
            p.lineTo (box.getX(), box.getY());
            p.lineTo (box.getX() + box.getWidth() * 0.4f, box.getY());
            p.lineTo (box.getX() + box.getWidth() * 0.5f, box.getY() + box.getHeight() * 0.15f);
            p.lineTo (box.getRight(), box.getY() + box.getHeight() * 0.15f);
            p.lineTo (box.getRight(), box.getBottom());
            p.closeSubPath();
            g.strokePath (p, juce::PathStrokeType (stroke, juce::PathStrokeType::mitered));
            break;
        }

        case Icon::spectrogram:
        {
            // A little grid of cells, brighter towards the bottom.
            auto box = r.reduced (s * 0.08f);
            const int rows = 4, cols = 5;
            const auto cw = box.getWidth() / (float) cols, chh = box.getHeight() / (float) rows;
            for (int row = 0; row < rows; ++row)
                for (int col = 0; col < cols; ++col)
                {
                    const float alpha = 0.25f + 0.75f * (float) ((row + col * 3) % 5 + row) / 8.0f;
                    g.setColour (colour.withMultipliedAlpha (juce::jmin (1.0f, alpha)));
                    g.fillRect (box.getX() + (float) col * cw + 0.5f, box.getY() + (float) row * chh + 0.5f, cw - 1.0f, chh - 1.0f);
                }
            break;
        }

        case Icon::close:
        {
            auto box = r.reduced (s * 0.15f);
            g.drawLine (box.getX(), box.getY(), box.getRight(), box.getBottom(), stroke);
            g.drawLine (box.getRight(), box.getY(), box.getX(), box.getBottom(), stroke);
            break;
        }

        case Icon::settings:
        {
            const auto c = r.getCentre();
            juce::Path gear;
            const int teeth = 8;
            for (int i = 0; i < teeth; ++i)
            {
                juce::Path tooth;
                tooth.addRectangle (-s * 0.08f, -s * 0.46f, s * 0.16f, s * 0.2f);
                tooth.applyTransform (juce::AffineTransform::rotation ((float) i * juce::MathConstants<float>::twoPi / (float) teeth)
                                          .translated (c.x, c.y));
                gear.addPath (tooth);
            }
            g.fillPath (gear);
            g.drawEllipse (juce::Rectangle<float> (s * 0.6f, s * 0.6f).withCentre (c), stroke * 1.6f);
            break;
        }
    }
}
} // namespace pointwave
