#pragma once

#include "audio/Recorder.h"
#include "audio/RecordInput.h"
#include "ui/Theme.h"

namespace pointwave
{
// Settings > Recording: the input device, the input new recordings use (multitrack tracks each
// choose their own with their R button), where recordings go, and a live input check.
class RecordingSettingsPage final : public juce::Component,
                                    private juce::Timer
{
public:
    RecordingSettingsPage (Recorder& r, juce::PropertiesFile& settings) : recorder (r), props (settings)
    {
        device.addItem ("Windows default input", 1);
        const auto saved = props.getValue ("recordDevice");
        int id = 2;
        for (auto& name : recorder.getInputDeviceNames())
        {
            device.addItem (name, id);
            if (name == saved)
                device.setSelectedId (id, juce::dontSendNotification);
            ++id;
        }
        if (device.getSelectedId() == 0)
            device.setSelectedId (1, juce::dontSendNotification);
        device.onChange = [this]
        {
            props.setValue ("recordDevice", device.getSelectedId() == 1 ? juce::String() : device.getText());
            props.saveIfNeeded();
            stopCheck();
        };
        addAndMakeVisible (device);

        const auto current = RecordInput::fromString (props.getValue ("recordInput", "1"));
        id = 1;
        for (auto& in : RecordInput::choices (8))
        {
            input.addItem (in.describe(), id);
            if (in == current)
                input.setSelectedId (id, juce::dontSendNotification);
            ++id;
        }
        input.onChange = [this]
        {
            props.setValue ("recordInput", RecordInput::choices (8)[(size_t) input.getSelectedItemIndex()].toString());
            props.saveIfNeeded();
        };
        addAndMakeVisible (input);

        browse.onClick = [this] { chooseFolder(); };
        addAndMakeVisible (browse);

        check.onClick = [this] { recorder.isOpen() && ! recorder.isRecording() ? stopCheck() : startCheck(); };
        addAndMakeVisible (check);
    }

    ~RecordingSettingsPage() override { stopCheck(); }

    // Where recordings go when there's no saved project to keep them beside.
    static juce::File recordingsFolder (juce::PropertiesFile& settings)
    {
        const juce::File chosen (settings.getValue ("recordFolder"));
        return chosen.getFullPathName().isNotEmpty() ? chosen
               : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("PointWave Recordings");
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        auto r = getLocalBounds().reduced (20, 16);
        auto heading = [&] (const juce::String& text)
        {
            g.setColour (theme::text);
            g.setFont (theme::semiboldFont (15.0f));
            g.drawText (text, r.removeFromTop (22), juce::Justification::centredLeft);
        };
        auto note = [&] (const juce::String& text, int lines = 1)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::uiFont (13.0f));
            g.drawFittedText (text, r.removeFromTop (20 * lines), juce::Justification::centredLeft, lines);
        };

        heading ("Input device");
        r.removeFromTop (40);
        note ("PointWave opens it only while recording. Nothing is played back while you record (no monitoring).");
        r.removeFromTop (14);
        heading ("Input for recordings in Waveform view");
        r.removeFromTop (40);
        note ("In Multitrack, each track's R button arms it; right-click R to choose that track's input.");
        r.removeFromTop (14);
        heading ("Recordings folder");
        r.removeFromTop (4);
        auto folderRow = r.removeFromTop (32);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (14.0f));
        g.drawText (recordingsFolder (props).getFullPathName(), folderRow.withTrimmedRight (110), juce::Justification::centredLeft, true);
        note ("Multitrack takes in a saved project go in its \"<project> Audio\" folder instead.");
        r.removeFromTop (14);
        heading ("Check the input");
        r.removeFromTop (40);

        if (recorder.isOpen() && ! recorder.isRecording())
        {
            // Level bars for the input's first two channels.
            auto bars = levelArea;
            for (int ch = 0; ch < 2; ++ch)
            {
                auto bar = bars.removeFromTop (12);
                bars.removeFromTop (6);
                g.setColour (theme::meterTrack);
                g.fillRoundedRectangle (bar.toFloat(), 3.0f);
                const auto db = juce::Decibels::gainToDecibels (shown[ch], -60.0f);
                const auto w = (float) bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                g.setColour (db > -3.0f ? theme::meterHigh : db > -12.0f ? theme::meterMid : theme::meterLow);
                g.fillRoundedRectangle (bar.toFloat().withWidth (w), 3.0f);
            }
            g.setColour (theme::textDim);
            g.setFont (theme::uiFont (13.0f));
            g.drawText (recorder.getDeviceName() + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String (recorder.getSampleRate() / 1000.0, 1) + juce::String (juce::CharPointer_UTF8 (" kHz  \xc2\xb7  "))
                            + juce::String (recorder.getInputChannelNames().size()) + " channels",
                        levelArea.withY (levelArea.getBottom() + 2).withHeight (20), juce::Justification::centredLeft, true);
        }
        else if (checkError.isNotEmpty())
        {
            g.setColour (theme::error);
            g.setFont (theme::uiFont (13.0f));
            g.drawFittedText (checkError, levelArea.withHeight (40), juce::Justification::centredLeft, 2);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 16);
        r.removeFromTop (26);
        device.setBounds (r.removeFromTop (32).removeFromLeft (420));
        r.removeFromTop (8 + 20 + 14 + 22 + 4);
        input.setBounds (r.removeFromTop (32).removeFromLeft (260));
        r.removeFromTop (8 + 20 + 14 + 22 + 4);
        browse.setBounds (r.removeFromTop (32).removeFromRight (100));
        r.removeFromTop (20 + 14 + 22 + 4);
        auto checkRow = r.removeFromTop (32);
        check.setBounds (checkRow.removeFromLeft (150));
        levelArea = checkRow.withTrimmedLeft (16).withHeight (30).withWidth (juce::jmin (360, checkRow.getWidth() - 16));
    }

private:
    void startCheck()
    {
        checkError = recorder.open (props.getValue ("recordDevice"));
        check.setButtonText (checkError.isEmpty() ? "Stop" : "Check input");
        if (checkError.isEmpty())
            startTimerHz (30);
        repaint();
    }

    void stopCheck()
    {
        stopTimer();
        if (recorder.isOpen() && ! recorder.isRecording())
            recorder.close();
        check.setButtonText ("Check input");
        shown[0] = shown[1] = 0.0f;
        repaint();
    }

    void timerCallback() override
    {
        float peak[2];
        recorder.getAndResetLevels (peak);
        for (int ch = 0; ch < 2; ++ch)
            shown[ch] = juce::jmax (peak[ch], shown[ch] * 0.85f);
        repaint (levelArea.expanded (2, 24));
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Recordings folder", recordingsFolder (props));
        juce::Component::SafePointer<RecordingSettingsPage> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
        {
            auto* self = safe.getComponent();
            if (self == nullptr || fc.getResult() == juce::File())
                return;
            self->props.setValue ("recordFolder", fc.getResult().getFullPathName());
            self->props.saveIfNeeded();
            self->repaint();
        });
    }

    Recorder& recorder;
    juce::PropertiesFile& props;
    juce::ComboBox device, input;
    juce::TextButton browse { "Change..." }, check { "Check input" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> levelArea;
    juce::String checkError;
    float shown[2] {};
};
} // namespace pointwave
