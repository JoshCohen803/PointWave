#include "edit/Envelope.h"

namespace pointwave
{
std::shared_ptr<AudioData> applyEnvelope (const AudioData& source, const Envelope& envelope)
{
    auto out = std::make_shared<AudioData>();
    out->sampleRate = source.sampleRate;
    out->numChannels = source.numChannels;
    out->numSamples = source.numSamples;
    out->buffer.makeCopyOf (source.buffer);

    if (! envelope.isEmpty())
    {
        constexpr int block = 4096;
        juce::HeapBlock<float> gains (block);
        size_t hint = 0;
        for (juce::int64 start = 0; start < source.numSamples; start += block)
        {
            const int len = (int) juce::jmin<juce::int64> (block, source.numSamples - start);
            for (int i = 0; i < len; ++i)
                gains[i] = envelope.gainAt ((double) (start + i), hint);
            for (int ch = 0; ch < out->numChannels; ++ch)
                juce::FloatVectorOperations::multiply (out->buffer.getWritePointer (ch, (int) start), gains.get(), len);
        }
    }

    out->buildPeaks();
    return out;
}
} // namespace pointwave
