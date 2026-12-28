#pragma once

#include "audio/AudioData.h"
#include "edit/Envelope.h"
#include "multitrack/Session.h"

namespace pointwave
{
// Audio to write, handed out in pieces, so a render never needs the whole result in memory:
// from an open file (with its volume envelope applied on the way), or mixed on the fly from
// a multitrack snapshot. read() may be called from several threads at once for different
// ranges; it fills numChannels channels with n samples starting at `start` (0 past the end).
struct RenderSource
{
    juce::int64 numSamples = 0;
    double sampleRate = 44100.0;
    int numChannels = 2;
    std::function<void (juce::int64 start, int n, float* const* channels)> read;

    bool isValid() const noexcept { return read != nullptr && numSamples > 0 && numChannels > 0; }

    // Samples [start, start + length) of this source as a source of its own (split at markers).
    RenderSource range (juce::int64 start, juce::int64 length) const
    {
        RenderSource r = *this;
        const auto base = *this;
        r.numSamples = juce::jlimit<juce::int64> (0, numSamples - start, length);
        r.read = [base, start] (juce::int64 pos, int n, float* const* channels) { base.read (start + pos, n, channels); };
        return r;
    }

    // An open file's audio, with its volume envelope (if any) applied as it is read.
    static RenderSource fromData (std::shared_ptr<const AudioData> data, std::shared_ptr<const Envelope> envelope = nullptr)
    {
        RenderSource s;
        s.numSamples = data->numSamples;
        s.sampleRate = data->sampleRate;
        s.numChannels = data->numChannels;
        s.read = [data, envelope] (juce::int64 start, int n, float* const* channels)
        {
            const auto available = (int) juce::jlimit<juce::int64> (0, n, data->numSamples - start);
            for (int ch = 0; ch < data->numChannels; ++ch)
            {
                if (available > 0)
                    std::memcpy (channels[ch], data->buffer.getReadPointer (ch, (int) start), sizeof (float) * (size_t) available);
                std::fill (channels[ch] + juce::jmax (0, available), channels[ch] + n, 0.0f);
            }
            if (envelope != nullptr && ! envelope->isEmpty() && available > 0)
            {
                size_t hint = 0;
                for (int i = 0; i < available; ++i)
                {
                    const auto g = envelope->gainAt ((double) (start + i), hint);
                    for (int ch = 0; ch < data->numChannels; ++ch)
                        channels[ch][i] *= g;
                }
            }
        };
        return s;
    }

    // A multitrack mix (stereo), mixed as it is read.
    static RenderSource fromMix (std::shared_ptr<const MixSnapshot> mix)
    {
        RenderSource s;
        s.numSamples = mix->numSamples;
        s.sampleRate = mix->sampleRate;
        s.numChannels = 2;
        s.read = [mix] (juce::int64 start, int n, float* const* channels)
        {
            std::fill (channels[0], channels[0] + n, 0.0f); // renderMix adds to what is there
            std::fill (channels[1], channels[1] + n, 0.0f);
            renderMix (*mix, (double) start, 1.0, channels[0], channels[1], n);
        };
        return s;
    }
};
} // namespace pointwave
