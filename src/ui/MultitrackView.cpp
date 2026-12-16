#include "ui/MultitrackView.h"
#include "ui/WheelZoom.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
constexpr int rulerHeight = 28, scrollSize = 12;
constexpr float snapPixels = 8.0f;

juce::String gainText (double db)
{
    if (db <= Track::minGainDb)
        return "-inf dB";
    return (db > 0.0 ? "+" : "") + juce::String (db, 1) + " dB";
}

juce::String panText (double pan)
{
    const int p = juce::roundToInt (pan * 100.0);
    if (p == 0)
        return "C";
    return (p < 0 ? "L" : "R") + juce::String (std::abs (p));
}
} // namespace

// --- Track header --------------------------------------------------------------------

class MultitrackView::TrackHeader final : public juce::Component
{
public:
    TrackHeader (MultitrackView& ownerView, int trackIndex) : owner (ownerView), index (trackIndex)
    {
        name.setEditable (false, true, false);
        name.setFont (theme::semiboldFont (14.5f));
        name.setTooltip ("Double-click to rename");
        name.onTextChange = [this]
        {
            const auto text = name.getText().trim();
            if (text.isEmpty() || text == track().name)
            {
                name.setText (track().name, juce::dontSendNotification);
                return;
            }
            owner.beginEdit ("Rename Track");
            track().name = text;
            owner.edited();
        };
        // Clicks on the header select the track.
        name.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (name);

        for (auto* b : { &mute, &solo })
        {
            b->setClickingTogglesState (false);
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        mute.setTooltip ("Mute");
        solo.setTooltip ("Solo");
        mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0a030));
        solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3aa860));
        mute.onClick = [this]
        {
            owner.beginEdit (track().mute ? "Unmute Track" : "Mute Track");
            track().mute = ! track().mute;
            owner.edited();
            refresh();
            owner.repaint(); // muted clips are dimmed
        };
        solo.onClick = [this]
        {
            owner.beginEdit (track().solo ? "Unsolo Track" : "Solo Track");
            track().solo = ! track().solo;
            owner.edited();
            refresh();
            owner.repaint(); // tracks that aren't soloed are dimmed
        };

        remove.setTooltip ("Remove track");
        remove.onClick = [this]
        {
            // Removing the track destroys this header, so do it once the click has finished.
            juce::Component::SafePointer<MultitrackView> view (&owner);
            const int i = index;
            juce::MessageManager::callAsync ([view, i] { if (auto* v = view.getComponent()) v->removeTrack (i); });
        };
        addAndMakeVisible (remove);

        setupSlider (volume, Track::minGainDb, Track::maxGainDb, 0.1, 0.0, "Track Volume");
        volume.setSkewFactorFromMidPoint (-12.0);
        volume.textFromValueFunction = [] (double v) { return gainText (v); };
        volume.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-+.0123456789").getDoubleValue(); };
        volume.setTooltip ("Volume (double-click for 0 dB)");
        volume.onValueChange = [this] { valueChanged (volume, "Track Volume", [this] { track().gainDb = (float) volume.getValue(); }); };

        setupSlider (pan, -1.0, 1.0, 0.01, 0.0, "Track Pan");
        pan.textFromValueFunction = [] (double v) { return panText (v); };
        pan.valueFromTextFunction = [] (const juce::String& t)
        {
            const auto v = t.retainCharacters ("0123456789").getDoubleValue() / 100.0;
            return t.containsIgnoreCase ("l") ? -v : v;
        };
        pan.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        pan.setPopupDisplayEnabled (true, true, this);
        pan.setTooltip ("Pan (double-click to centre)");
        pan.onValueChange = [this] { valueChanged (pan, "Track Pan", [this] { track().pan = (float) pan.getValue(); }); };

        refresh();
    }

    void refresh()
    {
        const auto& t = track();
        name.setText (t.name, juce::dontSendNotification);
        mute.setToggleState (t.mute, juce::dontSendNotification);
        solo.setToggleState (t.solo, juce::dontSendNotification);
        volume.setValue (t.gainDb, juce::dontSendNotification);
        pan.setValue (t.pan, juce::dontSendNotification);
        volume.updateText();
        pan.setTooltip ("Pan " + panText (t.pan) + " (double-click to centre)");
        name.setColour (juce::Label::textColourId, theme::text);
        for (auto* s : { &volume, &pan })
        {
            // Not the selection colour: the header itself turns that colour when selected.
            s->setColour (juce::Slider::trackColourId, theme::accent.withAlpha (0.55f));
            s->setColour (juce::Slider::backgroundColourId, theme::border);
            s->setColour (juce::Slider::thumbColourId, theme::accent);
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (owner.selectedTrack == index ? theme::rowSelected : theme::panelBg);
        g.setColour (theme::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

        // Track colour tab
        g.setColour (theme::trackColour (index));
        g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 8.0f, 4.0f, (float) getHeight() - 17.0f), 2.0f);

        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.0f));
        auto r = getLocalBounds().reduced (12, 8).withTrimmedLeft (2);
        r.removeFromTop (24);
        auto row = r.removeFromTop (26);
        row.removeFromLeft (2 * 28 + 4 + 10);
        g.drawText ("Pan " + panText (track().pan), row.removeFromLeft (50), juce::Justification::centredLeft);
        r.removeFromTop (4);
        g.drawText ("Vol", r.removeFromTop (26).removeFromLeft (28), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 8).withTrimmedLeft (2);
        auto top = r.removeFromTop (24);
        remove.setBounds (top.removeFromRight (24));
        name.setBounds (top.withTrimmedLeft (-4));

        auto row = r.removeFromTop (26);
        mute.setBounds (row.removeFromLeft (28).reduced (0, 2));
        row.removeFromLeft (4);
        solo.setBounds (row.removeFromLeft (28).reduced (0, 2));
        row.removeFromLeft (10 + 50);
        pan.setBounds (row);

        r.removeFromTop (4);
        auto volRow = r.removeFromTop (26);
        volRow.removeFromLeft (28);
        volume.setBounds (volRow);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        owner.selectedTrack = index;
        for (auto& h : owner.headers)
            h->repaint();
        owner.repaint();
    }

    void lookAndFeelChanged() override { refresh(); } // theme switch

    int index;

