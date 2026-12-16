// MP3 encoding through Windows Media Foundation. Windows only: keep platform code here.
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
 #include <wrl/client.h>
 #pragma comment (lib, "mf.lib")
 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
 #pragma comment (lib, "ole32.lib")
#endif

#include "platform/Mp3Encoder.h"

namespace pointwave::platform
{
#if defined (_WIN32)
using Microsoft::WRL::ComPtr;

namespace
{
juce::String hresultText (const char* what, HRESULT hr)
{
    return juce::String (what) + " (error 0x" + juce::String::toHexString ((juce::int64) (juce::uint32) hr) + ")";
}

// Finds the encoder's output type for this rate, channel count and bitrate (nearest bitrate
// if the exact one isn't offered).
ComPtr<IMFMediaType> findMp3Type (UINT32 rate, UINT32 channels, UINT32 kbps)
{
    ComPtr<IMFCollection> types;
    if (FAILED (MFTranscodeGetAudioOutputAvailableTypes (MFAudioFormat_MP3, MFT_ENUM_FLAG_ALL, nullptr, &types)))
        return nullptr;

    DWORD count = 0;
    types->GetElementCount (&count);
    ComPtr<IMFMediaType> best;
    UINT32 bestDiff = 0xffffffff;

    for (DWORD i = 0; i < count; ++i)
    {
        ComPtr<IUnknown> unknown;
        ComPtr<IMFMediaType> type;
        if (FAILED (types->GetElement (i, &unknown)) || FAILED (unknown.As (&type)))
            continue;

        UINT32 r = 0, c = 0, bytesPerSec = 0;
        type->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &r);
        type->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &c);
        type->GetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, &bytesPerSec);
        if (r != rate || c != channels)
            continue;

        const UINT32 k = bytesPerSec * 8 / 1000;
        const UINT32 diff = k > kbps ? k - kbps : kbps - k;
        if (diff < bestDiff)
        {
            bestDiff = diff;
            best = type;
        }
    }
    return best;
}

struct ComAndMf
{
    bool comOk = false, mfOk = false;
    ComAndMf()
    {
        const auto hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        comOk = SUCCEEDED (hr);
        mfOk = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE));
    }
    ~ComAndMf()
    {
        if (mfOk) MFShutdown();
        if (comOk) CoUninitialize();
    }
};
} // namespace

juce::String writeMp3 (const AudioData& data, const juce::File& target, int kbps,
                       std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    if (! mp3SupportsRate (data.sampleRate))
        return "MP3 needs 32, 44.1 or 48 kHz audio";

    const UINT32 channels = data.numChannels >= 2 ? 2 : 1;
    const UINT32 rate = (UINT32) data.sampleRate;

    ComAndMf session;
    if (! session.mfOk)
        return "Windows Media Foundation isn't available on this PC (needed for MP3)";

    auto outType = findMp3Type (rate, channels, (UINT32) kbps);
    if (outType == nullptr)
        return "This PC's MP3 encoder can't write " + juce::String (data.sampleRate / 1000.0, 1) + " kHz "
               + (channels == 2 ? "stereo" : "mono");

    auto temp = target.getSiblingFile ("~" + target.getFileNameWithoutExtension() + ".pointwave-saving.mp3");
    temp.deleteFile();

    juce::String error;
    {
        ComPtr<IMFSinkWriter> writer;
        DWORD stream = 0;
        HRESULT hr = MFCreateSinkWriterFromURL (temp.getFullPathName().toWideCharPointer(), nullptr, nullptr, &writer);
        if (FAILED (hr))
            return hresultText ("Couldn't create the MP3 file", hr);

        if (FAILED (hr = writer->AddStream (outType.Get(), &stream)))
            return hresultText ("The MP3 encoder refused the format", hr);

        ComPtr<IMFMediaType> inType;
        MFCreateMediaType (&inType);
        inType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        inType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
        inType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        inType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        inType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, channels);
        inType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, channels * 2);
        inType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * channels * 2);
        inType->SetUINT32 (MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        if (FAILED (hr = writer->SetInputMediaType (stream, inType.Get(), nullptr)))
            return hresultText ("The MP3 encoder refused the audio", hr);

        if (FAILED (hr = writer->BeginWriting()))
            return hresultText ("Couldn't start the MP3 encoder", hr);

        constexpr int chunk = 8192;
        juce::Random random (0x5eed);
        const float* src[2] = { data.buffer.getReadPointer (0), data.buffer.getReadPointer ((int) channels - 1) };

        for (juce::int64 pos = 0; pos < data.numSamples && error.isEmpty(); pos += chunk)
        {
            if (shouldCancel())
            {
                error = "Cancelled";
                break;
            }

            const int n = (int) juce::jmin<juce::int64> (chunk, data.numSamples - pos);
            const DWORD bytes = (DWORD) n * channels * 2;

            ComPtr<IMFMediaBuffer> buffer;
            if (FAILED (MFCreateMemoryBuffer (bytes, &buffer)))
            {
                error = "Out of memory while encoding MP3";
                break;
            }

            BYTE* raw = nullptr;
            buffer->Lock (&raw, nullptr, nullptr);
            auto* out = reinterpret_cast<int16_t*> (raw);
            for (int i = 0; i < n; ++i)
                for (UINT32 ch = 0; ch < channels; ++ch)
                {
                    // 16-bit with TPDF dither (the encoder takes 16-bit PCM).
                    const float v = src[ch][pos + i] * 32767.0f + (random.nextFloat() - random.nextFloat());
                    *out++ = (int16_t) juce::jlimit (-32768, 32767, juce::roundToInt (v));
                }
            buffer->Unlock();
            buffer->SetCurrentLength (bytes);

            ComPtr<IMFSample> sample;
            MFCreateSample (&sample);
            sample->AddBuffer (buffer.Get());
            sample->SetSampleTime ((LONGLONG) ((double) pos * 1.0e7 / data.sampleRate));
            sample->SetSampleDuration ((LONGLONG) ((double) n * 1.0e7 / data.sampleRate));

            if (FAILED (hr = writer->WriteSample (stream, sample.Get())))
                error = hresultText ("MP3 encoding failed", hr);

            progress.store ((float) (pos + n) / (float) juce::jmax<juce::int64> (1, data.numSamples));
        }

        if (error.isEmpty() && FAILED (hr = writer->Finalize()))
            error = hresultText ("Couldn't finish the MP3 file (is the disk full?)", hr);
    } // the writer closes the file here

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
#else
juce::String writeMp3 (const AudioData&, const juce::File&, int, std::atomic<float>&, const std::function<bool()>&)
{
    return "MP3 export isn't available on this platform yet";
}
#endif
} // namespace pointwave::platform
