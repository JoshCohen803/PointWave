#include "audio/ScotChunk.h"

namespace pointwave
{
namespace
{
constexpr int scotSize = 424;

// A scot chunk as Adobe Audition 3 writes it ("WO Automation for Radio"): the fixed values
// (flags, hours it may play, pitch, levels) come from here; the fields below are filled in.
const juce::uint8 scotTemplate[scotSize] = {
    0x00, 0x80, 0x00, 0x00, 0x54, 0x65, 0x73, 0x74, 0x20, 0x54, 0x49, 0x54, 0x4c, 0x45, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x00, 0x30, 0x31, 0x3a, 0x32, 0x38, 0x00, 0x00, 0x00, 0x00, 0x58, 0x00, 0x1d,
    0x00, 0x31, 0x32, 0x32, 0x31, 0x32, 0x36, 0x31, 0x32, 0x33, 0x31, 0x34, 0x35, 0x80, 0x80, 0x41,
    0x00, 0x00, 0x53, 0x0a, 0x72, 0x03, 0x00, 0x00, 0x00, 0x00, 0x08, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x54, 0x65, 0x73, 0x74, 0x20,
    0x41, 0x52, 0x54, 0x49, 0x53, 0x54, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x30,
    0x30, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x93, 0x31, 0x32, 0x32, 0x31, 0x32, 0x36, 0x00, 0x00,
    0x00, 0x80, 0x55, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x83, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x6e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Field offsets (Scott Studios scot layout; Rivendell reads the same ones).
constexpr int offTitle = 4, offCart = 47, offAsclen = 52, offStartSec = 57, offStartHun = 59, offEndSec = 61,
              offEndHun = 63, offStartDate = 65, offKillDate = 71, offEomStart = 84, offArtist = 267,
              offRecHour = 343, offRecDate = 344;

void putText (juce::uint8* d, int offset, int width, const juce::String& text)
{
    // Plain ASCII, space-padded, as the automation system expects.
    juce::String clean;
    for (auto c : text)
        clean += (c >= 32 && c < 127) ? c : (juce::juce_wchar) '?';
    for (int i = 0; i < width; ++i)
        d[offset + i] = (juce::uint8) (i < clean.length() ? clean[i] : ' ');
}

void putShort (juce::uint8* d, int offset, int v)
{
    d[offset] = (juce::uint8) (v & 0xff);
    d[offset + 1] = (juce::uint8) ((v >> 8) & 0xff);
}

void putDate (juce::uint8* d, int offset, int month, int day, int year)
{
    putText (d, offset, 6, juce::String::formatted ("%02d%02d%02d", month, day, year % 100));
}

juce::String getText (const juce::uint8* d, int offset, int width)
{
    juce::String s;
    for (int i = 0; i < width && d[offset + i] != 0; ++i)
        s += (juce::juce_wchar) d[offset + i];
    return s.trim();
}

ScotDate getDate (const juce::uint8* d, int offset)
{
    const auto s = getText (d, offset, 6);
    if (s.length() != 6 || ! s.containsOnly ("0123456789"))
        return {};
    ScotDate date { 2000 + s.substring (4, 6).getIntValue(), s.substring (0, 2).getIntValue(), s.substring (2, 4).getIntValue() };
    return date.isValid() ? date : ScotDate {};
}
} // namespace

juce::String ScotDate::toString() const
{
    return isValid() ? juce::String::formatted ("%02d/%02d/%04d", month, day, year) : juce::String();
}

ScotDate ScotDate::parse (const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens (text.trim(), "/-.", "");
    if (parts.size() != 3)
        return {};
    for (auto& p : parts)
        if (p.isEmpty() || ! p.containsOnly ("0123456789"))
            return {};

    ScotDate d;
    if (parts[0].length() == 4)       // 2026-12-21
        d = { parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue() };
    else                              // 12/21/2026 or 12/21/26
        d = { parts[2].getIntValue(), parts[0].getIntValue(), parts[1].getIntValue() };
    if (d.year < 100)
        d.year += 2000;
    return d.isValid() ? d : ScotDate {};
}

ScotDate ScotDate::today()
{
    const auto now = juce::Time::getCurrentTime();
    return { now.getYear(), now.getMonth() + 1, now.getDayOfMonth() };
}

juce::MemoryBlock makeScotChunk (const ScotInfo& info, double lengthSeconds, juce::Time now)
{
    juce::MemoryBlock block (scotTemplate, scotSize);
    auto* d = static_cast<juce::uint8*> (block.getData());

    putText (d, offTitle, ScotInfo::maxTitle, info.title.substring (0, ScotInfo::maxTitle));
    putText (d, offCart, 4, {});
    putText (d, offArtist, ScotInfo::maxArtist, info.artist.substring (0, ScotInfo::maxArtist));

    // Length: "mm:ss" text, then seconds + hundredths, and the end-of-message point in tenths.
    const auto hundredths = (juce::int64) std::floor (juce::jmax (0.0, lengthSeconds) * 100.0);
    const auto seconds = (int) juce::jmin<juce::int64> (65535, hundredths / 100);
    const auto minutes = juce::jmin (99, seconds / 60);
    putText (d, offAsclen, 5, juce::String::formatted ("%02d:%02d", minutes, seconds % 60));
    putShort (d, offStartSec, 0);
    putShort (d, offStartHun, 0);
    putShort (d, offEndSec, seconds);
    putShort (d, offEndHun, (int) (hundredths % 100));
    const auto tenths = (juce::uint32) juce::jmin<juce::int64> (0x7fffffff, hundredths / 10);
    for (int i = 0; i < 4; ++i)
        d[offEomStart + i] = (juce::uint8) ((tenths >> (8 * i)) & 0xff);

    // Dates it may play. With no end date, Audition writes 12/31/45.
    const auto start = info.start.isValid() ? info.start : ScotDate { now.getYear(), now.getMonth() + 1, now.getDayOfMonth() };
    putDate (d, offStartDate, start.month, start.day, start.year);
    if (info.end.isValid())
        putDate (d, offKillDate, info.end.month, info.end.day, info.end.year);
    else
        putDate (d, offKillDate, 12, 31, 2045);

    // When it was made: hour (with the 0x80 "set" flag) and date.
    d[offRecHour] = (juce::uint8) (0x80 | now.getHours());
    putDate (d, offRecDate, now.getMonth() + 1, now.getDayOfMonth(), now.getYear());
    return block;
}

std::optional<ScotInfo> parseScotChunk (const void* data, size_t size)
{
    if (size < (size_t) scotSize)
        return std::nullopt;
    const auto* d = static_cast<const juce::uint8*> (data);
    ScotInfo info;
    info.title = getText (d, offTitle, ScotInfo::maxTitle);
    info.artist = getText (d, offArtist, ScotInfo::maxArtist);
    info.start = getDate (d, offStartDate);
    info.end = getDate (d, offKillDate);
    if (info.end.year == 2045 && info.end.month == 12 && info.end.day == 31)
        info.end = {};   // "no end date"
    return info;
}

std::optional<ScotInfo> readScotInfo (const juce::File& file)
{
    juce::FileInputStream in (file);
    if (! in.openedOk() || in.readInt() != (int) juce::ByteOrder::littleEndianInt ("RIFF"))
        return std::nullopt;
    in.readInt();
    if (in.readInt() != (int) juce::ByteOrder::littleEndianInt ("WAVE"))
        return std::nullopt;

    while (! in.isExhausted())
    {
        const auto id = in.readInt();
        const auto size = (juce::uint32) in.readInt();
        const auto next = in.getPosition() + size + (size & 1);
        if (id == (int) juce::ByteOrder::littleEndianInt ("scot"))
        {
            juce::MemoryBlock body;
            if (size > 4096 || in.readIntoMemoryBlock (body, (juce::ssize_t) size) != (size_t) size)
                return std::nullopt;
            return parseScotChunk (body.getData(), body.getSize());
        }
        if (id == (int) juce::ByteOrder::littleEndianInt ("data") || ! in.setPosition (next))
            break;   // Audition puts scot before the audio
    }
    return std::nullopt;
}

juce::String writeWoAutomationWav (const AudioData& audio, const ScotInfo& info, const juce::File& target,
                                   std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    if (audio.numChannels != 2)
        return "WO Automation files are stereo";

    const auto temp = target.getSiblingFile ("~" + target.getFileNameWithoutExtension() + ".pointwave-saving.wav");
    temp.deleteFile();

    const auto rate = (juce::uint32) std::llround (audio.sampleRate);
    const auto frames = (juce::uint64) audio.numSamples;
    const auto dataBytes = frames * 4;
    if (dataBytes > 0xffffffffull - 512)
        return "This is too long for a WAV file";

    const auto scot = makeScotChunk (info, audio.getLengthSeconds(), juce::Time::getCurrentTime());
    juce::String error;
    {
        juce::FileOutputStream out (temp);
        if (! out.openedOk())
            return "Couldn't write to " + target.getParentDirectory().getFullPathName();

        // RIFF header, fmt (18 bytes, as Audition writes it), scot, data.
        const auto riffSize = (juce::uint32) (4 + (8 + 18) + (8 + scot.getSize()) + (8 + dataBytes));
        bool ok = out.write ("RIFF", 4) && out.writeInt ((int) riffSize) && out.write ("WAVE", 4)
               && out.write ("fmt ", 4) && out.writeInt (18) && out.writeShort (1) && out.writeShort (2)
               && out.writeInt ((int) rate) && out.writeInt ((int) (rate * 4)) && out.writeShort (4) && out.writeShort (16)
               && out.writeShort (0)
               && out.write ("scot", 4) && out.writeInt ((int) scot.getSize()) && out.write (scot.getData(), scot.getSize())
               && out.write ("data", 4) && out.writeInt ((int) dataBytes);

        // 16-bit samples with TPDF dither (+-1 LSB).
        constexpr int chunk = 1 << 15;
        juce::HeapBlock<juce::int16> pcm ((size_t) chunk * 2);
        juce::Random random (0x5c07);
        const auto* left = audio.buffer.getReadPointer (0);
        const auto* right = audio.buffer.getReadPointer (1);
        for (juce::int64 pos = 0; ok && pos < audio.numSamples; pos += chunk)
        {
            if (shouldCancel())
            {
                error = "Cancelled";
                break;
            }
            const auto n = (int) juce::jmin<juce::int64> (chunk, audio.numSamples - pos);
            for (int i = 0; i < n; ++i)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float s = (ch == 0 ? left : right)[pos + i] * 32767.0f + (random.nextFloat() - random.nextFloat());
                    pcm[2 * i + ch] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32768, 32767, (int) std::lround (s)));
                }
            ok = out.write (pcm.getData(), (size_t) n * 4);
            progress.store (0.5f + 0.5f * (float) (pos + n) / (float) juce::jmax<juce::int64> (1, audio.numSamples));
        }

        if (ok)
        {
            out.flush();
            ok = out.getStatus().wasOk();
        }
        if (! ok && error.isEmpty())
            error = "Writing failed (is the disk full?)";
    } // the file closes here

    if (error.isNotEmpty())
    {
        temp.deleteFile();
        return error;
    }

    if (! temp.replaceFileIn (target))
    {
        temp.deleteFile();
        return "Couldn't replace " + target.getFileName() + " (is it open in another program?)";
    }
    return {};
}
} // namespace pointwave
