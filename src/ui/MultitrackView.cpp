#include "ui/MultitrackView.h"
#include "ui/WheelZoom.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
constexpr int rulerHeight = 28, scrollSize = 12;
constexpr float snapPixels = 6.0f;   // gentle: a clip only catches an edge when it is really close
constexpr int dragThreshold = 5;     // pixels before a press becomes a drag (so clicks never nudge a clip)
constexpr float titleHeight = 23.0f;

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

// The track's record-arm button: click arms, right-click chooses the input.
class ArmButton final : public juce::TextButton
{
public:
    ArmButton() : juce::TextButton ("R") {}
    std::function<void()> onRightClick;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onRightClick)
                onRightClick();
            return;
        }
        juce::TextButton::mouseDown (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu())
            juce::TextButton::mouseUp (e);
    }
};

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

        for (auto* b : std::initializer_list<juce::Button*> { &mute, &solo, &arm })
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
        arm.setColour (juce::TextButton::buttonOnColourId, theme::cursor);
        arm.onClick = [this]
        {
            owner.beginEdit (track().armed ? "Disarm Track" : "Arm Track for Recording");
            track().armed = ! track().armed;
            owner.edited();
            refresh();
        };
        arm.onRightClick = [this] { chooseInput(); };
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
        arm.setToggleState (t.armed, juce::dontSendNotification);
        arm.setColour (juce::TextButton::buttonOnColourId, theme::cursor);
        arm.setTooltip ((t.armed ? "Armed: records " : "Arm for recording: ") + t.input.describe() + ". Right-click to choose the input.");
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

        if (compact())
            return;
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.0f));
        auto r = getLocalBounds().reduced (12, 8).withTrimmedLeft (2);
        r.removeFromTop (24);
        auto row = r.removeFromTop (26);
        row.removeFromLeft (3 * 28 + 2 * 4 + 10);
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
        row.removeFromLeft (4);
        arm.setBounds (row.removeFromLeft (28).reduced (0, 2));

        // Short tracks: mute, solo and volume on one row, no pan.
        pan.setVisible (! compact());
        if (compact())
        {
            row.removeFromLeft (10);
            volume.setBounds (row);
            return;
        }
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

    bool compact() const { return getHeight() < 96; }

    int index;

