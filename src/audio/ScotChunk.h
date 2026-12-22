#pragma once

#include "audio/AudioData.h"

namespace pointwave
{
// "WO Automation for Radio" WAV files: 16-bit PCM WAV with a Scott Studios "scot" chunk
// (the 424-byte block WideOrbit, ex-Scott Studios, reads on import). Layout: RIFF, fmt,
// scot, data, as Adobe Audition writes it.
struct ScotDate
{
    int year = 0, month = 0, day = 0;

    bool isValid() const noexcept { return year >= 2000 && year <= 2099 && month >= 1 && month <= 12 && day >= 1 && day <= 31; }
    juce::String toString() const;                   // "12/21/2026", or empty
    static ScotDate parse (const juce::String&);     // "12/21/2026", "12/21/26", "2026-12-21"; invalid if not a date
    static ScotDate today();
};

struct ScotInfo
{
    juce::String title;     // up to 43 characters
    juce::String artist;    // up to 34 characters
    ScotDate start;         // first day it may play (invalid: today)
    ScotDate end;           // last day it may play (invalid: no end date)

    static constexpr int maxTitle = 43, maxArtist = 34;
};

// The 424-byte chunk body for audio of this length.
juce::MemoryBlock makeScotChunk (const ScotInfo&, double lengthSeconds, juce::Time now);

// Reads the scot chunk of a WAV file, if it has one.
std::optional<ScotInfo> readScotInfo (const juce::File&);
std::optional<ScotInfo> parseScotChunk (const void* data, size_t size);

// Writes a WO Automation WAV: the audio must already be 2 channels (it is written at its own rate;
// WideOrbit expects 44.1 kHz). 16-bit with TPDF dither. Writes to a temporary file and swaps it in.
// Background thread. Returns an error, or empty.
juce::String writeWoAutomationWav (const AudioData&, const ScotInfo&, const juce::File& target,
                                   std::atomic<float>& progress, const std::function<bool()>& shouldCancel);
} // namespace pointwave
