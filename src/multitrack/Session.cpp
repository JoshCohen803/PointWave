#include "multitrack/Session.h"

namespace pointwave
{
namespace
{
inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
{
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b = w + a;
    return ((((a * t) - b) * t + c) * t + x0);
}
} // namespace

double Session::lengthSeconds() const noexcept
{
    double end = 0.0;
    for (const auto& t : tracks)
        for (const auto& c : t.clips)
            end = juce::jmax (end, c.end());
    return end;
}

bool Session::hasClips() const noexcept
{
    return std::any_of (tracks.begin(), tracks.end(), [] (const Track& t) { return ! t.clips.empty(); });
}

juce::String Session::newTrackName() const
{
    for (int n = 1;; ++n)
    {
        const auto name = "Track " + juce::String (n);
        if (std::none_of (tracks.begin(), tracks.end(), [&] (const Track& t) { return t.name == name; }))
            return name;
    }
}

std::shared_ptr<const MixSnapshot> makeMixSnapshot (const Session& session)
{
    auto mix = std::make_shared<MixSnapshot>();
    mix->sampleRate = session.sampleRate > 0.0 ? session.sampleRate : 44100.0;
    mix->numSamples = session.lengthInSamples();

    const bool anySolo = std::any_of (session.tracks.begin(), session.tracks.end(), [] (const Track& t) { return t.solo; });

    for (const auto& track : session.tracks)
    {
        if (track.mute || (anySolo && ! track.solo) || track.gainDb <= Track::minGainDb)
            continue;

        const float gain = juce::Decibels::decibelsToGain (track.gainDb);
        const float pan = juce::jlimit (-1.0f, 1.0f, track.pan);

        for (const auto& clip : track.clips)
        {
            if (clip.data == nullptr || clip.data->numSamples <= 0)
                continue;

            MixSnapshot::Source s;
            s.data = clip.data;
            s.ratio = clip.data->sampleRate / mix->sampleRate;
            s.start = clip.start * mix->sampleRate;
            s.length = (double) clip.data->numSamples / s.ratio;

            if (clip.data->numChannels == 1)
            {
                // Constant-power pan, 0 dB in the centre (a centred mono clip sounds as it does on its own).
                const auto angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                s.gainL = gain * juce::MathConstants<float>::sqrt2 * std::cos (angle);
                s.gainR = gain * juce::MathConstants<float>::sqrt2 * std::sin (angle);
            }
            else
            {
                // Balance for stereo clips.
                s.gainL = gain * juce::jmin (1.0f, 1.0f - pan);
                s.gainR = gain * juce::jmin (1.0f, 1.0f + pan);
            }

            mix->sources.push_back (std::move (s));
        }
    }

    return mix;
}

void renderMix (const MixSnapshot& mix, double position, double advance, float* left, float* right, int n) noexcept
{
    if (n <= 0 || advance <= 0.0)
        return;

    const double blockEnd = position + advance * n;

    for (const auto& s : mix.sources)
    {
        if (s.start + s.length <= position || s.start >= blockEnd)
            continue;

        const auto& data = *s.data;
        const auto len = data.numSamples;
        const float* l = data.buffer.getReadPointer (0);
        const float* r = data.buffer.getReadPointer (juce::jmin (1, data.numChannels - 1));

        auto at = [len] (const float* d, juce::int64 i) noexcept { return d[juce::jlimit<juce::int64> (0, len - 1, i)]; };

        // Output samples [first, last) fall inside this clip.
        const int first = juce::jlimit (0, n, (int) std::ceil ((s.start - position) / advance));
        const int last  = juce::jlimit (0, n, (int) std::ceil ((s.start + s.length - position) / advance));

        for (int i = first; i < last; ++i)
        {
            const double srcPos = (position + advance * i - s.start) * s.ratio;
            if (srcPos < 0.0)
                continue;
            const auto idx = (juce::int64) srcPos;
            if (idx >= len)
                break;
            const auto t = (float) (srcPos - (double) idx);

            left[i]  += s.gainL * hermite (at (l, idx - 1), at (l, idx), at (l, idx + 1), at (l, idx + 2), t);
            right[i] += s.gainR * hermite (at (r, idx - 1), at (r, idx), at (r, idx + 1), at (r, idx + 2), t);
        }
    }
}

std::shared_ptr<AudioData> renderMixdown (const Session& session)
{
    auto mix = makeMixSnapshot (session);
    auto out = std::make_shared<AudioData>();
    out->sampleRate = mix->sampleRate;
    out->numChannels = 2;
    out->numSamples = mix->numSamples;
    out->buffer.setSize (2, (int) juce::jmax<juce::int64> (1, mix->numSamples));
    out->buffer.clear();

    constexpr int block = 65536;
    for (juce::int64 pos = 0; pos < mix->numSamples; pos += block)
    {
        const int n = (int) juce::jmin<juce::int64> (block, mix->numSamples - pos);
        renderMix (*mix, (double) pos, 1.0, out->buffer.getWritePointer (0, (int) pos), out->buffer.getWritePointer (1, (int) pos), n);
    }

    out->buildPeaks();
    return out;
}
} // namespace pointwave