private:
    Track& track() const { return owner.session.tracks[(size_t) index]; }

    void setupSlider (juce::Slider& s, double min, double max, double step, double reset, const juce::String&)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
        s.setRange (min, max, step);
        s.setScrollWheelEnabled (false); // the wheel scrolls the track list instead
        s.setDoubleClickReturnValue (true, reset);
        s.setWantsKeyboardFocus (false);
        s.onDragStart = [this, &s] { draggingSlider = &s; };
        s.onDragEnd = [this] { draggingSlider = nullptr; editOpen = nullptr; };
        addAndMakeVisible (s);
    }

    // One undo step per drag; clicks, double-clicks and typed values get one each.
    void valueChanged (juce::Slider& s, const juce::String& actionName, std::function<void()> apply)
    {
        if (draggingSlider != &s || editOpen != &s)
        {
            owner.beginEdit (actionName);
            if (draggingSlider == &s)
                editOpen = &s;
        }
        apply();
        owner.edited();
        repaint();        // the pan readout
        owner.repaint(); // the clips are drawn at the track's volume
    }

    MultitrackView& owner;
    juce::Label name;
    juce::TextButton mute { "M" }, solo { "S" };
    IconButton remove { "Remove track", Icon::close };
    juce::Slider volume, pan;
    juce::Slider* draggingSlider = nullptr;
    juce::Slider* editOpen = nullptr;
};

// --- View ----------------------------------------------------------------------------

MultitrackView::MultitrackView (Session& sessionToEdit) : session (sessionToEdit)
{
    addAndMakeVisible (headerHolder);
    headerHolder.setInterceptsMouseClicks (false, true);
    headerHolder.addAndMakeVisible (addTrack);
    addTrack.setWantsKeyboardFocus (false);
    addTrack.onClick = [this]
    {
        beginEdit ("Add Track");
        Track t;
        t.name = session.newTrackName();
        session.tracks.push_back (std::move (t));
        selectedTrack = (int) session.tracks.size() - 1;
        edited();
        sessionChanged();
    };

    for (auto* s : { &hScroll, &vScroll })
    {
        s->setAutoHide (false);
        s->addListener (this);
        addAndMakeVisible (s);
    }

    setWantsKeyboardFocus (false);
}

MultitrackView::~MultitrackView()
{
    hScroll.removeListener (this);
    vScroll.removeListener (this);
}

