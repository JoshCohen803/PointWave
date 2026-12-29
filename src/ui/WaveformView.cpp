#include "ui/WaveformView.h"
#include "ui/WheelZoom.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
constexpr int overviewHeight = 48;
constexpr int rulerHeight = 26;
constexpr int scrollHeight = 12;
constexpr int dbScaleWidth = 46;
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

    gainBar.onChange = [this] (float db) { if (onSelectionGain) onSelectionGain (db); };
    gainBar.onApply = [this] { if (onSelectionGainApply) onSelectionGainApply(); };
    gainBar.onCancel = [this] { if (onSelectionGainCancel) onSelectionGainCancel(); };
    addChildComponent (gainBar);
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
    r.removeFromTop (10);
    scrollBar.setBounds (r.removeFromBottom (scrollHeight).withTrimmedRight (dbScaleWidth).reduced (6, 0));
    r.removeFromBottom (4);
    rulerArea = r.removeFromBottom (rulerHeight);
    dbArea = r.removeFromRight (dbScaleWidth);
    wavesArea = r;
    rulerArea.setWidth (wavesArea.getWidth());

    documentChanged();
}

juce::Rectangle<int> WaveformView::laneBounds (int channel) const
{
    const int numChannels = doc != nullptr && doc->isReady() ? juce::jmax (1, doc->data->numChannels) : 1;
    const int gap = 2;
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
    repaint (x - 9, wavesArea.getY(), 19, wavesArea.getHeight()); // line, glow and the head marker

    const auto ox = overviewArea.getX()
                  + juce::roundToInt ((double) sample / (double) doc->getNumSamples() * overviewArea.getWidth());
    repaint (ox - 2, overviewArea.getY(), 5, overviewArea.getHeight());
}

// --- Painting ------------------------------------------------------------------------

// Puts the volume bar over the visible part of the selection, near the top of the lanes, or
// hides it (no selection, still dragging it out, envelope mode, or the file can't be edited).
// Called from paint, which runs whenever the selection or the view changes.
void WaveformView::layoutGainBar()
{
    const bool show = doc != nullptr && doc->isReady() && doc->hasSelection() && dragMode != DragMode::select
                      && ! envelopeMode && canAdjustSelection != nullptr && canAdjustSelection();
    if (! show)
    {
        if (gainBar.isVisible() && ! gainBar.isAdjusting())
            gainBar.setVisible (false);
        return;
    }

    const auto parts = doc->selections();
    const auto x0 = juce::jmax ((float) wavesArea.getX(), xForSample ((double) parts.front().start));
    const auto x1 = juce::jmin ((float) wavesArea.getRight(), xForSample ((double) parts.back().end));
    if (x1 - x0 < 1.0f)
    {
        gainBar.setVisible (false);   // the selection is scrolled out of view
        return;
    }

    const int w = juce::jmin (SelectionGainBar::preferredWidth, wavesArea.getWidth() - 16);
    const int x = juce::jlimit (wavesArea.getX() + 8, wavesArea.getRight() - 8 - w, juce::roundToInt ((x0 + x1) * 0.5f) - w / 2);
    const juce::Rectangle<int> bounds (x, wavesArea.getY() + 30, w, SelectionGainBar::preferredHeight);
    if (gainBar.getBounds() != bounds)
        gainBar.setBounds (bounds);
    gainBar.showGain (doc->hasSelectionGain() ? doc->selectionGainDb : 0.0f);
    if (! gainBar.isVisible())
        gainBar.setVisible (true);
}

