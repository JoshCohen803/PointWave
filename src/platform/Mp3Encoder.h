#pragma once

#include "audio/AudioData.h"

namespace pointwave::platform
{
// MP3 bitrates the Windows encoder offers (kbps, constant bitrate).
inline constexpr int mp3Bitrates[] = { 128, 160, 192, 256, 320 };

// Sample rates MP3 can carry (others must be converted first).
inline bool mp3SupportsRate (double rate) { return rate == 32000.0 || rate == 44100.0 || rate == 48000.0; }

// Encodes mono or stereo audio to an MP3 file with Windows' built-in encoder (Media Foundation,
// Windows 8 and later). The audio must be 32, 44.1 or 48 kHz. Background thread. Returns an
// error message, or empty on success.
juce::String writeMp3 (const AudioData& data, const juce::File& target, int kbps,
                       std::atomic<float>& progress, const std::function<bool()>& shouldCancel);
} // namespace pointwave::platform
