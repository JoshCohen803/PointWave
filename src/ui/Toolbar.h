#pragma once

#include "ui/IconButton.h"
#include "ui/LcdDisplay.h"

namespace pointwave
{
// Top toolbar: file, transport and zoom buttons, the LCD, and the mode switch.
class Toolbar final : public juce::Component
{
public:
    Toolbar()
    {
        for (auto* b : allButtons())
            addAndMakeVisible (b);

        addAndMakeVisible (lcd);

        waveformMode.setToggleState (true, juce::dontSendNotification);
        waveformMode.setConnectedEdges (juce::Button::ConnectedOnRight);
        multitrackMode.setConnectedEdges (juce::Button::ConnectedOnLeft);
        waveformMode.setTooltip ("Edit one file (Ctrl+1)");
        multitrackMode.setTooltip ("Mix files on tracks (Ctrl+3)");
        for (auto* b : { &waveformMode, &multitrackMode })
        {
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
    }

    IconButton open        { "Open (Ctrl+O)", Icon::open };
    IconButton toStart     { "Go to start (Home)", Icon::toStart };
    IconButton rewind      { "Rewind 5 seconds (Ctrl+Left)", Icon::rewind };
    IconButton play        { "Play / Stop (Space)", Icon::play };
    IconButton stop        { "Stop", Icon::stop };
    IconButton fastForward { "Fast forward 5 seconds (Ctrl+Right)", Icon::fastForward };
    IconButton toEnd       { "Go to end (End)", Icon::toEnd };
    IconButton loop        { "Loop (Ctrl+L)", Icon::loop };
    IconButton zoomIn      { "Zoom in (Ctrl+=)", Icon::zoomIn };
    IconButton zoomOut     { "Zoom out (Ctrl+-)", Icon::zoomOut };
    IconButton zoomFit     { "Zoom to fit (Ctrl+0)", Icon::zoomFit };
    IconButton spectrogram { "Spectrogram (Ctrl+Shift+P)", Icon::spectrogram };
    IconButton settings    { "Settings", Icon::settings };

    LcdDisplay lcd;
    juce::TextButton waveformMode { "Waveform" }, multitrackMode { "Multitrack" };

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::border);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.drawHorizontalLine (0, 0.0f, (float) getWidth());

        g.setColour (theme::border);
        for (auto x : separators)
            g.drawVerticalLine (x, 8.0f, (float) getHeight() - 8.0f);
    }

    void resized() override
    {
        separators.clear();
        auto r = getLocalBounds().reduced (6, 5);
        const int size = r.getHeight();

        auto place = [&] (juce::Component& c) { c.setBounds (r.removeFromLeft (size)); };
        auto gap = [&]
        {
            r.removeFromLeft (5);
            separators.add (r.getX());
            r.removeFromLeft (6);
        };

        place (open);
        gap();
        for (auto* b : { &toStart, &rewind, &play, &stop, &fastForward, &toEnd, &loop })
            place (*b);
        gap();
        for (auto* b : { &zoomIn, &zoomOut, &zoomFit })
            place (*b);
        gap();
        place (spectrogram);
        gap();

        lcd.setBounds (r.removeFromLeft (juce::jmin (480, r.getWidth() - 260)));

        settings.setBounds (r.removeFromRight (size));
        r.removeFromRight (10);
        auto modes = r.removeFromRight (180).withSizeKeepingCentre (180, 26);
        waveformMode.setBounds (modes.removeFromLeft (90));
        multitrackMode.setBounds (modes);
    }

private:
    std::vector<juce::Button*> allButtons()
    {
        return { &open, &toStart, &rewind, &play, &stop, &fastForward, &toEnd, &loop,
                 &zoomIn, &zoomOut, &zoomFit, &spectrogram, &settings };
    }

    juce::Array<int> separators;
};
} // namespace pointwave
