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

juce::StringArray fadeShapeNames()
{
    return { "Linear", "Fast", "Slow", "S-curve", "Equal power" };
}

float fadeGain (FadeShape shape, float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);
    switch (shape)
    {
        case FadeShape::fast:       return 1.0f - (1.0f - x) * (1.0f - x);
        case FadeShape::slow:       return x * x;
        case FadeShape::sCurve:     return x * x * (3.0f - 2.0f * x);
        case FadeShape::equalPower: return std::sin (x * juce::MathConstants<float>::halfPi);
        case FadeShape::linear:
        default:                    return x;
    }
}

void sortClips (Track& track)
{
    std::stable_sort (track.clips.begin(), track.clips.end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
}

void updateAutoCrossfades (Track& track)
{
    auto& clips = track.clips;
    for (size_t i = 0; i < clips.size(); ++i)
    {
        auto& c = clips[i];
        // Overlap at the start: with any earlier clip still playing when this one begins.
        double inOverlap = 0.0, outOverlap = 0.0;
        for (size_t j = 0; j < clips.size(); ++j)
        {
            if (i == j)
                continue;
            const auto& o = clips[j];
            if (o.start < c.start || (o.start == c.start && j < i))
                inOverlap = juce::jmax (inOverlap, juce::jmin (o.end(), c.end()) - c.start);
            if (o.start > c.start || (o.start == c.start && j > i))
                if (o.start < c.end())
                    outOverlap = juce::jmax (outOverlap, c.end() - o.start);
        }
        inOverlap = juce::jmin (inOverlap, c.length());
        outOverlap = juce::jmin (outOverlap, c.length());

        if (inOverlap > 1.0e-6)
        {
            if (c.fadeInAuto || c.fadeIn < inOverlap)
            {
                c.fadeIn = inOverlap;
                c.fadeInAuto = true;
            }
        }
        else if (c.fadeInAuto)
        {
            c.fadeIn = 0.0;
            c.fadeInAuto = false;
        }

        if (outOverlap > 1.0e-6)
        {
            if (c.fadeOutAuto || c.fadeOut < outOverlap)
            {
                c.fadeOut = outOverlap;
                c.fadeOutAuto = true;
            }
        }
        else if (c.fadeOutAuto)
        {
            c.fadeOut = 0.0;
            c.fadeOutAuto = false;
        }
    }
}

int splitClip (Track& track, int clipIndex, double seconds)
{
    if (! juce::isPositiveAndBelow (clipIndex, (int) track.clips.size()))
        return -1;

    auto& clip = track.clips[(size_t) clipIndex];
    const auto at = (juce::int64) std::llround ((seconds - clip.start) * clip.rate());
    if (at <= 0 || at >= clip.playSamples())
        return -1;

    auto right = clip;
    right.renewId();
    right.start = clip.start + (double) at / clip.rate();
    right.sourceStart = clip.sourceStart + at;
    right.sourceLength = clip.playSamples() - at;
    right.fadeIn = 0.0;
    right.fadeInAuto = false;

    clip.sourceLength = at;
    clip.fadeOut = 0.0;
    clip.fadeOutAuto = false;
    clip.fadeIn = juce::jmin (clip.fadeIn, clip.length());
    right.fadeOut = juce::jmin (right.fadeOut, right.length());

    const auto rightPart = right;
    track.clips.insert (track.clips.begin() + clipIndex + 1, std::move (right));
    sortClips (track);
    return findClip (track, rightPart);
}

void clearRange (Track& track, double from, double to)
{
    if (to <= from)
        return;
    for (int i = (int) track.clips.size() - 1; i >= 0; --i)
    {
        auto& c = track.clips[(size_t) i];
        if (c.end() <= from || c.start >= to)
            continue;
        if (c.start >= from && c.end() <= to)
            track.clips.erase (track.clips.begin() + i);
        else if (c.start < from && c.end() > to)
        {
            const auto left = c;                              // (found again after the split re-sorts)
            splitClip (track, i, to);                         // keeps the part after the range
            if (const int l = findClip (track, left); l >= 0)
                trimClipEnd (track.clips[(size_t) l], from);  // and the part before it
        }
        else if (c.start < from)
            trimClipEnd (c, from);
        else
            trimClipStart (c, to);
    }
    sortClips (track);
}

void trimClipStart (Clip& clip, double seconds)
{
    if (clip.data == nullptr)
        return;
    const auto end = clip.sourceStart + clip.playSamples();
    const auto minSamples = (juce::int64) std::ceil (Clip::minLength * clip.rate());
    auto newStart = clip.sourceStart + (juce::int64) std::llround ((seconds - clip.start) * clip.rate());
    newStart = juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (0, end - minSamples), newStart);
    // Never earlier than the timeline's zero.
    const auto earliest = clip.sourceStart - (juce::int64) std::floor (clip.start * clip.rate());
    newStart = juce::jmax (newStart, earliest);

    clip.start += (double) (newStart - clip.sourceStart) / clip.rate();
    clip.start = juce::jmax (0.0, clip.start);
    clip.sourceStart = newStart;
    clip.sourceLength = end - newStart;
    clip.fadeIn = juce::jmin (clip.fadeIn, clip.length());
    clip.fadeOut = juce::jmin (clip.fadeOut, clip.length());
}