private:
    Track& track() const { return owner.session.tracks[(size_t) index]; }

    void chooseInput()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("Record from");
        const auto choices = RecordInput::choices (owner.inputChannels);
        int id = 1;
        for (auto& in : choices)
            menu.addItem (id++, in.describe(), true, in == track().input);
        juce::Component::SafePointer<TrackHeader> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&arm), [safe, choices] (int result)
        {
            auto* self = safe.getComponent();
            if (self == nullptr || result <= 0)
                return;
            self->owner.beginEdit ("Track Input");
            self->track().input = choices[(size_t) result - 1];
            self->track().armed = true;
            self->owner.edited();
            self->refresh();
        });
    }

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
    ArmButton arm;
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
    hover = {};
    syncSelection();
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
    stopAnimation();
    if (bar == &hScroll)
    {
        viewStart = newRangeStart;
        fit = false;
        userScrolled();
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
    stopAnimation();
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
    stopAnimation();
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
    stopAnimation();
    fit = true;
    secondsPerPixel = fitSecondsPerPixel();
    viewStart = 0.0;
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::zoomToRange (double start, double end)
{
    stopAnimation();
    if (end <= start)
        return;
    const auto span = end - start;
    fit = false;
    secondsPerPixel = span * 1.1 / juce::jmax (1, lanesArea.getWidth());
    viewStart = start - span * 0.05;
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::setTrackHeight (int pixels)
{
    pixels = juce::jlimit (minTrackHeight, maxTrackHeight, pixels);
    if (pixels == trackHeight)
        return;

    // Keep the selected (or top) track in the same place on screen.
    const int anchor = juce::jmax (0, selectedTrack);
    const int anchorY = anchor * trackHeight - scrollY;
    trackHeight = pixels;
    scrollY = anchor * trackHeight - anchorY;
    clampView();
    layoutHeaders();
    updateScrollBars();
    repaint();
    if (onTrackHeightChanged)
        onTrackHeightChanged (trackHeight);
}

void MultitrackView::setEnvelopeMode (bool on)
{
    envelopeMode = on;
    hover = {};
    repaint();
}

double MultitrackView::nextEdge (double after) const
{
    double best = -1.0;
    for (const auto& t : session.tracks)
        for (const auto& c : t.clips)
            for (auto edge : { c.start, c.end() })
                if (edge > after + 1.0e-6 && (best < 0.0 || edge < best))
                    best = edge;
    return best;
}

double MultitrackView::previousEdge (double before) const
{
    double best = -1.0;
    for (const auto& t : session.tracks)
        for (const auto& c : t.clips)
            for (auto edge : { c.start, c.end() })
                if (edge < before - 1.0e-6 && edge > best)
                    best = edge;
    return best;
}

void MultitrackView::selectTrack (int index)
{
    if (session.tracks.empty())
        return;
    index = juce::jlimit (0, (int) session.tracks.size() - 1, index);
    selectedTrack = index;

    // Scroll it into view.
    if (index * trackHeight < scrollY)
        scrollY = index * trackHeight;
    else if ((index + 1) * trackHeight > scrollY + lanesArea.getHeight())
        scrollY = (index + 1) * trackHeight - lanesArea.getHeight();
    clampView();
    layoutHeaders();
    updateScrollBars();

    // Select the clip under the cursor on that track, if there is one.
    const auto& clips = session.tracks[(size_t) index].clips;
    ClipRef ref;
    for (int c = 0; c < (int) clips.size(); ++c)
        if (cursor >= clips[(size_t) c].start && cursor < clips[(size_t) c].end())
            ref = { index, c };
    selectClip (ref);
}

void MultitrackView::scrollByPages (double pages)
{
    stopAnimation();
    userScrolled();
    viewStart += pages * secondsPerPixel * lanesArea.getWidth();
    fit = false;
    clampView();
    updateScrollBars();
    repaint();
}

void MultitrackView::ensureVisible (double seconds)
{
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    const auto margin = visible * 0.1;
    if (seconds < viewStart + margin * 0.5 || seconds > viewStart + visible - margin * 0.5)
    {
        // Just past an edge (stepping with the arrow keys): slide along, keeping a margin, so
        // the view moves with the cursor instead of jumping a screen. Further away: centre it.
        stopAnimation();
        const auto before = viewStart;
        if (seconds < viewStart && seconds > viewStart - visible)
            viewStart = seconds - margin;
        else if (seconds > viewStart + visible - margin && seconds < viewStart + 2.0 * visible)
            viewStart = seconds + margin - visible;
        else if (seconds >= viewStart && seconds <= viewStart + margin)
            viewStart = seconds - margin;
        else
            viewStart = seconds - visible * 0.5;
        clampView();
        if (std::abs (viewStart - before) > secondsPerPixel * 0.5)
            fit = false;
        updateScrollBars();
        repaint();
    }
}

void MultitrackView::setPlayhead (double seconds)
{
    if (seconds == playhead)
        return;

    playhead = seconds;
    if (seconds < 0.0)
    {
        followSuspended = false; // stopped: follow again next time
        repaint();
        return;
    }

    // Follow playback by scrolling continuously: once the playhead reaches the middle it stays
    // there and the clips slide past. Scrolled away by hand: leave the view alone until the
    // playhead comes back into the left half of it.
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    if (followSuspended && seconds >= viewStart && seconds <= viewStart + visible * 0.5)
        followSuspended = false;

    if (! followSuspended && dragMode == DragMode::none && ! scrollAnimating && ! zoomAnimating)
    {
        const auto before = viewStart;
        if (seconds < viewStart || seconds > viewStart + visible)
            viewStart = seconds - visible * 0.5;         // off screen (a jump): centre it
        else if (seconds > viewStart + visible * 0.5)
        {
            const auto wanted = seconds - visible * 0.5;
            // A big catch-up (after zooming, say) glides over a few frames; normal playback is exact.
            viewStart = wanted - viewStart > 40.0 * secondsPerPixel ? viewStart + (wanted - viewStart) * 0.25 : wanted;
        }
        clampView();
        if (std::abs (viewStart - before) > 1.0e-9)
        {
            fit = false;
            updateScrollBars();
        }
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
    selectClips (ref.track >= 0 ? std::vector<ClipRef> { ref } : std::vector<ClipRef> {});
}

void MultitrackView::selectClips (const std::vector<ClipRef>& refs)
{
    selectedIds.clear();
    selected = {};
    for (const auto& r : refs)
    {
        if (! juce::isPositiveAndBelow (r.track, (int) session.tracks.size())
            || ! juce::isPositiveAndBelow (r.clip, (int) session.tracks[(size_t) r.track].clips.size()))
            continue;
        const auto id = session.tracks[(size_t) r.track].clips[(size_t) r.clip].id;
        if (std::find (selectedIds.begin(), selectedIds.end(), id) == selectedIds.end())
            selectedIds.push_back (id);
        selected = r;
    }
    if (selected.track >= 0)
        selectedTrack = selected.track;
    for (auto& h : headers)
        h->repaint();
    repaint();
    if (onSelectionChanged)
        onSelectionChanged();
}

void MultitrackView::selectAllClips()
{
    std::vector<ClipRef> refs;
    for (int t = 0; t < (int) session.tracks.size(); ++t)
        for (int c = 0; c < (int) session.tracks[(size_t) t].clips.size(); ++c)
            if (! (ClipRef { t, c } == selected))
                refs.push_back ({ t, c });
    if (hasSelectedClip())
        refs.push_back (selected); // stays the main one
    selectClips (refs);
}

std::vector<MultitrackView::ClipRef> MultitrackView::getSelectedClips() const
{
    std::vector<ClipRef> refs;
    if (selectedIds.empty())
        return refs;
    for (int t = 0; t < (int) session.tracks.size(); ++t)
        for (int c = 0; c < (int) session.tracks[(size_t) t].clips.size(); ++c)
            if (isClipSelected (session.tracks[(size_t) t].clips[(size_t) c]))
                refs.push_back ({ t, c });
    return refs;
}

bool MultitrackView::isClipSelected (const Clip& clip) const
{
    return std::find (selectedIds.begin(), selectedIds.end(), clip.id) != selectedIds.end();
}

MultitrackView::ClipRef MultitrackView::findClipById (std::uint64_t id) const
{
    for (int t = 0; t < (int) session.tracks.size(); ++t)
        for (int c = 0; c < (int) session.tracks[(size_t) t].clips.size(); ++c)
            if (session.tracks[(size_t) t].clips[(size_t) c].id == id)
                return { t, c };
    return {};
}

void MultitrackView::syncSelection()
{
    // Clips are found by id, so the selection survives sorting, moves between tracks and undo.
    selectedIds.erase (std::remove_if (selectedIds.begin(), selectedIds.end(),
                                       [this] (std::uint64_t id) { return findClipById (id).track < 0; }),
                       selectedIds.end());
    selected = selectedIds.empty() ? ClipRef {} : findClipById (selectedIds.back());
    if (selectedTrack >= (int) session.tracks.size())
        selectedTrack = (int) session.tracks.size() - 1;
}

void MultitrackView::setTimeRange (double start, double end)
{
    start = juce::jmax (0.0, start);
    end = juce::jmax (0.0, end);
    if (end < start)
        std::swap (start, end);
    if (start == rangeStart && end == rangeEnd)
        return;
    rangeStart = start;
    rangeEnd = end;
    repaint();
    if (onSelectionChanged)
        onSelectionChanged();
}

void MultitrackView::clearTimeRange()
{
    if (! hasTimeRange())
        return;
    rangeStart = rangeEnd = 0.0;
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
    std::vector<std::uint64_t> ignore;
    if (juce::isPositiveAndBelow (moving.track, (int) session.tracks.size())
        && juce::isPositiveAndBelow (moving.clip, (int) session.tracks[(size_t) moving.track].clips.size()))
        ignore.push_back (session.tracks[(size_t) moving.track].clips[(size_t) moving.clip].id);
    double at = -1.0;
    return snapIgnoring (start, length, ignore, at);
}

double MultitrackView::snapIgnoring (double start, double length, const std::vector<std::uint64_t>& ignore, double& snappedAt) const
{
    std::vector<double> targets { 0.0, cursor };
    if (hasTimeRange())
    {
        targets.push_back (rangeStart);
        targets.push_back (rangeEnd);
    }
    if (session.sampleRate > 0.0)
        for (const auto& m : session.markers.items)
            targets.push_back ((double) m.position / session.sampleRate);
    for (const auto& track : session.tracks)
        for (const auto& clip : track.clips)
        {
            if (std::find (ignore.begin(), ignore.end(), clip.id) != ignore.end())
                continue;
            targets.push_back (clip.start);
            targets.push_back (clip.end());
        }

    const auto tolerance = snapPixels * secondsPerPixel;
    double best = start, bestDistance = tolerance;
    snappedAt = -1.0;
    for (auto target : targets)
    {
        if (std::abs (start - target) < bestDistance)
        {
            bestDistance = std::abs (start - target);
            best = target;
            snappedAt = target;
        }
        if (length > 0.0 && std::abs (start + length - target) < bestDistance)
        {
            bestDistance = std::abs (start + length - target);
            best = target - length;
            snappedAt = target;
        }
    }
    return juce::jmax (0.0, best);
}

double MultitrackView::snapPoint (double seconds, ClipRef moving) const
{
    return juce::jmax (0.0, snap (seconds, 0.0, moving));
}

juce::Rectangle<float> MultitrackView::clipBox (const Clip& clip, juce::Rectangle<int> lane) const
{
    const auto x0 = xForSeconds (clip.start), x1 = xForSeconds (clip.end());
    return { x0, (float) lane.getY() + 5.0f, juce::jmax (3.0f, x1 - x0), (float) lane.getHeight() - 11.0f };
}

MultitrackView::Hit MultitrackView::hitTest (juce::Point<int> p) const
{
    if (! lanesArea.contains (p))
        return {};

    const int t = trackAtY (p.y);
    if (t < 0 || t >= (int) session.tracks.size())
        return {};

    const auto lane = laneBounds (t);
    const auto& clips = session.tracks[(size_t) t].clips;
    const auto pos = p.toFloat();

    // Topmost (last drawn) first. The edges can be grabbed a few pixels outside the clip.
    for (int c = (int) clips.size() - 1; c >= 0; --c)
    {
        const auto& clip = clips[(size_t) c];
        const auto box = clipBox (clip, lane);
        if (! box.expanded (5.0f, 0.0f).contains (pos))
            continue;

        const ClipRef ref { t, c };
        const bool inTitle = pos.y < box.getY() + titleHeight;
        const bool wide = box.getWidth() >= 24.0f;

        if (wide && inTitle)
        {
            const auto fadeInX = xForSeconds (clip.start + clip.fadeIn);
            const auto fadeOutX = xForSeconds (clip.end() - clip.fadeOut);
            if (std::abs (pos.x - fadeInX) <= 7.0f && pos.x <= box.getCentreX())
                return { ref, DragMode::fadeIn };
            if (std::abs (pos.x - fadeOutX) <= 7.0f && pos.x > box.getCentreX())
                return { ref, DragMode::fadeOut };
        }
        if (wide || box.getWidth() >= 12.0f)
        {
            if (std::abs (pos.x - box.getX()) <= 6.0f)
                return { ref, DragMode::trimStart };
            if (std::abs (pos.x - box.getRight()) <= 6.0f)
                return { ref, DragMode::trimEnd };
        }
        // Volume points mode: the body adds and drags points; the title strip still moves the clip.
        if (envelopeMode && ! inTitle && box.contains (pos))
            return { ref, DragMode::envelopePoint, envelopePointAt (clip, box, pos) };
        if (box.contains (pos))
            return { ref, DragMode::move };
    }
    return {};
}

juce::Rectangle<float> MultitrackView::envelopeArea (juce::Rectangle<float> box) const
{
    return box.withTrimmedTop (titleHeight + 4.0f).withTrimmedBottom (4.0f);
}

int MultitrackView::envelopePointAt (const Clip& clip, juce::Rectangle<float> box, juce::Point<float> pos) const
{
    const auto area = envelopeArea (box);
    for (int i = 0; i < (int) clip.envelope.points.size(); ++i)
    {
        const auto& p = clip.envelope.points[(size_t) i];
        const auto x = xForSeconds (clip.start + (double) (p.sample - clip.sourceStart) / clip.rate());
        const auto y = area.getBottom() - p.gain * area.getHeight();
        if (pos.getDistanceFrom ({ x, y }) <= 7.0f)
            return i;
    }
    return -1;
}

void MultitrackView::dragEnvelopePoint (const juce::MouseEvent& e)
{
    auto& clip = session.tracks[(size_t) selected.track].clips[(size_t) selected.clip];
    auto& points = clip.envelope.points;
    if (! juce::isPositiveAndBelow (dragPoint, (int) points.size()))
        return;

    const auto area = envelopeArea (clipBox (clip, laneBounds (selected.track)));
    auto& p = points[(size_t) dragPoint];

    if (! e.mods.isShiftDown()) // Shift: level only
    {
        auto sample = clip.sourceStart + (juce::int64) std::llround ((secondsForX ((float) e.x) - clip.start) * clip.rate());
        auto lo = clip.sourceStart, hi = clip.sourceStart + clip.playSamples();
        if (dragPoint > 0)
            lo = juce::jmax (lo, points[(size_t) dragPoint - 1].sample + 1);
        if (dragPoint + 1 < (int) points.size())
            hi = juce::jmin (hi, points[(size_t) dragPoint + 1].sample - 1);
        p.sample = juce::jlimit (lo, juce::jmax (lo, hi), sample);
    }

    auto gain = juce::jlimit (0.0f, Envelope::maxGain, (area.getBottom() - (float) e.y) / area.getHeight());
    if (gain > 0.97f) gain = 1.0f;  // snap to 0 dB
    if (gain < 0.02f) gain = 0.0f;  // and to silence
    p.gain = gain;

    const auto db = gain <= 0.0f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (gain), 1) + " dB";
    setDragInfo (db + "   at " + formatTimeShort (clip.start + (double) (p.sample - clip.sourceStart) / clip.rate(), 3), e.getPosition());
}

void MultitrackView::setDragInfo (const juce::String& text, juce::Point<int> at)
{
    dragInfo = text;
    dragInfoPos = at;
    repaint();
}

// --- Mouse ---------------------------------------------------------------------------

void MultitrackView::mouseDown (const juce::MouseEvent& e)
{
    dragMode = DragMode::none;
    dragStarted = false;
    dragPoint = -1;

    // Middle button: drag the view around (time and tracks).
    if (e.mods.isMiddleButtonDown())
    {
        dragMode = DragMode::pan;
        panStartView = viewStart;
        panStartScroll = scrollY;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    if (markerMouseDown (e))
        return;

    if (rulerArea.contains (e.getPosition()))
    {
        // Click the ruler to place the cursor; drag along it to select a time range.
        dragMode = DragMode::range;
        rangeAnchor = juce::jmax (0.0, secondsForX ((float) e.x));
        setCursor (rangeAnchor);
        if (onCursorSet)
            onCursorSet (cursor);
        return;
    }

    if (! lanesArea.contains (e.getPosition()))
        return;

    if (e.mods.isPopupMenu() && envelopeMode)
    {
        // Right-click a volume point to remove it.
        const auto hit = hitTest (e.getPosition());
        if (hit.mode == DragMode::envelopePoint && hit.point >= 0)
        {
            selectClip (hit.ref);
            beginEdit ("Delete Volume Point");
            auto& points = session.tracks[(size_t) hit.ref.track].clips[(size_t) hit.ref.clip].envelope.points;
            points.erase (points.begin() + hit.point);
            edited();
            repaint();
            return;
        }
    }

    if (e.mods.isPopupMenu())
    {
        const auto hit = clipAt (e.getPosition());
        if (hit.track >= 0)
        {
            // Right-clicking one of several selected clips keeps them all (the menu works on all).
            const auto& clip = session.tracks[(size_t) hit.track].clips[(size_t) hit.clip];
            if (isClipSelected (clip) && selectedIds.size() > 1)
            {
                selectedIds.erase (std::find (selectedIds.begin(), selectedIds.end(), clip.id));
                selectedIds.push_back (clip.id);
                selected = hit;
                selectedTrack = hit.track;
                repaint();
                if (onSelectionChanged)
                    onSelectionChanged();
            }
            else
                selectClip (hit);
        }
        else
        {
            const int t = trackAtY (e.y);
            if (t < (int) session.tracks.size())
                selectedTrack = t;
            selectClip ({});
        }
        if (onContextMenu)
            onContextMenu (hit, secondsForX ((float) e.x));
        return;
    }

    const auto hit = hitTest (e.getPosition());
    pressed = hit.ref;
    pressMods = e.mods;
    pressedWasSelected = false;
    snapLine = -1.0;
    if (hit.ref.track >= 0)
    {
        const auto id = session.tracks[(size_t) hit.ref.track].clips[(size_t) hit.ref.clip].id;
        pressedWasSelected = std::find (selectedIds.begin(), selectedIds.end(), id) != selectedIds.end();
        const bool adding = e.mods.isCommandDown() || e.mods.isShiftDown();

        if (hit.mode == DragMode::envelopePoint || ! (adding || pressedWasSelected))
        {
            // A plain click on a clip that isn't selected: just that one (and no time range).
            selectClip (hit.ref);
            if (! adding)
                clearTimeRange();
        }
        else
        {
            // Ctrl/Shift+click adds it; a click on one of several selected clips keeps them all
            // so they can be dragged together (a click without dragging picks just that one, on
            // mouse up). Either way it becomes the main clip.
            if (pressedWasSelected)
                selectedIds.erase (std::find (selectedIds.begin(), selectedIds.end(), id));
            selectedIds.push_back (id);
            selected = hit.ref;
            selectedTrack = hit.ref.track;
            for (auto& h : headers)
                h->repaint();
            repaint();
            if (onSelectionChanged)
                onSelectionChanged();
        }

        if (hit.mode == DragMode::envelopePoint)
        {
            dragMode = DragMode::envelopePoint;
            dragPoint = hit.point;
            if (dragPoint < 0)
            {
                // A new point on the line where it was clicked (no jump in level); drag to set it.
                beginEdit ("Add Volume Point");
                dragStarted = true;
                auto& clip = session.tracks[(size_t) hit.ref.track].clips[(size_t) hit.ref.clip];
                const auto sample = juce::jlimit (clip.sourceStart, clip.sourceStart + clip.playSamples(),
                                                  clip.sourceStart + (juce::int64) std::llround ((secondsForX ((float) e.x) - clip.start) * clip.rate()));
                dragPoint = clip.envelope.add (sample, clip.envelope.gainAt ((double) sample));
                edited();
                repaint();
            }
            return;
        }

        const auto& clip = session.tracks[(size_t) hit.ref.track].clips[(size_t) hit.ref.clip];
        dragOriginal = clip;
        dragMode = clip.locked ? DragMode::none : hit.mode;

        const auto at = secondsForX ((float) e.x);
        switch (dragMode)
        {
            case DragMode::trimStart: grabOffset = at - clip.start; break;
            case DragMode::trimEnd:   grabOffset = at - clip.end(); break;
            case DragMode::fadeIn:    grabOffset = at - (clip.start + clip.fadeIn); break;
            case DragMode::fadeOut:   grabOffset = at - (clip.end() - clip.fadeOut); break;
            case DragMode::move:
            case DragMode::none:
            default:                  grabOffset = at - clip.start; break;
        }
        return;
    }

    // Empty lane: choose the track and move the cursor; dragging draws a box that selects the
    // clips it touches (with Ctrl or Shift, added to those already selected).
    const int t = trackAtY (e.y);
    selectedTrack = t < (int) session.tracks.size() ? t : selectedTrack;
    const bool adding = e.mods.isCommandDown() || e.mods.isShiftDown();
    marqueeBase = adding ? selectedIds : std::vector<std::uint64_t> {};
    if (! adding)
        selectClip ({});
    dragMode = DragMode::marquee;
    marqueeT0 = secondsForX ((float) e.x);
    marqueeY0 = e.y - lanesArea.getY() + scrollY;
    marquee = {};
}

void MultitrackView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode == DragMode::marker)
    {
        if (! dragStarted && std::abs (e.getDistanceFromDragStartX()) < 3)
            return;
        dragStarted = true;
        const auto seconds = juce::jlimit (0.0, juce::jmax (0.0, session.lengthSeconds()), secondsForX ((float) e.x));
        markerDragIndex = session.markers.move (markerDragIndex, (juce::int64) std::llround (seconds * session.sampleRate));
        repaint();
        return;
    }

    if (dragMode == DragMode::pan)
    {
        viewStart = panStartView - e.getDistanceFromDragStartX() * secondsPerPixel;
        scrollY = panStartScroll - e.getDistanceFromDragStartY();
        fit = false;
        stopAnimation();
        userScrolled();
        clampView();
        layoutHeaders();
        updateScrollBars();
        repaint();
        return;
    }

    if (dragMode == DragMode::none)
        return;

    // Remembered so the timer can keep scrolling (and dragging) while the mouse rests at an edge.
    if (dragMode != DragMode::envelopePoint)
    {
        lastDrag.reset();
        lastDrag.emplace (e);
        if (! isTimerRunning())
            startTimerHz (60);
    }

    if (dragMode == DragMode::range)
    {
        if (! dragStarted && std::abs (e.getDistanceFromDragStartX()) < 3)
            return;
        dragStarted = true;
        auto t = juce::jmax (0.0, secondsForX ((float) juce::jlimit (lanesArea.getX(), lanesArea.getRight(), e.x)));
        snapLine = -1.0;
        if (! e.mods.isAltDown())
            t = snapIgnoring (t, 0.0, {}, snapLine);
        setTimeRange (rangeAnchor, t);
        const auto time = [] (double s) { return formatTimeShort (s, 3); };
        setDragInfo ("Start " + time (rangeStart) + "   End " + time (rangeEnd) + "\nLength " + time (rangeEnd - rangeStart),
                     e.getPosition());
        return;
    }

    if (dragMode == DragMode::marquee)
    {
        if (! dragStarted && e.getDistanceFromDragStart() < dragThreshold)
            return;
        dragStarted = true;
        dragMarquee (e);
        return;
    }

    if (! hasSelectedClip())
        return;

    if (! dragStarted)
    {
        if (e.getDistanceFromDragStart() < dragThreshold)
            return;
        dragStarted = true;
        if (dragMode == DragMode::move)
        {
            // Everything selected and not locked moves together; Ctrl+drag moves copies instead.
            groupCopy = e.mods.isCommandDown();
            group.clear();
            for (const auto& r : getSelectedClips())
            {
                const auto& c = session.tracks[(size_t) r.track].clips[(size_t) r.clip];
                if (! c.locked)
                    group.push_back ({ r.track, c });
            }
            const auto mainId = session.tracks[(size_t) selected.track].clips[(size_t) selected.clip].id;
            beginEdit (juce::String (groupCopy ? "Copy " : "Move ") + (group.size() > 1 ? "Clips" : "Clip"));

            groupIds.clear();
            std::uint64_t newMain = mainId;
            for (auto& g : group)
            {
                if (groupCopy)
                {
                    const auto oldId = g.clip.id;
                    g.clip.renewId();
                    if (oldId == mainId)
                        newMain = g.clip.id;
                    session.tracks[(size_t) g.track].clips.push_back (g.clip);
                }
                groupIds.push_back (g.clip.id);
            }
            if (groupCopy)
            {
                // The copies are what's selected now (the main one last).
                selectedIds = groupIds;
                selectedIds.erase (std::remove (selectedIds.begin(), selectedIds.end(), newMain), selectedIds.end());
                selectedIds.push_back (newMain);
                selected = findClipById (newMain);
            }
            groupStart0 = dragOriginal.start;
            groupTrack0 = selected.track;
            groupTrackDelta = 0;
            dragGroup (e);
            return;
        }
        beginEdit (dragMode == DragMode::trimStart     ? "Trim Clip Start"
                 : dragMode == DragMode::trimEnd       ? "Trim Clip End"
                 : dragMode == DragMode::fadeIn        ? "Fade In"
                 : dragMode == DragMode::envelopePoint ? "Move Volume Point"
                                                       : "Fade Out");
    }

    if (dragMode == DragMode::envelopePoint)
    {
        dragEnvelopePoint (e);
        edited();
        repaint();
        return;
    }

    const bool free = e.mods.isAltDown();
    const auto t = secondsForX ((float) e.x) - grabOffset;
    auto& fromTrack = session.tracks[(size_t) selected.track];
    auto* clip = &fromTrack.clips[(size_t) selected.clip];
    const auto info = e.getPosition();
    const auto time = [] (double s) { return formatTimeShort (s, 3); };

    switch (dragMode)
    {
        case DragMode::move:
            dragGroup (e);
            return;

        case DragMode::trimStart:
        case DragMode::trimEnd:
        {
            const auto at = free ? juce::jmax (0.0, t) : snapPoint (t, selected);
            const auto keepFadeIn = clip->fadeIn, keepFadeOut = clip->fadeOut;
            *clip = dragOriginal;
            clip->fadeIn = keepFadeIn;
            clip->fadeOut = keepFadeOut;
            if (dragMode == DragMode::trimStart)
                trimClipStart (*clip, at);
            else
                trimClipEnd (*clip, at);
            updateAutoCrossfades (fromTrack);
            clip = &fromTrack.clips[(size_t) selected.clip];
            setDragInfo ((dragMode == DragMode::trimStart ? "Start " + time (clip->start) : "End " + time (clip->end()))
                             + "   Length " + time (clip->length())
                             + "\nFrom " + time (clip->sourceOffset()) + " in " + clip->name,
                         info);
            break;
        }

        case DragMode::fadeIn:
        case DragMode::fadeOut:
        {
            const bool in = dragMode == DragMode::fadeIn;
            auto length = in ? t - clip->start : clip->end() - t;
            if (length < 3.0 * secondsPerPixel)
                length = 0.0; // pulled back to the edge: no fade
            length = juce::jlimit (0.0, clip->length(), length);
            (in ? clip->fadeIn : clip->fadeOut) = length;
            (in ? clip->fadeInAuto : clip->fadeOutAuto) = false;
            setDragInfo ((in ? "Fade in " : "Fade out ") + time (length), info);
            break;
        }

        case DragMode::none:
        default:
            break;
    }

    edited();
    updateScrollBars();
    repaint();
}

void MultitrackView::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::marker)
    {
        dragMode = DragMode::none;
        const int index = markerDragIndex;
        markerDragIndex = -1;
        if (dragStarted)
        {
            dragStarted = false;
            if (onMarkersEdited)
                onMarkersEdited ("Move Marker", markersBefore);
        }
        else if (juce::isPositiveAndBelow (index, session.markers.size()))
        {
            setCursor ((double) session.markers.items[(size_t) index].position / session.sampleRate);
            if (onCursorSet)
                onCursorSet (cursor);
        }
        repaint();
        return;
    }

    lastDrag.reset();
    snapLine = -1.0;

    if (dragMode == DragMode::range)
    {
        if (dragStarted)
        {
            setCursor (rangeStart);
            if (onCursorSet)
                onCursorSet (cursor);
        }
        else
            clearTimeRange(); // a click on the ruler: just the cursor
    }
    else if (dragMode == DragMode::marquee)
    {
        if (! dragStarted)
        {
            // A click on empty space: the cursor goes there (a box drag leaves it alone).
            setCursor (marqueeT0);
            if (onCursorSet)
                onCursorSet (cursor);
            if (! (pressMods.isCommandDown() || pressMods.isShiftDown()))
                clearTimeRange();
        }
        marquee = {};
    }
    else if (pressed.track >= 0 && ! dragStarted && dragMode != DragMode::envelopePoint && pressedWasSelected)
    {
        // A click (no drag) on a clip that was already selected.
        if (pressMods.isCommandDown())
        {
            // Ctrl+click: take it out of the selection.
            const auto pressedId = session.tracks[(size_t) pressed.track].clips[(size_t) pressed.clip].id;
            selectedIds.erase (std::remove (selectedIds.begin(), selectedIds.end(), pressedId), selectedIds.end());
            syncSelection();
            repaint();
            if (onSelectionChanged)
                onSelectionChanged();
        }
        else if (! pressMods.isShiftDown())
        {
            selectClip (pressed); // just this one
            clearTimeRange();
        }
    }

    if (dragStarted && dragMode != DragMode::envelopePoint && dragMode != DragMode::range && dragMode != DragMode::marquee)
    {
        // Keep each track's clips in time order (drawing order and hit-testing rely on it).
        for (auto& track : session.tracks)
        {
            sortClips (track);
            updateAutoCrossfades (track);
        }
        syncSelection();
        if (fit)
            secondsPerPixel = fitSecondsPerPixel();
        clampView();
        updateScrollBars();
        edited();
    }
    group.clear();
    groupIds.clear();
    pressed = {};
    dragMode = DragMode::none;
    dragStarted = false;
    dragInfo.clear();
    for (auto& h : headers)
        h->repaint();
    repaint();
}

