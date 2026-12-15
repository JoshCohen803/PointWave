#include "ui/LevelMeter.h"

namespace pointwave
{
namespace
{
constexpr float decayDbPerSecond = 24.0f;
constexpr double holdSeconds = 1.5;

float toDb (float linear)
{
    return linear > 1.0e-5f ? 20.0f * std::log10 (linear) : -100.0f;
}
} // namespace

void LevelMeter::push (const float peak[2], const float rms[2], double dt)
{
    bool changed = false;
    const auto decay = (float) (decayDbPerSecond * dt);

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto newPeak = juce::jmax (minDb, toDb (peak[ch]));
        const auto newRms  = juce::jmax (minDb, toDb (rms[ch]));

        const auto p = juce::jmax (newPeak, peakDb[ch] - decay);
        const auto r = juce::jmax (newRms, rmsDb[ch] - decay);

        holdAge[ch] += dt;
        if (newPeak >= holdDb[ch] || holdAge[ch] > holdSeconds)
        {
            holdDb[ch] = newPeak;
            holdAge[ch] = 0.0;
        }

        changed = changed || p != peakDb[ch] || r != rmsDb[ch];
        peakDb[ch] = p;
        rmsDb[ch] = r;
    }

    if (changed)
        repaint();
}

void LevelMeter::reset()
{
    for (int ch = 0; ch < 2; ++ch)
        peakDb[ch] = rmsDb[ch] = holdDb[ch] = minDb;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    const auto card = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (theme::panelBg);
    g.fillRoundedRectangle (card, theme::radiusLarge);
    g.setColour (theme::border);
    g.drawRoundedRectangle (card, theme::radiusLarge, 1.0f);

    auto r = getLocalBounds().reduced (10, 12);

    // Peak readouts (highest hold of each channel) along the top.
    auto readouts = r.removeFromTop (20);
    r.removeFromTop (6);
    auto labels = r.removeFromBottom (16);
    r.removeFromBottom (4);

    auto scale = r.removeFromLeft (24);
    r.removeFromLeft (4);
    const auto barArea = r;

    auto yForDb = [&] (float db)
    {
        return (float) barArea.getBottom() - (juce::jlimit (minDb, 0.0f, db) - minDb) / -minDb * (float) barArea.getHeight();
    };

    // Scale
    g.setFont (theme::uiFont (10.5f));
    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f })
    {
        const auto y = yForDb (db);
        g.setColour (theme::textDim);
        g.drawText (juce::String ((int) db), scale.getX(), (int) y - 6, scale.getWidth() - 3, 12, juce::Justification::centredRight);
        g.setColour (theme::border.withAlpha (0.6f));
        g.fillRect ((float) barArea.getX(), y, (float) barArea.getWidth(), 1.0f);
    }

    // One gradient for both bars: green, yellow from -12, red from -3.
    juce::ColourGradient grad (theme::meterLow, 0.0f, (float) barArea.getBottom(), theme::meterHigh, 0.0f, (float) barArea.getY(), false);
    const auto at = [&] (float db) { return (double) ((yForDb (db) - (float) barArea.getBottom()) / (float) -barArea.getHeight()); };
    grad.addColour (at (-14.0f), theme::meterLow);
    grad.addColour (at (-9.0f), theme::meterMid);
    grad.addColour (at (-4.0f), theme::meterMid);
    grad.addColour (at (-1.5f), theme::meterHigh);

    const auto gap = 6;
    const auto barW = (barArea.getWidth() - gap) / 2;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto bar = barArea.withX (barArea.getX() + ch * (barW + gap)).withWidth (barW).toFloat();

        g.setColour (theme::meterTrack);
        g.fillRoundedRectangle (bar, 3.0f);

        const juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (bar, 3.0f);
        g.reduceClipRegion (clip);

        // Peak (translucent), then RMS (solid) on top.
        g.setGradientFill (grad);
        g.setOpacity (0.45f);
        g.fillRect (bar.withTop (yForDb (peakDb[ch])));
        g.setOpacity (1.0f);
        g.fillRect (bar.withTop (yForDb (rmsDb[ch])));

        if (holdDb[ch] > minDb)
        {
            g.setColour (holdDb[ch] > -1.0f ? theme::meterHigh : theme::text.withAlpha (0.85f));
            g.fillRect (bar.getX(), yForDb (holdDb[ch]) - 1.0f, bar.getWidth(), 2.0f);
        }
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        auto col = juce::Rectangle<int> (barArea.getX() + ch * (barW + gap), 0, barW, 0);

        g.setColour (theme::textDim);
        g.setFont (theme::semiboldFont (11.5f));
        g.drawText (ch == 0 ? "L" : "R", col.withY (labels.getY()).withHeight (labels.getHeight()), juce::Justification::centred);

        const auto hold = holdDb[ch];
        g.setColour (hold > -1.0f ? theme::meterHigh : (hold > minDb ? theme::text : theme::textDim));
        g.setFont (theme::semiboldFont (11.0f));
        g.drawText (hold > minDb ? juce::String (hold, 1) : juce::String::fromUTF8 ("\xe2\x80\x93"),
                    col.withY (readouts.getY()).withHeight (readouts.getHeight()).expanded (4, 0),
                    juce::Justification::centred);
    }
}
} // namespace pointwave