void WaveformView::paint (juce::Graphics& g)
{
    g.fillAll (theme::windowBg);
    layoutGainBar();

    if (doc == nullptr || ! doc->isReady())
    {
        paintEmpty (g);
        return;
    }

    paintOverview (g);

    // Lanes, scale and ruler sit together in one rounded card.
    const auto card = wavesArea.getUnion (dbArea).getUnion (rulerArea).toFloat();
    {
        const juce::Graphics::ScopedSaveState state (g);
        juce::Path shape;
        shape.addRoundedRectangle (card, theme::radiusLarge);
        g.reduceClipRegion (shape);
        g.setColour (theme::panelBg);
        g.fillRect (card);

        for (int ch = 0; ch < doc->data->numChannels; ++ch)
        {
            if (spectrogram)
                paintSpectrogramLane (g, ch, laneBounds (ch));
            else
                paintLane (g, ch, laneBounds (ch));
        }
        paintMarkers (g);

        if (spectrogram)
            paintFrequencyScale (g, dbArea);
        else
            paintDbScale (g, dbArea);
        paintRuler (g);
    }
    g.setColour (theme::border);
    g.drawRoundedRectangle (card.reduced (0.5f), theme::radiusLarge, 1.0f);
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

    for (const auto& part : doc->selections())
    {
        const auto x1 = xForSample ((double) part.start), x2 = xForSample ((double) part.end);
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
    g.setFont (theme::uiFont (11.5f));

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
    const auto card = wavesArea.getUnion (dbArea).getUnion (rulerArea).withTop (overviewArea.getY()).toFloat();
    g.setColour (theme::waveBg);
    g.fillRoundedRectangle (card, theme::radiusLarge);
    g.setColour (theme::border);
    g.drawRoundedRectangle (card.reduced (0.5f), theme::radiusLarge, 1.0f);

    juce::String title = "Drop audio here";
    juce::String detail = juce::String (juce::CharPointer_UTF8 ("WAV, MP3, FLAC, M4A and more  \xc2\xb7  or press Ctrl+O to open"));
    if (doc != nullptr && doc->error.isNotEmpty())
    {
        title = "Couldn't open " + doc->file.getFileName();
        detail = doc->error + ". The details are saved: Help > Report a Problem > Copy Details.";
    }
    else if (doc != nullptr)
    {
        title = "Loading " + doc->file.getFileName();
        detail = juce::String (juce::roundToInt (doc->loadProgress.load() * 100.0f)) + "%";
    }

    auto centre = card.toNearestInt().withSizeKeepingCentre (juce::jmin (640, card.toNearestInt().getWidth() - 40), 90);

    // Dashed drop zone outline
    const auto zone = card.reduced (24.0f);
    juce::Path outline;
    outline.addRoundedRectangle (zone, theme::radiusLarge);
    juce::Path dashed;
    const float dashes[] = { 8.0f, 6.0f };
    juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
    g.setColour (theme::textDim.withAlpha (0.35f));
    g.fillPath (dashed);

    g.setColour (theme::text);
    g.setFont (theme::semiboldFont (22.0f));
    g.drawText (title, centre.removeFromTop (36), juce::Justification::centred, true);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (15.0f));
    g.drawFittedText (detail, centre, juce::Justification::centredTop, 3, 1.0f);
}

