#include "audio/WavFallback.h"

namespace pointwave
{
namespace
{
struct WavInfo
{
    bool isWav = false, rf64 = false, hasFmt = false, dataSizeGuessed = false;
    int tag = 0, channels = 0, bits = 0, blockAlign = 0;
    double rate = 0.0;
    juce::uint32 byteRate = 0;
    juce::MemoryBlock fmtExtra;              // the fmt chunk after its first 16 bytes (cbSize onward)
    juce::int64 dataStart = -1, dataSize = 0;
    juce::StringArray chunks;
};

juce::String chunkName (const char* id)
{
    juce::String s;
    for (int i = 0; i < 4; ++i)
        s << (id[i] >= 32 && id[i] < 127 ? juce::String::charToString ((juce::juce_wchar) id[i]) : juce::String ("?"));
    return s;
}

int readExtraShort (const juce::MemoryBlock& extra, size_t offset)
{
    if (offset + 2 > extra.getSize())
        return -1;
    const auto* b = static_cast<const juce::uint8*> (extra.getData()) + offset;
    return (int) (juce::int16) (b[0] | (b[1] << 8));
}

// Walks the RIFF chunks, forgiving sizes that are wrong or missing.
WavInfo parseWav (juce::InputStream& in, juce::int64 fileSize)
{
    WavInfo w;
    char id[4] = {};
    if (in.read (id, 4) != 4)
        return w;
    const auto riffId = chunkName (id);
    if (riffId != "RIFF" && riffId != "RF64" && riffId != "BW64")
        return w;
    w.rf64 = riffId != "RIFF";
    in.readInt(); // the RIFF size: often wrong in damaged files, so not trusted
    if (in.read (id, 4) != 4 || chunkName (id) != "WAVE")
        return w;
    w.isWav = true;

    juce::int64 ds64DataSize = -1;
    while (in.getPosition() + 8 <= fileSize)
    {
        if (in.read (id, 4) != 4)
            break;
        const auto size = (juce::uint32) in.readInt();
        const auto start = in.getPosition();
        const auto name = chunkName (id);
        w.chunks.add (name.trimEnd() + " (" + juce::String ((juce::int64) size) + ")");

        if (name == "ds64" && size >= 16)
        {
            in.readInt64(); // RIFF size
            ds64DataSize = in.readInt64();
        }
        else if (name == "fmt " && size >= 16)
        {
            w.tag = (juce::uint16) in.readShort();
            w.channels = (juce::uint16) in.readShort();
            w.rate = (double) (juce::uint32) in.readInt();
            w.byteRate = (juce::uint32) in.readInt();
            w.blockAlign = (juce::uint16) in.readShort();
            w.bits = (juce::uint16) in.readShort();
            if (size > 16)
                in.readIntoMemoryBlock (w.fmtExtra, (juce::ssize_t) juce::jmin<juce::uint32> (size - 16, 4096));
            w.hasFmt = true;

            // WAVE_FORMAT_EXTENSIBLE: the real format is the first two bytes of the subformat GUID.
            if (w.tag == 0xfffe && w.fmtExtra.getSize() >= 24)
            {
                const auto validBits = readExtraShort (w.fmtExtra, 2);
                w.tag = readExtraShort (w.fmtExtra, 8) & 0xffff;
                if (validBits > 0 && validBits <= w.bits)
                    w.bits = validBits;
            }
        }
        else if (name == "data")
        {
            juce::int64 dataSize = size;
            if (w.rf64 && size == 0xffffffff && ds64DataSize >= 0)
                dataSize = ds64DataSize;
            const auto rest = fileSize - start;
            if (dataSize == 0 || dataSize > rest || (size == 0xffffffff && ! w.rf64))
            {
                // Unfinished or damaged: the audio runs to the end of the file.
                dataSize = rest;
                w.dataSizeGuessed = true;
            }
            w.dataStart = start;
            w.dataSize = dataSize;
            if (w.hasFmt || w.dataSizeGuessed)
                break;
            in.setPosition (start + dataSize + (dataSize & 1));
            continue;
        }

        if ((juce::int64) size > fileSize - start)
            break; // a broken chunk: nothing sensible after it
        in.setPosition (start + size + (size & 1));
    }
    return w;
}

std::shared_ptr<AudioData> allocate (int channels, juce::int64 frames, double rate, juce::String& error)
{
    if (frames <= 0 || channels <= 0)
    {
        error = "The file contains no audio";
        return nullptr;
    }
    if (frames > std::numeric_limits<int>::max())
    {
        error = "The file is too long to open";
        return nullptr;
    }
    auto data = std::make_shared<AudioData>();
    try
    {
        data->buffer.setSize (channels, (int) frames);
    }
    catch (const std::bad_alloc&)
    {
        error = "Not enough memory to open this file";
        return nullptr;
    }
    data->sampleRate = rate;
    data->numChannels = channels;
    data->numSamples = frames;
    return data;
}

float muLaw (juce::uint8 u)
{
    u = (juce::uint8) ~u;
    int t = ((u & 0x0f) << 3) + 0x84;
    t <<= (u & 0x70) >> 4;
    return (float) ((u & 0x80) ? (0x84 - t) : (t - 0x84)) / 32768.0f;
}

float aLaw (juce::uint8 a)
{
    a ^= 0x55;
    int t = (a & 0x0f) << 4;
    const int seg = (a & 0x70) >> 4;
    if (seg == 0)
        t += 8;
    else
    {
        t += 0x108;
        if (seg > 1)
            t <<= seg - 1;
    }
    return (float) ((a & 0x80) ? t : -t) / 32768.0f;
}

// PCM (8/16/24/32-bit), float (32/64-bit), A-law and mu-law: one sample per container.
juce::String decodeLinear (juce::InputStream& in, const WavInfo& w, AudioData& out, std::atomic<float>& progress,
                           const std::function<bool()>& shouldCancel)
{
    const int container = w.blockAlign / w.channels;
    const juce::int64 frames = out.numSamples;
    constexpr int chunkFrames = 1 << 15;
    juce::HeapBlock<juce::uint8> raw ((size_t) chunkFrames * (size_t) w.blockAlign);
    in.setPosition (w.dataStart);

    for (juce::int64 pos = 0; pos < frames; pos += chunkFrames)
    {
        if (shouldCancel())
            return "Cancelled";
        const int n = (int) juce::jmin<juce::int64> (chunkFrames, frames - pos);
        const int got = in.read (raw.get(), n * w.blockAlign);
        const int whole = juce::jmax (0, got) / w.blockAlign;

        for (int ch = 0; ch < w.channels; ++ch)
        {
            auto* dst = out.buffer.getWritePointer (ch, (int) pos);
            const auto* p = raw.get() + ch * container;
            for (int i = 0; i < whole; ++i, p += w.blockAlign)
            {
                float v = 0.0f;
                if (w.tag == 3)
                {
                    if (container == 8)
                    {
                        double d;
                        std::memcpy (&d, p, 8);
                        v = (float) d;
                    }
                    else
                        std::memcpy (&v, p, 4);
                }
                else if (w.tag == 6)
                    v = aLaw (*p);
                else if (w.tag == 7)
                    v = muLaw (*p);
                else if (container == 1)
                    v = ((float) *p - 128.0f) / 128.0f;
                else if (container == 2)
                    v = (float) (juce::int16) juce::ByteOrder::littleEndianShort (p) / 32768.0f;
                else if (container == 3)
                    v = (float) juce::ByteOrder::littleEndian24Bit (p) / 8388608.0f;
                else
                    v = (float) (double) (juce::int32) juce::ByteOrder::littleEndianInt (p) / 2147483648.0f;
                dst[i] = std::isfinite (v) ? v : 0.0f;
            }
            for (int i = whole; i < n; ++i)
                dst[i] = 0.0f; // the file ended early
        }
        progress.store ((float) (pos + n) / (float) frames);
    }
    return {};
}

constexpr int imaIndexTable[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
constexpr int imaStepTable[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

int imaSamplesPerBlock (const WavInfo& w)
{
    const auto fromHeader = readExtraShort (w.fmtExtra, 2);
    const int computed = (w.blockAlign - 4 * w.channels) * 8 / (4 * w.channels) + 1;
    return fromHeader > 0 ? (fromHeader & 0xffff) : computed;
}

// IMA (DVI) ADPCM, as Windows and many recorders write it: per block, a 4-byte header per
// channel, then 4-byte groups of 8 nibbles per channel in turn.
int decodeImaBlock (const juce::uint8* block, int bytes, const WavInfo& w, int samplesPerBlock, AudioData& out, juce::int64 at)
{
    const int channels = w.channels;
    if (bytes < 4 * channels)
        return 0;
    const int maxSamples = juce::jmin (samplesPerBlock, (bytes - 4 * channels) * 8 / (4 * channels) + 1);
    const auto frames = (int) juce::jmin<juce::int64> (maxSamples, out.numSamples - at);
    if (frames <= 0)
        return 0;

    for (int ch = 0; ch < channels; ++ch)
    {
        const auto* h = block + 4 * ch;
        int predictor = (juce::int16) (h[0] | (h[1] << 8));
        int index = juce::jlimit (0, 88, (int) h[2]);
        auto* dst = out.buffer.getWritePointer (ch, (int) at);
        dst[0] = (float) predictor / 32768.0f;

        int produced = 1;
        const auto* data = block + 4 * channels;
        for (int group = 0; produced < frames; ++group)
        {
            const auto* g = data + (group * channels + ch) * 4;
            if (g + 4 > block + bytes)
                break;
            for (int k = 0; k < 8 && produced < frames; ++k)
            {
                const int nibble = (g[k / 2] >> ((k & 1) * 4)) & 0x0f;
                const int step = imaStepTable[index];
                int diff = step >> 3;
                if (nibble & 1) diff += step >> 2;
                if (nibble & 2) diff += step >> 1;
                if (nibble & 4) diff += step;
                predictor = juce::jlimit (-32768, 32767, (nibble & 8) ? predictor - diff : predictor + diff);
                index = juce::jlimit (0, 88, index + imaIndexTable[nibble]);
                dst[produced++] = (float) predictor / 32768.0f;
            }
        }
        for (int i = produced; i < frames; ++i)
            dst[i] = dst[produced - 1];
    }
    return frames;
}

constexpr int msAdaptTable[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230 };
constexpr int msDefaultCoefs[7][2] = { { 256, 0 }, { 512, -256 }, { 0, 0 }, { 192, 64 }, { 240, 0 }, { 460, -208 }, { 392, -232 } };

// Microsoft ADPCM: per block, a predictor, delta and two samples per channel, then nibbles
// (high first) alternating between the channels.
int decodeMsBlock (const juce::uint8* block, int bytes, const WavInfo& w, int samplesPerBlock,
                   const std::vector<std::pair<int, int>>& coefs, AudioData& out, juce::int64 at)
{
    const int channels = w.channels;
    if (channels > 2 || bytes < 7 * channels)
        return 0;
    const int maxSamples = juce::jmin (samplesPerBlock, (bytes - 7 * channels) * 2 / channels + 2);
    const auto frames = (int) juce::jmin<juce::int64> (maxSamples, out.numSamples - at);
    if (frames <= 0)
        return 0;

    int c1[2] = {}, c2[2] = {}, delta[2] = {}, s1[2] = {}, s2[2] = {};
    const auto* p = block;
    auto readShortAt = [] (const juce::uint8* q) { return (int) (juce::int16) (q[0] | (q[1] << 8)); };
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto& c = coefs[(size_t) juce::jmin ((int) p[ch], (int) coefs.size() - 1)];
        c1[ch] = c.first;
        c2[ch] = c.second;
    }
    p += channels;
    for (int ch = 0; ch < channels; ++ch, p += 2) delta[ch] = readShortAt (p);
    for (int ch = 0; ch < channels; ++ch, p += 2) s1[ch] = readShortAt (p);
    for (int ch = 0; ch < channels; ++ch, p += 2) s2[ch] = readShortAt (p);

    float* dst[2] = { out.buffer.getWritePointer (0, (int) at), out.buffer.getWritePointer (channels - 1, (int) at) };
    for (int ch = 0; ch < channels; ++ch)
    {
        dst[ch][0] = (float) s2[ch] / 32768.0f;
        if (frames > 1)
            dst[ch][1] = (float) s1[ch] / 32768.0f;
    }

    int produced = 2, ch = 0;
    for (const auto* end = block + bytes; p < end && produced < frames; ++p)
    {
        for (int half = 0; half < 2 && produced < frames; ++half)
        {
            const int nibble = half == 0 ? (*p >> 4) : (*p & 0x0f);
            const int signedNibble = nibble >= 8 ? nibble - 16 : nibble;
            const int predicted = (s1[ch] * c1[ch] + s2[ch] * c2[ch]) / 256;
            const int sample = juce::jlimit (-32768, 32767, predicted + signedNibble * delta[ch]);
            s2[ch] = s1[ch];
            s1[ch] = sample;
            delta[ch] = juce::jmax (16, (msAdaptTable[nibble] * delta[ch]) / 256);
            dst[ch][produced] = (float) sample / 32768.0f;
            if (++ch == channels)
            {
                ch = 0;
                ++produced;
            }
        }
    }
    for (int c = 0; c < channels; ++c)
        for (int i = juce::jmax (1, produced); i < frames; ++i)
            dst[c][i] = dst[c][i - 1];
    return frames;
}

juce::String decodeAdpcm (juce::InputStream& in, const WavInfo& w, std::shared_ptr<AudioData>& data, std::atomic<float>& progress,
                          const std::function<bool()>& shouldCancel)
{
    const bool ima = w.tag == 0x11;
    if (w.blockAlign <= 0 || (! ima && w.channels > 2))
        return "Unsupported " + wavFormatName (w.tag) + " layout";

    std::vector<std::pair<int, int>> coefs;
    int samplesPerBlock = 0;
    if (ima)
    {
        samplesPerBlock = imaSamplesPerBlock (w);
    }
    else
    {
        samplesPerBlock = readExtraShort (w.fmtExtra, 2) & 0xffff;
        const int numCoef = readExtraShort (w.fmtExtra, 4);
        const int available = w.fmtExtra.getSize() > 6 ? (int) ((w.fmtExtra.getSize() - 6) / 4) : 0;
        for (int i = 0; i < juce::jmin (numCoef, available, 256); ++i)
            coefs.push_back ({ readExtraShort (w.fmtExtra, 6 + (size_t) i * 4), readExtraShort (w.fmtExtra, 8 + (size_t) i * 4) });
        if (coefs.empty())
            for (auto& c : msDefaultCoefs)
                coefs.push_back ({ c[0], c[1] });
        if (samplesPerBlock <= 0)
            samplesPerBlock = (w.blockAlign - 7 * w.channels) * 2 / w.channels + 2;
    }
    if (samplesPerBlock <= 0)
        return "Unsupported " + wavFormatName (w.tag) + " layout";

    const juce::int64 blocks = w.dataSize / w.blockAlign;
    const int tail = (int) (w.dataSize % w.blockAlign);
    juce::int64 frames = blocks * samplesPerBlock;
    if (tail > 0)
        frames += ima ? juce::jmax (0, (tail - 4 * w.channels) * 8 / (4 * w.channels) + 1)
                      : juce::jmax (0, (tail - 7 * w.channels) * 2 / w.channels + 2);
    // A fact chunk would give the exact length; the last block is usually padded.

    juce::String error;
    data = allocate (w.channels, frames, w.rate, error);
    if (data == nullptr)
        return error;

    in.setPosition (w.dataStart);
    juce::HeapBlock<juce::uint8> block ((size_t) w.blockAlign);
    juce::int64 at = 0;
    for (juce::int64 b = 0; at < frames; ++b)
    {
        if ((b & 255) == 0)
        {
            if (shouldCancel())
                return "Cancelled";
            progress.store ((float) at / (float) frames);
        }
        const int got = in.read (block.get(), w.blockAlign);
        if (got <= 0)
            break;
        const int n = ima ? decodeImaBlock (block.get(), got, w, samplesPerBlock, *data, at)
                          : decodeMsBlock (block.get(), got, w, samplesPerBlock, coefs, *data, at);
        if (n <= 0)
            break;
        at += n;
    }
    data->numSamples = at;
    if (at <= 0)
        return "The file contains no audio";
    data->buffer.setSize (w.channels, (int) at, true, false, true);
    return {};
}
} // namespace

juce::String wavFormatName (int tag)
{
    switch (tag)
    {
        case 0x0001: return "PCM";
        case 0x0002: return "Microsoft ADPCM";
        case 0x0003: return "32-bit float";
        case 0x0006: return "A-law";
        case 0x0007: return "mu-law";
        case 0x0011: return "IMA ADPCM";
        case 0x0022: return "TrueSpeech";
        case 0x0031: return "GSM 6.10";
        case 0x0040: return "G.721 ADPCM";
        case 0x0050: return "MPEG audio (layer I/II)";
        case 0x0055: return "MPEG layer III (MP3)";
        case 0x00ff: return "AAC";
        case 0x0160:
        case 0x0161: return "Windows Media Audio";
        case 0x2000: return "AC-3";
        case 0xfffe: return "extensible";
        default:     return "format 0x" + juce::String::toHexString (tag).paddedLeft ('0', 4);
    }
}

LoadResult loadWavFallback (const juce::File& file, std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    LoadResult result;
    juce::FileInputStream in (file);
    if (! in.openedOk())
    {
        result.error = in.getStatus().getErrorMessage().isNotEmpty() ? in.getStatus().getErrorMessage() : juce::String ("Couldn't open the file");
        return result;
    }

    const auto w = parseWav (in, file.getSize());
    if (! w.isWav)
    {
        result.error = "Not a WAV file";
        return result;
    }
    if (! w.hasFmt || w.dataStart < 0 || w.channels <= 0 || w.rate <= 0.0)
    {
        result.error = "The WAV file is damaged (" + juce::String (w.hasFmt ? "no audio data" : "no format") + " chunk)";
        return result;
    }

    result.formatName = "WAV";
    result.bitsPerSample = w.bits;
    std::shared_ptr<AudioData> data;
    juce::String error;

    switch (w.tag)
    {
        case 0x0001:
        case 0x0003:
        case 0x0006:
        case 0x0007:
        {
            const int container = w.channels > 0 ? w.blockAlign / w.channels : 0;
            const bool ok = w.blockAlign > 0 && w.blockAlign % w.channels == 0
                            && (w.tag == 1 ? (container >= 1 && container <= 4)
                                : w.tag == 3 ? (container == 4 || container == 8) : container == 1);
            if (! ok)
            {
                result.error = "Unsupported " + wavFormatName (w.tag) + " WAV (" + juce::String (w.bits) + "-bit in "
                               + juce::String (container * 8) + "-bit samples)";
                return result;
            }
            data = allocate (w.channels, w.dataSize / w.blockAlign, w.rate, error);
            if (data != nullptr)
                error = decodeLinear (in, w, *data, progress, shouldCancel);
            if (w.tag == 6 || w.tag == 7)
            {
                result.bitsPerSample = 16;
                result.isCompressed = true;
            }
            break;
        }

        case 0x0002:
        case 0x0011:
            error = decodeAdpcm (in, w, data, progress, shouldCancel);
            result.bitsPerSample = 16;
            result.isCompressed = true;
            break;

        case 0x0050:
        case 0x0055:
        {
            // MPEG audio inside a WAV (broadcast systems): decode the data chunk as an MPEG stream.
            juce::MP3AudioFormat mp3;
            auto* region = new juce::SubregionStream (new juce::FileInputStream (file), w.dataStart, w.dataSize, true);
            std::unique_ptr<juce::AudioFormatReader> reader (mp3.createReaderFor (region, true));
            if (reader == nullptr)
            {
                result.error = "Couldn't decode the " + wavFormatName (w.tag) + " audio in this WAV";
                return result;
            }
            auto decoded = readWholeFile (*reader, progress, shouldCancel);
            decoded.formatName = "WAV";
            decoded.bitsPerSample = 16;
            decoded.isCompressed = true;
            return decoded;
        }

        default:
            result.error = "This WAV is compressed as " + wavFormatName (w.tag) + ", which PointWave can't decode";
            return result;
    }

    if (error.isNotEmpty())
    {
        result.error = error;
        return result;
    }
    data->buildPeaks();
    result.data = std::move (data);
    return result;
}

juce::String describeWavHeader (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk())
        return "can't open: " + in.getStatus().getErrorMessage();

