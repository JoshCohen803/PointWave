// Decoding through Windows Media Foundation. Windows only: keep platform code here.
#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
 #include <mferror.h>
 #include <propvarutil.h>
 #include <wrl/client.h>
 #pragma comment (lib, "mf.lib")
 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
 #pragma comment (lib, "ole32.lib")
 #pragma comment (lib, "propsys.lib")
#endif

#include "platform/WindowsDecoder.h"

namespace pointwave::platform
{
#if defined (_WIN32)
using Microsoft::WRL::ComPtr;

namespace
{
struct MfSession
{
    bool comOk = false, mfOk = false;
    MfSession()
    {
        comOk = SUCCEEDED (CoInitializeEx (nullptr, COINIT_MULTITHREADED));
        mfOk = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE));
    }
    ~MfSession()
    {
        if (mfOk) MFShutdown();
        if (comOk) CoUninitialize();
    }
};
} // namespace

LoadResult decodeWithWindows (const juce::File& file, std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    LoadResult result;
    MfSession session;
    if (! session.mfOk)
    {
        result.error = "Windows Media Foundation isn't available";
        return result;
    }

    ComPtr<IMFSourceReader> reader;
    if (FAILED (MFCreateSourceReaderFromURL (file.getFullPathName().toWideCharPointer(), nullptr, &reader)))
    {
        result.error = "Windows can't read this file either";
        return result;
    }

    const auto stream = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    reader->SetStreamSelection (stream, TRUE);

    // Ask for 32-bit float PCM, then see what we got.
    ComPtr<IMFMediaType> want;
    MFCreateMediaType (&want);
    want->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    want->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);
    if (FAILED (reader->SetCurrentMediaType (stream, nullptr, want.Get())))
    {
        result.error = "Windows has no decoder for this file's audio";
        return result;
    }

    ComPtr<IMFMediaType> got;
    if (FAILED (reader->GetCurrentMediaType (stream, &got)))
    {
        result.error = "Windows couldn't decode this file";
        return result;
    }
    UINT32 channels = 0, rate = 0, bits = 0;
    got->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &channels);
    got->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
    got->GetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
    if (channels == 0 || rate == 0 || bits != 32)
    {
        result.error = "Windows decoded this file in a form PointWave can't use";
        return result;
    }

    // The length, to size the buffer (it can be a little off for compressed files).
    juce::int64 expected = 0;
    {
        PROPVARIANT var;
        PropVariantInit (&var);
        if (SUCCEEDED (reader->GetPresentationAttribute ((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &var)))
        {
            ULONGLONG duration = 0;
            if (SUCCEEDED (PropVariantToUInt64 (var, &duration)))
                expected = (juce::int64) ((double) duration * 1.0e-7 * rate);
            PropVariantClear (&var);
        }
    }

    auto data = std::make_shared<AudioData>();
    data->sampleRate = rate;
    data->numChannels = (int) channels;
    juce::int64 capacity = juce::jmax<juce::int64> (rate, expected + rate);
    try
    {
        if (capacity > std::numeric_limits<int>::max())
        {
            result.error = "The file is too long to open";
            return result;
        }
        data->buffer.setSize ((int) channels, (int) capacity);
    }
    catch (const std::bad_alloc&)
    {
        result.error = "Not enough memory to open this file";
        return result;
    }

    juce::int64 written = 0;
    for (;;)
    {
        if (shouldCancel())
            return {};

        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED (reader->ReadSample (stream, 0, nullptr, &flags, nullptr, &sample)))
        {
            result.error = "Windows stopped decoding part way through the file";
            return result;
        }
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
            break;
        if (sample == nullptr)
            continue;

        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED (sample->ConvertToContiguousBuffer (&buffer)))
            continue;
        BYTE* raw = nullptr;
        DWORD bytes = 0;
        if (FAILED (buffer->Lock (&raw, nullptr, &bytes)))
            continue;

        const auto frames = (juce::int64) (bytes / (sizeof (float) * channels));
        if (written + frames > capacity)
        {
            capacity = juce::jmax (written + frames, capacity + capacity / 4);
            try
            {
                if (capacity > std::numeric_limits<int>::max())
                    throw std::bad_alloc();
                data->buffer.setSize ((int) channels, (int) capacity, true, false, true);
            }
            catch (const std::bad_alloc&)
            {
                buffer->Unlock();
                result.error = "Not enough memory to open this file";
                return result;
            }
        }

        const auto* in = reinterpret_cast<const float*> (raw);
        for (UINT32 ch = 0; ch < channels; ++ch)
        {
            auto* dst = data->buffer.getWritePointer ((int) ch, (int) written);
            for (juce::int64 i = 0; i < frames; ++i)
                dst[i] = in[i * channels + ch];
        }
        buffer->Unlock();
        written += frames;
        if (expected > 0)
            progress.store ((float) juce::jmin (1.0, (double) written / (double) expected));
    }

    if (written <= 0)
    {
        result.error = "The file contains no audio";
        return result;
    }
    data->buffer.setSize ((int) channels, (int) written, true, false, true);
    data->numSamples = written;
    data->buildPeaks();

    const auto ext = file.getFileExtension().substring (1).toUpperCase();
    result.formatName = ext.isNotEmpty() ? ext : juce::String ("Audio");
    result.bitsPerSample = 16;
    result.isCompressed = true;
    result.data = std::move (data);
    return result;
}
#else
LoadResult decodeWithWindows (const juce::File&, std::atomic<float>&, const std::function<bool()>&)
{
    LoadResult r;
    r.error = "No system decoder on this platform";
    return r;
}
#endif
} // namespace pointwave::platform