void MultitrackView::sessionChanged()
{
    if (selected.track >= (int) session.tracks.size()
        || (selected.track >= 0 && selected.clip >= (int) session.tracks[(size_t) selected.track].clips.size()))
        selected = {};
    if (selectedTrack >= (int) session.tracks.size())
        selectedTrack = (int) session.tracks.size() - 1;

    rebuildHeaders();
    if (fit)
        secondsPerPixel = fitSecondsPerPixel();
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::removeTrack (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) session.tracks.size()))
        return;

    beginEdit ("Remove Track");
    session.tracks.erase (session.tracks.begin() + index);
    if (selected.track == index)
        selected = {};
    else if (selected.track > index)
        --selected.track;
    selectedTrack = juce::jmin (selectedTrack, (int) session.tracks.size() - 1);
    edited();
    sessionChanged();
}

void MultitrackView::rebuildHeaders()
{
    if (headers.size() != session.tracks.size())
    {
        for (auto& h : headers)
            headerHolder.removeChildComponent (h.get());
        headers.clear();

        for (int i = 0; i < (int) session.tracks.size(); ++i)
        {
            headers.push_back (std::make_unique<TrackHeader> (*this, i));
            headerHolder.addAndMakeVisible (*headers.back());
        }
    }
    else
    {
        for (auto& h : headers)
            h->refresh();
    }
    layoutHeaders();
}

void MultitrackView::layoutHeaders()
{
    headerHolder.setBounds (headerArea);
    for (int i = 0; i < (int) headers.size(); ++i)
        headers[(size_t) i]->setBounds (0, i * trackHeight - scrollY, headerArea.getWidth(), trackHeight);

    const int addY = (int) headers.size() * trackHeight - scrollY;
    addTrack.setBounds (juce::Rectangle<int> (0, addY, headerArea.getWidth(), addRowHeight).reduced (12, 7));
}

// --- Geometry ------------------------------------------------------------------------

void MultitrackView::resized()
{
    auto r = getLocalBounds();
    auto bottom = r.removeFromBottom (rulerHeight + scrollSize);
    hScroll.setBounds (bottom.removeFromBottom (scrollSize).withTrimmedLeft (headerWidth).withTrimmedRight (scrollSize));
    rulerArea = bottom.withTrimmedLeft (headerWidth);

    vScroll.setBounds (r.removeFromRight (scrollSize));
    headerArea = r.removeFromLeft (headerWidth);
    lanesArea = r;

    if (fit)
        secondsPerPixel = fitSecondsPerPixel();
    clampView();
    layoutHeaders();
    updateScrollBars();
}

juce::Rectangle<int> MultitrackView::laneBounds (int track) const
{
    return { lanesArea.getX(), lanesArea.getY() + track * trackHeight - scrollY, lanesArea.getWidth(), trackHeight };
}

int MultitrackView::trackAtY (int y) const
{
    const int rel = y - lanesArea.getY() + scrollY;
    if (rel < 0)
        return -1;
    return juce::jmin (rel / trackHeight, (int) session.tracks.size());
}

double MultitrackView::secondsForX (float x) const
{
    return viewStart + (double) (x - (float) lanesArea.getX()) * secondsPerPixel;
}

float MultitrackView::xForSeconds (double seconds) const
{
    return (float) lanesArea.getX() + (float) ((seconds - viewStart) / secondsPerPixel);
}

double MultitrackView::fitSecondsPerPixel() const
{
    const auto length = juce::jmax (30.0, session.lengthSeconds() * 1.05);
    return length / juce::jmax (1, lanesArea.getWidth());
}

void MultitrackView::clampView()
{
    secondsPerPixel = juce::jlimit (0.0002, 10.0, secondsPerPixel);
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    const auto total = juce::jmax (session.lengthSeconds() * 1.05, visible, 30.0);
    viewStart = juce::jlimit (0.0, juce::jmax (0.0, total - visible), viewStart);

    const int contentHeight = (int) session.tracks.size() * trackHeight + addRowHeight;
    scrollY = juce::jlimit (0, juce::jmax (0, contentHeight - lanesArea.getHeight()), scrollY);
}

void MultitrackView::updateScrollBars()
{
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    const auto total = juce::jmax (session.lengthSeconds() * 1.05, visible, 30.0);
    hScroll.setRangeLimits (0.0, total, juce::dontSendNotification);
    hScroll.setCurrentRange (viewStart, visible, juce::dontSendNotification);

    const int contentHeight = (int) session.tracks.size() * trackHeight + addRowHeight;
    vScroll.setRangeLimits (0.0, (double) juce::jmax (contentHeight, lanesArea.getHeight()), juce::dontSendNotification);
    vScroll.setCurrentRange ((double) scrollY, (double) lanesArea.getHeight(), juce::dontSendNotification);
}

