#include "ui/WaveformView.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
constexpr int overviewHeight = 36;
constexpr int rulerHeight = 20;
constexpr int scrollHeight = 14;
constexpr int dbScaleWidth = 38;
constexpr double minSamplesPerPixel = 0.02;

struct DbMark
{
    float gain;
    const char* label;
};
constexpr DbMark dbMarks[] = { { 1.0f, "+0" }, { 0.708f, "-3" }, { 0.501f, "-6" }, { 0.251f, "-12" } };
} // namespace

WaveformView::WaveformView()
{
    scrollBar.setAutoHide (false);
    scrollBar.addListener (this);
    scrollBar.setWantsKeyboardFocus (false);
    addAndMakeVisible (scrollBar);
    setWantsKeyboardFocus (false);
}

WaveformView::~WaveformView()
{
    scrollBar.removeListener (this);
}

void WaveformView::setDocument (std::shared_ptr<AudioDocument> newDoc)
{
    doc = std::move (newDoc);
    playhead = -1;
    documentChanged();
}

void WaveformView::documentChanged()
{
    if (doc != nullptr && doc->isReady())
    {
        if (doc->fitToWindow)
        {
            doc->samplesPerPixel = getFitSamplesPerPixel();
            doc->viewStart = 0.0;
        }
        clampView();
    }
    updateScrollBar();
    repaint();
}

// --- Geometry ------------------------------------------------------------------------

void WaveformView::resized()
{
    auto r = getLocalBounds();
    overviewArea = r.removeFromTop (overviewHeight);
    r.removeFromTop (2);
    scrollBar.setBounds (r.removeFromBottom (scrollHeight).withTrimmedRight (dbScaleWidth));
    rulerArea = r.removeFromBottom (rulerHeight);
    dbArea = r.removeFromRight (dbScaleWidth);
    wavesArea = r;
    rulerArea.setWidth (wavesArea.getWidth());

    documentChanged();
}

juce::Rectangle<int> WaveformView::laneBounds (int channel) const
{
    const int numChannels = doc != nullptr && doc->isReady() ? juce::jmax (1, doc->data->numChannels) : 1;
    const int gap = 1;
    const int laneH = (wavesArea.getHeight() - gap * (numChannels - 1)) / numChannels;
    return { wavesArea.getX(), wavesArea.getY() + channel * (laneH + gap), wavesArea.getWidth(), laneH };
}

double WaveformView::getFitSamplesPerPixel() const
{
    if (doc == nullptr || ! doc->isReady() || wavesArea.getWidth() <= 0)
        return 1.0;
    return juce::jmax (minSamplesPerPixel, (double) doc->getNumSamples() / (double) wavesArea.getWidth());
}

double WaveformView::visibleSamples() const
{
    return doc != nullptr ? (double) wavesArea.getWidth() * doc->samplesPerPixel : 0.0;
}

float WaveformView::xForSample (double sample) const
{
    return (float) wavesArea.getX() + (float) ((sample - doc->viewStart) / doc->samplesPerPixel);
}

juce::int64 WaveformView::sampleForX (float x) const
{
    const auto s = doc->viewStart + (double) (x - (float) wavesArea.getX()) * doc->samplesPerPixel;
    return juce::jlimit<juce::int64> (0, doc->getNumSamples(), (juce::int64) std::llround (s));
}

void WaveformView::clampView()
{
    if (doc == nullptr || ! doc->isReady())
        return;
    const auto maxStart = juce::jmax (0.0, (double) doc->getNumSamples() - visibleSamples());
    doc->viewStart = juce::jlimit (0.0, maxStart, doc->viewStart);
}

void WaveformView::updateScrollBar()
{
    if (doc == nullptr || ! doc->isReady())
    {
        scrollBar.setRangeLimits (0.0, 1.0, juce::dontSendNotification);
        scrollBar.setCurrentRange (0.0, 1.0, juce::dontSendNotification);
        return;
    }
    scrollBar.setRangeLimits (0.0, (double) doc->getNumSamples(), juce::dontSendNotification);
    scrollBar.setCurrentRange (doc->viewStart, visibleSamples(), juce::dontSendNotification);
}

