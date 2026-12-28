#include "audio/AudioWriter.h"

namespace pointwave
{
juce::String saveAudioFile (const AudioData& audio, const juce::File& target, const SaveOptions& options,
                            std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    // Not owned: the caller keeps `audio` alive for the call.
    const std::shared_ptr<const AudioData> borrowed (std::shared_ptr<const AudioData>(), &audio);
    return saveAudioFile (RenderSource::fromData (borrowed), target, options, progress, shouldCancel);
}

juce::String saveAudioFile (const RenderSource& data, const juce::File& target, const SaveOptions& options,
                            std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    std::unique_ptr<juce::AudioFormat> format;
    if (target.hasFileExtension ("flac"))
        format = std::make_unique<juce::FlacAudioFormat>();
    else if (target.hasFileExtension ("wav"))
        format = std::make_unique<juce::WavAudioFormat>();
    else
        return "PointWave can save WAV and FLAC files";

    int bits = options.bitsPerSample;
    if (target.hasFileExtension ("flac"))
        bits = juce::jmin (bits, 24);

    auto temp = target.getSiblingFile ("~" + target.getFileNameWithoutExtension() + ".pointwave-saving" + target.getFileExtension());
    temp.deleteFile();

    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (temp);
        if (! static_cast<juce::FileOutputStream*> (stream.get())->openedOk())
            return "Couldn't write to " + target.getParentDirectory().getFullPathName();

        auto writerOptions = juce::AudioFormatWriterOptions()
                                 .withSampleRate (data.sampleRate)
                                 .withNumChannels (data.numChannels)
                                 .withBitsPerSample (bits)
                                 .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                               : juce::AudioFormatWriterOptions::SampleFormat::integral);
        if (target.hasFileExtension ("wav") && ! options.markers.isEmpty())
        {
            std::unordered_map<juce::String, juce::String> metadata;
            options.markers.writeTo (metadata);
            writerOptions = writerOptions.withMetadataValues (metadata);
        }

        auto writer = format->createWriterFor (stream, writerOptions);
        if (writer == nullptr)
        {
            temp.deleteFile();
            return "This format can't store " + juce::String (bits) + "-bit, "
                   + juce::String (data.sampleRate, 0) + " Hz, " + juce::String (data.numChannels) + "-channel audio";
        }

        constexpr int chunk = 1 << 16;
        juce::AudioBuffer<float> block (data.numChannels, chunk);
        juce::Random random (0x5eed);
        const bool dither = options.dither && bits == 16;
        const float lsb = 1.0f / 32768.0f;

        for (juce::int64 pos = 0; pos < data.numSamples; pos += chunk)
        {
            if (shouldCancel())
            {
                writer.reset();
                temp.deleteFile();
                return "Cancelled";
            }

            const auto n = (int) juce::jmin<juce::int64> (chunk, data.numSamples - pos);
            data.read (pos, n, block.getArrayOfWritePointers());
            for (int ch = 0; ch < data.numChannels; ++ch)
            {
                if (dither)
                {
                    // TPDF dither: two uniform randoms, +-1 LSB peak.
                    auto* d = block.getWritePointer (ch);
                    for (int i = 0; i < n; ++i)
                        d[i] += (random.nextFloat() - random.nextFloat()) * lsb;
                }
            }

            if (! writer->writeFromAudioSampleBuffer (block, 0, n))
            {
                writer.reset();
                temp.deleteFile();
                return "Writing failed (is the disk full?)";
            }
            progress.store ((float) (pos + n) / (float) juce::jmax<juce::int64> (1, data.numSamples));
        }

        // Only the WAV writer implements flush(); the FLAC one always reports false (it
        // finishes the stream when the writer is destroyed, just below).
        if (target.hasFileExtension ("wav") && ! writer->flush())
        {
            writer.reset();
            temp.deleteFile();
            return "Writing failed (is the disk full?)";
        }
    } // writer closes the file here

    if (! temp.replaceFileIn (target))
    {
        temp.deleteFile();
        return "Couldn't replace " + target.getFileName() + " (is it open in another program?)";
    }
    return {};
}
} // namespace pointwave
