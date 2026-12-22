#pragma once

#include "ui/IconButton.h"
#include "ui/LcdDisplay.h"

namespace pointwave
{
// Top toolbar: file actions, the transport capsule (with the big Play button), the time
// readout, zoom, the view switch (Waveform / Spectrogram / Multitrack) and Settings.
class Toolbar final : public juce::Component
{
public:
    Toolbar()
    {
        for (auto* b : allButtons())
            addAndMakeVisible (b);
        addChildComponent (stop); // Play turns into Stop while playing; kept for the command wiring

        play.setHero (true);
        play.setIconScale (0.5f);
        addAndMakeVisible (lcd);

        waveformMode.setConnectedEdges (juce::Button::ConnectedOnRight);
        spectrogramMode.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        multitrackMode.setConnectedEdges (juce::Button::ConnectedOnLeft);
        waveformMode.setTooltip ("Edit one file (Ctrl+1)");
        spectrogramMode.setTooltip ("Spectrogram of the file (Ctrl+2)");
        multitrackMode.setTooltip ("Mix files on tracks (Ctrl+3)");
        for (auto* b : { &waveformMode, &spectrogramMode, &multitrackMode })
        {
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        waveformMode.setToggleState (true, juce::dontSendNotification);
    }

    // Play shows Stop while playing.
    void setPlaying (bool isPlaying)
    {
        play.setIcon (isPlaying ? Icon::stop : Icon::play);
        play.setTooltip (isPlaying ? "Stop (Space)" : "Play (Space)");
    }

    void setRecording (bool isRecording)
    {
        record.setToggleState (isRecording, juce::dontSendNotification);
        record.setTooltip (isRecording ? "Stop recording (R or Space)" : "Record (R)");
    }

    IconButton open        { "Open (Ctrl+O)", Icon::open };
    IconButton save        { "Save (Ctrl+S)", Icon::save };
    IconButton render      { "Render to WAV, FLAC or MP3 (Ctrl+Alt+R)", Icon::render };
    IconButton undo        { "Undo (Ctrl+Z)", Icon::undo };
    IconButton redo        { "Redo (Ctrl+Y)", Icon::redo };
    IconButton record      { "Record (R)", Icon::record };
    IconButton toStart     { "Go to start (Home)", Icon::toStart };
    IconButton rewind      { "Back 5 seconds (Ctrl+Left)", Icon::rewind };
    IconButton play        { "Play (Space)", Icon::play };
    IconButton stop        { "Stop", Icon::stop };
    IconButton fastForward { "Forward 5 seconds (Ctrl+Right)", Icon::fastForward };
    IconButton toEnd       { "Go to end (End)", Icon::toEnd };
    IconButton loop        { "Loop (Ctrl+L)", Icon::loop };
    IconButton zoomIn      { "Zoom in (Ctrl+=)", Icon::zoomIn };
    IconButton zoomOut     { "Zoom out (Ctrl+-)", Icon::zoomOut };
    IconButton zoomFit     { "Zoom to fit (Ctrl+0)", Icon::zoomFit };
    IconButton envelope    { "Volume envelope (E): click the line to add points, drag to ramp", Icon::envelope };
    IconButton settings    { "Settings (Ctrl+,)", Icon::settings };

    LcdDisplay lcd;
    juce::TextButton waveformMode { "Waveform" }, spectrogramMode { "Spectrogram" }, multitrackMode { "Multitrack" };

    static constexpr int preferredHeight = 68;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);

        // Transport capsule
        g.setColour (theme::panelBg);
        g.fillRoundedRectangle (capsule.toFloat(), (float) capsule.getHeight() * 0.5f);
        g.setColour (theme::border);
        g.drawRoundedRectangle (capsule.toFloat().reduced (0.5f), (float) capsule.getHeight() * 0.5f, 1.0f);

        g.setColour (theme::border);
        for (auto x : separators)
            g.fillRect (x, getHeight() / 2 - 12, 1, 24);
    }

    void resized() override
    {
        separators.clear();
        auto r = getLocalBounds().reduced (12, 10);
        const int button = 38;
        const int cy = r.getCentreY();

        auto place = [&] (juce::Component& c, int w, int h)
        {
            c.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, h));
        };
        auto gap = [&] (int w, bool line)
        {
            if (line)
            {
                r.removeFromLeft (w / 2);
                separators.add (r.getX());
                r.removeFromLeft (w - w / 2);
            }
            else
                r.removeFromLeft (w);
        };

        // Right side first: settings and the view switch.
        settings.setBounds (r.removeFromRight (button).withSizeKeepingCentre (button, button));
        r.removeFromRight (12);
        const bool compact = getWidth() < 1180;
        auto modes = r.removeFromRight (compact ? 270 : 330).withSizeKeepingCentre (compact ? 270 : 330, 34);
        const int segment = modes.getWidth() / 3;
        waveformMode.setBounds (modes.removeFromLeft (segment));
        spectrogramMode.setBounds (modes.removeFromLeft (segment));
        multitrackMode.setBounds (modes);
        r.removeFromRight (16);

        for (auto* b : { &open, &save, &render })
            place (*b, button, button);
        gap (16, true);
        for (auto* b : { &undo, &redo })
            place (*b, button, button);
        gap (16, true);
        place (envelope, button, button);
        gap (20, false);

        // Transport capsule
        const int capsuleStart = r.getX();
        r.removeFromLeft (8);
        for (auto* b : { &record, &toStart, &rewind })
            place (*b, 36, 36);
        r.removeFromLeft (4);
        place (play, 48, 48);
        r.removeFromLeft (4);
        for (auto* b : { &fastForward, &toEnd, &loop })
            place (*b, 36, 36);
        r.removeFromLeft (8);
        capsule = juce::Rectangle<int> (capsuleStart, cy - 28, r.getX() - capsuleStart, 56);
        stop.setBounds (loop.getBounds());

        gap (20, false);

        // Zoom group sits at the right of the remaining space; the readout fills the middle.
        // On narrow windows the zoom buttons step aside (they stay in the View menu) so the
        // readout always has room.
        const bool showZoom = r.getWidth() >= 3 * button + 16 + 300;
        for (auto* b : { &zoomIn, &zoomOut, &zoomFit })
            b->setVisible (showZoom);
        if (showZoom)
        {
            auto zoom = r.removeFromRight (3 * button);
            for (auto* b : { &zoomIn, &zoomOut, &zoomFit })
                b->setBounds (zoom.removeFromLeft (button).withSizeKeepingCentre (button, button));
            r.removeFromRight (16);
        }

        const int lcdWidth = juce::jlimit (0, 520, r.getWidth());
        lcd.setBounds (r.removeFromLeft (lcdWidth).withSizeKeepingCentre (lcdWidth, 52));
    }

private:
    std::vector<juce::Button*> allButtons()
    {
        return { &open, &save, &render, &undo, &redo, &record, &toStart, &rewind, &play, &fastForward, &toEnd, &loop,
                 &zoomIn, &zoomOut, &zoomFit, &settings, &envelope };
    }

    juce::Rectangle<int> capsule;
    juce::Array<int> separators;
};
} // namespace pointwave