void WaveformView::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    if (doc == nullptr || ! doc->isReady())
        return;
    doc->viewStart = newRangeStart;
    clampView();
    repaint();
}

// --- Zoom ----------------------------------------------------------------------------

void WaveformView::setZoom (double samplesPerPixel, double anchorSample, float anchorX)
{
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto fit = getFitSamplesPerPixel();
    doc->samplesPerPixel = juce::jlimit (minSamplesPerPixel, fit, samplesPerPixel);
    doc->fitToWindow = doc->samplesPerPixel >= fit * 0.999;
    doc->viewStart = anchorSample - (double) (anchorX - (float) wavesArea.getX()) * doc->samplesPerPixel;
    clampView();
    updateScrollBar();
    repaint();
}

void WaveformView::zoomIn()
{
    if (doc == nullptr || ! doc->isReady())
        return;

    double anchor = (double) doc->cursor;
    if (doc->hasSelection())
        anchor = 0.5 * (double) (doc->selStart + doc->selEnd);
    else if (playhead >= 0)
        anchor = (double) playhead;

    auto x = xForSample (anchor);
    if (x < (float) wavesArea.getX() || x > (float) wavesArea.getRight())
        x = (float) wavesArea.getCentreX();

    setZoom (doc->samplesPerPixel * 0.5, anchor, x);
}

void WaveformView::zoomOut()
{
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto centreX = (float) wavesArea.getCentreX();
    setZoom (doc->samplesPerPixel * 2.0, (double) sampleForX (centreX), centreX);
}

void WaveformView::zoomToFit()
{
    if (doc == nullptr)
        return;
    doc->fitToWindow = true;
    documentChanged();
}

void WaveformView::zoomToSelection()
{
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection() || wavesArea.getWidth() <= 0)
        return;

    const auto length = (double) (doc->selEnd - doc->selStart);
    setZoom (length / (double) wavesArea.getWidth(), (double) doc->selStart, (float) wavesArea.getX());
}

void WaveformView::scrollByPages (double pages)
{
    if (doc == nullptr || ! doc->isReady())
        return;

    doc->viewStart += pages * visibleSamples();
    clampView();
    updateScrollBar();
    repaint();
}

void WaveformView::ensureVisible (juce::int64 sample)
{
    if (doc == nullptr || ! doc->isReady())
        return;
    if ((double) sample < doc->viewStart || (double) sample > doc->viewStart + visibleSamples())
    {
        doc->viewStart = (double) sample - visibleSamples() * 0.5;
        clampView();
        updateScrollBar();
    }
    repaint();
}

// --- Playhead ------------------------------------------------------------------------

void WaveformView::setPlayhead (juce::int64 sample)
{
    if (sample == playhead)
        return;

    const auto old = playhead;
    playhead = sample;

    if (doc == nullptr || ! doc->isReady())
        return;

    // Page the view to follow playback, like ocenaudio.
    if (sample >= 0 && ! doc->fitToWindow && dragMode == DragMode::none)
    {
        const auto vis = visibleSamples();
        if ((double) sample < doc->viewStart || (double) sample >= doc->viewStart + vis)
        {
            doc->viewStart = (double) sample - vis * 0.02;
            clampView();
            updateScrollBar();
            repaint();
            return;
        }
    }

    repaintPlayhead (old);
    repaintPlayhead (sample);
}

void WaveformView::repaintPlayhead (juce::int64 sample)
{
    if (sample < 0 || doc == nullptr || ! doc->isReady())
        return;

    const auto x = juce::roundToInt (xForSample ((double) sample));
    repaint (x - 2, wavesArea.getY(), 5, wavesArea.getHeight());

    const auto ox = overviewArea.getX()
                  + juce::roundToInt ((double) sample / (double) doc->getNumSamples() * overviewArea.getWidth());
    repaint (ox - 2, overviewArea.getY(), 5, overviewArea.getHeight());
}

