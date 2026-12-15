#include "effects/Dynamics.h"
#include <cmath>
#include <deque>

namespace pointwave::dynamics
{
namespace
{
constexpr int progressInterval = 1 << 16;

float coefficient (double sampleRate, float timeMs)
{
    // One-pole smoothing: reaches ~63% of a step in timeMs.
    const double samples = juce::jmax (1.0, (double) timeMs * 0.001 * sampleRate);
    return (float) (1.0 - std::exp (-1.0 / samples));
}

float linkedLevel (const juce::AudioBuffer<float>& audio, int i)
{
    float level = 0.0f;
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        level = juce::jmax (level, std::abs (audio.getSample (ch, i)));
    return level;
}

bool report (const ProgressFn& progress, int i, int n)
{
    return (i % progressInterval) != 0 || progress == nullptr || progress ((float) i / (float) juce::jmax (1, n));
}
} // namespace

bool limit (juce::AudioBuffer<float>& audio, double sampleRate, float ceiling,
            float lookaheadMs, float releaseMs, const ProgressFn& progress)
{
    const int n = audio.getNumSamples();
    const int channels = audio.getNumChannels();
    const int L = juce::jmax (1, (int) std::lround (lookaheadMs * 0.001 * sampleRate));
    const float release = coefficient (sampleRate, releaseMs);

    // r[k]: gain needed at sample k. m[j] = min r[j .. j+L-1] (sliding minimum, monotonic deque).
    // a[j] = mean m[j-L+1 .. j], which is <= r[j] for every j, so no sample overshoots.
    // Output sample j is written once r up to j+L-1 is known: in place, behind the read point.
    std::deque<std::pair<int, float>> window;      // (index, r) increasing r from the front
    std::vector<float> mRing ((size_t) L, 1.0f);   // last L values of m
    double mSum = (double) L;                      // sum of mRing (m before the start counts as 1)
    float envelope = 1.0f;

    auto required = [&] (int k) -> float
    {
        if (k >= n)
            return 1.0f;
        const float level = linkedLevel (audio, k);
        return level > ceiling ? ceiling / level : 1.0f;
    };

    for (int k = 0; k < n + L - 1; ++k)
    {
        if (! report (progress, k, n))
            return false;

        const float r = required (k);
        while (! window.empty() && window.back().second >= r)
            window.pop_back();
        window.emplace_back (k, r);

        const int j = k - L + 1; // m[j] = min r[j..k] is complete now (r before 0 counts as 1)
        while (window.front().first < j)
            window.pop_front();

        const float m = window.front().second;
        auto& slot = mRing[(size_t) (((j % L) + L) % L)];
        mSum += (double) m - (double) slot;
        slot = m;

        if (j < 0)
            continue; // still filling the look-ahead

        const float a = (float) (mSum / (double) L);
        envelope = a < envelope ? a : envelope + (a - envelope) * release;
        envelope = juce::jmin (envelope, a); // never above the smoothed requirement

        for (int ch = 0; ch < channels; ++ch)
            audio.setSample (ch, j, audio.getSample (ch, j) * envelope);
    }

    return progress == nullptr || progress (1.0f);
}

bool compress (juce::AudioBuffer<float>& audio, double sampleRate, float thresholdDb, float ratio,
               float kneeDb, float attackMs, float releaseMs, float makeupDb, const ProgressFn& progress)
{
    const int n = audio.getNumSamples();
    const int channels = audio.getNumChannels();
    const float attack = coefficient (sampleRate, attackMs);
    const float release = coefficient (sampleRate, releaseMs);
    const float slope = 1.0f - 1.0f / juce::jmax (1.0f, ratio);
    const float halfKnee = juce::jmax (0.0f, kneeDb) * 0.5f;
    float reduction = 0.0f; // dB, >= 0

    for (int i = 0; i < n; ++i)
    {
        if (! report (progress, i, n))
            return false;

        const float level = linkedLevel (audio, i);
        const float levelDb = level > 1.0e-9f ? 20.0f * std::log10 (level) : -180.0f;
        const float over = levelDb - thresholdDb;

        float target = 0.0f;
        if (over >= halfKnee)
            target = over * slope;
        else if (halfKnee > 0.0f && over > -halfKnee)
            target = slope * (over + halfKnee) * (over + halfKnee) / (4.0f * halfKnee);

        reduction += (target - reduction) * (target > reduction ? attack : release);

        const float gain = std::pow (10.0f, (makeupDb - reduction) / 20.0f);
        for (int ch = 0; ch < channels; ++ch)
            audio.setSample (ch, i, audio.getSample (ch, i) * gain);
    }

    return progress == nullptr || progress (1.0f);
}

bool gate (juce::AudioBuffer<float>& audio, double sampleRate, float thresholdDb, float attackMs,
           float holdMs, float releaseMs, float rangeDb, const ProgressFn& progress)
{
    const int n = audio.getNumSamples();
    const int channels = audio.getNumChannels();
    const float threshold = std::pow (10.0f, thresholdDb / 20.0f);
    const float floorGain = std::pow (10.0f, juce::jmin (0.0f, rangeDb) / 20.0f);
    const float rangeAbs = std::abs (juce::jmin (0.0f, rangeDb));
    // Opening and closing are straight ramps in dB that take exactly attackMs / releaseMs.
    const float attackStep = rangeAbs / juce::jmax (1.0f, attackMs * 0.001f * (float) sampleRate);
    const float releaseStep = rangeAbs / juce::jmax (1.0f, releaseMs * 0.001f * (float) sampleRate);
    const float detectorRelease = coefficient (sampleRate, 10.0f);
    const int holdSamples = (int) std::lround (holdMs * 0.001 * sampleRate);

    float detector = 0.0f;
    float gainDb = -rangeAbs;
    int holdLeft = 0;

    for (int i = 0; i < n; ++i)
    {
        if (! report (progress, i, n))
            return false;

        const float level = linkedLevel (audio, i);
        detector = level > detector ? level : detector + (level - detector) * detectorRelease;

        if (detector >= threshold)
            holdLeft = holdSamples;
        else if (holdLeft > 0)
            --holdLeft;

        const bool open = detector >= threshold || holdLeft > 0;
        gainDb = open ? juce::jmin (0.0f, gainDb + attackStep) : juce::jmax (-rangeAbs, gainDb - releaseStep);
        const float gain = gainDb <= -rangeAbs + 1.0e-4f ? floorGain : std::pow (10.0f, gainDb / 20.0f);

        for (int ch = 0; ch < channels; ++ch)
            audio.setSample (ch, i, audio.getSample (ch, i) * gain);
    }

    return progress == nullptr || progress (1.0f);
}
} // namespace pointwave::dynamics
