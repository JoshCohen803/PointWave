#pragma once

#include "audio/AudioDocument.h"
#include "ui/SpectrogramRenderer.h"
#include "ui/Theme.h"

namespace pointwave
{
// The main editor view: overview strip, one lane per channel with a dB scale,
// time ruler and horizontal scrollbar. View/selection state lives in the document.
class WaveformView final : public juce::Component,
                           private juce::ScrollBar::Listener
{
public:
    WaveformView();
    ~WaveformView() override;

    void setDocument (std::shared_ptr<AudioDocument> doc);
    void documentChanged(); // call after the document finishes loading

    // -1 hides the playhead. Follows it by paging the view while playing.
    void setPlayhead (juce::int64 sample);

    void zoomIn();
    void zoomOut();
    void zoomToFit();
    void zoomToSelection();
    void scrollByPages (double pages);
    void ensureVisible (juce::int64 sample);

    void setSpectrogram (bool shouldShow);
    bool isSpectrogram() const noexcept { return spectrogram; }

    std::function<void (juce::int64)> onCursorSet;   // single click: move cursor/playhead
    std::function<void()> onSelectionChanged;        // drag-select or select-all

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class DragMode { none, select, overview };

    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;

    void paintOverview (juce::Graphics&);
    void paintLane (juce::Graphics&, int channel, juce::Rectangle<int> lane);
    void paintDbScale (juce::Graphics&, juce::Rectangle<int> area);
    void paintSpectrogramLane (juce::Graphics&, int channel, juce::Rectangle<int> lane);
    void paintFrequencyScale (juce::Graphics&, juce::Rectangle<int> area);
    void paintLaneOverlays (juce::Graphics&, int channel, juce::Rectangle<int> lane);
    void paintRuler (juce::Graphics&);
    void paintEmpty (juce::Graphics&);

    juce::Rectangle<int> laneBounds (int channel) const;
    double getFitSamplesPerPixel() const;
    double visibleSamples() const;
    float xForSample (double sample) const;
    juce::int64 sampleForX (float x) const;
    void setZoom (double samplesPerPixel, double anchorSample, float anchorX);
    void clampView();
    void updateScrollBar();
    void repaintPlayhead (juce::int64 sample);
    void centreOverviewAt (int x);

    std::shared_ptr<AudioDocument> doc;
    juce::int64 playhead = -1;

    juce::Rectangle<int> overviewArea, wavesArea, dbArea, rulerArea;
    juce::ScrollBar scrollBar { false };

    DragMode dragMode = DragMode::none;
    juce::int64 dragAnchor = 0;
    bool dragMoved = false;

    bool spectrogram = false;
    std::unique_ptr<SpectrogramRenderer> spectro;
    SpectrogramRenderer::Result spectroResult;
    SpectrogramRenderer::View spectroRequested;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
} // namespace pointwave
