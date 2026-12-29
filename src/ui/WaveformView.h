#pragma once

#include "audio/AudioDocument.h"
#include "ui/SpectrogramRenderer.h"
#include "ui/SelectionGainBar.h"
#include "ui/Theme.h"
#include "edit/Envelope.h"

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

    // Volume envelope editing: click the line to add a point, drag points, double-click or
    // right-click a point to remove it. Shift+drag changes only the level.
    void setEnvelopeMode (bool on);
    bool isEnvelopeMode() const noexcept { return envelopeMode; }
    std::function<void()> onEnvelopeChanging;                                    // while dragging (to hear it live)
    std::function<void (const juce::String& name, const Envelope& before)> onEnvelopeEdited; // one undo step

    // Markers: a line and a flag along the top of the lanes. Click a flag to put the cursor there,
    // drag it to move the marker, double-click to rename, right-click for Rename and Delete.
    std::function<void (const juce::String& name, const MarkerList& before)> onMarkersEdited; // one undo step
    std::function<void (int index)> onMarkerRename;
    std::function<void (int index)> onMarkerDelete;

    // The volume bar over the selection (see SelectionGainBar). canAdjustSelection says whether
    // it may show (the file can be edited now); the others are its slider, check and X.
    std::function<bool()> canAdjustSelection;
    std::function<void (float db)> onSelectionGain;
    std::function<void()> onSelectionGainApply, onSelectionGainCancel;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class DragMode { none, select, overview, envelope, marker };

    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;

    void paintOverview (juce::Graphics&);
    void paintLane (juce::Graphics&, int channel, juce::Rectangle<int> lane);
    void paintDbScale (juce::Graphics&, juce::Rectangle<int> area);
    void paintSpectrogramLane (juce::Graphics&, int channel, juce::Rectangle<int> lane);
    void paintFrequencyScale (juce::Graphics&, juce::Rectangle<int> area);
    void paintLaneOverlays (juce::Graphics&, int channel, juce::Rectangle<int> lane);
    void paintRuler (juce::Graphics&);
    void paintEmpty (juce::Graphics&);
    void paintEnvelope (juce::Graphics&, juce::Rectangle<int> lane);
    void paintMarkers (juce::Graphics&);
    void layoutGainBar();
    juce::Rectangle<float> markerFlag (int index) const;
    int markerFlagAt (juce::Point<int>) const;
    bool markerMouseDown (const juce::MouseEvent&);

    float envelopeYForGain (float gain, juce::Rectangle<int> lane) const;
    float envelopeGainForY (float y, juce::Rectangle<int> lane) const;
    int laneAt (juce::Point<int>) const;
    int envelopePointAt (juce::Point<int>) const;
    bool isNearEnvelopeLine (juce::Point<int>) const;
    bool envelopeMouseDown (const juce::MouseEvent&);
    void envelopeMouseDrag (const juce::MouseEvent&);
    void envelopeChanged (const juce::String& name);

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
    bool addingPart = false;   // Ctrl+drag: add a part to the selection

    bool envelopeMode = false;
    int envDragIndex = -1, envHoverIndex = -1, envDragLane = 0;
    bool envAdded = false;
    int markerDragIndex = -1;
    MarkerList markersBefore;
    Envelope envBefore;
    static constexpr float envelopeMargin = 6.0f;

    SelectionGainBar gainBar;

    bool spectrogram = false;
    std::unique_ptr<SpectrogramRenderer> spectro;
    SpectrogramRenderer::Result spectroResult;
    SpectrogramRenderer::View spectroRequested;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};
} // namespace pointwave
