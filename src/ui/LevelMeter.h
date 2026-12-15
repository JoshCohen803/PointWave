#pragma once

#include "ui/Theme.h"

namespace pointwave
{
// Peak/RMS meter for two channels: smooth gradient bars with a peak hold and readout.
// The RMS level is solid; from RMS up to the peak is translucent.
class LevelMeter final : public juce::Component
{
public:
    // Called ~30 times a second with linear levels.
    void push (const float peak[2], const float rms[2], double dtSeconds);
    void reset();

    void paint (juce::Graphics&) override;

private:
    static constexpr float minDb = -60.0f;

    float peakDb[2] { minDb, minDb }, rmsDb[2] { minDb, minDb };
    float holdDb[2] { minDb, minDb };
    double holdAge[2] {};
};
} // namespace pointwave