// --- Painting ------------------------------------------------------------------------

void WaveformView::paint (juce::Graphics& g)
{
    g.fillAll (theme::windowBg);

    if (doc == nullptr || ! doc->isReady())
    {
        paintEmpty (g);
        return;
    }

    paintOverview (g);
    for (int ch = 0; ch < doc->data->numChannels; ++ch)
    {
        if (spectrogram)
            paintSpectrogramLane (g, ch, laneBounds (ch));
        else
            paintLane (g, ch, laneBounds (ch));
    }

    if (spectrogram)
        paintFrequencyScale (g, dbArea);
    else
        paintDbScale (g, dbArea);
    paintRuler (g);
}

// --- Spectrogram ---------------------------------------------------------------------

void WaveformView::setSpectrogram (bool shouldShow)
{
    if (spectrogram == shouldShow)
        return;

    spectrogram = shouldShow;
    if (spectrogram && spectro == nullptr)
    {
        spectro = std::make_unique<SpectrogramRenderer>();
        spectro->onRendered = [this] (SpectrogramRenderer::Result result)
        {
            spectroResult = std::move (result);
            repaint (wavesArea);
        };
    }
    repaint();
}

void WaveformView::paintSpectrogramLane (juce::Graphics& g, int channel, juce::Rectangle<int> lane)
{
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (lane);

    // Ask for a render of exactly what is on screen (the renderer drops stale requests).
    const SpectrogramRenderer::View current { doc->data, doc->viewStart, doc->samplesPerPixel,
                                              wavesArea.getWidth(), lane.getHeight() };
    if (! (current == spectroRequested))
    {
        spectroRequested = current;
        spectro->request (current);
    }

    g.setColour (juce::Colours::black);
    g.fillRect (lane);

    // Draw the latest render, stretched to fit while a fresh one is being made.
    const auto& shown = spectroResult.view;
    if (shown.data == doc->data && juce::isPositiveAndBelow (channel, (int) spectroResult.channels.size()))
    {
        const auto x = xForSample (shown.viewStart);
        const auto w = (float) (shown.width * shown.samplesPerPixel / doc->samplesPerPixel);
        g.drawImage (spectroResult.channels[(size_t) channel],
                     juce::Rectangle<float> (x, (float) lane.getY(), w, (float) lane.getHeight()),
                     juce::RectanglePlacement::stretchToFit);
    }

    if (doc->hasSelection())
    {
        const auto x1 = xForSample ((double) doc->selStart), x2 = xForSample ((double) doc->selEnd);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float> (x1, (float) lane.getY(), juce::jmax (1.0f, x2 - x1), (float) lane.getHeight()));
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.drawVerticalLine (juce::roundToInt (x1), (float) lane.getY(), (float) lane.getBottom());
        g.drawVerticalLine (juce::roundToInt (x2), (float) lane.getY(), (float) lane.getBottom());
    }

    paintLaneOverlays (g, channel, lane);
}

void WaveformView::paintFrequencyScale (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (theme::panelBg);
    g.fillRect (area);
    g.setColour (theme::border);
    g.drawVerticalLine (area.getX(), (float) area.getY(), (float) area.getBottom());
    g.setFont (theme::uiFont (10.0f));

    const auto sr = doc->getSampleRate();
    static constexpr double marks[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };

    for (int ch = 0; ch < doc->data->numChannels; ++ch)
    {
        const auto lane = laneBounds (ch);
        float lastY = 1.0e9f;

        for (auto f : marks)
        {
            if (f >= sr * 0.5)
                break;

            const auto y = (float) lane.getY() + SpectrogramRenderer::yForFrequency (f, sr, (float) lane.getHeight());
            if (lastY - y < 12.0f)
                continue;
            lastY = y;

            g.setColour (theme::textDim);
            g.drawHorizontalLine (juce::roundToInt (y), (float) area.getX(), (float) area.getX() + 4.0f);
            g.setColour (theme::text);
            const auto text = f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f);
            const auto textY = juce::jlimit (lane.getY(), lane.getBottom() - 12, juce::roundToInt (y) - 6);
            g.drawText (text, area.getX() + 6, textY, area.getWidth() - 8, 12, juce::Justification::centredLeft);
        }

        if (ch > 0)
        {
            g.setColour (theme::border);
            g.drawHorizontalLine (lane.getY() - 1, (float) area.getX(), (float) area.getRight());
        }
    }
}