void MultitrackView::dragGroup (const juce::MouseEvent& e)
{
    if (group.empty())
        return;

    double minStart = group.front().clip.start;
    int minTrack = group.front().track, maxTrack = minTrack;
    for (const auto& g : group)
    {
        minStart = juce::jmin (minStart, g.clip.start);
        minTrack = juce::jmin (minTrack, g.track);
        maxTrack = juce::jmax (maxTrack, g.track);
    }

    // In time: where the grabbed clip would start, never pushing any clip before zero.
    auto delta = juce::jmax (-minStart, secondsForX ((float) e.x) - grabOffset - groupStart0);

    // Snap whichever moving edge is nearest another edge (Alt: no snapping).
    snapLine = -1.0;
    if (! e.mods.isAltDown())
    {
        auto ignore = groupIds;
        std::sort (ignore.begin(), ignore.end());
        std::vector<double> targets { 0.0, cursor };
        if (hasTimeRange())
        {
            targets.push_back (rangeStart);
            targets.push_back (rangeEnd);
        }
        if (session.sampleRate > 0.0)
            for (const auto& m : session.markers.items)
                targets.push_back ((double) m.position / session.sampleRate);
        for (const auto& track : session.tracks)
            for (const auto& clip : track.clips)
                if (! std::binary_search (ignore.begin(), ignore.end(), clip.id))
                {
                    targets.push_back (clip.start);
                    targets.push_back (clip.end());
                }

        double bestShift = 0.0, bestDistance = snapPixels * secondsPerPixel;
        for (const auto& g : group)
            for (const auto edge : { g.clip.start + delta, g.clip.end() + delta })
                for (const auto target : targets)
                    if (std::abs (target - edge) < bestDistance)
                    {
                        bestDistance = std::abs (target - edge);
                        bestShift = target - edge;
                        snapLine = target;
                    }
        delta = juce::jmax (-minStart, delta + bestShift);
    }

    // Between tracks: only once the mouse is well into another lane (a quarter of a lane past
    // the edge), so a clip doesn't flick between tracks while being slid along in time.
    // Shift: time only, every clip stays on its track.
    if (e.mods.isShiftDown())
        groupTrackDelta = 0;
    else
    {
        const int rel = e.y - lanesArea.getY() + scrollY;
        const int top = (groupTrack0 + groupTrackDelta) * trackHeight;
        const int slack = trackHeight / 4;
        if (rel < top - slack || rel >= top + trackHeight + slack)
            groupTrackDelta = (int) std::floor ((double) rel / trackHeight) - groupTrack0;
    }
    groupTrackDelta = juce::jlimit (-minTrack, juce::jmax (-minTrack, (int) session.tracks.size() - 1 - maxTrack), groupTrackDelta);

    // Rebuild the moved clips from how they were when the drag began.
    auto ids = groupIds;
    std::sort (ids.begin(), ids.end());
    for (auto& track : session.tracks)
        track.clips.erase (std::remove_if (track.clips.begin(), track.clips.end(),
                                           [&ids] (const Clip& c) { return std::binary_search (ids.begin(), ids.end(), c.id); }),
                           track.clips.end());
    for (const auto& g : group)
    {
        auto c = g.clip;
        c.start = juce::jmax (0.0, c.start + delta);
        session.tracks[(size_t) (g.track + groupTrackDelta)].clips.push_back (std::move (c)); // last: drawn on top
    }
    for (auto& track : session.tracks)
        updateAutoCrossfades (track);

    const int oldTrack = selected.track;
    syncSelection();
    if (selected.track >= 0)
        selectedTrack = selected.track;
    if (selected.track != oldTrack)
        for (auto& h : headers)
            h->repaint();

    if (hasSelectedClip())
    {
        const auto& c = session.tracks[(size_t) selected.track].clips[(size_t) selected.clip];
        const auto time = [] (double s) { return formatTimeShort (s, 3); };
        juce::String info = "Start " + time (c.start) + "   End " + time (c.end());
        if (group.size() > 1 || groupCopy)
            info << "\n" << (groupCopy ? "Copying " : "Moving ") << (int) group.size() << (group.size() > 1 ? " clips" : " clip");
        setDragInfo (info, e.getPosition());
    }
    edited();
    updateScrollBars();
    repaint();
}