void trimClipEnd (Clip& clip, double seconds)
{
    if (clip.data == nullptr)
        return;
    const auto minSamples = (juce::int64) std::ceil (Clip::minLength * clip.rate());
    auto length = (juce::int64) std::llround ((seconds - clip.start) * clip.rate());
    length = juce::jlimit<juce::int64> (juce::jmin (minSamples, clip.data->numSamples - clip.sourceStart),
                                        clip.data->numSamples - clip.sourceStart, length);
    clip.sourceLength = length;
    clip.fadeIn = juce::jmin (clip.fadeIn, clip.length());
    clip.fadeOut = juce::jmin (clip.fadeOut, clip.length());
}

float clipPeak (const Clip& clip)
{
    if (clip.data == nullptr)
        return 0.0f;
    float peak = 0.0f;
    const auto s0 = clip.sourceStart, s1 = clip.sourceStart + clip.playSamples();
    for (int ch = 0; ch < clip.data->numChannels; ++ch)
    {
        const auto mm = clip.data->getMinMax (ch, s0, s1);
        peak = juce::jmax (peak, std::abs (mm.lo), std::abs (mm.hi));
    }
    return peak;
}

int findClip (const Track& track, const Clip& clip)
{
    for (int c = 0; c < (int) track.clips.size(); ++c)
    {
        const auto& o = track.clips[(size_t) c];
        if (o.data == clip.data && o.start == clip.start && o.sourceStart == clip.sourceStart)
            return c;
    }
    return -1;
}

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

        const float trackGain = juce::Decibels::decibelsToGain (track.gainDb);
        const float pan = juce::jlimit (-1.0f, 1.0f, track.pan);

        for (const auto& clip : track.clips)
        {
            if (clip.data == nullptr || clip.data->numSamples <= 0)
                continue;

            if (clip.mute || clip.gainDb <= Clip::minGainDb || clip.playSamples() <= 0)
                continue;

            MixSnapshot::Source s;
            s.data = clip.data;
            s.ratio = clip.data->sampleRate / mix->sampleRate;
            s.start = clip.start * mix->sampleRate;
            s.length = (double) clip.playSamples() / s.ratio;
            s.offset = (double) clip.sourceStart;
            s.fadeIn = juce::jmin (clip.fadeIn, clip.length()) * mix->sampleRate;
            s.fadeOut = juce::jmin (clip.fadeOut, clip.length()) * mix->sampleRate;
            s.fadeInShape = clip.fadeInShape;
            s.fadeOutShape = clip.fadeOutShape;
            if (! clip.envelope.isEmpty())
                s.envelope = std::make_shared<const Envelope> (clip.envelope);
            const float gain = trackGain * clip.gain();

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

        const bool fades = s.fadeIn > 0.0 || s.fadeOut > 0.0;
        const Envelope* envelope = s.envelope.get();
        size_t hint = 0;

        for (int i = first; i < last; ++i)
        {
            const double rel = position + advance * i - s.start; // session samples into the clip
            if (rel < 0.0)
                continue;
            const double srcPos = rel * s.ratio + s.offset;
            const auto idx = (juce::int64) srcPos;
            if (idx >= len)
                break;
            const auto t = (float) (srcPos - (double) idx);

            float g = 1.0f;
            if (fades)
            {
                if (rel < s.fadeIn)
                    g *= fadeGain (s.fadeInShape, (float) (rel / s.fadeIn));
                const double toEnd = s.length - rel;
                if (toEnd < s.fadeOut)
                    g *= fadeGain (s.fadeOutShape, (float) (toEnd / s.fadeOut));
            }
            if (envelope != nullptr)
                g *= envelope->gainAt (srcPos, hint);

            left[i]  += g * s.gainL * hermite (at (l, idx - 1), at (l, idx), at (l, idx + 1), at (l, idx + 2), t);
            right[i] += g * s.gainR * hermite (at (r, idx - 1), at (r, idx), at (r, idx + 1), at (r, idx + 2), t);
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
