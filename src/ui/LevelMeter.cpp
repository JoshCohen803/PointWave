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

juce::Colour segmentColour (float db)
{
    if (db > -3.0f)  return juce::Colour (0xffe0352b);
    if (db > -9.0f)  return juce::Colour (0xffe8c21a);
    return juce::Colour (0xff36c24a);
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
    g.fillAll (theme::windowBg);
    g.setColour (theme::border);
    g.drawVerticalLine (0, 0.0f, (float) getHeight());

    auto r = getLocalBounds().reduced (4, 8);
    auto scale = r.removeFromLeft (22);
    r.removeFromLeft (2);

    const auto barArea = r.withTrimmedBottom (14);
    const auto segH = (float) barArea.getHeight() / (float) numSegments;

    auto yForDb = [&] (float db)
    {
        return (float) barArea.getBottom() - (db - minDb) / -minDb * (float) barArea.getHeight();
    };

    // Scale
    g.setFont (theme::uiFont (9.5f));
    g.setColour (theme::textDim);
    for (float db : { 0.0f, -3.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f })
    {
        const auto y = yForDb (db);
        g.drawText (juce::String ((int) db), scale.getX(), (int) y - 6, scale.getWidth() - 2, 12,
                    juce::Justification::centredRight);
    }

    const auto barW = (barArea.getWidth() - 3) / 2;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto bar = barArea.withX (barArea.getX() + ch * (barW + 3)).withWidth (barW).toFloat();

        for (int i = 0; i < numSegments; ++i)
        {
            const auto segTopDb = minDb + (float) (i + 1) * (-minDb / (float) numSegments);
            auto seg = juce::Rectangle<float> (bar.getX(), bar.getBottom() - (float) (i + 1) * segH,
                                               bar.getWidth(), segH - 1.0f);
            auto colour = segmentColour (segTopDb);

            if (segTopDb <= rmsDb[ch] + 0.01f)
                g.setColour (colour);
            else if (segTopDb <= peakDb[ch] + 0.01f)
                g.setColour (colour.withAlpha (0.55f));
            else
                g.setColour (colour.withAlpha (0.12f));

            g.fillRect (seg);
        }

        if (holdDb[ch] > minDb)
        {
            g.setColour (segmentColour (holdDb[ch]));
            g.fillRect (bar.getX(), yForDb (holdDb[ch]) - 1.0f, bar.getWidth(), 2.0f);
        }

        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (10.0f, true));
        g.drawText (ch == 0 ? "L" : "R", bar.toNearestInt().withY (barArea.getBottom() + 2).withHeight (12),
                    juce::Justification::centred);
    }
}
} // namespace pointwave