void MultitrackView::dragMarquee (const juce::MouseEvent& e)
{
    const auto t1 = secondsForX ((float) e.x);
    const int y1 = e.y - lanesArea.getY() + scrollY;
    const auto lo = juce::jmin (marqueeT0, t1), hi = juce::jmax (marqueeT0, t1);
    const int top = juce::jmin (marqueeY0, y1), bottom = juce::jmax (marqueeY0, y1);

    marquee = juce::Rectangle<int>::leftTopRightBottom (juce::roundToInt (xForSeconds (lo)), top + lanesArea.getY() - scrollY,
                                                        juce::roundToInt (xForSeconds (hi)), bottom + lanesArea.getY() - scrollY);

    auto ids = marqueeBase;
    for (int t = 0; t < (int) session.tracks.size(); ++t)
    {
        // The clip boxes, not the whole lanes.
        if (bottom < t * trackHeight + 5 || top > (t + 1) * trackHeight - 6)
            continue;
        for (const auto& clip : session.tracks[(size_t) t].clips)
            if (clip.end() > lo && clip.start < hi && std::find (ids.begin(), ids.end(), clip.id) == ids.end())
                ids.push_back (clip.id);
    }
    if (ids != selectedIds)
    {
        selectedIds = std::move (ids);
        syncSelection();
        if (selected.track >= 0)
            selectedTrack = selected.track;
        for (auto& h : headers)
            h->repaint();
        if (onSelectionChanged)
            onSelectionChanged();
    }
    repaint();
}