    juce::MemoryBlock head;
    in.readIntoMemoryBlock (head, 32);
    in.setPosition (0);
    const auto w = parseWav (in, file.getSize());
    const auto hex = juce::String::toHexString (head.getData(), (int) head.getSize());
    if (! w.isWav)
        return "not RIFF/WAVE; first bytes " + hex;

    juce::String s;
    s << (w.rf64 ? "RF64" : "RIFF") << " WAVE, ";
    if (w.hasFmt)
        s << wavFormatName (w.tag) << " (0x" << juce::String::toHexString (w.tag) << "), " << w.channels << " ch, "
          << (int) w.rate << " Hz, " << w.bits << " bits, block " << w.blockAlign << ", ";
    else
        s << "no fmt chunk, ";
    if (w.dataStart >= 0)
        s << "data at " << w.dataStart << " size " << w.dataSize << (w.dataSizeGuessed ? " (header size wrong: used the rest of the file)" : "");
    else
        s << "no data chunk";
    s << "; file " << file.getSize() << " bytes; chunks: " << w.chunks.joinIntoString (", ");
    return s;
}
} // namespace pointwave

namespace pointwave
{
int wavFormatTag (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk())
        return -1;
    const auto w = parseWav (in, file.getSize());
    return w.isWav && w.hasFmt ? w.tag : -1;
}
} // namespace pointwave