void WaveformView::paintEmpty (juce::Graphics& g)
{
    g.setColour (theme::overviewBg);
    g.fillRect (overviewArea);
    g.setColour (theme::waveBg);
    g.fillRect (wavesArea);

    juce::String message = "Drop WAV or MP3 files here, or press Ctrl+O to open";
    if (doc != nullptr && doc->error.isNotEmpty())
        message = "Couldn't open " + doc->file.getFileName() + ": " + doc->error;
    else if (doc != nullptr)
        message = "Loading " + doc->file.getFileName() + "...  "
                + juce::String (juce::roundToInt (doc->loadProgress.load() * 100.0f)) + "%";

    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.setFont (theme::uiFont (15.0f));
    g.drawText (message, wavesArea.reduced (20), juce::Justification::centred, true);
}

void WaveformView::paintOverview (juce::Graphics& g)
{
    const auto& data = *doc->data;
    const auto area = overviewArea;
    const auto n = (double) data.numSamples;

    g.setColour (theme::overviewBg);
    g.fillRect (area);

    const auto cy = (float) area.getCentreY();
    const auto half = (float) area.getHeight() * 0.5f - 2.0f;
    const auto clip = g.getClipBounds().getIntersection (area);

    g.setColour (theme::wave.withAlpha (0.85f));
    for (int x = clip.getX(); x < clip.getRight(); ++x)
    {
        const auto s0 = (juce::int64) ((double) (x - area.getX()) / area.getWidth() * n);
        const auto s1 = (juce::int64) ((double) (x - area.getX() + 1) / area.getWidth() * n);

        MinMax mm { 1.0f, -1.0f };
        for (int ch = 0; ch < data.numChannels; ++ch)
        {
            const auto m = data.getMinMax (ch, s0, juce::jmax (s1, s0 + 1));
            mm.lo = juce::jmin (mm.lo, m.lo);
            mm.hi = juce::jmax (mm.hi, m.hi);
        }
        if (mm.hi < mm.lo)
            continue;
        const auto y1 = cy - mm.hi * half, y2 = cy - mm.lo * half;
        g.fillRect ((float) x, y1, 1.0f, juce::jmax (1.0f, y2 - y1));
    }

    // Visible range: darken everything outside it.
    const auto vx1 = (float) area.getX() + (float) (doc->viewStart / n) * (float) area.getWidth();
    const auto vx2 = (float) area.getX() + (float) ((doc->viewStart + visibleSamples()) / n) * (float) area.getWidth();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (juce::Rectangle<float> ((float) area.getX(), (float) area.getY(), vx1 - (float) area.getX(), (float) area.getHeight()));
    g.fillRect (juce::Rectangle<float> (vx2, (float) area.getY(), (float) area.getRight() - vx2, (float) area.getHeight()));
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.drawRect (juce::Rectangle<float> (vx1, (float) area.getY(), juce::jmax (2.0f, vx2 - vx1), (float) area.getHeight()), 1.0f);

    if (playhead >= 0)
    {
        g.setColour (theme::playhead);
        g.fillRect ((float) area.getX() + (float) ((double) playhead / n) * (float) area.getWidth(),
                    (float) area.getY(), 1.0f, (float) area.getHeight());
    }
}

