#pragma once

#include "audio/AudioData.h"

namespace pointwave
{
// WAV files JUCE's reader can't open: compressed WAVs (IMA and Microsoft ADPCM, A-law, mu-law,
// MPEG layer II/III inside a WAV, as broadcast systems write), and damaged or unfinished ones
// (a data size of 0 or past the end of the file, chunks in an odd order, a wrong RIFF size).
// Background thread. Returns data, or an error saying what the file is.
LoadResult loadWavFallback (const juce::File& file, std::atomic<float>& progress,
                            const std::function<bool()>& shouldCancel);

// What a WAV's header says (format tag, channels, rate, bits, chunk list), for the log when a
// file won't open.
juce::String describeWavHeader (const juce::File& file);

// The format tag of a WAV (after WAVE_FORMAT_EXTENSIBLE), or -1 if it isn't a WAV or has no fmt chunk.
int wavFormatTag (const juce::File& file);

// The name of a WAV format tag, e.g. 0x0011 = "IMA ADPCM".
juce::String wavFormatName (int tag);
} // namespace pointwave
