#pragma once

#include "effects/Effect.h"

namespace pointwave
{
// Removes steady background noise (hiss, hum, air conditioning, room tone) with a spectral gate.
// The noise is learned automatically from the quietest tenth of the audio, so there is no
// "noise sample" to pick. Each frequency is turned down by up to reductionDb where it is no louder
// than that noise, and left alone where speech or music is above it. One gain for every channel,
// so the stereo image doesn't move. Streams through the audio: memory doesn't grow with length.
bool reduceNoise (juce::AudioBuffer<float>& audio, double sampleRate, float reductionDb,
                  const ProgressFn& progress, juce::String& error);
} // namespace pointwave