void WaveformView::paintLane (juce::Graphics& g, int channel, juce::Rectangle<int> lane)
{
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (lane);

    const auto& data = *doc->data;
    const auto n = data.numSamples;
    const auto spp = doc->samplesPerPixel;
    const bool hasSel = doc->hasSelection();

    g.setColour (theme::waveBg);
    g.fillRect (lane);

    float selX1 = 0.0f, selX2 = 0.0f;
    if (hasSel)
    {
        selX1 = xForSample ((double) doc->selStart);
        selX2 = xForSample ((double) doc->selEnd);
        g.setColour (theme::waveBgSel);
        g.fillRect (juce::Rectangle<float> (selX1, (float) lane.getY(), juce::jmax (1.0f, selX2 - selX1), (float) lane.getHeight()));
    }

    const auto cy = (float) lane.getCentreY();
    const auto half = (float) lane.getHeight() * 0.5f - 2.0f;

    // dB grid
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    for (const auto& mark : dbMarks)
    {
        g.drawHorizontalLine (juce::roundToInt (cy - mark.gain * half), (float) lane.getX(), (float) lane.getRight());
        g.drawHorizontalLine (juce::roundToInt (cy + mark.gain * half), (float) lane.getX(), (float) lane.getRight());
    }
    g.setColour (juce::Colours::white.withAlpha (0.22f));
    g.drawHorizontalLine (juce::roundToInt (cy), (float) lane.getX(), (float) lane.getRight());

    const auto clip = g.getClipBounds();

    if (spp >= 1.0)
    {
        // Filled min/max column per pixel.
        for (int x = clip.getX(); x < clip.getRight(); ++x)
        {
            const auto s0 = doc->viewStart + (double) (x - wavesArea.getX()) * spp;
            if (s0 >= (double) n)
                break;
            const auto a = (juce::int64) s0;
            const auto b = juce::jmax ((juce::int64) (s0 + spp), a + 1);
            const auto mm = data.getMinMax (channel, a, b);

            const bool inSel = hasSel && (float) x >= selX1 && (float) x < selX2;
            g.setColour (inSel ? theme::waveSel : theme::wave);

            const auto y1 = cy - mm.hi * half, y2 = cy - mm.lo * half;
            g.fillRect ((float) x, y1, 1.0f, juce::jmax (1.0f, y2 - y1));
        }
    }
    else
    {
        // Zoomed in past one sample per pixel: draw the actual sample curve.
        const auto first = juce::jmax<juce::int64> (0, sampleForX ((float) clip.getX()) - 2);
        const auto last  = juce::jmin<juce::int64> (n - 1, sampleForX ((float) clip.getRight()) + 2);
        const float* samples = data.buffer.getReadPointer (channel);

        juce::Path path;
        for (auto s = first; s <= last; ++s)
        {
            const juce::Point<float> p (xForSample ((double) s), cy - samples[s] * half);
            if (s == first) path.startNewSubPath (p);
            else            path.lineTo (p);
        }
        g.setColour (theme::wave);
        g.strokePath (path, juce::PathStrokeType (1.5f));

        if (spp < 0.15)
            for (auto s = first; s <= last; ++s)
                g.fillEllipse (xForSample ((double) s) - 2.0f, cy - samples[s] * half - 2.0f, 4.0f, 4.0f);
    }

    paintLaneOverlays (g, channel, lane);
}

void WaveformView::paintLaneOverlays (juce::Graphics& g, int channel, juce::Rectangle<int> lane)
{
    // Channel label
    auto label = juce::Rectangle<int> (lane.getX() + 4, lane.getY() + 4, 24, 15);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (label);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.setFont (theme::uiFont (10.5f, true));
    g.drawText ("#" + juce::String (channel), label, juce::Justification::centred);

    // Edit cursor (dashed) and playhead (solid).
    const auto cursorX = xForSample ((double) doc->cursor);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    for (float y = (float) lane.getY(); y < (float) lane.getBottom(); y += 6.0f)
        g.fillRect (std::floor (cursorX), y, 1.0f, 3.0f);

    if (playhead >= 0)
    {
        g.setColour (theme::playhead);
        g.fillRect (xForSample ((double) playhead) - 0.5f, (float) lane.getY(), 2.0f, (float) lane.getHeight());
    }
}

