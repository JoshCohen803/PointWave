#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Vertical segmented LED peak/RMS meter for two channels.
// Segments up to the RMS level are fully lit; from RMS up to peak are dimmer.
class LevelMeter final : public juce::Component
{
public:
    // Called ~30 times a second with linear levels.
    void push (const float peak[2], const float rms[2], double dtSeconds);
    void reset();

    void paint (juce::Graphics&) override;

private:
    static constexpr float minDb = -60.0f;
    static constexpr int numSegments = 40;

    float peakDb[2] { minDb, minDb }, rmsDb[2] { minDb, minDb };
    float holdDb[2] { minDb, minDb };
    double holdAge[2] {};
};
} // namespace pointwave
