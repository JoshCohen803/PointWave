#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace pointwave
{
// Finds the pauses in a recording (between questions at a press conference, between speakers).
// "Silence" adapts to the recording: the threshold sits between its background noise (the
// quietest tenth) and its speech (the loudest tenth), so a noisy room works as well as a quiet
// studio. Each pause found is at least minSeconds long, and keeps 'padSeconds' next to the speech
// on each side so cutting it never clips the end of a word.
struct SilenceRange
{
    juce::int64 start = 0, end = 0;
};

inline std::vector<SilenceRange> findSilences (const juce::AudioBuffer<float>& audio, double sampleRate,
                                               double minSeconds, double padSeconds = 0.15)
{
    std::vector<SilenceRange> found;
    const int channels = audio.getNumChannels();
    const auto n = (juce::int64) audio.getNumSamples();
    const int window = juce::jmax (1, (int) std::lround (sampleRate * 0.02));   // 20 ms
    const auto numWindows = (int) (n / window);
    if (channels == 0 || numWindows < 10)
        return found;

    std::vector<float> db ((size_t) numWindows);
    for (int w = 0; w < numWindows; ++w)
    {
        double sum = 0.0;
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto* d = audio.getReadPointer (ch, w * window);
            for (int i = 0; i < window; ++i)
                sum += (double) d[i] * d[i];
        }
        db[(size_t) w] = (float) (10.0 * std::log10 (sum / ((double) window * channels) + 1.0e-12));
    }

    auto sorted = db;
    std::sort (sorted.begin(), sorted.end());
    const float floorDb = sorted[sorted.size() / 10];
    const float speechDb = sorted[sorted.size() * 9 / 10];
    const float threshold = floorDb + juce::jlimit (6.0f, 20.0f, (speechDb - floorDb) * 0.3f);

    const auto minWindows = (int) std::ceil (minSeconds * sampleRate / window);
    const auto pad = (juce::int64) std::lround (padSeconds * sampleRate);
    int runStart = -1;
    for (int w = 0; w <= numWindows; ++w)
    {
        const bool quiet = w < numWindows && db[(size_t) w] < threshold;
        if (quiet && runStart < 0)
            runStart = w;
        else if (! quiet && runStart >= 0)
        {
            if (w - runStart >= minWindows)
            {
                // A pause at the very start or end of the file has no speech to keep a gap from.
                const auto s = (juce::int64) runStart * window + (runStart > 0 ? pad : 0);
                const auto e = (w == numWindows ? n : (juce::int64) w * window - pad);
                if (e - s > window)
                    found.push_back ({ s, e });
            }
            runStart = -1;
        }
    }
    return found;
}
} // namespace pointwave