void WaveformView::paintDbScale (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (theme::panelBg);
    g.fillRect (area);
    g.setColour (theme::border);
    g.drawVerticalLine (area.getX(), (float) area.getY(), (float) area.getBottom());

    g.setFont (theme::uiFont (10.0f));

    for (int ch = 0; ch < doc->data->numChannels; ++ch)
    {
        const auto lane = laneBounds (ch);
        const auto cy = (float) lane.getCentreY();
        const auto half = (float) lane.getHeight() * 0.5f - 2.0f;

        auto drawMark = [&] (float y, const char* text)
        {
            g.setColour (theme::textDim);
            g.drawHorizontalLine (juce::roundToInt (y), (float) area.getX(), (float) area.getX() + 4.0f);
            g.setColour (theme::text);
            // Keep the label inside its own lane so neighbouring lanes' labels don't collide.
            const auto textY = juce::jlimit (lane.getY(), lane.getBottom() - 12, juce::roundToInt (y) - 6);
            g.drawText (text, area.getX() + 6, textY, area.getWidth() - 8, 12, juce::Justification::centredLeft);
        };

        // Top half from +0 down, bottom half mirrored, skipping labels that would overlap.
        float lastY = -100.0f;
        for (const auto& mark : dbMarks)
        {
            const auto y = cy - mark.gain * half;
            if (y - lastY >= 11.0f) { drawMark (y, mark.label); lastY = y; }
        }
        drawMark (cy, "-inf");
        lastY = cy;
        for (auto it = std::rbegin (dbMarks); it != std::rend (dbMarks); ++it)
        {
            const auto y = cy + it->gain * half;
            if (y - lastY >= 11.0f) { drawMark (y, it->label); lastY = y; }
        }

        if (ch > 0)
        {
            g.setColour (theme::border);
            g.drawHorizontalLine (lane.getY() - 1, (float) area.getX(), (float) area.getRight());
        }
    }
}

void WaveformView::paintRuler (juce::Graphics& g)
{
    const auto area = rulerArea;
    g.setColour (theme::panelBg);
    g.fillRect (area.withRight (getWidth()));
    g.setColour (theme::border);
    g.drawHorizontalLine (area.getY(), 0.0f, (float) getWidth());

    const auto sr = doc->getSampleRate();
    const auto pxPerSecond = sr / doc->samplesPerPixel;

    static constexpr double steps[] = { 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30,
                                        60, 120, 300, 600, 900, 1800, 3600 };
    double step = steps[std::size (steps) - 1];
    for (auto s : steps)
        if (s * pxPerSecond >= 90.0) { step = s; break; }

    const int decimals = step < 0.01 ? 3 : step < 0.1 ? 2 : step < 1.0 ? 1 : 0;
    const int minorDivisions = (step / 5.0) * pxPerSecond >= 8.0 ? 5 : 2;

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area);
    g.setFont (theme::uiFont (10.5f));

    const auto startSeconds = doc->viewStart / sr;
    const auto endSeconds = (doc->viewStart + visibleSamples()) / sr;

    for (auto k = (juce::int64) std::floor (startSeconds / step); (double) k * step <= endSeconds + step; ++k)
    {
        const auto t = (double) k * step;
        const auto x = xForSample (t * sr);

        g.setColour (theme::textDim);
        g.fillRect (x, (float) area.getY() + 1.0f, 1.0f, 7.0f);
        for (int m = 1; m < minorDivisions; ++m)
        {
            const auto mx = xForSample ((t + step * m / minorDivisions) * sr);
            g.fillRect (mx, (float) area.getY() + 1.0f, 1.0f, 3.0f);
        }

        g.setColour (theme::text);
        g.drawText (formatTimeShort (t, decimals), juce::roundToInt (x) + 3, area.getY() + 3, 80, area.getHeight() - 3,
                    juce::Justification::centredLeft);
    }
}