void MultitrackView::scrollBarMoved (juce::ScrollBar* bar, double newRangeStart)
{
    if (bar == &hScroll)
    {
        viewStart = newRangeStart;
        fit = false;
    }
    else
    {
        scrollY = juce::roundToInt (newRangeStart);
        layoutHeaders();
    }
    clampView();
    repaint();
}

// --- Zoom and scroll -----------------------------------------------------------------

void MultitrackView::zoomIn()
{
    const auto centre = playhead >= 0.0 ? playhead : cursor;
    const auto x = juce::jlimit ((float) lanesArea.getX(), (float) lanesArea.getRight(), xForSeconds (centre));
    secondsPerPixel *= 0.5;
    viewStart = centre - (double) (x - (float) lanesArea.getX()) * secondsPerPixel;
    fit = false;
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::zoomOut()
{
    const auto centre = playhead >= 0.0 ? playhead : cursor;
    const auto x = juce::jlimit ((float) lanesArea.getX(), (float) lanesArea.getRight(), xForSeconds (centre));
    secondsPerPixel *= 2.0;
    viewStart = centre - (double) (x - (float) lanesArea.getX()) * secondsPerPixel;
    fit = secondsPerPixel >= fitSecondsPerPixel();
    if (fit)
        secondsPerPixel = fitSecondsPerPixel();
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::zoomToFit()
{
    fit = true;
    secondsPerPixel = fitSecondsPerPixel();
    viewStart = 0.0;
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::scrollByPages (double pages)
{
    viewStart += pages * secondsPerPixel * lanesArea.getWidth();
    fit = false;
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::ensureVisible (double seconds)
{
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    if (seconds < viewStart || seconds > viewStart + visible)
    {
        viewStart = seconds - visible * 0.1;
        clampView();
        updateScrollBars();
        repaint();
    }
}

void MultitrackView::setPlayhead (double seconds)
{
    if (seconds == playhead)
        return;

    playhead = seconds;

    // Page along with playback, like the waveform view.
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    if (seconds >= 0.0 && (seconds > viewStart + visible || seconds < viewStart))
    {
        viewStart = seconds;
        clampView();
        updateScrollBars();
    }
    repaint();
}

void MultitrackView::setCursor (double seconds)
{
    cursor = juce::jmax (0.0, seconds);
    repaint();
}

// --- Clips ---------------------------------------------------------------------------

bool MultitrackView::hasSelectedClip() const noexcept
{
    return selected.track >= 0 && selected.track < (int) session.tracks.size()
        && selected.clip >= 0 && selected.clip < (int) session.tracks[(size_t) selected.track].clips.size();
}

void MultitrackView::selectClip (ClipRef ref)
{
    selected = ref;
    if (ref.track >= 0)
        selectedTrack = ref.track;
    for (auto& h : headers)
        h->repaint();
    repaint();
    if (onSelectionChanged)
        onSelectionChanged();
}

MultitrackView::ClipRef MultitrackView::clipAt (juce::Point<int> p) const
{
    if (! lanesArea.contains (p))
        return {};

    const int t = trackAtY (p.y);
    if (t < 0 || t >= (int) session.tracks.size())
        return {};

    const auto seconds = secondsForX ((float) p.x);
    const auto& clips = session.tracks[(size_t) t].clips;
    // Topmost (last drawn) first.
    for (int c = (int) clips.size() - 1; c >= 0; --c)
        if (seconds >= clips[(size_t) c].start && seconds < clips[(size_t) c].end())
            return { t, c };
    return {};
}

double MultitrackView::snap (double start, double length, ClipRef moving) const
{
    std::vector<double> targets { 0.0, cursor };
    for (int t = 0; t < (int) session.tracks.size(); ++t)
        for (int c = 0; c < (int) session.tracks[(size_t) t].clips.size(); ++c)
        {
            if (ClipRef { t, c } == moving)
                continue;
            const auto& clip = session.tracks[(size_t) t].clips[(size_t) c];
            targets.push_back (clip.start);
            targets.push_back (clip.end());
        }

    const auto tolerance = snapPixels * secondsPerPixel;
    double best = start, bestDistance = tolerance;
    for (auto target : targets)
    {
        if (std::abs (start - target) < bestDistance)
        {
            bestDistance = std::abs (start - target);
            best = target;
        }
        if (std::abs (start + length - target) < bestDistance)
        {
            bestDistance = std::abs (start + length - target);
            best = target - length;
        }
    }
    return juce::jmax (0.0, best);
}

// --- Mouse ---------------------------------------------------------------------------

void MultitrackView::mouseDown (const juce::MouseEvent& e)
{
    draggingClip = dragStarted = false;

    if (rulerArea.contains (e.getPosition()))
    {
        setCursor (secondsForX ((float) e.x));
        if (onCursorSet)
            onCursorSet (cursor);
        return;
    }

    if (! lanesArea.contains (e.getPosition()))
        return;

    const auto hit = clipAt (e.getPosition());
    if (hit.track >= 0)
    {
        selectClip (hit);
        draggingClip = true;
        grabOffset = secondsForX ((float) e.x) - session.tracks[(size_t) hit.track].clips[(size_t) hit.clip].start;
        return;
    }

    // Empty lane: deselect, choose the track, and move the cursor.
    const int t = trackAtY (e.y);
    selectedTrack = t < (int) session.tracks.size() ? t : selectedTrack;
    selectClip ({});
    setCursor (secondsForX ((float) e.x));
    if (onCursorSet)
        onCursorSet (cursor);
}

void MultitrackView::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingClip || ! hasSelectedClip())
        return;

    if (! dragStarted)
    {
        if (e.getDistanceFromDragStart() < 3)
            return;
        dragStarted = true;
        beginEdit ("Move Clip");
    }

    auto& fromTrack = session.tracks[(size_t) selected.track];
    const auto length = fromTrack.clips[(size_t) selected.clip].length();
    auto start = juce::jmax (0.0, secondsForX ((float) e.x) - grabOffset);
    if (! e.mods.isAltDown())
        start = snap (start, length, selected);

    fromTrack.clips[(size_t) selected.clip].start = start;

    // Onto another track?
    const int target = juce::jlimit (0, (int) session.tracks.size() - 1, trackAtY (e.y));
    if (target != selected.track)
    {
        auto clip = fromTrack.clips[(size_t) selected.clip];
        fromTrack.clips.erase (fromTrack.clips.begin() + selected.clip);
        auto& toTrack = session.tracks[(size_t) target].clips;
        toTrack.push_back (std::move (clip));
        selected = { target, (int) toTrack.size() - 1 };
        selectedTrack = target;
        for (auto& h : headers)
            h->repaint();
    }

    edited();
    updateScrollBars();
    repaint();
}

void MultitrackView::mouseUp (const juce::MouseEvent&)
{
    if (dragStarted)
    {
        // Keep each track's clips in time order (drawing order and hit-testing rely on it).
        if (hasSelectedClip())
        {
            auto& clips = session.tracks[(size_t) selected.track].clips;
            const auto moved = clips[(size_t) selected.clip];
            std::stable_sort (clips.begin(), clips.end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
            for (int c = 0; c < (int) clips.size(); ++c)
                if (clips[(size_t) c].data == moved.data && clips[(size_t) c].start == moved.start)
                    selected.clip = c;
        }
        if (fit)
            secondsPerPixel = fitSecondsPerPixel();
        clampView();
        updateScrollBars();
        repaint();
    }
    draggingClip = dragStarted = false;
}

void MultitrackView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (clipAt (e.getPosition()).track >= 0 ? juce::MouseCursor::DraggingHandCursor
                                                        : juce::MouseCursor::NormalCursor);
}

void MultitrackView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Over the lanes the wheel zooms around the mouse. Shift+wheel (or a sideways swipe) scrolls
    // in time; over the track headers, or with Ctrl, the wheel scrolls the tracks up and down.
    const bool horizontalGesture = std::abs (wheel.deltaX) > std::abs (wheel.deltaY);
    const bool overHeaders = e.x < lanesArea.getX();

    if (e.mods.isShiftDown() || horizontalGesture)
    {
        const auto delta = horizontalGesture ? wheel.deltaX : wheel.deltaY;
        viewStart -= (double) delta * secondsPerPixel * lanesArea.getWidth() * 0.5;
        fit = false;
    }
    else if (overHeaders || e.mods.isCommandDown())
    {
        scrollY -= juce::roundToInt (wheel.deltaY * 240.0f);
        clampView();
        layoutHeaders();
    }
    else
    {
        if (wheel.deltaY == 0.0f)
            return;
        const auto x = juce::jlimit ((float) lanesArea.getX(), (float) lanesArea.getRight(), (float) e.x);
        const auto anchor = secondsForX (x);
        secondsPerPixel *= zoomFactorForWheel (wheel.deltaY);
        viewStart = anchor - (double) (x - (float) lanesArea.getX()) * secondsPerPixel;
        fit = false;
    }
    clampView();
    updateScrollBars();
    repaint();
}

// --- Drag and drop -------------------------------------------------------------------

bool MultitrackView::isInterestedInDragSource (const SourceDetails& details)
{
    return details.description.toString().startsWith (docDragPrefix());
}

void MultitrackView::itemDragMove (const SourceDetails& details)
{
    dropTrack = lanesArea.contains (details.localPosition) ? trackAtY (details.localPosition.y) : -2;
    dropTime = snap (juce::jmax (0.0, secondsForX ((float) details.localPosition.x)), 0.0, {});
    repaint();
}

void MultitrackView::itemDragExit (const SourceDetails&)
{
    dropTrack = -2;
    repaint();
}

void MultitrackView::itemDropped (const SourceDetails& details)
{
    const int track = dropTrack >= 0 && dropTrack < (int) session.tracks.size() ? dropTrack : -1;
    const auto time = dropTime;
    const bool inLanes = dropTrack != -2;
    dropTrack = -2;
    repaint();

    if (inLanes && onDocDropped)
        onDocDropped (details.description.toString().fromFirstOccurrenceOf (docDragPrefix(), false, false).getIntValue(),
                      track, time);
}

bool MultitrackView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return canOpenFiles != nullptr && canOpenFiles (files);
}

