#pragma once

#include "audio/AudioData.h"

namespace pointwave::platform
{
// Decodes a file with the codecs built into Windows (Media Foundation): the last try for files
// PointWave can't read itself, e.g. AAC/M4A, WMA, and WAVs in rarer codecs. Background thread.
LoadResult decodeWithWindows (const juce::File& file, std::atomic<float>& progress,
                              const std::function<bool()>& shouldCancel);
} // namespace pointwave::platform
