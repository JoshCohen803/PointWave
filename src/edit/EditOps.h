#pragma once

#include "audio/AudioData.h"

// Pure functions on audio. AudioData is immutable once built, so every edit
// produces a new AudioData; nothing here touches the audio thread.
namespace pointwave::edit
{
// Samples [start, start + length) of every channel.
juce::AudioBuffer<float> copyRange (const AudioData& src, juce::int64 start, juce::int64 length);

// A copy of src with samples [start, start + removeLength) replaced by 'insert'
// (which must have src.numChannels channels). Peaks are rebuilt.
// Throws std::bad_alloc if there isn't enough memory.
std::shared_ptr<AudioData> replaceRange (const AudioData& src, juce::int64 start, juce::int64 removeLength,
                                         const juce::AudioBuffer<float>& insert);

// Converts audio to another channel count and sample rate (for pasting between files).
// Mono to more channels copies the mono channel; more channels to mono averages them.
juce::AudioBuffer<float> conform (const juce::AudioBuffer<float>& in, double inRate, int outChannels, double outRate);

// Linear fade over the whole buffer (ocenaudio's default fade shape).
void fade (juce::AudioBuffer<float>& buffer, bool fadeIn);

// Highest absolute sample value over all channels.
float peak (const juce::AudioBuffer<float>& buffer);
} // namespace pointwave::edit
