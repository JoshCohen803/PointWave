#include "ui/Icons.h"

namespace pointwave
{
namespace
{
// Icons are drawn on a 24-unit grid and scaled to fit.
struct Pen
{
    juce::Graphics& g;
    juce::Rectangle<float> r;
    float stroke;

    juce::Point<float> p (float x, float y) const { return { r.getX() + x / 24.0f * r.getWidth(), r.getY() + y / 24.0f * r.getHeight() }; }
    float u (float v) const { return v / 24.0f * r.getWidth(); }

    void stroked (const juce::Path& path) const
    {
        g.strokePath (path, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void line (float x1, float y1, float x2, float y2) const
    {
        juce::Path path;
        path.startNewSubPath (p (x1, y1));
        path.lineTo (p (x2, y2));
        stroked (path);
    }

    void poly (std::initializer_list<juce::Point<float>> pts, bool close = false) const
    {
        juce::Path path;
        bool first = true;
        for (auto pt : pts)
        {
            if (first) path.startNewSubPath (p (pt.x, pt.y));
            else       path.lineTo (p (pt.x, pt.y));
            first = false;
        }
        if (close)
            path.closeSubPath();
        stroked (path);
    }

    // A filled triangle with softened corners.
    void tri (float x1, float y1, float x2, float y2, float x3, float y3) const
    {
        juce::Path path;
        path.addTriangle (p (x1, y1), p (x2, y2), p (x3, y3));
        g.fillPath (path.createPathWithRoundedCorners (u (1.6f)));
    }

    void roundRect (float x, float y, float w, float h, float corner, bool fill) const
    {
        const auto a = p (x, y), b = p (x + w, y + h);
        juce::Rectangle<float> box (a, b);
        if (fill) g.fillRoundedRectangle (box, u (corner));
        else      g.drawRoundedRectangle (box, u (corner), stroke);
    }

    void arc (float cx, float cy, float radius, float fromDeg, float toDeg) const
    {
        juce::Path path;
        const auto c = p (cx, cy);
        path.addCentredArc (c.x, c.y, u (radius), u (radius), 0.0f,
                            juce::degreesToRadians (fromDeg), juce::degreesToRadians (toDeg), true);
        stroked (path);
    }
};
} // namespace

void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour)
{
    const auto s = juce::jmin (area.getWidth(), area.getHeight());
    const Pen pen { g, area.withSizeKeepingCentre (s, s), juce::jmax (1.4f, s / 12.0f) };
    g.setColour (colour);

    switch (icon)
    {
        case Icon::play:        pen.tri (7.0f, 4.5f, 19.5f, 12.0f, 7.0f, 19.5f); break;
        case Icon::pause:       pen.roundRect (6.0f, 5.0f, 4.0f, 14.0f, 1.2f, true); pen.roundRect (14.0f, 5.0f, 4.0f, 14.0f, 1.2f, true); break;
        case Icon::stop:        pen.roundRect (6.0f, 6.0f, 12.0f, 12.0f, 2.2f, true); break;
        case Icon::record:      { const auto c = pen.p (12.0f, 12.0f); const auto rad = pen.u (6.5f); g.fillEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad); break; }
        case Icon::rewind:      pen.tri (12.0f, 6.0f, 12.0f, 18.0f, 3.0f, 12.0f); pen.tri (21.0f, 6.0f, 21.0f, 18.0f, 12.0f, 12.0f); break;
        case Icon::fastForward: pen.tri (3.0f, 6.0f, 12.0f, 12.0f, 3.0f, 18.0f); pen.tri (12.0f, 6.0f, 21.0f, 12.0f, 12.0f, 18.0f); break;
        case Icon::toStart:     pen.roundRect (5.0f, 6.0f, 2.6f, 12.0f, 1.0f, true); pen.tri (19.0f, 6.0f, 19.0f, 18.0f, 9.0f, 12.0f); break;
        case Icon::toEnd:       pen.tri (5.0f, 6.0f, 15.0f, 12.0f, 5.0f, 18.0f); pen.roundRect (16.4f, 6.0f, 2.6f, 12.0f, 1.0f, true); break;

        case Icon::loop:
            pen.poly ({ { 17.0f, 4.0f }, { 20.0f, 7.0f }, { 17.0f, 10.0f } });
            pen.poly ({ { 4.0f, 11.0f }, { 4.0f, 10.0f }, { 7.0f, 7.0f }, { 20.0f, 7.0f } });
            pen.poly ({ { 7.0f, 20.0f }, { 4.0f, 17.0f }, { 7.0f, 14.0f } });
            pen.poly ({ { 20.0f, 13.0f }, { 20.0f, 14.0f }, { 17.0f, 17.0f }, { 4.0f, 17.0f } });
            break;

        case Icon::zoomIn:
        case Icon::zoomOut:
            g.drawEllipse (juce::Rectangle<float> (pen.p (3.5f, 3.5f), pen.p (17.5f, 17.5f)), pen.stroke);
            pen.line (15.5f, 15.5f, 20.5f, 20.5f);
            pen.line (7.5f, 10.5f, 13.5f, 10.5f);
            if (icon == Icon::zoomIn)
                pen.line (10.5f, 7.5f, 10.5f, 13.5f);
            break;

        case Icon::zoomFit:
            pen.poly ({ { 8.0f, 4.0f }, { 4.0f, 4.0f }, { 4.0f, 8.0f } });
            pen.poly ({ { 16.0f, 4.0f }, { 20.0f, 4.0f }, { 20.0f, 8.0f } });
            pen.poly ({ { 4.0f, 16.0f }, { 4.0f, 20.0f }, { 8.0f, 20.0f } });
            pen.poly ({ { 20.0f, 16.0f }, { 20.0f, 20.0f }, { 16.0f, 20.0f } });
            pen.line (8.5f, 12.0f, 15.5f, 12.0f);
            break;

        case Icon::render:
            // Arrow up out of a tray
            pen.poly ({ { 4.0f, 14.0f }, { 4.0f, 19.5f }, { 20.0f, 19.5f }, { 20.0f, 14.0f } });
            pen.line (12.0f, 15.0f, 12.0f, 4.0f);
            pen.poly ({ { 7.5f, 8.5f }, { 12.0f, 4.0f }, { 16.5f, 8.5f } });
            break;

        case Icon::envelope:
            // A ramp: low, rising, high, with point handles
            pen.poly ({ { 3.0f, 17.0f }, { 8.0f, 17.0f }, { 16.0f, 7.0f }, { 21.0f, 7.0f } });
            for (auto pt : { juce::Point<float> { 8.0f, 17.0f }, juce::Point<float> { 16.0f, 7.0f } })
            {
                const auto c = pen.p (pt.x, pt.y);
                const auto rad = pen.u (2.4f);
                g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
            }
            break;

        case Icon::open:
            pen.poly ({ { 3.0f, 18.0f }, { 3.0f, 6.0f }, { 9.0f, 6.0f }, { 11.0f, 8.0f }, { 19.0f, 8.0f }, { 19.0f, 10.5f } });
            pen.poly ({ { 3.0f, 18.0f }, { 6.0f, 11.0f }, { 21.5f, 11.0f }, { 18.5f, 18.0f } }, true);
            break;

        case Icon::save:
            pen.poly ({ { 5.0f, 4.0f }, { 16.0f, 4.0f }, { 20.0f, 8.0f }, { 20.0f, 20.0f }, { 4.0f, 20.0f }, { 4.0f, 4.0f } }, true);
            pen.poly ({ { 8.0f, 4.0f }, { 8.0f, 9.0f }, { 15.0f, 9.0f }, { 15.0f, 4.0f } });
            pen.roundRect (8.0f, 13.0f, 8.0f, 7.0f, 1.0f, false);
            break;

        case Icon::undo:
            pen.poly ({ { 8.0f, 5.0f }, { 4.0f, 9.0f }, { 8.0f, 13.0f } });
            pen.arc (13.0f, 14.0f, 5.0f, -90.0f, 180.0f);
            pen.line (4.0f, 9.0f, 13.0f, 9.0f);
            break;

        case Icon::redo:
            pen.poly ({ { 16.0f, 5.0f }, { 20.0f, 9.0f }, { 16.0f, 13.0f } });
            pen.arc (11.0f, 14.0f, 5.0f, 90.0f, -180.0f);
            pen.line (20.0f, 9.0f, 11.0f, 9.0f);
            break;

        case Icon::spectrogram:
        {
            const float heights[] = { 0.45f, 0.8f, 0.6f, 0.95f, 0.5f };
            for (int i = 0; i < 5; ++i)
            {
                const auto h = 15.0f * heights[i];
                g.setColour (colour.withMultipliedAlpha (0.45f + 0.11f * (float) i));
                pen.roundRect (3.5f + (float) i * 3.6f, 19.5f - h, 2.4f, h, 1.0f, true);
            }
            break;
        }

        case Icon::waveform:
        {
            const float heights[] = { 4.0f, 10.0f, 16.0f, 8.0f, 13.0f, 5.0f };
            for (int i = 0; i < 6; ++i)
                pen.line (4.0f + (float) i * 3.2f, 12.0f - heights[i] * 0.5f, 4.0f + (float) i * 3.2f, 12.0f + heights[i] * 0.5f);
            break;
        }

        case Icon::multitrack:
            pen.roundRect (3.0f, 4.5f, 11.0f, 4.0f, 1.5f, true);
            pen.roundRect (8.0f, 10.0f, 13.0f, 4.0f, 1.5f, true);
            pen.roundRect (5.0f, 15.5f, 9.0f, 4.0f, 1.5f, true);
            break;

        case Icon::close:
            pen.line (6.5f, 6.5f, 17.5f, 17.5f);
            pen.line (17.5f, 6.5f, 6.5f, 17.5f);
            break;

        case Icon::check:
            pen.poly ({ { 5.5f, 12.5f }, { 10.0f, 17.0f }, { 18.5f, 7.0f } });
            break;

        case Icon::volume:
            pen.poly ({ { 4.0f, 9.5f }, { 8.0f, 9.5f }, { 13.0f, 5.0f }, { 13.0f, 19.0f }, { 8.0f, 14.5f }, { 4.0f, 14.5f } }, true);
            pen.line (16.5f, 9.0f, 16.5f, 15.0f);
            pen.line (19.5f, 6.5f, 19.5f, 17.5f);
            break;

        case Icon::plus:
            pen.line (12.0f, 5.0f, 12.0f, 19.0f);
            pen.line (5.0f, 12.0f, 19.0f, 12.0f);
            break;

        case Icon::settings:
        {
            // Sliders ("mixer") rather than a gear: settings for an audio app.
            pen.line (4.0f, 7.0f, 20.0f, 7.0f);
            pen.line (4.0f, 17.0f, 20.0f, 17.0f);
            g.setColour (colour);
            const auto k1 = juce::Rectangle<float> (pen.u (6.0f), pen.u (6.0f)).withCentre (pen.p (9.0f, 7.0f));
            const auto k2 = juce::Rectangle<float> (pen.u (6.0f), pen.u (6.0f)).withCentre (pen.p (15.0f, 17.0f));
            g.fillEllipse (k1);
            g.fillEllipse (k2);
            break;
        }
    }
}
} // namespace pointwave
