#include "audio/Mp3Lame.h"
#include <lame.h>
#include <thread>

namespace pointwave
{
namespace
{
constexpr int samplesPerFrame = 1152; // MPEG-1 layer III (32, 44.1 and 48 kHz)
constexpr int preRollFrames = 4, postRollFrames = 6;

struct Piece
{
    juce::int64 keepFirst = 0, keepEnd = 0; // global frame numbers to keep, [first, end); end < 0: to the end
    juce::MemoryBlock mp3;                  // the kept frames
    juce::String error;
};

// Length in bytes of the MPEG audio frame starting at p (0 if it isn't a frame header).
int frameLength (const juce::uint8* p, size_t available)
{
    if (available < 4 || p[0] != 0xff || (p[1] & 0xe0) != 0xe0)
        return 0;
    static constexpr int kbpsTable[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static constexpr int rateTable[4] = { 44100, 48000, 32000, 0 };
    const int version = (p[1] >> 3) & 3, layer = (p[1] >> 1) & 3;
    const int kbps = kbpsTable[p[2] >> 4], rate = rateTable[(p[2] >> 2) & 3], padding = (p[2] >> 1) & 1;
    if (version != 3 || layer != 1 || kbps == 0 || rate == 0) // MPEG-1 layer III only (what we write)
        return 0;
    return 144000 * kbps / rate + padding;
}

void encodePiece (const RenderSource& source, int channels, int kbps, bool reservoir, juce::int64 inputFirstFrame,
                  juce::int64 inputEnd, Piece& piece, std::atomic<juce::int64>& done, std::atomic<bool>& failed,
                  const std::function<bool()>& shouldCancel)
{
    const juce::ScopeGuard noteFailure { [&piece, &failed] { if (piece.error.isNotEmpty()) failed = true; } };
    auto* gf = lame_init();
    if (gf == nullptr)
    {
        piece.error = "Couldn't start the MP3 encoder (out of memory?)";
        return;
    }
    const juce::ScopeGuard closeLame { [gf] { lame_close (gf); } };

    lame_set_num_channels (gf, channels);
    lame_set_in_samplerate (gf, (int) source.sampleRate);
    lame_set_out_samplerate (gf, (int) source.sampleRate);
    lame_set_VBR (gf, vbr_off);
    lame_set_brate (gf, kbps);
    lame_set_mode (gf, channels == 1 ? MONO : JOINT_STEREO);
    lame_set_quality (gf, 3);         // LAME's own default for CBR: good, and fast
    lame_set_bWriteVbrTag (gf, 0);    // plain frames only (no Xing header), so pieces can be joined
    lame_set_disable_reservoir (gf, reservoir ? 0 : 1);
    if (lame_init_params (gf) < 0)
    {
        piece.error = "The MP3 encoder can't write " + juce::String (kbps) + " kbps at " + juce::String (source.sampleRate / 1000.0, 1) + " kHz";
        return;
    }

    constexpr int chunk = samplesPerFrame * 16;
    juce::AudioBuffer<float> in (source.numChannels, chunk);
    std::vector<unsigned char> out ((size_t) (chunk * 5 / 4 + 7200));
    juce::MemoryBlock encoded;

    const auto inputFirst = inputFirstFrame * samplesPerFrame;
    for (juce::int64 pos = inputFirst; pos < inputEnd; pos += chunk)
    {
        if (shouldCancel())
        {
            piece.error = "Cancelled";
            return;
        }
        const int n = (int) juce::jmin<juce::int64> (chunk, inputEnd - pos);
        source.read (pos, n, in.getArrayOfWritePointers());
        const auto bytes = lame_encode_buffer_ieee_float (gf, in.getReadPointer (0), in.getReadPointer (juce::jmin (1, channels - 1)),
                                                          n, out.data(), (int) out.size());
        if (bytes < 0)
        {
            piece.error = "MP3 encoding failed (error " + juce::String (bytes) + ")";
            return;
        }
        encoded.append (out.data(), (size_t) bytes);
        done += n;
    }
    const auto tail = lame_encode_flush (gf, out.data(), (int) out.size());
    if (tail > 0)
        encoded.append (out.data(), (size_t) tail);

    // Keep the frames this piece is responsible for.
    const auto* p = static_cast<const juce::uint8*> (encoded.getData());
    size_t at = 0;
    for (juce::int64 frame = inputFirstFrame; at < encoded.getSize(); ++frame)
    {
        const int len = frameLength (p + at, encoded.getSize() - at);
        if (len <= 0 || at + (size_t) len > encoded.getSize())
            break;
        if (frame >= piece.keepFirst && (piece.keepEnd < 0 || frame < piece.keepEnd))
            piece.mp3.append (p + at, (size_t) len);
        at += (size_t) len;
    }
}
} // namespace

juce::String encodeMp3 (const RenderSource& source, int kbps, const juce::File& target,
                        std::atomic<float>& progress, const std::function<bool()>& shouldCancel, int threads)
{
    if (! source.isValid())
        return "Nothing to encode";
    const auto rate = (int) source.sampleRate;
    if (rate != 32000 && rate != 44100 && rate != 48000)
        return "MP3 needs 32, 44.1 or 48 kHz audio";
    const int channels = juce::jmin (2, source.numChannels);

    // Split into pieces on frame boundaries: one per core, none shorter than mp3MinPieceSeconds.
    const auto totalFrames = (source.numSamples + samplesPerFrame - 1) / samplesPerFrame;
    if (threads <= 0)
        threads = (int) juce::jlimit (1u, 16u, std::thread::hardware_concurrency());
    const auto minPieceFrames = (juce::int64) (mp3MinPieceSeconds * source.sampleRate / samplesPerFrame);
    const int pieces = (int) juce::jlimit<juce::int64> (1, threads, totalFrames / juce::jmax<juce::int64> (1, minPieceFrames));
    const auto framesPerPiece = (totalFrames + pieces - 1) / pieces;

    std::vector<Piece> parts ((size_t) pieces);
    std::atomic<juce::int64> done { 0 };
    std::atomic<bool> failed { false };
    juce::int64 inputTotal = 0;
    std::vector<std::thread> workers;
    for (int k = 0; k < pieces; ++k)
    {
        auto& part = parts[(size_t) k];
        part.keepFirst = k * framesPerPiece;
        part.keepEnd = k == pieces - 1 ? -1 : (k + 1) * framesPerPiece;
        const auto inputFirstFrame = juce::jmax<juce::int64> (0, part.keepFirst - (k == 0 ? 0 : preRollFrames));
        const auto inputEnd = part.keepEnd < 0 ? source.numSamples
                                               : juce::jmin (source.numSamples, (part.keepEnd + postRollFrames) * samplesPerFrame);
        inputTotal += inputEnd - inputFirstFrame * samplesPerFrame;
        workers.emplace_back ([&, k, inputFirstFrame, inputEnd]
        {
            encodePiece (source, channels, kbps, pieces == 1, inputFirstFrame, inputEnd, parts[(size_t) k], done, failed, shouldCancel);
        });
    }

    // Report progress while they work.
    for (;;)
    {
        progress.store ((float) juce::jmin (0.99, (double) done.load() / (double) juce::jmax<juce::int64> (1, inputTotal)));
        if (done.load() >= inputTotal)
            break;
        if (failed.load())
            break;
        juce::Thread::sleep (50);
    }
    for (auto& w : workers)
        w.join();

    for (const auto& part : parts)
        if (part.error.isNotEmpty())
            return part.error;

    auto temp = target.getSiblingFile ("~" + target.getFileNameWithoutExtension() + ".pointwave-saving.mp3");
    temp.deleteFile();
    {
        juce::FileOutputStream out (temp);
        if (! out.openedOk())
            return "Couldn't write to " + target.getParentDirectory().getFullPathName();
        for (const auto& part : parts)
            if (! out.write (part.mp3.getData(), part.mp3.getSize()))
                break;
        out.flush();
        if (out.getStatus().failed())
        {
            temp.deleteFile();
            return "Writing failed (is the disk full?)";
        }
    }
    if (! temp.replaceFileIn (target))
    {
        temp.deleteFile();
        return "Couldn't replace " + target.getFileName() + " (is it open in another program?)";
    }
    progress.store (1.0f);
    return {};
}
} // namespace pointwave
