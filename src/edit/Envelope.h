#pragma once

#include "audio/AudioData.h"
#include <vector>

namespace pointwave
{
// A volume envelope over a file: points (sample position, linear gain), joined by straight
// lines. Before the first point the first point's gain applies, after the last the last one's.
// No points means no change. It is heard live and written into the file when saving.
struct EnvelopePoint
{
    juce::int64 sample = 0;
    float gain = 1.0f;

    bool operator== (const EnvelopePoint&) const = default;
};

struct Envelope
{
    static constexpr float maxGain = 1.0f; // envelopes only turn down (use Effects > Gain to boost)

    std::vector<EnvelopePoint> points;     // sorted by sample

    bool isEmpty() const noexcept          { return points.empty(); }
    bool operator== (const Envelope&) const = default;

    // Gain at a (fractional) sample position. 'hint' speeds up walks forward through the file:
    // start it at 0 and pass the same variable back each time. Real-time safe.
    float gainAt (double position, size_t& hint) const noexcept
    {
        const auto n = points.size();
        if (n == 0)
            return 1.0f;
        if (position <= (double) points.front().sample)
            return points.front().gain;
        if (position >= (double) points.back().sample)
            return points.back().gain;

        if (hint >= n - 1 || (double) points[hint].sample > position)
            hint = 0;
        while (hint + 1 < n && (double) points[hint + 1].sample <= position)
            ++hint;

        const auto& a = points[hint];
        const auto& b = points[hint + 1];
        const auto span = (double) (b.sample - a.sample);
        const auto t = span > 0.0 ? (float) ((position - (double) a.sample) / span) : 0.0f;
        return a.gain + (b.gain - a.gain) * t;
    }

    float gainAt (double position) const noexcept { size_t hint = 0; return gainAt (position, hint); }

    // Inserts a point (keeping the order); returns its index.
    int add (juce::int64 sample, float gain)
    {
        auto it = std::upper_bound (points.begin(), points.end(), sample,
                                    [] (juce::int64 s, const EnvelopePoint& p) { return s < p.sample; });
        it = points.insert (it, { sample, juce::jlimit (0.0f, maxGain, gain) });
        return (int) (it - points.begin());
    }

    // Keeps the envelope lined up with the audio after samples [start, start + removed) were
    // replaced by 'inserted' new samples: points inside the removed range go, later ones move.
    void replaceRange (juce::int64 start, juce::int64 removed, juce::int64 inserted)
    {
        if (points.empty())
            return;

        const auto end = start + removed;
        const auto inside = [&] (const EnvelopePoint& p) { return p.sample > start && p.sample < end; };
        if (removed > 0 && removed != inserted)
        {
            // Keep the level continuous across the cut: pin the gains at both edges first.
            const auto gStart = gainAt ((double) start), gEnd = gainAt ((double) end);
            std::erase_if (points, inside);
            for (auto& p : points)
                if (p.sample >= end)
                    p.sample += inserted - removed;
            if (start > points.front().sample || end < points.back().sample)
            {
                add (start, gStart);
                if (inserted > 0)
                    add (start + inserted, gEnd);
            }
        }
        else if (removed == 0 && inserted > 0)
        {
            for (auto& p : points)
                if (p.sample >= start)
                    p.sample += inserted;
        }
    }
};

// A copy of the audio with the envelope applied (message thread; may throw bad_alloc).
std::shared_ptr<AudioData> applyEnvelope (const AudioData& source, const Envelope& envelope);
} // namespace pointwave
