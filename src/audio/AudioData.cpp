#include "audio/AudioData.h"
#include "audio/WavFallback.h"
#include "platform/WindowsDecoder.h"

namespace pointwave
{
MinMax AudioData::getMinMax (int channel, juce::int64 start, juce::int64 end) const noexcept
{
    start = juce::jlimit<juce::int64> (0, numSamples, start);
    end   = juce::jlimit<juce::int64> (0, numSamples, end);

    if (end <= start || channel < 0 || channel >= numChannels)
        return {};

    const auto length = end - start;

    // Use the coarsest cached level whose blocks fit inside the range.
    for (auto level = peaks.rbegin(); level != peaks.rend(); ++level)
    {
        if (length < level->blockSize)
            continue;

        const auto& blocks = level->channels[(size_t) channel];
        const auto first = (size_t) (start / level->blockSize);
        const auto last  = juce::jmin (blocks.size(), (size_t) ((end + level->blockSize - 1) / level->blockSize));

        MinMax result { blocks[first].lo, blocks[first].hi };
        for (auto i = first + 1; i < last; ++i)
        {
            result.lo = juce::jmin (result.lo, blocks[i].lo);
            result.hi = juce::jmax (result.hi, blocks[i].hi);
        }
        return result;
    }

    const auto range = juce::FloatVectorOperations::findMinAndMax (buffer.getReadPointer (channel, (int) start), (int) length);
    return { range.getStart(), range.getEnd() };
}

void AudioData::buildPeaks()
{
    peaks.clear();

    constexpr int baseBlock = 64;
    constexpr int factor = 16;

    PeakLevel base;
    base.blockSize = baseBlock;
    base.channels.resize ((size_t) numChannels);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& blocks = base.channels[(size_t) ch];
        blocks.reserve ((size_t) (numSamples / baseBlock + 1));
        const float* samples = buffer.getReadPointer (ch);

        for (juce::int64 pos = 0; pos < numSamples; pos += baseBlock)
        {
            const auto n = (int) juce::jmin<juce::int64> (baseBlock, numSamples - pos);
            const auto r = juce::FloatVectorOperations::findMinAndMax (samples + pos, n);
            blocks.push_back ({ r.getStart(), r.getEnd() });
        }
    }
    peaks.push_back (std::move (base));

    // Two coarser levels built from the previous one: 1024 and 16384 samples per block.
    for (int level = 0; level < 2; ++level)
    {
        const auto& prev = peaks.back();
        PeakLevel next;
        next.blockSize = prev.blockSize * factor;
        next.channels.resize ((size_t) numChannels);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto& src = prev.channels[(size_t) ch];
            auto& dst = next.channels[(size_t) ch];
            dst.reserve (src.size() / factor + 1);

            for (size_t i = 0; i < src.size(); i += factor)
            {
                MinMax m = src[i];
                for (size_t j = i + 1; j < juce::jmin (src.size(), i + factor); ++j)
                {
                    m.lo = juce::jmin (m.lo, src[j].lo);
                    m.hi = juce::jmax (m.hi, src[j].hi);
                }
                dst.push_back (m);
            }
        }
        peaks.push_back (std::move (next));
    }
}

LoadResult readWholeFile (juce::AudioFormatReader& reader, std::atomic<float>& progress,
                          const std::function<bool()>& shouldCancel)
{
    LoadResult result;
    if (reader.lengthInSamples <= 0 || reader.numChannels <= 0)
    {
        result.error = "The file contains no audio";
        return result;
    }

    result.formatName = reader.getFormatName().upToFirstOccurrenceOf (" file", false, true).trim();
    result.bitsPerSample = (int) reader.bitsPerSample;
    result.markers = MarkerList::readFrom (reader.metadataValues, reader.lengthInSamples);

    const auto numSamples = reader.lengthInSamples;
    const auto numChannels = (int) reader.numChannels;

    if (numSamples > std::numeric_limits<int>::max())
    {
        result.error = "The file is too long to open";
        return result;
    }

    auto data = std::make_shared<AudioData>();
    try
    {
        data->buffer.setSize (numChannels, (int) numSamples);
    }
    catch (const std::bad_alloc&)
    {
        result.error = "Not enough memory to open this file";
        return result;
    }

    data->sampleRate = reader.sampleRate;
    data->numSamples = numSamples;
    data->numChannels = numChannels;

    constexpr int chunk = 1 << 16;
    for (juce::int64 pos = 0; pos < numSamples; pos += chunk)
    {
        if (shouldCancel())
            return {};

        const auto n = (int) juce::jmin<juce::int64> (chunk, numSamples - pos);
        reader.read (&data->buffer, (int) pos, n, pos, true, true);
        progress.store ((float) (pos + n) / (float) numSamples);
    }

    data->buildPeaks();
    result.data = std::move (data);
    return result;
}