void MultitrackView::autoScrollForDrag()
{
    if (! lastDrag || dragMode == DragMode::none || dragMode == DragMode::pan || dragMode == DragMode::envelopePoint)
        return;

    // Past (or near) an edge: scroll that way, faster the further out the mouse is.
    const auto& e = *lastDrag;
    constexpr int edge = 24;
    int dx = 0, dy = 0;
    if (e.x < lanesArea.getX() + edge)
        dx = e.x - (lanesArea.getX() + edge);
    else if (e.x > lanesArea.getRight() - edge)
        dx = e.x - (lanesArea.getRight() - edge);
    if (dragMode == DragMode::move || dragMode == DragMode::marquee)
    {
        if (e.y < lanesArea.getY() + edge && e.y >= lanesArea.getY() - 200)
            dy = e.y - (lanesArea.getY() + edge);
        else if (e.y > lanesArea.getBottom() - edge)
            dy = e.y - (lanesArea.getBottom() - edge);
    }
    if ((dx == 0 && dy == 0) || ! dragStarted)
        return;

    const auto beforeView = viewStart;
    const auto beforeY = scrollY;
    viewStart += (double) juce::jlimit (-80, 80, dx) * 0.5 * secondsPerPixel;
    scrollY += juce::jlimit (-60, 60, dy) / 3;
    fit = false;
    clampView();
    if (viewStart == beforeView && scrollY == beforeY)
        return;
    layoutHeaders();
    updateScrollBars();
    const auto event = *lastDrag; // mouseDrag replaces lastDrag
    mouseDrag (event);
    repaint();
}

void MultitrackView::timerCallback()
{
    const bool dragging = lastDrag.has_value() && dragMode != DragMode::none;
    if (dragging)
        autoScrollForDrag();

    bool moved = false;
    if (zoomAnimating)
    {
        const auto ratio = std::log (targetSecondsPerPixel / secondsPerPixel);
        if (std::abs (ratio) < 0.01)
        {
            secondsPerPixel = targetSecondsPerPixel;
            zoomAnimating = false;
        }
        else
            secondsPerPixel *= std::exp (ratio * 0.35);
        viewStart = zoomAnchorSeconds - (double) (zoomAnchorX - (float) lanesArea.getX()) * secondsPerPixel;
        moved = true;
    }
    if (scrollAnimating)
    {
        const auto visible = secondsPerPixel * lanesArea.getWidth();
        const auto total = juce::jmax (session.lengthSeconds() * 1.05, visible, 30.0);
        targetViewStart = juce::jlimit (0.0, juce::jmax (0.0, total - visible), targetViewStart);
        const auto diff = targetViewStart - viewStart;
        if (std::abs (diff) < 0.5 * secondsPerPixel)
        {
            viewStart = targetViewStart;
            scrollAnimating = false;
        }
        else
            viewStart += diff * 0.3;
        moved = true;
    }
    if (moved)
    {
        clampView();
        updateScrollBars();
        repaint();
    }
    if (! dragging && ! zoomAnimating && ! scrollAnimating)
        stopTimer();
}

void MultitrackView::stopAnimation()
{
    scrollAnimating = zoomAnimating = false;
    if (! lastDrag)
        stopTimer();
}

void MultitrackView::userScrolled()
{
    if (playhead >= 0.0)
        followSuspended = true;
}