void WaveformView::paintOverview (juce::Graphics& g)
{
    const auto& data = *doc->data;
    const auto area = overviewArea;
    const auto areaF = area.toFloat();
    const auto n = (double) data.numSamples;

    const juce::Graphics::ScopedSaveState state (g);
    juce::Path shape;
    shape.addRoundedRectangle (areaF, theme::radius);
    g.reduceClipRegion (shape);

    g.setColour (theme::overviewBg);
    g.fillRect (area);

    const auto cy = (float) area.getCentreY();
    const auto half = (float) area.getHeight() * 0.5f - 4.0f;
    const auto clip = g.getClipBounds().getIntersection (area);

    juce::Path columns;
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
        columns.addRectangle ((float) x, y1, 1.6f, juce::jmax (1.0f, y2 - y1));
    }
    auto grad = theme::waveGradient (cy, half, false);
    grad.multiplyOpacity (0.75f);
    g.setGradientFill (grad);
    g.fillPath (columns);

    // Visible range: dim everything outside it and outline the window.
    const auto vx1 = (float) area.getX() + (float) (doc->viewStart / n) * (float) area.getWidth();
    const auto vx2 = (float) area.getX() + (float) ((doc->viewStart + visibleSamples()) / n) * (float) area.getWidth();
    g.setColour (theme::windowBg.withAlpha (0.55f));
    g.fillRect (juce::Rectangle<float> (areaF.getX(), areaF.getY(), vx1 - areaF.getX(), areaF.getHeight()));
    g.fillRect (juce::Rectangle<float> (vx2, areaF.getY(), areaF.getRight() - vx2, areaF.getHeight()));

    const auto window = juce::Rectangle<float> (vx1, areaF.getY(), juce::jmax (6.0f, vx2 - vx1), areaF.getHeight()).reduced (1.0f);
    g.setColour (theme::accent.withAlpha (0.10f));
    g.fillRoundedRectangle (window, theme::radius - 1.0f);
    g.setColour (theme::accent);
    g.drawRoundedRectangle (window, theme::radius - 1.0f, 1.5f);

    g.setColour (theme::marker);
    for (auto& m : doc->markers.items)
        g.fillRect ((float) area.getX() + (float) ((double) m.position / n) * (float) area.getWidth(), (float) area.getY(), 1.0f, (float) area.getHeight());

    if (playhead >= 0)
    {
        g.setColour (theme::playhead);
        g.fillRect ((float) area.getX() + (float) ((double) playhead / n) * (float) area.getWidth(),
                    (float) area.getY(), 1.5f, (float) area.getHeight());
    }

    g.setColour (theme::border);
    g.drawRoundedRectangle (areaF.reduced (0.5f), theme::radius, 1.0f);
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

    // Every selected part (Ctrl+drag adds parts), as pixel ranges left to right.
    std::vector<std::pair<float, float>> selXs;
    for (const auto& part : doc->selections())
    {
        const auto x1 = xForSample ((double) part.start), x2 = xForSample ((double) part.end);
        selXs.emplace_back (x1, x2);
        g.setColour (theme::waveBgSel);
        g.fillRect (juce::Rectangle<float> (x1, (float) lane.getY(), juce::jmax (1.0f, x2 - x1), (float) lane.getHeight()));
    }
    size_t selIndex = 0;
    auto inSelection = [&selXs, &selIndex] (float x)
    {
        while (selIndex < selXs.size() && x >= selXs[selIndex].second)
            ++selIndex;
        return selIndex < selXs.size() && x >= selXs[selIndex].first;
    };

    const auto cy = (float) lane.getCentreY();
    const auto half = (float) lane.getHeight() * 0.5f - 6.0f;

    // dB grid
    g.setColour (theme::grid);
    for (const auto& mark : dbMarks)
    {
        g.drawHorizontalLine (juce::roundToInt (cy - mark.gain * half), (float) lane.getX(), (float) lane.getRight());
        g.drawHorizontalLine (juce::roundToInt (cy + mark.gain * half), (float) lane.getX(), (float) lane.getRight());
    }
    g.setColour (theme::gridStrong);
    g.drawHorizontalLine (juce::roundToInt (cy), (float) lane.getX(), (float) lane.getRight());

    const auto clip = g.getClipBounds();

    if (spp >= 1.0)
    {
        // Filled min/max column per pixel, drawn with a vertical gradient (bright core, deeper edges).
        juce::Path normal, selected;
        const auto env = doc->heardEnvelope();   // with a pending gain-bar change
        size_t envHint = 0;
        for (int x = clip.getX(); x < clip.getRight(); ++x)
        {
            const auto s0 = doc->viewStart + (double) (x - wavesArea.getX()) * spp;
            if (s0 >= (double) n)
                break;
            if (s0 < 0.0)
                continue;
            const auto a = (juce::int64) s0;
            const auto b = juce::jmax ((juce::int64) (s0 + spp), a + 1);
            auto mm = data.getMinMax (channel, a, b);
            if (! env.isEmpty())
            {
                const auto gain = env.gainAt (s0, envHint);
                mm.lo *= gain;
                mm.hi *= gain;
            }

            const bool inSel = hasSel && inSelection ((float) x);
            const auto y1 = cy - mm.hi * half, y2 = cy - mm.lo * half;
            (inSel ? selected : normal).addRectangle ((float) x, y1, 1.6f, juce::jmax (1.0f, y2 - y1));
        }
        g.setGradientFill (theme::waveGradient (cy, half, false));
        g.fillPath (normal);
        if (! selected.isEmpty())
        {
            g.setGradientFill (theme::waveGradient (cy, half, true));
            g.fillPath (selected);
        }
    }
    else
    {
        // Zoomed in past one sample per pixel: draw the actual sample curve.
        const auto first = juce::jmax<juce::int64> (0, sampleForX ((float) clip.getX()) - 2);
        const auto last  = juce::jmin<juce::int64> (n - 1, sampleForX ((float) clip.getRight()) + 2);
        const float* samples = data.buffer.getReadPointer (channel);
        const auto heard = doc->heardEnvelope();

        juce::Path path;
        for (auto s = first; s <= last; ++s)
        {
            const juce::Point<float> p (xForSample ((double) s), cy - samples[s] * heard.gainAt ((double) s) * half);
            if (s == first) path.startNewSubPath (p);
            else            path.lineTo (p);
        }
        g.setColour (theme::wave);
        g.strokePath (path, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (spp < 0.15)
        {
            g.setColour (theme::waveCore);
            for (auto s = first; s <= last; ++s)
                g.fillEllipse (xForSample ((double) s) - 2.5f, cy - samples[s] * half - 2.5f, 5.0f, 5.0f);
        }
    }

    g.setColour (theme::accent.withAlpha (0.9f));
    for (const auto& [x1, x2] : selXs)
    {
        g.fillRect (x1 - 0.5f, (float) lane.getY(), 1.0f, (float) lane.getHeight());
        g.fillRect (x2 - 0.5f, (float) lane.getY(), 1.0f, (float) lane.getHeight());
    }

    paintEnvelope (g, lane);
    paintLaneOverlays (g, channel, lane);
}

