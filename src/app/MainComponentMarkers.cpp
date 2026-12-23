#include "app/MainComponent.h"
#include "util/TimeFormat.h"

// Markers: M adds one at the cursor (or where you are listening, while playing), 1-9 jump to
// marker 1-9 (as in Reaper), Ctrl+Shift+Left/Right jump to the previous/next one. Each file has
// its own markers (saved in the WAV as cue points); a multitrack session has its own too.
namespace pointwave
{
MarkerList* MainComponent::activeMarkers()
{
    if (multitrack)
        return session.sampleRate > 0.0 ? &session.markers : nullptr;
    auto* doc = activeDoc();
    return doc != nullptr && doc->isReady() ? &doc->markers : nullptr;
}

double MainComponent::markerRate() const
{
    if (multitrack)
        return session.sampleRate > 0.0 ? session.sampleRate : 48000.0;
    auto* doc = const_cast<MainComponent*> (this)->activeDoc();
    return doc != nullptr ? doc->getSampleRate() : 44100.0;
}

juce::int64 MainComponent::markerLength()
{
    if (multitrack)
        return session.lengthInSamples();
    auto* doc = activeDoc();
    return doc != nullptr ? doc->getNumSamples() : 0;
}

juce::int64 MainComponent::markerCursor()
{
    // While playing, mark what you are hearing (allowing for the output latency).
    if (engine.isPlaying() && ! playingOther())
        return juce::jlimit<juce::int64> (0, markerLength(),
                                          (juce::int64) engine.positionHeardAt (juce::Time::getMillisecondCounterHiRes()));
    if (multitrack)
        return (juce::int64) std::llround (multitrackView.getCursor() * markerRate());
    auto* doc = activeDoc();
    return doc != nullptr ? doc->cursor : 0;
}

void MainComponent::goToMarkerPosition (juce::int64 position)
{
    if (multitrack)
        multitrackGoTo ((double) position / markerRate());
    else
        goTo (position);
}

void MainComponent::changeMarkers (const juce::String& name, const std::function<void (MarkerList&)>& change)
{
    if (multitrack)
    {
        if (session.sampleRate <= 0.0)
            return;
        pushSessionUndo (name);
        change (session.markers);
        sessionEdited();
        markersChanged();
        return;
    }

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! canEdit())
        return;
    const auto before = doc->markers;
    change (doc->markers);
    pushMarkerEdit (*doc, name, before);
}

void MainComponent::pushMarkerEdit (AudioDocument& doc, const juce::String& name, const MarkerList& before)
{
    EditStep step;
    step.name = name;
    step.envelopeOnly = true; // no samples change
    step.envelopeBefore = step.envelopeAfter = doc.envelope;
    step.markersBefore = before;
    step.markersAfter = doc.markers;
    step.cursorBefore = step.cursorAfter = doc.cursor;
    step.selStartBefore = step.selStartAfter = doc.selStart;
    step.selEndBefore = step.selEndAfter = doc.selEnd;
    doc.history.push (std::move (step));
    markersChanged (doc);
}

void MainComponent::markersChanged (AudioDocument& doc)
{
    if (activeDoc() == &doc)
        markersChanged();
    fileList.refresh();
}

void MainComponent::markersChanged()
{
    waveform.repaint();
    multitrackView.repaint();
    markerPanel.refresh();
    commands.commandStatusChanged();
    updateStatus();
}

void MainComponent::addMarker()
{
    if (activeMarkers() == nullptr)
        return;
    const auto position = markerCursor();
    changeMarkers ("Add Marker", [position] (MarkerList& m)
    {
        for (auto& existing : m.items)
            if (existing.position == position)
                return; // already one here
        m.add (position, m.nextName());
    });
    if (! markerPanelShown && ! markerPanelClosedByUser)
        showMarkerPanel (true);
}

void MainComponent::jumpToMarker (bool forward)
{
    auto* markers = activeMarkers();
    if (markers == nullptr)
        return;
    const auto from = multitrack ? (juce::int64) std::llround (multitrackView.getCursor() * markerRate())
                                 : (engine.isPlaying() && ! playingOther() ? engine.getPosition() : activeDoc()->cursor);
    const int index = forward ? markers->nextAfter (from) : markers->lastBefore (from);
    if (index >= 0)
        goToMarkerPosition (markers->items[(size_t) index].position);
}