void MultitrackView::mouseMove (const juce::MouseEvent& e)
{
    if (markerFlagAt (e.getPosition()) >= 0)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    const auto newHover = hitTest (e.getPosition());
    const bool hoverChanged = newHover.ref != hover.ref || newHover.mode != hover.mode || newHover.point != hover.point;
    hover = newHover;
    const bool locked = hover.ref.track >= 0 && hover.mode != DragMode::envelopePoint
                        && session.tracks[(size_t) hover.ref.track].clips[(size_t) hover.ref.clip].locked;

    switch (locked ? DragMode::none : hover.mode)
    {
        case DragMode::trimStart:
        case DragMode::trimEnd:   setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); break;
        case DragMode::fadeIn:
        case DragMode::fadeOut:   setMouseCursor (juce::MouseCursor::CrosshairCursor); break;
        case DragMode::move:      setMouseCursor (juce::MouseCursor::DraggingHandCursor); break;
        case DragMode::envelopePoint:
            setMouseCursor (hover.point >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
            break;
        case DragMode::none:
        default:                  setMouseCursor (juce::MouseCursor::NormalCursor); break;
    }

    const bool overTimeline = (lanesArea.contains (e.getPosition()) || rulerArea.contains (e.getPosition()));
    const int oldX = hoverX;
    hoverX = overTimeline ? e.x : -1;

    if (hoverChanged)
    {
        repaint();
        return;
    }
    // Just the hover line (old and new) and the ruler.
    for (int x : { oldX, hoverX })
        if (x >= 0)
            repaint (x - 1, lanesArea.getY(), 3, lanesArea.getHeight());
    repaint (rulerArea);
}

void MultitrackView::mouseExit (const juce::MouseEvent&)
{
    hoverX = -1;
    hover = {};
    repaint();
}

void MultitrackView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isMiddleButtonDown())
        return;

    const auto hit = hitTest (e.getPosition());
    if (hit.mode == DragMode::envelopePoint)
    {
        // Double-click a volume point to remove it.
        if (hit.point >= 0)
        {
            beginEdit ("Delete Volume Point");
            auto& points = session.tracks[(size_t) hit.ref.track].clips[(size_t) hit.ref.clip].envelope.points;
            points.erase (points.begin() + hit.point);
            edited();
            repaint();
        }
        return;
    }

    if (hit.ref.track >= 0 && onClipDoubleClicked)
        onClipDoubleClicked (hit.ref);
}

void MultitrackView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // The wheel scrolls in time and Ctrl+wheel zooms around the mouse, both gliding smoothly.
    // Shift+wheel, or the wheel over the track headers, scrolls the tracks up and down;
    // Alt+wheel makes the tracks taller or shorter. A sideways swipe scrolls in time.
    const bool horizontalGesture = std::abs (wheel.deltaX) > std::abs (wheel.deltaY);
    const bool overHeaders = e.x < lanesArea.getX();

    if (e.mods.isAltDown() && ! horizontalGesture)
    {
        if (wheel.deltaY != 0.0f)
            setTrackHeight (trackHeight + (wheel.deltaY > 0.0f ? 12 : -12));
        return;
    }

    if (! horizontalGesture && (overHeaders || e.mods.isShiftDown()))
    {
        scrollY -= juce::roundToInt (wheel.deltaY * 240.0f);
        clampView();
        layoutHeaders();
        updateScrollBars();
        repaint();
        return;
    }

    if (e.mods.isCommandDown() && ! horizontalGesture)
    {
        if (wheel.deltaY == 0.0f)
            return;
        if (scrollAnimating)
        {
            scrollAnimating = false;
            viewStart = targetViewStart;
            clampView();
        }
        if (! zoomAnimating)
            targetSecondsPerPixel = secondsPerPixel;
        const auto x = juce::jlimit ((float) lanesArea.getX(), (float) lanesArea.getRight(), (float) e.x);
        zoomAnchorX = x;
        zoomAnchorSeconds = secondsForX (x);
        const auto widest = juce::jmin (10.0, juce::jmax (fitSecondsPerPixel(), secondsPerPixel));
        targetSecondsPerPixel = juce::jlimit (0.0002, widest, targetSecondsPerPixel * zoomFactorForWheel (wheel.deltaY));
        zoomAnimating = true;
        fit = false;
        if (! isTimerRunning())
            startTimerHz (60);
        return;
    }

    const auto delta = horizontalGesture ? wheel.deltaX : wheel.deltaY;
    if (delta == 0.0f)
        return;
    if (zoomAnimating)
    {
        zoomAnimating = false;
        secondsPerPixel = targetSecondsPerPixel;
        viewStart = zoomAnchorSeconds - (double) (zoomAnchorX - (float) lanesArea.getX()) * secondsPerPixel;
        clampView();
    }
    if (! scrollAnimating)
        targetViewStart = viewStart;
    const auto visible = secondsPerPixel * lanesArea.getWidth();
    const auto total = juce::jmax (session.lengthSeconds() * 1.05, visible, 30.0);
    targetViewStart = juce::jlimit (0.0, juce::jmax (0.0, total - visible),
                                    targetViewStart - (double) delta * visible * 0.6);
    scrollAnimating = true;
    fit = false;
    userScrolled();
    if (! isTimerRunning())
        startTimerHz (60);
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
                paintClip (g, t, track, track.clips[(size_t) c], lane, isClipSelected (track.clips[(size_t) c]));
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

        // Takes being recorded: red clips that grow, with their live waveform.
        for (const auto& take : liveTakes)
        {
            if (take.track < 0 || take.track >= (int) session.tracks.size())
                continue;
            const auto lane = laneBounds (take.track).reduced (0, 4);
            const auto x1 = xForSeconds (take.start), x2 = xForSeconds (take.start + take.seconds);
            juce::Rectangle<float> box (x1, (float) lane.getY(), juce::jmax (2.0f, x2 - x1), (float) lane.getHeight());
            g.setColour (theme::cursor.withAlpha (0.22f));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (theme::cursor.withAlpha (0.9f));
            g.fillRoundedRectangle (box.withHeight ((float) titleHeight), 6.0f);
            g.setColour (juce::Colours::white);
            g.setFont (theme::semiboldFont (13.0f));
            g.drawText ("Recording  " + formatTimeShort (take.seconds, 1), box.withHeight ((float) titleHeight).reduced (8.0f, 0.0f),
                        juce::Justification::centredLeft, true);

            auto wave = box.withTrimmedTop ((float) titleHeight + 2.0f).reduced (0.0f, 2.0f);
            const float mid = wave.getCentreY(), half = wave.getHeight() * 0.5f;
            g.setColour (theme::cursor.brighter (0.4f));
            const int firstX = (int) juce::jmax ((float) lanesArea.getX(), box.getX());
            const int lastX = (int) juce::jmin ((float) lanesArea.getRight(), box.getRight());
            for (int x = firstX; x < lastX; ++x)
            {
                const auto from = (secondsForX ((float) x) - take.start) / take.secondsPerPeak;
                const auto to = (secondsForX ((float) x + 1.0f) - take.start) / take.secondsPerPeak;
                float p = 0.0f;
                for (int i = juce::jmax (0, (int) from); i < juce::jmin (take.numPeaks, juce::jmax ((int) from + 1, (int) to)); ++i)
                    p = juce::jmax (p, take.peaks[i]);
                const auto h = juce::jmax (0.5f, juce::jmin (1.0f, p) * half);
                g.fillRect ((float) x, mid - h, 1.0f, 2.0f * h);
            }
        }

        const float top = (float) lanesArea.getY(), bottom = (float) lanesArea.getBottom();

        // The time range: a light band through every track.
        if (hasTimeRange())
        {
            const auto x1 = xForSeconds (rangeStart), x2 = xForSeconds (rangeEnd);
            g.setColour (theme::text.withAlpha (0.13f));
            g.fillRect (x1, top, juce::jmax (1.0f, x2 - x1), bottom - top);
            g.setColour (theme::text.withAlpha (0.55f));
            g.fillRect (x1, top, 1.0f, bottom - top);
            g.fillRect (x2 - 1.0f, top, 1.0f, bottom - top);
        }

        // The box being dragged to select clips.
        if (! marquee.isEmpty())
        {
            g.setColour (theme::accent.withAlpha (0.16f));
            g.fillRect (marquee);
            g.setColour (theme::accent.brighter (0.3f));
            g.drawRect (marquee, 1);
        }

        // The edge a dragged clip (or range end) caught.
        if (snapLine >= 0.0 && dragStarted)
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.fillRect (std::floor (xForSeconds (snapLine)), top, 1.0f, bottom - top);
        }

        // Cursor and playhead
        if (session.sampleRate > 0.0)
            for (int i = 0; i < session.markers.size(); ++i)
            {
                g.setColour (theme::marker.withAlpha (i == markerDragIndex ? 1.0f : 0.8f));
                g.fillRect (std::floor (xForSeconds ((double) session.markers.items[(size_t) i].position / session.sampleRate)), top,
                            i == markerDragIndex ? 2.0f : 1.0f, bottom - top);
            }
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
    paintMarkerFlags (g);

    // The time under the mouse: a faint line through the tracks and its time on the ruler.
    if (hoverX >= lanesArea.getX() && hoverX < lanesArea.getRight() && dragInfo.isEmpty())
    {
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (lanesArea);
            g.setColour (theme::text.withAlpha (0.22f));
            g.fillRect ((float) hoverX, (float) lanesArea.getY(), 1.0f, (float) lanesArea.getHeight());
        }
        const auto label = formatTimeShort (secondsForX ((float) hoverX), 3);
        const auto font = theme::semiboldFont (12.5f);
        const int w = juce::GlyphArrangement::getStringWidthInt (font, label) + 14;
        auto pill = juce::Rectangle<int> (w, rulerArea.getHeight() - 6).withCentre ({ hoverX, rulerArea.getCentreY() });
        pill = pill.withX (juce::jlimit (rulerArea.getX(), rulerArea.getRight() - w, pill.getX()));
        g.setColour (theme::accent);
        g.fillRoundedRectangle (pill.toFloat(), theme::radiusSmall);
        g.setColour (theme::accentText);
        g.setFont (font);
        g.drawText (label, pill, juce::Justification::centred, false);
    }

    if (session.tracks.empty() || ! session.hasClips())
        paintEmpty (g);

    paintDragInfo (g);
}