void MultitrackView::fileDragMove (const juce::StringArray&, int x, int y)
{
    dropTrack = lanesArea.contains (x, y) ? trackAtY (y) : -2;
    dropTime = snap (juce::jmax (0.0, secondsForX ((float) x)), 0.0, {});
    repaint();
}

void MultitrackView::fileDragExit (const juce::StringArray&)
{
    dropTrack = -2;
    repaint();
}

void MultitrackView::filesDropped (const juce::StringArray& files, int, int)
{
    const int track = dropTrack >= 0 && dropTrack < (int) session.tracks.size() ? dropTrack : -1;
    const auto time = dropTrack == -2 ? cursor : dropTime;
    dropTrack = -2;
    repaint();

    if (onFilesDropped)
        onFilesDropped (files, track, time);
}

// --- Painting ------------------------------------------------------------------------

void MultitrackView::paint (juce::Graphics& g)
{
    g.fillAll (theme::panelBg);

    // Header column background (below the headers) and its edge.
    g.setColour (theme::panelBg);
    g.fillRect (headerArea);
    g.setColour (theme::border);
    g.drawVerticalLine (headerArea.getRight() - 1, (float) headerArea.getY(), (float) getHeight());

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (lanesArea);
        g.fillAll (theme::waveBg);

        // Soft vertical grid at the ruler's major ticks.
        {
            const auto step = rulerStep();
            g.setColour (theme::grid);
            const auto endSeconds = viewStart + secondsPerPixel * lanesArea.getWidth();
            for (auto k = (juce::int64) std::floor (viewStart / step); (double) k * step <= endSeconds; ++k)
                g.fillRect (xForSeconds ((double) k * step), (float) lanesArea.getY(), 1.0f, (float) lanesArea.getHeight());
        }

        for (int t = 0; t < (int) session.tracks.size(); ++t)
        {
            const auto lane = laneBounds (t);
            if (! lane.intersects (lanesArea))
                continue;

            if (t == selectedTrack)
            {
                g.setColour (theme::trackColour (t).withAlpha (0.06f));
                g.fillRect (lane);
            }
            g.setColour (theme::border);
            g.drawHorizontalLine (lane.getBottom() - 1, (float) lane.getX(), (float) lane.getRight());

            const auto& track = session.tracks[(size_t) t];
            for (int c = 0; c < (int) track.clips.size(); ++c)
                paintClip (g, t, track, track.clips[(size_t) c], lane, ClipRef { t, c } == selected);
        }

        // Drop indicator
        if (dropTrack != -2)
        {
            const auto x = xForSeconds (dropTime);
            auto lane = dropTrack >= 0 && dropTrack < (int) session.tracks.size()
                            ? laneBounds (dropTrack)
                            : laneBounds ((int) session.tracks.size()).withHeight (addRowHeight);
            g.setColour (theme::accent.withAlpha (0.18f));
            g.fillRoundedRectangle (lane.withLeft ((int) x).toFloat().reduced (0.0f, 4.0f), theme::radius);
            g.setColour (theme::accent);
            g.fillRect (x - 1.0f, (float) lane.getY(), 2.0f, (float) lane.getHeight());
        }

        // Cursor and playhead
        const float top = (float) lanesArea.getY(), bottom = (float) lanesArea.getBottom();
        const auto cx = xForSeconds (cursor);
        g.setColour (theme::cursor);
        for (float y = top; y < bottom; y += 7.0f)
            g.fillRect (cx, y, 1.0f, 4.0f);

        if (playhead >= 0.0)
        {
            const auto x = xForSeconds (playhead);
            g.setColour (theme::playhead.withAlpha (0.25f));
            g.fillRect (x - 2.0f, top, 5.0f, bottom - top);
            g.setColour (theme::playhead);
            g.fillRect (x - 0.5f, top, 2.0f, bottom - top);
        }
    }

    paintRuler (g);

    if (session.tracks.empty() || ! session.hasClips())
        paintEmpty (g);
}

