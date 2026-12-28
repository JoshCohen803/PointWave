#pragma once

#include "audio/Recorder.h"
#include "ui/Theme.h"
#include "util/TimeFormat.h"

namespace pointwave
{
// Waveform view while recording: covers the waveform with the take's live waveform, its
// length and where it is being written. Updated by the owner's timer (refresh()).
class RecordingPanel final : public juce::Component
{
public:
    explicit RecordingPanel (const Recorder& r) : recorder (r) { setInterceptsMouseClicks (true, false); }

    // The take's file, an optional line saying where it goes, and the hint at the bottom.
    void setTarget (const juce::File& f, const juce::String& where, const juce::String& stopHint)
    {
        file = f;
        destination = where;
        hintText = stopHint;
        repaint();
    }
    void refresh() { repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::waveBg);
        g.fillRoundedRectangle (r, theme::radiusLarge);
        g.setColour (theme::border);
        g.drawRoundedRectangle (r.reduced (0.5f), theme::radiusLarge, 1.0f);

        auto area = getLocalBounds().reduced (24, 18);
        auto top = area.removeFromTop (40);

        // Blinking red dot and the length so far.
        const bool on = (juce::Time::getMillisecondCounter() / 500) % 2 == 0;
        g.setColour (theme::cursor.withAlpha (on ? 1.0f : 0.35f));
        g.fillEllipse (top.removeFromLeft (22).withSizeKeepingCentre (18, 18).toFloat());
        top.removeFromLeft (10);
        g.setColour (theme::text);
        g.setFont (theme::semiboldFont (24.0f));
        g.drawText ("Recording  " + formatTimeShort (recorder.getRecordedSeconds(), 1), top, juce::Justification::centredLeft, true);

        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (14.0f));
        auto info = area.removeFromTop (22);
        if (destination.isNotEmpty())
        {
            g.setColour (theme::text);
            g.drawText (destination, info, juce::Justification::centredLeft, true);
            g.setColour (theme::textDim);
            info = area.removeFromTop (22);
        }
        g.drawText ((destination.isNotEmpty() ? "Take saved as " : "") + file.getFullPathName(), info, juce::Justification::centredLeft, true);
        auto hint = area.removeFromBottom (22);
        g.drawText (hintText, hint,
                    juce::Justification::centredLeft, true);
        if (recorder.hadOverflow())
        {
            g.setColour (theme::error);
            g.drawText ("The disk couldn't keep up: some audio was lost.", area.removeFromBottom (22), juce::Justification::centredLeft, true);
        }
        area.reduce (0, 12);

        // Live waveform of the whole take so far (at least a minute wide).
        if (recorder.getNumTakes() == 0)
            return;
        const auto* peaks = recorder.getPeaks (0);
        const int n = recorder.getNumPeaks();
        const double secondsPerPeak = (double) Recorder::peakBlock / juce::jmax (1.0, recorder.getSampleRate());
        const double span = juce::jmax (60.0, recorder.getRecordedSeconds() * 1.1);
        const float mid = (float) area.getCentreY(), half = (float) area.getHeight() * 0.5f;

        g.setColour (theme::grid);
        g.fillRect ((float) area.getX(), mid, (float) area.getWidth(), 1.0f);
        g.setColour (theme::wave);
        for (int x = 0; x < area.getWidth(); ++x)
        {
            const auto from = (int) (x * span / area.getWidth() / secondsPerPeak);
            const auto to = juce::jmax (from + 1, (int) ((x + 1) * span / area.getWidth() / secondsPerPeak));
            if (from >= n)
                break;
            float p = 0.0f;
            for (int i = from; i < juce::jmin (n, to); ++i)
                p = juce::jmax (p, peaks[i]);
            const auto h = juce::jmax (0.5f, juce::jmin (1.0f, p) * half);
            g.fillRect ((float) (area.getX() + x), mid - h, 1.0f, 2.0f * h);
        }
    }

private:
    const Recorder& recorder;
    juce::File file;
    juce::String destination, hintText;
};
} // namespace pointwave
