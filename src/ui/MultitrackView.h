#pragma once

#include "multitrack/Session.h"
#include <optional>
#include "ui/IconButton.h"
#include "ui/Theme.h"

namespace pointwave
{
// Multitrack mode: a header per track (name, mute, solo, volume, pan) beside its lane of
// clips, a time ruler and scrollbars. Clips are moved by dragging (snapping to other clip
// edges and the cursor; hold Alt to move freely) and can be dragged onto other tracks.
// Files are added by dropping them from Opened Files or from Explorer.
//
// The view edits the session it is given directly. Before each change it calls
// onBeginEdit (so the owner can store an undo step) and afterwards onEdited.
class MultitrackView final : public juce::Component,
                             public juce::DragAndDropTarget,
                             public juce::FileDragAndDropTarget,
                             private juce::ScrollBar::Listener,
                             private juce::Timer
{
public:
    explicit MultitrackView (Session& sessionToEdit);
    ~MultitrackView() override;

    // Call after the session was changed from outside (undo, a clip added...).
    void sessionChanged();

    void setPlayhead (double seconds); // < 0 hides it; follows it by paging while playing
    double getCursor() const noexcept { return cursor; }
    void setCursor (double seconds);
    void ensureVisible (double seconds);

    void zoomIn();
    void zoomOut();
    void zoomToFit();
    void zoomToRange (double start, double end);
    void scrollByPages (double pages);

    // Track height (all tracks), in pixels; Alt+wheel or Ctrl+Up/Down.
    void setTrackHeight (int pixels);
    int getTrackHeight() const noexcept { return trackHeight; }
    static constexpr int minTrackHeight = 64, maxTrackHeight = 320, defaultTrackHeight = 104;
    std::function<void (int pixels)> onTrackHeightChanged;

    // Clip volume points: when on, clicking a clip's body adds a point and points can be dragged.
    void setEnvelopeMode (bool on);
    bool isEnvelopeMode() const noexcept { return envelopeMode; }

    // Navigation: clip edges (starts and ends of every clip) around a time.
    double nextEdge (double after) const;      // < 0 if there is none
    double previousEdge (double before) const; // < 0 if there is none
    double visibleSeconds() const noexcept { return secondsPerPixel * lanesArea.getWidth(); }
    double getSecondsPerPixel() const noexcept { return secondsPerPixel; }
    void selectTrack (int index); // and the clip on it under the cursor, if any

    struct ClipRef
    {
        int track = -1, clip = -1;
        bool operator== (const ClipRef&) const = default;
    };
    ClipRef getSelectedClip() const noexcept { return selected; }

    // Where the view is and what is selected: each project tab keeps its own.
    struct ViewState
    {
        double viewStart = 0.0, secondsPerPixel = 0.05, cursor = 0.0;
        bool fit = true;
        int scrollY = 0, selectedTrack = -1;
        ClipRef selected;
        std::vector<std::uint64_t> selectedIds;
        double rangeStart = 0.0, rangeEnd = 0.0;
    };
    ViewState getViewState() const { return { viewStart, secondsPerPixel, cursor, fit, scrollY, selectedTrack, selected, selectedIds, rangeStart, rangeEnd }; }
    void setViewState (const ViewState& s)
    {
        viewStart = s.viewStart; secondsPerPixel = s.secondsPerPixel; cursor = s.cursor; fit = s.fit;
        scrollY = s.scrollY; selectedTrack = s.selectedTrack; selected = s.selected;
        selectedIds = s.selectedIds; rangeStart = s.rangeStart; rangeEnd = s.rangeEnd;
        stopAnimation();
        sessionChanged();
    }
    bool hasSelectedClip() const noexcept;
    void selectClip (ClipRef ref);   // just this clip (or none)
    int getSelectedTrack() const noexcept { return selectedTrack; }

    // Several clips: Ctrl+click toggles, Shift+click adds, drag a box over empty space, Ctrl+A.
    // getSelectedClip() is the one clicked last (Properties, trims and volume points use it).
    std::vector<ClipRef> getSelectedClips() const;   // in track and time order
    int numSelectedClips() const { return (int) getSelectedClips().size(); }
    bool isClipSelected (const Clip&) const;
    void selectClips (const std::vector<ClipRef>& refs);   // the last one becomes the main one
    void selectAllClips();

    // A time range (drag along the ruler): copy, cut and delete then work on that part of the
    // clips. Empty when rangeEnd <= rangeStart.
    bool hasTimeRange() const noexcept { return rangeEnd > rangeStart; }
    double getRangeStart() const noexcept { return rangeStart; }
    double getRangeEnd() const noexcept { return rangeEnd; }
    void setTimeRange (double start, double end);
    void clearTimeRange();

    std::function<void (double seconds)> onCursorSet;
    std::function<void (const juce::String& actionName)> onBeginEdit;
    std::function<void()> onEdited;
    std::function<void()> onSelectionChanged;
    std::function<void (int docIndex, int track, double start)> onDocDropped;          // track -1: new track
    std::function<void (const juce::StringArray& files, int track, double start)> onFilesDropped;
    std::function<bool (const juce::StringArray& files)> canOpenFiles;
    std::function<void (ClipRef clip, double seconds)> onContextMenu;   // right-click (clip -1: empty lane)
    std::function<void (ClipRef clip)> onClipDoubleClicked;

    // Session markers: lines through the tracks with flags on the ruler. Click a flag to put the
    // cursor there, drag it to move the marker, double-click to rename, right-click for a menu.
    std::function<void (const juce::String& name, const MarkerList& before)> onMarkersEdited; // after a move
    std::function<void (int index)> onMarkerRename;
    std::function<void (int index)> onMarkerDelete;

    // Recording: the input's channel count (for the tracks' input menus), and the takes being
    // recorded, drawn as growing red clips with their live waveform (peaks stay owned by the caller).
    int inputChannels = 2;
    struct LiveTake
    {
        int track = 0;
        double start = 0.0, seconds = 0.0, secondsPerPeak = 1.0;
        const float* peaks = nullptr;
        int numPeaks = 0;
    };
    void setLiveTakes (std::vector<LiveTake> takes) { liveTakes = std::move (takes); repaint(); }

    static juce::String docDragPrefix() { return "pointwave-doc:"; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // DragAndDropTarget (files dragged from Opened Files)
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    // FileDragAndDropTarget (files from Explorer)
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    static constexpr int headerWidth = 264, addRowHeight = 44;

private:
    class TrackHeader;
    friend class TrackHeader;

    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void timerCallback() override;
    void stopAnimation();
    void userScrolled();            // the view was moved by hand: stop following playback for now
    void syncSelection();           // after clips moved or went: drop missing ids, find the main clip again
    ClipRef findClipById (std::uint64_t id) const;
    void dragGroup (const juce::MouseEvent&);
    void dragMarquee (const juce::MouseEvent&);
    void autoScrollForDrag();

    void removeTrack (int index);
    void rebuildHeaders();
    void layoutHeaders();
    void updateScrollBars();
    void clampView();

    juce::Rectangle<int> laneBounds (int track) const;   // in view coordinates; may be off-screen
    int trackAtY (int y) const;                          // -1 above the first, tracks.size() below the last
    double secondsForX (float x) const;
    float xForSeconds (double seconds) const;
    double fitSecondsPerPixel() const;
    ClipRef clipAt (juce::Point<int>) const;
    double snap (double start, double length, ClipRef moving) const;
    double snapPoint (double seconds, ClipRef moving) const;
    // Snaps a start (and its end, start + length) to clip edges, the cursor and zero, ignoring the
    // clips with these ids (the ones being moved). Sets snappedAt to the edge it caught, or -1.
    double snapIgnoring (double start, double length, const std::vector<std::uint64_t>& ignore, double& snappedAt) const;

    enum class DragMode { none, move, trimStart, trimEnd, fadeIn, fadeOut, envelopePoint, pan, range, marquee, marker };
    struct Hit
    {
        ClipRef ref;
        DragMode mode = DragMode::none;
        int point = -1; // envelope point index (envelopePoint)
    };
    juce::Rectangle<float> envelopeArea (juce::Rectangle<float> box) const; // where a clip's volume line is drawn
    int envelopePointAt (const Clip&, juce::Rectangle<float> box, juce::Point<float>) const;
    void dragEnvelopePoint (const juce::MouseEvent&);
    Hit hitTest (juce::Point<int>) const;
    juce::Rectangle<float> clipBox (const Clip&, juce::Rectangle<int> lane) const;
    void setDragInfo (const juce::String& text, juce::Point<int> at);

    std::vector<LiveTake> liveTakes;

    void beginEdit (const juce::String& name) { if (onBeginEdit) onBeginEdit (name); }
    void edited()                             { if (onEdited) onEdited(); }

    void paintClip (juce::Graphics&, int trackIndex, const Track&, const Clip&, juce::Rectangle<int> lane, bool isSelected);
    double rulerStep() const;
    void paintRuler (juce::Graphics&);
    void paintMarkerFlags (juce::Graphics&);
    juce::Rectangle<float> markerFlag (int index) const;
    int markerFlagAt (juce::Point<int>) const;
    bool markerMouseDown (const juce::MouseEvent&);
    int markerDragIndex = -1;
    MarkerList markersBefore;
    void paintEmpty (juce::Graphics&);
    void paintDragInfo (juce::Graphics&);

    Session& session;
    std::vector<std::unique_ptr<TrackHeader>> headers;
    juce::Component headerHolder;
    juce::TextButton addTrack { "+ Add Track" };

    juce::Rectangle<int> lanesArea, rulerArea, headerArea;
    juce::ScrollBar hScroll { false }, vScroll { true };

    double viewStart = 0.0;        // seconds at the left edge of the lanes
    double secondsPerPixel = 0.05;
    bool fit = true;
    int scrollY = 0;               // pixels the tracks are scrolled up by
    int trackHeight = defaultTrackHeight;
    bool envelopeMode = false;

    // Envelope point dragging and panning
    int dragPoint = -1;
    double panStartView = 0.0;
    int panStartScroll = 0;

    double cursor = 0.0, playhead = -1.0;
    ClipRef selected;
    int selectedTrack = -1;
    std::vector<std::uint64_t> selectedIds;   // every selected clip, the main one (selected) included
    double rangeStart = 0.0, rangeEnd = 0.0, rangeAnchor = 0.0;

    // Box selection over empty space.
    juce::Rectangle<int> marquee;
    double marqueeT0 = 0.0;        // where the box started, in seconds and content pixels (survives scrolling)
    int marqueeY0 = 0;
    std::vector<std::uint64_t> marqueeBase;   // what was selected before (Ctrl/Shift adds to it)

    // Moving several clips: copies of them as they were, on their tracks, and the ids they have
    // in the session while dragged (new ones when Ctrl+drag copies).
    struct GroupClip { int track; Clip clip; };
    std::vector<GroupClip> group;
    std::vector<std::uint64_t> groupIds;
    double groupStart0 = 0.0;      // the main clip's start when the drag began
    int groupTrack0 = 0, groupTrackDelta = 0;
    bool groupCopy = false;
    ClipRef pressed;               // the clip the mouse went down on
    bool pressedWasSelected = false;
    juce::ModifierKeys pressMods;
    double snapLine = -1.0;        // the edge a dragged clip snapped to (drawn as a line)
    std::optional<juce::MouseEvent> lastDrag;   // for scrolling along while the mouse rests at an edge

    // Smooth scrolling and zooming (mouse wheel), eased towards a target each frame.
    bool scrollAnimating = false, zoomAnimating = false;
    double targetViewStart = 0.0, targetSecondsPerPixel = 0.05, zoomAnchorSeconds = 0.0;
    float zoomAnchorX = 0.0f;
    bool followSuspended = false;  // scrolled away by hand while playing: don't pull the view back

    // Clip dragging: moving, trimming either end, or setting a fade.
    DragMode dragMode = DragMode::none;
    bool dragStarted = false;
    double grabOffset = 0.0;       // seconds from the clip start (or the edge being trimmed) to where it was grabbed
    Clip dragOriginal;             // the clip as it was when the drag began
    juce::String dragInfo;         // times shown beside the mouse while dragging
    juce::Point<int> dragInfoPos;

    // Hover: the time under the mouse, and the clip part it would grab.
    int hoverX = -1;
    Hit hover;

    // Drop indicator
    int dropTrack = -2;
    double dropTime = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MultitrackView)
};
} // namespace pointwave