void MultitrackView::paintClip (juce::Graphics& g, int trackIndex, const Track& track, const Clip& clip,
                                juce::Rectangle<int> lane, bool isSelected)
{
    const auto x0 = xForSeconds (clip.start), x1 = xForSeconds (clip.end());
    if (x1 < (float) lanesArea.getX() || x0 > (float) lanesArea.getRight() || clip.data == nullptr)
        return;

    const auto box = juce::Rectangle<float> (x0, (float) lane.getY() + 5.0f, juce::jmax (3.0f, x1 - x0), (float) lane.getHeight() - 11.0f);
    const bool anySolo = std::any_of (session.tracks.begin(), session.tracks.end(), [] (const Track& t) { return t.solo; });
    const bool silent = track.mute || (anySolo && ! track.solo);
    const float alpha = silent ? 0.35f : 1.0f;
    const auto colour = theme::trackColour (trackIndex);
    const float corner = 6.0f;

    const juce::Graphics::ScopedSaveState state (g);
    juce::Path shape;
    shape.addRoundedRectangle (box, corner);
    g.reduceClipRegion (shape);

    // Body and title strip
    g.setColour (colour.withAlpha ((isSelected ? 0.30f : 0.18f) * alpha));
    g.fillRect (box);
    const auto title = box.withHeight (23.0f);
    g.setColour (colour.withAlpha ((isSelected ? 0.95f : 0.75f) * alpha));
    g.fillRect (title);

    // Waveform (both channels folded together), drawn at the track's volume.
    const auto body = box.withTrimmedTop (24.0f).reduced (0.0f, 3.0f);
    const auto& data = *clip.data;
    const float gain = track.gainDb <= Track::minGainDb ? 0.0f : juce::Decibels::decibelsToGain (track.gainDb);
    const auto mid = body.getCentreY();
    const auto halfHeight = body.getHeight() * 0.5f;

    juce::Path columns;
    const int px0 = juce::jmax ((int) std::floor (box.getX()), lanesArea.getX());
    const int px1 = juce::jmin ((int) std::ceil (box.getRight()), lanesArea.getRight());
    for (int px = px0; px < px1; ++px)
    {
        const auto t0 = secondsForX ((float) px) - clip.start;
        const auto t1 = t0 + secondsPerPixel;
        const auto s0 = juce::jmax<juce::int64> (0, (juce::int64) (t0 * data.sampleRate));
        const auto s1 = juce::jmin<juce::int64> (data.numSamples, (juce::int64) (t1 * data.sampleRate) + 1);
        if (s1 <= s0)
            continue;

        auto mm = data.getMinMax (0, s0, s1);
        if (data.numChannels > 1)
        {
            const auto other = data.getMinMax (1, s0, s1);
            mm.lo = juce::jmin (mm.lo, other.lo);
            mm.hi = juce::jmax (mm.hi, other.hi);
        }
        const auto top = mid - juce::jlimit (-1.0f, 1.0f, mm.hi * gain) * halfHeight;
        const auto bottom = mid - juce::jlimit (-1.0f, 1.0f, mm.lo * gain) * halfHeight;
        columns.addRectangle ((float) px, top, 1.6f, juce::jmax (1.0f, bottom - top));
    }
    const auto waveColour = theme::isDark() ? colour.brighter (0.35f) : colour.darker (0.15f);
    juce::ColourGradient grad (waveColour.withMultipliedAlpha (0.8f * alpha), 0.0f, body.getY(),
                               waveColour.withMultipliedAlpha (0.8f * alpha), 0.0f, body.getBottom(), false);
    grad.addColour (0.5, waveColour.brighter (0.4f).withMultipliedAlpha (alpha));
    g.setGradientFill (grad);
    g.fillPath (columns);

    g.setColour (juce::Colours::white.withAlpha (0.95f * alpha));
    g.setFont (theme::semiboldFont (14.0f));
    const auto textArea = title.withLeft (juce::jmax (title.getX(), (float) lanesArea.getX())).reduced (8.0f, 0.0f);
    g.drawText (clip.name, textArea, juce::Justification::centredLeft, true);

    g.setColour (isSelected ? theme::text : colour.withAlpha (0.6f * alpha));
    g.drawRoundedRectangle (box.reduced (isSelected ? 1.0f : 0.5f), corner, isSelected ? 2.0f : 1.0f);
}

