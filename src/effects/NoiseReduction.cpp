#include "effects/NoiseReduction.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace pointwave
{
namespace
{
constexpr int fftOrder = 11;
constexpr int fftSize = 1 << fftOrder;   // 2048: about 45 ms at 44.1 kHz
constexpr int hop = fftSize / 4;         // 75% overlap
constexpr int numBins = fftSize / 2 + 1;
constexpr float olaScale = 1.0f / 1.5f;  // periodic Hann analysis and synthesis at 75% overlap sum to 1.5

// Reads fftSize samples of one channel from 'start' (zeros outside the audio), windowed.
void readFrame (const juce::AudioBuffer<float>& audio, int ch, juce::int64 start, const std::vector<float>& window, float* out)
{
    const auto n = (juce::int64) audio.getNumSamples();
    const auto* data = audio.getReadPointer (ch);
    for (int i = 0; i < fftSize; ++i)
    {
        const auto t = start + i;
        out[i] = (t >= 0 && t < n) ? data[t] * window[(size_t) i] : 0.0f;
    }
}
} // namespace

bool reduceNoise (juce::AudioBuffer<float>& audio, double sampleRate, float reductionDb,
                  const ProgressFn& progress, juce::String& error)
{
    juce::ignoreUnused (sampleRate);
    const int channels = audio.getNumChannels();
    const auto n = (juce::int64) audio.getNumSamples();
    if (channels == 0 || n < fftSize * 8)
    {
        error = "Reduce Noise needs at least a second of audio.";
        return false;
    }

    std::vector<float> window ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);

    // Frames start every hop samples, from before the audio so every sample gets full overlap.
    const juce::int64 firstStart = -(fftSize - hop);
    const auto numFrames = (int) ((n - firstStart + hop - 1) / hop);
    auto frameStart = [&] (int f) { return firstStart + (juce::int64) f * hop; };

    // 1. The level of every frame; the quietest tenth (ignoring digital silence) is the noise.
    std::vector<float> frameDb ((size_t) numFrames);
    for (int f = 0; f < numFrames; ++f)
    {
        const auto s = juce::jmax<juce::int64> (0, frameStart (f));
        const auto e = juce::jmin<juce::int64> (n, frameStart (f) + fftSize);
        double sum = 0.0;
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto* d = audio.getReadPointer (ch);
            for (auto t = s; t < e; ++t)
                sum += (double) d[t] * d[t];
        }
        const auto count = juce::jmax<juce::int64> (1, (e - s) * channels);
        frameDb[(size_t) f] = (float) (10.0 * std::log10 (sum / (double) count + 1.0e-20));
    }

    std::vector<float> audible;
    for (auto db : frameDb)
        if (db > -90.0f)
            audible.push_back (db);
    if (audible.size() < 20)
    {
        error = "There's no background noise to remove: the audio is silent.";
        return false;
    }
    std::nth_element (audible.begin(), audible.begin() + (long) (audible.size() / 10), audible.end());
    const float noiseLevelDb = audible[audible.size() / 10];

    juce::dsp::FFT fft (fftOrder);
    std::vector<float> buffer ((size_t) fftSize * 2);

    // 2. The noise spectrum: the average power of those quiet frames.
    std::vector<double> noise ((size_t) numBins, 0.0);
    int noiseFrames = 0;
    for (int f = 0; f < numFrames; ++f)
    {
        const auto db = frameDb[(size_t) f];
        if (db <= -90.0f || db > noiseLevelDb)
            continue;
        for (int ch = 0; ch < channels; ++ch)
        {
            readFrame (audio, ch, frameStart (f), window, buffer.data());
            fft.performRealOnlyForwardTransform (buffer.data(), true);
            for (int k = 0; k < numBins; ++k)
            {
                const auto re = buffer[(size_t) (2 * k)], im = buffer[(size_t) (2 * k + 1)];
                noise[(size_t) k] += (double) (re * re + im * im) / channels;
            }
        }
        ++noiseFrames;
    }
    if (noiseFrames == 0)
    {
        error = "Couldn't find any background noise to learn from.";
        return false;
    }
    for (auto& p : noise)
        p /= noiseFrames;

    // 3. Gate every frame. A bin is turned down to 'floor' where its power is no more than
    // 'over' times the noise; gains smoothed across neighbouring bins and over time (opening at
    // once, closing over ~30 ms) so the result doesn't warble.
    const float floorGain = juce::Decibels::decibelsToGain (-juce::jlimit (0.0f, 40.0f, reductionDb));
    const float over = 1.5f + reductionDb / 12.0f;
    const float closeRate = 0.6f;

    std::vector<std::vector<float>> spectra ((size_t) channels, std::vector<float> ((size_t) fftSize * 2));
    std::vector<std::vector<float>> acc ((size_t) channels, std::vector<float> ((size_t) fftSize + hop, 0.0f));
    std::vector<float> power ((size_t) numBins), raw ((size_t) numBins), gain ((size_t) numBins, 1.0f);

    for (int f = 0; f < numFrames; ++f)
    {
        if (progress != nullptr && (f & 255) == 0 && ! progress ((float) f / (float) numFrames))
            return false;

        const auto start = frameStart (f);
        std::fill (power.begin(), power.end(), 0.0f);
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& spec = spectra[(size_t) ch];
            readFrame (audio, ch, start, window, spec.data());
            fft.performRealOnlyForwardTransform (spec.data());
            for (int k = 0; k < numBins; ++k)
            {
                const auto re = spec[(size_t) (2 * k)], im = spec[(size_t) (2 * k + 1)];
                power[(size_t) k] += (re * re + im * im) / (float) channels;
            }
        }

        for (int k = 0; k < numBins; ++k)
            raw[(size_t) k] = juce::jlimit (floorGain, 1.0f, 1.0f - over * (float) noise[(size_t) k] / (power[(size_t) k] + 1.0e-20f));

        for (int k = 0; k < numBins; ++k)
        {
            const auto smooth = (raw[(size_t) juce::jmax (0, k - 1)] + 2.0f * raw[(size_t) k] + raw[(size_t) juce::jmin (numBins - 1, k + 1)]) * 0.25f;
            auto& g = gain[(size_t) k];
            g = smooth >= g ? smooth : g * closeRate + smooth * (1.0f - closeRate);
        }

        for (int ch = 0; ch < channels; ++ch)
        {
            auto& spec = spectra[(size_t) ch];
            for (int k = 0; k < numBins; ++k)
            {
                spec[(size_t) (2 * k)] *= gain[(size_t) k];
                spec[(size_t) (2 * k + 1)] *= gain[(size_t) k];
            }
            for (int k = numBins; k < fftSize; ++k)   // the mirrored half, for the real inverse
            {
                spec[(size_t) (2 * k)] *= gain[(size_t) (fftSize - k)];
                spec[(size_t) (2 * k + 1)] *= gain[(size_t) (fftSize - k)];
            }
            fft.performRealOnlyInverseTransform (spec.data());

            auto& a = acc[(size_t) ch];
            for (int i = 0; i < fftSize; ++i)
                a[(size_t) i] += spec[(size_t) i] * window[(size_t) i] * olaScale;

            // Samples [start, start + hop) have had every frame that covers them: write them out.
            // Later frames only read from start + hop onwards, so this never overwrites unread input.
            auto* out = audio.getWritePointer (ch);
            for (int i = 0; i < hop; ++i)
                if (const auto t = start + i; t >= 0 && t < n)
                    out[t] = a[(size_t) i];
            std::move (a.begin() + hop, a.end(), a.begin());
            std::fill (a.end() - hop, a.end(), 0.0f);
        }
    }

    // The last samples (covered by fewer frames at the very end) are flushed from the accumulator.
    const auto lastStart = frameStart (numFrames - 1) + hop;
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* out = audio.getWritePointer (ch);
        for (int i = 0; i < fftSize; ++i)
            if (const auto t = lastStart + i; t >= 0 && t < n)
                out[t] = acc[(size_t) ch][(size_t) i];
    }

    if (progress != nullptr)
        progress (1.0f);
    return true;
}
} // namespace pointwave