// --- Mouse ---------------------------------------------------------------------------

void WaveformView::centreOverviewAt (int x)
{
    const auto n = (double) doc->getNumSamples();
    const auto centre = (double) (x - overviewArea.getX()) / overviewArea.getWidth() * n;
    doc->viewStart = centre - visibleSamples() * 0.5;
    clampView();
    updateScrollBar();
    repaint();
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto p = e.getPosition();

    if (overviewArea.contains (p))
    {
        dragMode = DragMode::overview;
        centreOverviewAt (p.x);
        return;
    }

    if (! wavesArea.contains (p) && ! rulerArea.contains (p))
        return;

    dragMode = DragMode::select;
    dragMoved = false;
    const auto s = sampleForX ((float) p.x);

    if (e.mods.isShiftDown())
    {
        // Shift+click extends the selection (or makes one from the cursor).
        if (doc->hasSelection())
            dragAnchor = std::abs (s - doc->selStart) < std::abs (s - doc->selEnd) ? doc->selEnd : doc->selStart;
        else
            dragAnchor = doc->cursor;

        dragMoved = true;
        mouseDrag (e);
    }
    else
    {
        dragAnchor = s;
    }
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (doc == nullptr || ! doc->isReady())
        return;

    if (dragMode == DragMode::overview)
    {
        centreOverviewAt (e.x);
        return;
    }

    if (dragMode != DragMode::select)
        return;

    if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 3)
        return;
    dragMoved = true;

    // Scroll when dragging past either edge.
    if (! doc->fitToWindow)
    {
        if (e.x > wavesArea.getRight())
            doc->viewStart += (e.x - wavesArea.getRight()) * doc->samplesPerPixel * 0.5;
        else if (e.x < wavesArea.getX())
            doc->viewStart -= (wavesArea.getX() - e.x) * doc->samplesPerPixel * 0.5;
        clampView();
        updateScrollBar();
    }

    const auto s = sampleForX ((float) e.x);
    doc->selStart = juce::jmin (dragAnchor, s);
    doc->selEnd = juce::jmax (dragAnchor, s);
    doc->cursor = doc->selStart;
    repaint();

    if (onSelectionChanged != nullptr)
        onSelectionChanged();
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::select && ! dragMoved && doc != nullptr && doc->isReady())
    {
        doc->clearSelection();
        doc->cursor = dragAnchor;
        repaint();
        if (onCursorSet != nullptr)
            onCursorSet (dragAnchor);
    }
    dragMode = DragMode::none;
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    const bool overWaves = wavesArea.contains (e.getPosition()) || rulerArea.contains (e.getPosition());
    setMouseCursor (overWaves && doc != nullptr && doc->isReady() ? juce::MouseCursor::IBeamCursor
                                                                  : juce::MouseCursor::NormalCursor);
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (doc == nullptr || ! doc->isReady())
        return;

    if (e.mods.isCommandDown())
    {
        // Ctrl+wheel zooms around the mouse position.
        if (wheel.deltaY == 0.0f)
            return;
        const auto x = (float) juce::jlimit (wavesArea.getX(), wavesArea.getRight(), e.x);
        const auto anchor = doc->viewStart + (double) (x - (float) wavesArea.getX()) * doc->samplesPerPixel;
        setZoom (doc->samplesPerPixel * (wheel.deltaY > 0.0f ? 0.8 : 1.25), anchor, x);
        return;
    }

    const auto delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
    doc->viewStart -= (double) delta * visibleSamples() * 0.5;
    clampView();
    updateScrollBar();
    repaint();
}
} // namespace pointwave