double MultitrackView::rulerStep() const
{
    const auto pxPerSecond = 1.0 / secondsPerPixel;
    static constexpr double steps[] = { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600 };
    for (auto s : steps)
        if (s * pxPerSecond >= 110.0)
            return s;
    return steps[std::size (steps) - 1];
}

void MultitrackView::paintRuler (juce::Graphics& g)
{
    const auto area = rulerArea;
    g.setColour (theme::panelBg);
    g.fillRect (area.withX (0).withWidth (getWidth()));
    g.setColour (theme::border);
    g.drawHorizontalLine (area.getY(), 0.0f, (float) getWidth());

    const auto pxPerSecond = 1.0 / secondsPerPixel;
    const double step = rulerStep();
    const int decimals = step < 0.1 ? 2 : step < 1.0 ? 1 : 0;
    const int minorDivisions = (step / 5.0) * pxPerSecond >= 10.0 ? 5 : 2;

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area);
    g.setFont (theme::uiFont (12.0f));

    const auto endSeconds = viewStart + secondsPerPixel * lanesArea.getWidth();
    for (auto k = (juce::int64) std::floor (viewStart / step); (double) k * step <= endSeconds + step; ++k)
    {
        const auto t = (double) k * step;
        const auto x = xForSeconds (t);
        g.setColour (theme::textDim.withAlpha (0.6f));
        g.fillRect (x, (float) area.getY() + 1.0f, 1.0f, 8.0f);
        g.setColour (theme::gridStrong);
        for (int m = 1; m < minorDivisions; ++m)
            g.fillRect (xForSeconds (t + step * m / minorDivisions), (float) area.getY() + 1.0f, 1.0f, 4.0f);

        g.setColour (theme::textDim);
        g.drawText (formatTimeShort (t, decimals), juce::roundToInt (x) + 4, area.getY() + 2, 90, area.getHeight() - 2,
                    juce::Justification::centredLeft);
    }
}