LoadResult loadAudioFile (const juce::File& file,
                          std::atomic<float>& progress,
                          const std::function<bool()>& shouldCancel)
{
    LoadResult failed;
    if (! file.existsAsFile())
    {
        failed.error = "The file isn't there any more";
        return failed;
    }
    if (file.getSize() == 0)
    {
        failed.error = "The file is empty (0 bytes)";
        return failed;
    }
    {
        juce::FileInputStream probe (file);
        if (! probe.openedOk())
        {
            failed.error = "Couldn't open the file (" + probe.getStatus().getErrorMessage().trim()
                           + "). Another program may have it locked.";
            failed.details = failed.error;
            return failed;
        }
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::StringArray tried;
    const bool compressedName = ! file.hasFileExtension ("wav;aif;aiff;flac;bwf");

    auto finish = [&] (LoadResult r)
    {
        if (r.data != nullptr && r.formatName.isEmpty())
            r.formatName = file.getFileExtension().substring (1).toUpperCase();
        return r;
    };

    // A WAV cut short (a copy that stopped, a recorder that crashed) claims more audio than the
    // file holds; JUCE would pad it with silence, so let the WAV fallback read what is there.
    auto claimsTooMuch = [&file] (const juce::AudioFormatReader& reader)
    {
        return reader.getFormatName().containsIgnoreCase ("WAV") && reader.bitsPerSample >= 8
               && (juce::int64) reader.lengthInSamples * reader.numChannels * (reader.bitsPerSample / 8) > file.getSize();
    };

    // A WAV that isn't plain PCM or float: JUCE would read A-law and mu-law as 8-bit PCM (noise),
    // so these go straight to PointWave's own WAV decoders.
    if (const auto tag = wavFormatTag (file); tag >= 0 && tag != 1 && tag != 3)
    {
        auto r = loadWavFallback (file, progress, shouldCancel);
        if (r.data != nullptr || shouldCancel())
            return finish (std::move (r));
        tried.add ("WAV (" + wavFormatName (tag) + "): " + r.error);
    }

    // 1. The reader for the file's extension (the usual case).
    if (std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file)); reader != nullptr)
    {
        if (claimsTooMuch (*reader))
            tried.add ("WAV header claims more audio than the file holds");
        else if (reader->lengthInSamples > 0 && reader->numChannels > 0)
        {
            auto r = readWholeFile (*reader, progress, shouldCancel);
            r.isCompressed = compressedName;
            if (r.data != nullptr || r.error.isEmpty())
                return finish (std::move (r));
            tried.add (reader->getFormatName() + ": " + r.error);
            if (r.error.startsWith ("Not enough memory"))
                return r;
        }
        else
        {
            tried.add (reader->getFormatName() + ": no audio found (length 0)");
        }
    }
    else
    {
        tried.add ("no reader for ." + file.getFileExtension().substring (1));
    }
    if (shouldCancel())
        return {};

    // 2. Whatever the file really is, whatever it's called (an MP3 named .wav, a WAV named .mp3).
    {
        auto stream = std::make_unique<juce::FileInputStream> (file);
        // JUCE's MP3 reader finds "frames" in almost anything (AAC, ADPCM...): only believe it
        // when the file starts like an MP3 (an ID3 tag or an MPEG frame header).
        auto startsLikeMpeg = [&file]
        {
            juce::FileInputStream in (file);
            juce::uint8 b[3] = {};
            return in.read (b, 3) == 3 && ((b[0] == 'I' && b[1] == 'D' && b[2] == '3') || (b[0] == 0xff && (b[1] & 0xe0) == 0xe0));
        };
        if (std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::move (stream)));
            reader != nullptr && ! claimsTooMuch (*reader)
            && ! (reader->getFormatName().containsIgnoreCase ("MP3") && ! startsLikeMpeg()))
        {
            if (reader->lengthInSamples > 0 && reader->numChannels > 0)
            {
                auto r = readWholeFile (*reader, progress, shouldCancel);
                r.isCompressed = reader->getFormatName().containsIgnoreCase ("MP3") || reader->getFormatName().containsIgnoreCase ("Ogg");
                if (r.data != nullptr || r.error.isEmpty())
                    return finish (std::move (r));
                tried.add ("by content, " + reader->getFormatName() + ": " + r.error);
            }
            else
            {
                tried.add ("by content, " + reader->getFormatName() + ": length 0");
            }
        }
    }
    if (shouldCancel())
        return {};

    // 3. WAVs JUCE can't read: compressed, damaged or unfinished.
    LoadResult wavResult = loadWavFallback (file, progress, shouldCancel);
    const bool isWav = wavResult.error != "Not a WAV file";
    if (wavResult.data != nullptr)
        return finish (std::move (wavResult));
    if (shouldCancel())
        return {};
    if (isWav)
        tried.add ("WAV: " + wavResult.error);

    // 4. The codecs built into Windows (AAC/M4A, WMA, rarer WAV codecs).
    auto windows = platform::decodeWithWindows (file, progress, shouldCancel);
    if (windows.data != nullptr || shouldCancel())
        return finish (std::move (windows));
    tried.add ("Windows: " + windows.error);

    failed.error = isWav ? wavResult.error + (wavResult.error.contains ("can't decode") ? ", and neither can Windows" : "")
                         : juce::String ("PointWave doesn't recognise this kind of file");
    failed.details = (isWav ? describeWavHeader (file) + "\n" : juce::String()) + "Tried: " + tried.joinIntoString ("; ");
    return failed;
}
} // namespace pointwave