void MainComponent::goToMarker (int index)
{
    if (auto* markers = activeMarkers(); markers != nullptr && juce::isPositiveAndBelow (index, markers->size()))
        goToMarkerPosition (markers->items[(size_t) index].position);
}

int MainComponent::markerAtCursor()
{
    // The marker at the cursor, or else the last one before it.
    auto* markers = activeMarkers();
    if (markers == nullptr || markers->isEmpty())
        return -1;
    const auto at = multitrack ? (juce::int64) std::llround (multitrackView.getCursor() * markerRate()) : activeDoc()->cursor;
    for (int i = 0; i < markers->size(); ++i)
        if (markers->items[(size_t) i].position == at)
            return i;
    return markers->lastBefore (at);
}

void MainComponent::renameMarker (int index)
{
    auto* markers = activeMarkers();
    if (markers == nullptr || ! juce::isPositiveAndBelow (index, markers->size()))
        return;

    auto* window = new juce::AlertWindow ("Rename Marker", "Marker " + juce::String (index + 1) + " at "
                                          + formatTimeShort ((double) markers->items[(size_t) index].position / markerRate(), 2),
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", markers->items[(size_t) index].name);
    window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    const auto position = markers->items[(size_t) index].position;
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window, position] (int result)
    {
        auto* self = safe.getComponent();
        const auto name = window->getTextEditorContents ("name").trim();
        if (self == nullptr || result != 1 || name.isEmpty())
            return;
        self->changeMarkers ("Rename Marker", [position, name] (MarkerList& m)
        {
            for (auto& marker : m.items)
                if (marker.position == position)
                {
                    marker.name = name;
                    break;
                }
        });
    }), true);
    if (auto* editor = window->getTextEditor ("name"))
    {
        editor->grabKeyboardFocus();
        editor->selectAll();
    }
}

void MainComponent::deleteMarker (int index)
{
    auto* markers = activeMarkers();
    if (markers == nullptr || ! juce::isPositiveAndBelow (index, markers->size()))
        return;
    changeMarkers ("Delete Marker", [index] (MarkerList& m) { m.remove (index); });
}

void MainComponent::deleteAllMarkers()
{
    auto* markers = activeMarkers();
    if (markers == nullptr || markers->isEmpty())
        return;
    changeMarkers ("Delete All Markers", [] (MarkerList& m) { m.items.clear(); });
}

void MainComponent::showMarkerPanel (bool show)
{
    markerPanelShown = show;
    markerPanel.setVisible (show);
    appProperties.getUserSettings()->setValue ("showMarkers", show);
    resized();
    commands.commandStatusChanged();
}

void MainComponent::setupMarkers()
{
    waveform.onMarkersEdited = [this] (const juce::String& name, const MarkerList& before)
    {
        if (auto* doc = activeDoc())
            pushMarkerEdit (*doc, name, before);
    };
    waveform.onMarkerRename = [this] (int index) { renameMarker (index); };
    waveform.onMarkerDelete = [this] (int index) { deleteMarker (index); };

    multitrackView.onMarkersEdited = [this] (const juce::String& name, const MarkerList& before)
    {
        // The view moved a session marker: record the state before the move for undo.
        auto moved = session.markers;
        session.markers = before;
        pushSessionUndo (name);
        session.markers = moved;
        sessionEdited();
        markersChanged();
    };
    multitrackView.onMarkerRename = [this] (int index) { renameMarker (index); };
    multitrackView.onMarkerDelete = [this] (int index) { deleteMarker (index); };

    markerPanel.getMarkers = [this] { return activeMarkers(); };
    markerPanel.getRate = [this] { return markerRate(); };
    markerPanel.onGoTo = [this] (int index) { goToMarker (index); };
    markerPanel.onRename = [this] (int index) { renameMarker (index); };
    markerPanel.onDelete = [this] (int index) { deleteMarker (index); };
    markerPanel.onClose = [this] { markerPanelClosedByUser = true; showMarkerPanel (false); };
    addChildComponent (markerPanel);

    markerPanelShown = appProperties.getUserSettings()->getBoolValue ("showMarkers", false);
    markerPanelClosedByUser = appProperties.getUserSettings()->containsKey ("showMarkers") && ! markerPanelShown;
    markerPanel.setVisible (markerPanelShown);
}
} // namespace pointwave