void MultitrackView::paintClip (juce::Graphics& g, int trackIndex, const Track& track, const Clip& clip,
                                juce::Rectangle<int> lane, bool isSelected)
{
    const auto box = clipBox (clip, lane);
    if (box.getRight() < (float) lanesArea.getX() || box.getX() > (float) lanesArea.getRight() || clip.data == nullptr)
        return;

    const bool anySolo = std::any_of (session.tracks.begin(), session.tracks.end(), [] (const Track& t) { return t.solo; });
    const bool silent = track.mute || clip.mute || (anySolo && ! track.solo);
    const float alpha = silent ? 0.35f : 1.0f;
    const auto colour = theme::trackColour (trackIndex);
    const float corner = 6.0f;
    const bool hovered = hover.ref == ClipRef { trackIndex, (int) (&clip - track.clips.data()) };

    const juce::Graphics::ScopedSaveState state (g);
    juce::Path shape;
    shape.addRoundedRectangle (box, corner);
    g.reduceClipRegion (shape);

    // Body and title strip
    g.setColour (colour.withAlpha ((isSelected ? 0.30f : 0.18f) * alpha));
    g.fillRect (box);
    const auto title = box.withHeight (titleHeight);
    g.setColour (colour.withAlpha ((isSelected ? 0.95f : 0.75f) * alpha));
    g.fillRect (title);

    // Waveform (both channels folded together), drawn as it will sound: track and clip volume, fades.
    const auto body = box.withTrimmedTop (titleHeight + 1.0f).reduced (0.0f, 3.0f);
    const auto& data = *clip.data;
    const float trackGain = track.gainDb <= Track::minGainDb ? 0.0f : juce::Decibels::decibelsToGain (track.gainDb);
    const float gain = trackGain * clip.gain();
    const auto mid = body.getCentreY();
    const auto halfHeight = body.getHeight() * 0.5f;
    const auto length = clip.length();
    const auto fadeIn = juce::jmin (clip.fadeIn, length), fadeOut = juce::jmin (clip.fadeOut, length);

    auto fadeAt = [&] (double rel)
    {
        float f = 1.0f;
        if (rel < fadeIn)
            f *= fadeGain (clip.fadeInShape, (float) (rel / fadeIn));
        if (length - rel < fadeOut)
            f *= fadeGain (clip.fadeOutShape, (float) ((length - rel) / fadeOut));
        return f;
    };

    juce::Path columns;
    const int px0 = juce::jmax ((int) std::floor (box.getX()), lanesArea.getX());
    const int px1 = juce::jmin ((int) std::ceil (box.getRight()), lanesArea.getRight());
    const auto playEnd = clip.sourceStart + clip.playSamples();
    size_t envHint = 0;
    for (int px = px0; px < px1; ++px)
    {
        const auto t0 = secondsForX ((float) px) - clip.start;
        const auto t1 = t0 + secondsPerPixel;
        const auto s0 = juce::jmax<juce::int64> (clip.sourceStart, clip.sourceStart + (juce::int64) (t0 * data.sampleRate));
        const auto s1 = juce::jmin<juce::int64> (playEnd, clip.sourceStart + (juce::int64) (t1 * data.sampleRate) + 1);
        if (s1 <= s0)
            continue;

        auto mm = data.getMinMax (0, s0, s1);
        if (data.numChannels > 1)
        {
            const auto other = data.getMinMax (1, s0, s1);
            mm.lo = juce::jmin (mm.lo, other.lo);
            mm.hi = juce::jmax (mm.hi, other.hi);
        }
        float k = gain * fadeAt (juce::jlimit (0.0, length, (t0 + t1) * 0.5));
        if (! clip.envelope.isEmpty())
            k *= clip.envelope.gainAt ((double) (s0 + s1) * 0.5, envHint);
        const auto top = mid - juce::jlimit (-1.0f, 1.0f, mm.hi * k) * halfHeight;
        const auto bottom = mid - juce::jlimit (-1.0f, 1.0f, mm.lo * k) * halfHeight;
        columns.addRectangle ((float) px, top, 1.6f, juce::jmax (1.0f, bottom - top));
    }
    const auto waveColour = theme::isDark() ? colour.brighter (0.35f) : colour.darker (0.15f);
    juce::ColourGradient grad (waveColour.withMultipliedAlpha (0.8f * alpha), 0.0f, body.getY(),
                               waveColour.withMultipliedAlpha (0.8f * alpha), 0.0f, body.getBottom(), false);
    grad.addColour (0.5, waveColour.brighter (0.4f).withMultipliedAlpha (alpha));
    g.setGradientFill (grad);
    g.fillPath (columns);

    // Fades: shade what they take away and draw their curves.
    auto drawFade = [&] (bool in)
    {
        const auto len = in ? fadeIn : fadeOut;
        if (len <= 0.0)
            return;
        const auto xa = xForSeconds (in ? clip.start : clip.end() - len);
        const auto xb = xForSeconds (in ? clip.start + len : clip.end());
        const auto area = box.withTrimmedTop (titleHeight);
        juce::Path curve, shade;
        const int steps = juce::jlimit (2, 200, (int) (xb - xa) / 2);
        for (int i = 0; i <= steps; ++i)
        {
            const float x = xa + (xb - xa) * (float) i / (float) steps;
            const float p = (float) i / (float) steps;
            const float level = fadeGain (in ? clip.fadeInShape : clip.fadeOutShape, in ? p : 1.0f - p);
            const float y = area.getBottom() - level * area.getHeight();
            if (i == 0) { curve.startNewSubPath (x, y); shade.startNewSubPath (x, area.getY()); shade.lineTo (x, y); }
            else        { curve.lineTo (x, y); shade.lineTo (x, y); }
        }
        shade.lineTo (xb, area.getY());
        shade.closeSubPath();
        g.setColour (juce::Colours::black.withAlpha (0.4f * alpha));
        g.fillPath (shade);
        g.setColour (juce::Colours::white.withAlpha (0.85f * alpha));
        g.strokePath (curve, juce::PathStrokeType (1.5f));
    };
    drawFade (true);
    drawFade (false);

    // Volume points: an amber line (0 dB at the top, silence at the bottom of the waveform area).
    if (envelopeMode || ! clip.envelope.isEmpty())
    {
        const auto area = envelopeArea (box);
        const auto yFor = [&] (float gainValue) { return area.getBottom() - gainValue * area.getHeight(); };
        const auto sampleAt = [&] (float x) { return (double) clip.sourceStart + (secondsForX (x) - clip.start) * clip.rate(); };

        juce::Path line;
        size_t hint = 0;
        bool started = false;
        for (int px = px0; px <= px1; px += 2)
        {
            const auto y = yFor (clip.envelope.gainAt (sampleAt ((float) px), hint));
            if (! started) { line.startNewSubPath ((float) px, y); started = true; }
            else           line.lineTo ((float) px, y);
        }
        const auto amber = theme::envelope.withMultipliedAlpha (alpha * (envelopeMode ? 1.0f : 0.7f));
        g.setColour (amber);
        g.strokePath (line, juce::PathStrokeType (envelopeMode ? 2.0f : 1.5f));

        if (envelopeMode)
        {
            const bool hoveredClip = hovered && hover.mode == DragMode::envelopePoint;
            for (int i = 0; i < (int) clip.envelope.points.size(); ++i)
            {
                const auto& p = clip.envelope.points[(size_t) i];
                const auto x = xForSeconds (clip.start + (double) (p.sample - clip.sourceStart) / clip.rate());
                if (x < box.getX() - 4.0f || x > box.getRight() + 4.0f)
                    continue;
                const bool hot = hoveredClip && hover.point == i;
                const auto dot = juce::Rectangle<float> (hot ? 11.0f : 9.0f, hot ? 11.0f : 9.0f).withCentre ({ x, yFor (p.gain) });
                g.setColour (hot ? juce::Colours::white : amber);
                g.fillEllipse (dot);
                g.setColour (juce::Colours::black.withAlpha (0.5f));
                g.drawEllipse (dot, 1.0f);
            }
        }
    }

    // Title: name, with the clip volume, mute and lock when set.
    juce::String text;
    if (clip.locked)
        text << juce::String::fromUTF8 ("\xf0\x9f\x94\x92 ");
    if (clip.mute)
        text << "[muted] ";
    if (std::abs (clip.gainDb) >= 0.05f)
        text << "[" << (clip.gainDb <= Clip::minGainDb ? juce::String ("-inf") : juce::String (clip.gainDb, 1)) << " dB] ";
    text << clip.name;

    g.setColour (juce::Colours::white.withAlpha (0.95f * alpha));
    g.setFont (theme::semiboldFont (14.0f));
    const auto textArea = title.withLeft (juce::jmax (title.getX(), (float) lanesArea.getX())).reduced (10.0f, 0.0f);
    g.drawText (text, textArea, juce::Justification::centredLeft, true);

    // Fade handles, on the selected or hovered clip.
    if ((isSelected || hovered) && ! clip.locked && box.getWidth() >= 24.0f)
    {
        for (bool in : { true, false })
        {
            const auto x = xForSeconds (in ? clip.start + fadeIn : clip.end() - fadeOut);
            const bool active = hovered && hover.mode == (in ? DragMode::fadeIn : DragMode::fadeOut);
            const auto handle = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ juce::jlimit (box.getX() + 5.0f, box.getRight() - 5.0f, x),
                                                                                  title.getBottom() - 1.0f });
            g.setColour (active ? juce::Colours::white : juce::Colours::white.withAlpha (0.7f));
            g.fillEllipse (handle);
            g.setColour (colour.darker (0.4f));
            g.drawEllipse (handle, 1.2f);
        }
    }

    // Trim edge under the mouse.
    if (hovered && ! clip.locked && (hover.mode == DragMode::trimStart || hover.mode == DragMode::trimEnd))
    {
        g.setColour (juce::Colours::white);
        g.fillRect (hover.mode == DragMode::trimStart ? box.getX() : box.getRight() - 3.0f, box.getY(), 3.0f, box.getHeight());
    }

    g.setColour (isSelected ? theme::text : colour.withAlpha (0.6f * alpha));
    g.drawRoundedRectangle (box.reduced (isSelected ? 1.0f : 0.5f), corner, isSelected ? 2.0f : 1.0f);
}