void WaveformView::paintLaneOverlays (juce::Graphics& g, int channel, juce::Rectangle<int> lane)
{
    // Channel pill: L / R for stereo, M for mono, a number otherwise.
    const int numChannels = doc->data->numChannels;
    juce::String name = numChannels == 1 ? "M" : numChannels == 2 ? (channel == 0 ? "L" : "R")
                                                                  : juce::String (channel + 1);
    const auto pill = juce::Rectangle<float> ((float) lane.getX() + 8.0f, (float) lane.getY() + 8.0f, 24.0f, 20.0f);
    g.setColour (theme::panelBg.withAlpha (0.85f));
    g.fillRoundedRectangle (pill, theme::radiusSmall);
    g.setColour (theme::textDim);
    g.setFont (theme::semiboldFont (12.0f));
    g.drawText (name, pill, juce::Justification::centred);

    // Edit cursor (dashed) and playhead (solid).
    const auto cursorX = xForSample ((double) doc->cursor);
    g.setColour (theme::cursor);
    for (float y = (float) lane.getY(); y < (float) lane.getBottom(); y += 7.0f)
        g.fillRect (std::floor (cursorX), y, 1.0f, 4.0f);

    if (playhead >= 0)
    {
        const auto x = xForSample ((double) playhead);
        g.setColour (theme::playhead.withAlpha (0.25f));
        g.fillRect (x - 2.0f, (float) lane.getY(), 5.0f, (float) lane.getHeight());
        g.setColour (theme::playhead);
        g.fillRect (x - 0.5f, (float) lane.getY(), 2.0f, (float) lane.getHeight());

        if (channel == 0)
        {
            juce::Path head;
            head.addTriangle (x - 6.0f, (float) lane.getY(), x + 7.0f, (float) lane.getY(), x + 0.5f, (float) lane.getY() + 8.0f);
            g.fillPath (head);
        }
    }
}

