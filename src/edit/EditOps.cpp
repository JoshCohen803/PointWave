#include "edit/EditOps.h"

namespace pointwave::edit
{
juce::AudioBuffer<float> copyRange (const AudioData& src, juce::int64 start, juce::int64 length)
{
    start = juce::jlimit<juce::int64> (0, src.numSamples, start);
    length = juce::jlimit<juce::int64> (0, src.numSamples - start, length);

    juce::AudioBuffer<float> out (src.numChannels, (int) length);
    for (int ch = 0; ch < src.numChannels; ++ch)
        out.copyFrom (ch, 0, src.buffer, ch, (int) start, (int) length);
    return out;
}

std::shared_ptr<AudioData> replaceRange (const AudioData& src, juce::int64 start, juce::int64 removeLength,
                                         const juce::AudioBuffer<float>& insert)
{
    jassert (insert.getNumChannels() == src.numChannels || insert.getNumSamples() == 0);

    start = juce::jlimit<juce::int64> (0, src.numSamples, start);
    removeLength = juce::jlimit<juce::int64> (0, src.numSamples - start, removeLength);

    const auto insertLength = (juce::int64) insert.getNumSamples();
    const auto tail = src.numSamples - start - removeLength;
    const auto total = src.numSamples - removeLength + insertLength;

    if (total > std::numeric_limits<int>::max())
        throw std::bad_alloc();

    auto out = std::make_shared<AudioData>();
    out->sampleRate = src.sampleRate;
    out->numChannels = src.numChannels;
    out->numSamples = total;
    out->buffer.setSize (src.numChannels, (int) total);

    for (int ch = 0; ch < src.numChannels; ++ch)
    {
        if (start > 0)
            out->buffer.copyFrom (ch, 0, src.buffer, ch, 0, (int) start);
        if (insertLength > 0)
            out->buffer.copyFrom (ch, (int) start, insert, ch, 0, (int) insertLength);
        if (tail > 0)
            out->buffer.copyFrom (ch, (int) (start + insertLength), src.buffer, ch, (int) (start + removeLength), (int) tail);
    }

    out->buildPeaks();
    return out;
}

juce::AudioBuffer<float> conform (const juce::AudioBuffer<float>& in, double inRate, int outChannels, double outRate)
{
    const int inChannels = in.getNumChannels();
    const int inLength = in.getNumSamples();

    // Channels first.
    juce::AudioBuffer<float> mapped (outChannels, inLength);
    mapped.clear();
    if (inChannels == outChannels)
    {
        mapped.makeCopyOf (in);
    }
    else if (inChannels == 1)
    {
        for (int ch = 0; ch < outChannels; ++ch)
            mapped.copyFrom (ch, 0, in, 0, 0, inLength);
    }
    else if (outChannels == 1)
    {
        for (int ch = 0; ch < inChannels; ++ch)
            mapped.addFrom (0, 0, in, ch, 0, inLength, 1.0f / (float) inChannels);
    }
    else
    {
        for (int ch = 0; ch < outChannels; ++ch)
            mapped.copyFrom (ch, 0, in, juce::jmin (ch, inChannels - 1), 0, inLength);
    }

    if (std::abs (inRate - outRate) < 0.5 || inLength == 0)
        return mapped;

    // Then the sample rate.
    const double ratio = inRate / outRate;
    const int outLength = juce::jmax (1, (int) std::llround ((double) inLength / ratio));
    juce::AudioBuffer<float> out (outChannels, outLength);

    for (int ch = 0; ch < outChannels; ++ch)
    {
        juce::WindowedSincInterpolator interpolator;
        // Pad the input so the interpolator can read past the end without garbage.
        std::vector<float> padded ((size_t) inLength + 256, 0.0f);
        std::copy (mapped.getReadPointer (ch), mapped.getReadPointer (ch) + inLength, padded.begin());
        interpolator.process (ratio, padded.data(), out.getWritePointer (ch), outLength);
    }
    return out;
}

void fade (juce::AudioBuffer<float>& buffer, bool fadeIn)
{
    const int n = buffer.getNumSamples();
    if (n <= 0)
        return;

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            const float t = n > 1 ? (float) i / (float) (n - 1) : 1.0f;
            d[i] *= fadeIn ? t : 1.0f - t;
        }
    }
}

float peak (const juce::AudioBuffer<float>& buffer)
{
    float p = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        p = juce::jmax (p, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
    return p;
}
} // namespace pointwave::edit
