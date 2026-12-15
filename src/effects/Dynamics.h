#pragma once

#include "effects/Effect.h"

// Offline dynamics processors. All are stereo-linked (one gain for every channel)
// and stream through the audio, so memory use doesn't grow with file length.
namespace pointwave::dynamics
{
// Look-ahead brickwall limiter: no output sample exceeds 'ceiling' (linear).
bool limit (juce::AudioBuffer<float>& audio, double sampleRate, float ceiling,
            float lookaheadMs, float releaseMs, const ProgressFn& progress);

// Feed-forward compressor with a soft knee.
bool compress (juce::AudioBuffer<float>& audio, double sampleRate, float thresholdDb, float ratio,
               float kneeDb, float attackMs, float releaseMs, float makeupDb, const ProgressFn& progress);

// Noise gate: attenuates by rangeDb while the level stays under thresholdDb.
bool gate (juce::AudioBuffer<float>& audio, double sampleRate, float thresholdDb, float attackMs,
           float holdMs, float releaseMs, float rangeDb, const ProgressFn& progress);
} // namespace pointwave::dynamics
