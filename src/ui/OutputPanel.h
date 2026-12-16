#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Always-visible playback controls beside the meters: master volume and playback speed.
// Both can be changed while audio plays.
class OutputPanel final : public juce::Component
{
public:
    static constexpr double minVolumeDb = -60.0, maxVolumeDb = 6.0;

    OutputPanel()
    {
        volume.setRange (minVolumeDb, maxVolumeDb, 0.1);
        volume.setSkewFactorFromMidPoint (-12.0);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip ("Playback volume (double-click for 0 dB). Doesn't change the file or the meters.");
        volume.onValueChange = [this]
        {
            repaint();
            if (onVolumeChange)
                onVolumeChange (volume.getValue());
        };

        speed.setRange (0.5, 3.0, 0.05);
        speed.setSkewFactorFromMidPoint (1.25);
        speed.setDoubleClickReturnValue (true, 1.0);
        speed.setTooltip ("Playback speed; the pitch stays the same (double-click for 1x)");
        speed.onValueChange = [this]
        {
            repaint();
            if (onSpeedChange)
                onSpeedChange (speed.getValue());
        };

        for (auto* s : { &volume, &speed })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s->setWantsKeyboardFocus (false);
            s->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (s);
        }
        volume.setValue (0.0, juce::dontSendNotification);
        speed.setValue (1.0, juce::dontSendNotification);

        for (auto* b : { &speed1, &speed125, &speed15, &speed2 })
        {
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            b->getProperties().set ("pill", true);
            addAndMakeVisible (b);
        }
        speed1.onClick   = [this] { speed.setValue (1.0); };
        speed125.onClick = [this] { speed.setValue (1.25); };
        speed15.onClick  = [this] { speed.setValue (1.5); };
        speed2.onClick   = [this] { speed.setValue (2.0); };
    }

    std::function<void (double dB)> onVolumeChange;
    std::function<void (double speed)> onSpeedChange;

    void setVolumeDb (double dB)  { volume.setValue (dB); }
    void setSpeed (double x)      { speed.setValue (x); }
    double getVolumeDb() const    { return volume.getValue(); }
    double getSpeed() const       { return speed.getValue(); }

    static float gainForDb (double dB)
    {
        return dB <= minVolumeDb ? 0.0f : juce::Decibels::decibelsToGain ((float) dB);
    }

    static constexpr int preferredHeight = 176;

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (theme::panelBg);
        g.fillRoundedRectangle (bounds, theme::radiusLarge);
        g.setColour (theme::border);
        g.drawRoundedRectangle (bounds, theme::radiusLarge, 1.0f);

        const auto v = volume.getValue();
        drawHeading (g, volumeLabel, "VOLUME", v <= minVolumeDb ? juce::String ("Off")
                                                     : (v > 0.0 ? "+" : "") + juce::String (v, 1) + " dB",
                     std::abs (v) > 0.05);
        const auto x = speed.getValue();
        drawHeading (g, speedLabel, "SPEED", juce::String (x, 2) + juce::String::fromUTF8 ("\xc3\x97"),
                     std::abs (x - 1.0) > 0.001);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        volumeLabel = r.removeFromTop (18);
        volume.setBounds (r.removeFromTop (28));
        r.removeFromTop (10);
        speedLabel = r.removeFromTop (18);
        speed.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);

        auto row = r.removeFromTop (26);
        const int w = row.getWidth() / 4;
        for (auto* b : { &speed1, &speed125, &speed15 })
            b->setBounds (row.removeFromLeft (w).reduced (2, 0));
        speed2.setBounds (row.reduced (2, 0));
    }

private:
    static void drawHeading (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label,
                             const juce::String& value, bool highlight)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::semiboldFont (11.0f));
        g.drawText (label, area, juce::Justification::centredLeft);
        g.setColour (highlight ? theme::accent.brighter (theme::isDark() ? 0.5f : 0.0f) : theme::text);
        g.setFont (theme::semiboldFont (13.5f));
        g.drawText (value, area, juce::Justification::centredRight);
    }

    juce::Slider volume, speed;
    juce::TextButton speed1 { "1x" }, speed125 { "1.25" }, speed15 { "1.5" }, speed2 { "2x" };
    juce::Rectangle<int> volumeLabel, speedLabel;
};
} // namespace pointwave