void MultitrackView::paintEmpty (juce::Graphics& g)
{
    auto area = lanesArea.withTrimmedTop ((int) session.tracks.size() * trackHeight - scrollY + addRowHeight);
    if (area.getHeight() < 120)
        area = lanesArea;

    auto text = area.reduced (24).withSizeKeepingCentre (juce::jmin (620, area.getWidth() - 48), 110);
    g.setColour (theme::text);
    g.setFont (theme::semiboldFont (20.0f));
    g.drawText ("Build a mix", text.removeFromTop (34), juce::Justification::centred, true);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (14.5f));
    g.drawFittedText ("Drag files here from the Files list or from Explorer. Each file becomes a clip you can move;\n"
                      "Delete removes the selected clip. File > Export Mixdown makes a new file you can edit and save.",
                      text, juce::Justification::centredTop, 3);
}

void MultitrackView::paintOverChildren (juce::Graphics& g)
{
    // Round the card's corners: mask them with the window colour, then draw the outline.
    const auto bounds = getLocalBounds().toFloat();
    juce::Path corners;
    corners.addRectangle (bounds.expanded (1.0f));
    corners.addRoundedRectangle (bounds, theme::radiusLarge);
    corners.setUsingNonZeroWinding (false);
    g.setColour (theme::windowBg);
    g.fillPath (corners);
    g.setColour (theme::border);
    g.drawRoundedRectangle (bounds.reduced (0.5f), theme::radiusLarge, 1.0f);
}
} // namespace pointwave