void MultitrackView::paintDragInfo (juce::Graphics& g)
{
    if (dragInfo.isEmpty())
        return;

    const auto font = theme::semiboldFont (13.5f);
    const auto lines = juce::StringArray::fromLines (dragInfo);
    int width = 0;
    for (const auto& l : lines)
        width = juce::jmax (width, juce::GlyphArrangement::getStringWidthInt (font, l));
    auto r = juce::Rectangle<int> (width + 20, 10 + 19 * lines.size()).withPosition (dragInfoPos.translated (16, -12 - 19 * lines.size()));
    r = r.constrainedWithin (getLocalBounds().reduced (4));

    g.setColour (theme::menuBg.withAlpha (0.97f));
    g.fillRoundedRectangle (r.toFloat(), theme::radiusSmall);
    g.setColour (theme::accent);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), theme::radiusSmall, 1.0f);
    g.setColour (theme::text);
    g.setFont (font);
    auto text = r.reduced (10, 5);
    for (const auto& l : lines)
        g.drawText (l, text.removeFromTop (19), juce::Justification::centredLeft, false);
}

double MultitrackView::rulerStep() const
{
    const auto pxPerSecond = 1.0 / secondsPerPixel;
    static constexpr double steps[] = { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200 };
    // A label every 72 px or so: "1:45:00" is about 50 px wide.
    for (auto s : steps)
        if (s * pxPerSecond >= 72.0)
            return s;
    return steps[std::size (steps) - 1];
}

// --- Markers -------------------------------------------------------------------------

juce::Rectangle<float> MultitrackView::markerFlag (int index) const
{
    const auto& m = session.markers.items[(size_t) index];
    const auto label = juce::String (index + 1) + "  " + m.name;
    const auto width = juce::jlimit (24.0f, 180.0f, juce::GlyphArrangement::getStringWidth (theme::semiboldFont (12.5f), label) + 14.0f);
    const auto x = std::floor (xForSeconds ((double) m.position / juce::jmax (1.0, session.sampleRate)));
    return { x, (float) rulerArea.getY() + 4.0f, width, 20.0f };
}

int MultitrackView::markerFlagAt (juce::Point<int> p) const
{
    if (session.sampleRate <= 0.0 || ! rulerArea.contains (p))
        return -1;
    for (int i = session.markers.size(); --i >= 0;)
        if (markerFlag (i).expanded (2.0f, 2.0f).contains (p.toFloat()))
            return i;
    return -1;
}

void MultitrackView::paintMarkerFlags (juce::Graphics& g)
{
    if (session.markers.isEmpty() || session.sampleRate <= 0.0)
        return;
    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (rulerArea);
    g.setFont (theme::semiboldFont (12.5f));
    for (int i = 0; i < session.markers.size(); ++i)
    {
        const auto flag = markerFlag (i);
        juce::Path shape;
        shape.addRoundedRectangle (flag.getX(), flag.getY(), flag.getWidth(), flag.getHeight(), 4.0f, 4.0f, false, true, false, true);
        g.setColour (theme::marker);
        g.fillPath (shape);
        g.setColour (juce::Colour (0xff10261f));
        g.drawText (juce::String (i + 1) + "  " + session.markers.items[(size_t) i].name,
                    flag.withTrimmedLeft (6.0f).withTrimmedRight (6.0f), juce::Justification::centredLeft, true);
    }
}

bool MultitrackView::markerMouseDown (const juce::MouseEvent& e)
{
    const int index = markerFlagAt (e.getPosition());
    if (index < 0)
        return false;

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Rename Marker...");
        menu.addItem (2, "Delete Marker");
        juce::Component::SafePointer<MultitrackView> safe (this);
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
    markersBefore = session.markers;
    return true;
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
    // Unlabelled ticks between the labels at the finest round time that still has room
    // (e.g. every 5 minutes between 15-minute labels, every minute between 5-minute ones).
    int minorDivisions = 1;
    for (int div : { 2, 3, 4, 5, 6, 10, 12, 15 })
    {
        const double minor = step / div;
        static constexpr double roundTimes[] = { 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800 };
        const bool round = std::any_of (std::begin (roundTimes), std::end (roundTimes), [minor] (double r) { return std::abs (r - minor) < 1.0e-9; });
        if (round && minor * pxPerSecond >= 9.0)
            minorDivisions = div;
    }
    // Halfway ticks a little taller, when there are any.
    const int half = minorDivisions % 2 == 0 ? minorDivisions / 2 : -1;

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area);

    if (hasTimeRange())
    {
        const auto x1 = xForSeconds (rangeStart), x2 = xForSeconds (rangeEnd);
        g.setColour (theme::accent.withAlpha (0.45f));
        g.fillRect (x1, (float) area.getY() + 1.0f, juce::jmax (1.0f, x2 - x1), (float) area.getHeight() - 1.0f);
    }

    g.setFont (theme::uiFont (theme::minFontSize));

    const auto endSeconds = viewStart + secondsPerPixel * lanesArea.getWidth();
    for (auto k = (juce::int64) std::floor (viewStart / step); (double) k * step <= endSeconds + step; ++k)
    {
        const auto t = (double) k * step;
        const auto x = xForSeconds (t);
        g.setColour (theme::textDim.withAlpha (0.6f));
        g.fillRect (x, (float) area.getY() + 1.0f, 1.0f, 8.0f);
        g.setColour (theme::gridStrong);
        for (int m = 1; m < minorDivisions; ++m)
            g.fillRect (xForSeconds (t + step * m / minorDivisions), (float) area.getY() + 1.0f, 1.0f, m == half ? 6.0f : 4.0f);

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
    g.drawFittedText ("Drag files here from the Files list or Explorer, or press Insert. Drag a clip's edges to trim it,\n"
                      "its top corners to fade it; S splits at the cursor, F2 or a double-click opens its properties.",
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