void WaveformView::paintDbScale (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (theme::panelBg);
    g.fillRect (area);
    g.setColour (theme::border);
    g.drawVerticalLine (area.getX(), (float) area.getY(), (float) area.getBottom());

    g.setFont (theme::uiFont (11.5f));

    for (int ch = 0; ch < doc->data->numChannels; ++ch)
    {
        const auto lane = laneBounds (ch);
        const auto cy = (float) lane.getCentreY();
        const auto half = (float) lane.getHeight() * 0.5f - 6.0f;

        auto drawMark = [&] (float y, const char* text)
        {
            g.setColour (theme::gridStrong);
            g.drawHorizontalLine (juce::roundToInt (y), (float) area.getX(), (float) area.getX() + 5.0f);
            g.setColour (theme::textDim);
            // Keep the label inside its own lane so neighbouring lanes' labels don't collide.
            const auto textY = juce::jlimit (lane.getY(), lane.getBottom() - 14, juce::roundToInt (y) - 7);
            g.drawText (text, area.getX() + 8, textY, area.getWidth() - 12, 14, juce::Justification::centredLeft);
        };

        // Top half from +0 down, bottom half mirrored, skipping labels that would overlap.
        float lastY = -100.0f;
        for (const auto& mark : dbMarks)
        {
            const auto y = cy - mark.gain * half;
            if (y - lastY >= 14.0f) { drawMark (y, mark.label); lastY = y; }
        }
        drawMark (cy, "-inf");
        lastY = cy;
        for (auto it = std::rbegin (dbMarks); it != std::rend (dbMarks); ++it)
        {
            const auto y = cy + it->gain * half;
            if (y - lastY >= 14.0f) { drawMark (y, it->label); lastY = y; }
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
    g.fillRect (area.withRight (dbArea.getRight()));
    g.setColour (theme::border);
    g.drawHorizontalLine (area.getY(), (float) area.getX(), (float) dbArea.getRight());

    const auto sr = doc->getSampleRate();
    const auto pxPerSecond = sr / doc->samplesPerPixel;

    static constexpr double steps[] = { 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30,
                                        60, 120, 300, 600, 900, 1800, 3600 };
    double step = steps[std::size (steps) - 1];
    for (auto s : steps)
        if (s * pxPerSecond >= 110.0) { step = s; break; }

    const int decimals = step < 0.01 ? 3 : step < 0.1 ? 2 : step < 1.0 ? 1 : 0;
    const int minorDivisions = (step / 5.0) * pxPerSecond >= 10.0 ? 5 : 2;

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area);
    g.setFont (theme::uiFont (12.0f));

    const auto startSeconds = doc->viewStart / sr;
    const auto endSeconds = (doc->viewStart + visibleSamples()) / sr;

    for (auto k = (juce::int64) std::floor (startSeconds / step); (double) k * step <= endSeconds + step; ++k)
    {
        const auto t = (double) k * step;
        const auto x = xForSample (t * sr);

        g.setColour (theme::textDim.withAlpha (0.6f));
        g.fillRect (x, (float) area.getY() + 1.0f, 1.0f, 8.0f);
        g.setColour (theme::gridStrong);
        for (int m = 1; m < minorDivisions; ++m)
        {
            const auto mx = xForSample ((t + step * m / minorDivisions) * sr);
            g.fillRect (mx, (float) area.getY() + 1.0f, 1.0f, 4.0f);
        }

        g.setColour (theme::textDim);
        g.drawText (formatTimeShort (t, decimals), juce::roundToInt (x) + 4, area.getY() + 2, 90, area.getHeight() - 2,
                    juce::Justification::centredLeft);
    }
}

// --- Volume envelope -----------------------------------------------------------------

void WaveformView::setEnvelopeMode (bool on)
{
    envelopeMode = on;
    envDragIndex = -1;
    repaint();
}

float WaveformView::envelopeYForGain (float gain, juce::Rectangle<int> lane) const
{
    // On the waveform's own amplitude scale: full volume on the +0 line, silence at the centre.
    // This is the upper line; the lower one mirrors it.
    const auto half = (float) lane.getHeight() * 0.5f - envelopeMargin;
    return (float) lane.getCentreY() - juce::jlimit (0.0f, Envelope::maxGain, gain) * half;
}

float WaveformView::envelopeGainForY (float y, juce::Rectangle<int> lane) const
{
    const auto half = juce::jmax (1.0f, (float) lane.getHeight() * 0.5f - envelopeMargin);
    auto gain = juce::jlimit (0.0f, Envelope::maxGain, std::abs ((float) lane.getCentreY() - y) / half);
    if (gain > 0.985f) gain = 1.0f;   // snap to full volume
    if (gain < 0.01f)  gain = 0.0f;   // and to silence
    return gain;
}

int WaveformView::laneAt (juce::Point<int> p) const
{
    if (doc == nullptr || ! doc->isReady() || ! wavesArea.contains (p))
        return -1;
    for (int ch = 0; ch < doc->data->numChannels; ++ch)
        if (laneBounds (ch).contains (p))
            return ch;
    return -1;
}

int WaveformView::envelopePointAt (juce::Point<int> p) const
{
    const int ch = laneAt (p);
    if (ch < 0)
        return -1;
    const auto lane = laneBounds (ch);
    const auto& pts = doc->envelope.points;
    int best = -1;
    float bestDist = 8.0f;
    for (int i = 0; i < (int) pts.size(); ++i)
    {
        const auto px = xForSample ((double) pts[(size_t) i].sample);
        const auto py = envelopeYForGain (pts[(size_t) i].gain, lane);
        const auto mirrored = 2.0f * (float) lane.getCentreY() - py;
        const auto d = juce::jmin (juce::Point<float> (px, py).getDistanceFrom (p.toFloat()),
                                   juce::Point<float> (px, mirrored).getDistanceFrom (p.toFloat()));
        if (d < bestDist) { bestDist = d; best = i; }
    }
    return best;
}

bool WaveformView::isNearEnvelopeLine (juce::Point<int> p) const
{
    const int ch = laneAt (p);
    if (ch < 0)
        return false;
    const auto lane = laneBounds (ch);
    const auto y = envelopeYForGain (doc->envelope.gainAt ((double) sampleForX ((float) p.x)), lane);
    const auto mirrored = 2.0f * (float) lane.getCentreY() - y;
    return std::abs (y - (float) p.y) <= 7.0f || std::abs (mirrored - (float) p.y) <= 7.0f;
}

void WaveformView::paintEnvelope (juce::Graphics& g, juce::Rectangle<int> lane)
{
    const auto& env = doc->envelope;
    if (env.isEmpty() && ! envelopeMode)
        return;

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (lane);

    const auto colour = theme::envelope;
    const float alpha = envelopeMode ? 1.0f : 0.6f;
    const auto cy = (float) lane.getCentreY();
    const auto x0 = (float) lane.getX(), x1 = (float) lane.getRight();

    // The upper line, straight between points and flat before the first / after the last.
    juce::Path upper;
    upper.startNewSubPath (x0, envelopeYForGain (env.gainAt ((double) sampleForX (x0)), lane));
    for (const auto& p : env.points)
    {
        const auto x = xForSample ((double) p.sample);
        if (x > x0 && x < x1)
            upper.lineTo (x, envelopeYForGain (p.gain, lane));
    }
    upper.lineTo (x1, envelopeYForGain (env.gainAt ((double) sampleForX (x1)), lane));

    juce::Path lower (upper);
    lower.applyTransform (juce::AffineTransform::verticalFlip (2.0f * cy));

    // Shade what the envelope turns down (outside the lines).
    if (! env.isEmpty())
    {
        juce::Path shade (upper);
        shade.lineTo (x1, (float) lane.getY());
        shade.lineTo (x0, (float) lane.getY());
        shade.closeSubPath();
        juce::Path shadeLow (shade);
        shadeLow.applyTransform (juce::AffineTransform::verticalFlip (2.0f * cy));
        g.setColour (colour.withAlpha (0.07f * alpha));
        g.fillPath (shade);
        g.fillPath (shadeLow);
    }

    g.setColour (colour.withAlpha (alpha));
    const juce::PathStrokeType stroke (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.strokePath (upper, stroke);
    g.strokePath (lower, stroke);

    for (int i = 0; i < (int) env.points.size(); ++i)
    {
        const auto& p = env.points[(size_t) i];
        const auto x = xForSample ((double) p.sample);
        if (x < x0 - 8.0f || x > x1 + 8.0f)
            continue;
        const auto y = envelopeYForGain (p.gain, lane);
        const bool hot = i == envDragIndex || i == envHoverIndex;
        const float r = hot ? 6.0f : 4.5f;
        for (auto py : { y, 2.0f * cy - y })
        {
            g.setColour (theme::waveBg);
            g.fillEllipse (x - r - 1.5f, py - r - 1.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
            g.setColour (colour.withAlpha (alpha));
            g.fillEllipse (x - r, py - r, r * 2.0f, r * 2.0f);
        }

        if (i == envDragIndex)
        {
            const auto db = p.gain <= 0.0f ? juce::String ("-inf dB")
                                           : juce::String (juce::Decibels::gainToDecibels (p.gain), 1) + " dB";
            const auto text = db + "   " + formatTimeShort ((double) p.sample / doc->getSampleRate(), 2);
            g.setFont (theme::semiboldFont (12.5f));
            const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 16.0f;
            auto bubble = juce::Rectangle<float> (x + 10.0f, y - 30.0f, w, 22.0f);
            if (bubble.getRight() > x1) bubble.setX (x - 10.0f - w);
            if (bubble.getY() < (float) lane.getY()) bubble.setY (y + 10.0f);
            g.setColour (theme::menuBg);
            g.fillRoundedRectangle (bubble, theme::radiusSmall);
            g.setColour (theme::text);
            g.drawText (text, bubble, juce::Justification::centred);
        }
    }
}

bool WaveformView::envelopeMouseDown (const juce::MouseEvent& e)
{
    if (! envelopeMode || spectrogram)
        return false;

    const auto p = e.getPosition();
    const int ch = laneAt (p);
    if (ch < 0)
        return false;

    int index = envelopePointAt (p);

    // Right-click or double-click on a point removes it.
    if (index >= 0 && (e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2))
    {
        envBefore = doc->envelope;
        doc->envelope.points.erase (doc->envelope.points.begin() + index);
        envHoverIndex = -1;
        envelopeChanged ("Delete Envelope Point");
        return true;
    }
    if (e.mods.isPopupMenu())
        return true;

    if (index < 0)
    {
        if (! isNearEnvelopeLine (p))
            return false;
        // Click on the line: add a point there, keeping the level where it was.
        envBefore = doc->envelope;
        const auto s = juce::jlimit<juce::int64> (0, doc->getNumSamples(), sampleForX ((float) p.x));
        index = doc->envelope.add (s, doc->envelope.gainAt ((double) s));
        envAdded = true;
    }
    else
    {
        envBefore = doc->envelope;
        envAdded = false;
    }

    envDragIndex = index;
    envDragLane = ch;
    dragMode = DragMode::envelope;
    repaint();
    if (onEnvelopeChanging != nullptr)
        onEnvelopeChanging();
    return true;
}

void WaveformView::envelopeMouseDrag (const juce::MouseEvent& e)
{
    auto& pts = doc->envelope.points;
    if (! juce::isPositiveAndBelow (envDragIndex, (int) pts.size()))
        return;

    // Move between the neighbouring points (never past them), and up/down for the level.
    const auto lo = envDragIndex > 0 ? pts[(size_t) envDragIndex - 1].sample : (juce::int64) 0;
    const auto hi = envDragIndex + 1 < (int) pts.size() ? pts[(size_t) envDragIndex + 1].sample : doc->getNumSamples();
    auto& point = pts[(size_t) envDragIndex];
    if (! e.mods.isShiftDown()) // Shift: change only the level
        point.sample = juce::jlimit (lo, hi, sampleForX ((float) e.x));
    point.gain = envelopeGainForY ((float) e.y, laneBounds (envDragLane));

    repaint();
    if (onEnvelopeChanging != nullptr)
        onEnvelopeChanging();
}

void WaveformView::envelopeChanged (const juce::String& name)
{
    repaint();
    if (onEnvelopeEdited != nullptr && ! (doc->envelope == envBefore))
        onEnvelopeEdited (name, envBefore);
}

// --- Mouse ---------------------------------------------------------------------------

// --- Markers -------------------------------------------------------------------------

juce::Rectangle<float> WaveformView::markerFlag (int index) const
{
    const auto& m = doc->markers.items[(size_t) index];
    const auto label = juce::String (index + 1) + "  " + m.name;
    const auto width = juce::jlimit (24.0f, 180.0f, juce::GlyphArrangement::getStringWidth (theme::semiboldFont (12.5f), label) + 14.0f);
    const auto x = std::floor (xForSample ((double) m.position));
    return { x, (float) wavesArea.getY() + 3.0f, width, 20.0f };
}

int WaveformView::markerFlagAt (juce::Point<int> p) const
{
    if (doc == nullptr || ! doc->isReady() || ! wavesArea.contains (p))
        return -1;
    // Later flags are drawn on top, so look from the last one back.
    for (int i = doc->markers.size(); --i >= 0;)
    {
        const auto flag = markerFlag (i);
        if (flag.expanded (2.0f, 1.0f).contains (p.toFloat()) || (std::abs ((float) p.x - flag.getX()) <= 3.0f && (float) p.y <= flag.getBottom() + 4.0f))
            return i;
    }
    return -1;
}

void WaveformView::paintMarkers (juce::Graphics& g)
{
    if (doc->markers.isEmpty())
        return;

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (wavesArea);
    g.setFont (theme::semiboldFont (12.5f));

    for (int i = 0; i < doc->markers.size(); ++i)
    {
        const auto flag = markerFlag (i);
        if (flag.getX() > (float) wavesArea.getRight() + 1.0f || flag.getRight() < (float) wavesArea.getX())
            continue;

        const bool active = i == markerDragIndex;
        g.setColour (theme::marker.withAlpha (active ? 1.0f : 0.85f));
        g.fillRect (flag.getX(), (float) wavesArea.getY(), active ? 2.0f : 1.0f, (float) wavesArea.getHeight());

        // A flag with a square corner on the line, rounded on the other side.
        juce::Path shape;
        shape.addRoundedRectangle (flag.getX(), flag.getY(), flag.getWidth(), flag.getHeight(), 4.0f, 4.0f, false, true, false, true);
        g.setColour (theme::marker);
        g.fillPath (shape);
        g.setColour (juce::Colour (0xff10261f));
        const auto& m = doc->markers.items[(size_t) i];
        g.drawText (juce::String (i + 1) + "  " + m.name, flag.withTrimmedLeft (6.0f).withTrimmedRight (6.0f),
                    juce::Justification::centredLeft, true);
    }

    // Keep the edit cursor visible on top of a marker line (it sits on one after jumping to it).
    const auto cursorX = std::floor (xForSample ((double) doc->cursor));
    g.setColour (theme::cursor);
    for (float y = (float) wavesArea.getY(); y < (float) wavesArea.getBottom(); y += 7.0f)
        g.fillRect (cursorX, y, 1.0f, 4.0f);
}

bool WaveformView::markerMouseDown (const juce::MouseEvent& e)
{
    const int index = markerFlagAt (e.getPosition());
    if (index < 0)
        return false;

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Rename Marker...");
        menu.addItem (2, "Delete Marker");
        juce::Component::SafePointer<WaveformView> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                            [safe, index] (int result)
                            {
                                auto* self = safe.getComponent();
                                if (self == nullptr)
                                    return;
                                if (result == 1 && self->onMarkerRename)
                                    self->onMarkerRename (index);
                                else if (result == 2 && self->onMarkerDelete)
                                    self->onMarkerDelete (index);
                            });
        return true;
    }

    if (e.getNumberOfClicks() >= 2)
    {
        if (onMarkerRename)
            onMarkerRename (index);
        return true;
    }

    dragMode = DragMode::marker;
    markerDragIndex = index;
    markersBefore = doc->markers;
    dragMoved = false;
    return true;
}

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

    if (markerMouseDown (e))
        return;

    if (envelopeMouseDown (e))
        return;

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
    addingPart = e.mods.isCtrlDown() && ! e.mods.isShiftDown();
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

    if (dragMode == DragMode::envelope)
    {
        envelopeMouseDrag (e);
        return;
    }

    if (dragMode == DragMode::marker)
    {
        if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 3)
            return;
        dragMoved = true;
        const auto position = juce::jlimit<juce::int64> (0, doc->getNumSamples(), sampleForX ((float) e.x));
        markerDragIndex = doc->markers.move (markerDragIndex, position);
        repaint();
        return;
    }

    if (dragMode == DragMode::overview)
    {
        centreOverviewAt (e.x);
        return;
    }

    if (dragMode != DragMode::select)
        return;

    if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 3)
        return;
    if (! dragMoved)
    {
        // Ctrl+drag keeps what was selected and adds this part; a plain drag starts afresh.
        if (addingPart && doc->hasSelection())
            doc->extraSel.push_back ({ doc->selStart, doc->selEnd });
        else if (! addingPart)
            doc->extraSel.clear();
    }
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
    if (dragMode == DragMode::marker)
    {
        dragMode = DragMode::none;
        const int index = markerDragIndex;
        markerDragIndex = -1;
        if (dragMoved)
        {
            if (onMarkersEdited)
                onMarkersEdited ("Move Marker", markersBefore);
        }
        else if (doc != nullptr && juce::isPositiveAndBelow (index, doc->markers.size()))
        {
            const auto position = doc->markers.items[(size_t) index].position;
            doc->clearSelection();
            doc->cursor = position;
            if (onCursorSet != nullptr)
                onCursorSet (position);
        }
        repaint();
        return;
    }

    if (dragMode == DragMode::envelope)
    {
        dragMode = DragMode::none;
        envDragIndex = -1;
        envelopeChanged (envAdded ? "Add Envelope Point" : "Move Envelope Point");
        return;
    }

    if (dragMode == DragMode::select && ! dragMoved && doc != nullptr && doc->isReady())
    {
        doc->clearSelection();
        doc->cursor = dragAnchor;
        repaint();
        if (onCursorSet != nullptr)
            onCursorSet (dragAnchor);
    }
    const bool selected = dragMode == DragMode::select;
    dragMode = DragMode::none;
    if (selected)
        repaint();   // shows the volume bar over the new selection
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    if (markerFlagAt (e.getPosition()) >= 0)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    if (envelopeMode && ! spectrogram && doc != nullptr && doc->isReady())
    {
        const int hover = envelopePointAt (e.getPosition());
        if (hover != envHoverIndex)
        {
            envHoverIndex = hover;
            repaint (wavesArea);
        }
        if (hover >= 0)
        {
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            return;
        }
        if (isNearEnvelopeLine (e.getPosition()))
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            return;
        }
    }

    const bool overWaves = wavesArea.contains (e.getPosition()) || rulerArea.contains (e.getPosition());
    setMouseCursor (overWaves && doc != nullptr && doc->isReady() ? juce::MouseCursor::IBeamCursor
                                                                  : juce::MouseCursor::NormalCursor);
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (doc == nullptr || ! doc->isReady())
        return;

    // The wheel zooms around the mouse when over the waveform (no Ctrl needed). Shift+wheel,
    // a sideways wheel/touchpad swipe, or the wheel over the overview strip scrolls instead.
    const bool horizontalGesture = std::abs (wheel.deltaX) > std::abs (wheel.deltaY);
    const bool overWaves = ! overviewArea.contains (e.getPosition());

    if (overWaves && ! e.mods.isShiftDown() && ! horizontalGesture)
    {
        if (wheel.deltaY == 0.0f)
            return;
        const auto x = (float) juce::jlimit (wavesArea.getX(), wavesArea.getRight(), e.x);
        const auto anchor = doc->viewStart + (double) (x - (float) wavesArea.getX()) * doc->samplesPerPixel;
        setZoom (doc->samplesPerPixel * zoomFactorForWheel (wheel.deltaY), anchor, x);
        return;
    }

    const auto delta = horizontalGesture ? wheel.deltaX : wheel.deltaY;
    doc->viewStart -= (double) delta * visibleSamples() * 0.5;
    clampView();
    updateScrollBar();
    repaint();
}
} // namespace pointwave
