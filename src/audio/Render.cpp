#include "audio/Render.h"
#include "audio/AudioWriter.h"
#include "edit/EditOps.h"
#include "platform/Mp3Encoder.h"

namespace pointwave
{
juce::String RenderSettings::describe() const
{
    if (format == Format::woAutomation)
        return "WO Automation WAV, 16-bit, 44.1 kHz stereo";
    juce::String s = format == Format::mp3  ? "MP3, " + juce::String (mp3Kbps) + " kbps"
                   : format == Format::flac ? "FLAC, " + juce::String (bitsPerSample) + "-bit"
                   : "WAV, " + (bitsPerSample == 32 ? juce::String ("32-bit float") : juce::String (bitsPerSample) + "-bit");
    s << ", " << (sampleRate > 0.0 ? juce::String (sampleRate / 1000.0, sampleRate == 44100.0 ? 1 : 0) + " kHz"
                                   : juce::String ("source rate"));
    return s;
}

juce::String RenderSettings::toString() const
{
    const char* f = format == Format::mp3 ? "mp3" : format == Format::woAutomation ? "wo" : format == Format::flac ? "flac" : "wav";
    return juce::String (f) + ";" + juce::String (bitsPerSample) + ";" + juce::String (mp3Kbps) + ";" + juce::String (sampleRate, 0);
}

RenderSettings RenderSettings::fromString (const juce::String& text)
{
    RenderSettings s;
    const auto parts = juce::StringArray::fromTokens (text, ";", "");
    if (parts.size() >= 4)
    {
        s.format = parts[0] == "mp3" ? Format::mp3 : parts[0] == "wo" ? Format::woAutomation : parts[0] == "flac" ? Format::flac : Format::wav;
        s.bitsPerSample = juce::jlimit (16, 32, parts[1].getIntValue());
        s.mp3Kbps = juce::jlimit (64, 320, parts[2].getIntValue());
        s.sampleRate = juce::jmax (0.0, parts[3].getDoubleValue());
    }
    return s;
}

std::shared_ptr<AudioData> renderSnapshot (const MixSnapshot& mix, std::atomic<float>& progress,
                                           const std::function<bool()>& shouldCancel)
{
    auto out = std::make_shared<AudioData>();
    out->sampleRate = mix.sampleRate;
    out->numChannels = 2;
    out->numSamples = mix.numSamples;
    out->buffer.setSize (2, (int) juce::jmax<juce::int64> (1, mix.numSamples));
    out->buffer.clear();

    constexpr int chunk = 1 << 15;
    for (juce::int64 pos = 0; pos < mix.numSamples; pos += chunk)
    {
        if (shouldCancel())
            return nullptr;
        const int n = (int) juce::jmin<juce::int64> (chunk, mix.numSamples - pos);
        renderMix (mix, (double) pos, 1.0, out->buffer.getWritePointer (0, (int) pos), out->buffer.getWritePointer (1, (int) pos), n);
        progress.store (0.5f * (float) (pos + n) / (float) juce::jmax<juce::int64> (1, mix.numSamples));
    }
    return out;
}

juce::String renderToFile (const AudioData& audio, const RenderSettings& settings, const juce::File& target,
                           std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    double rate = settings.sampleRate > 0.0 ? settings.sampleRate : audio.sampleRate;
    if (settings.format == RenderSettings::Format::mp3 && ! platform::mp3SupportsRate (rate))
        rate = 44100.0;
    const bool wo = settings.format == RenderSettings::Format::woAutomation;
    if (wo)
        rate = 44100.0;

    // Convert the rate if needed (MP3 also takes at most two channels).
    const AudioData* source = &audio;
    AudioData converted;
    const int channels = wo ? 2 : settings.format == RenderSettings::Format::mp3 ? juce::jmin (2, audio.numChannels) : audio.numChannels;
    if (rate != audio.sampleRate || channels != audio.numChannels)
    {
        converted.buffer = edit::conform (audio.buffer, audio.sampleRate, channels, rate);
        converted.sampleRate = rate;
        converted.numChannels = channels;
        converted.numSamples = converted.buffer.getNumSamples();
        source = &converted;
    }

    if (settings.format == RenderSettings::Format::mp3)
        return platform::writeMp3 (*source, target, settings.mp3Kbps, progress, shouldCancel);
    if (wo)
        return writeWoAutomationWav (*source, settings.scot, target, progress, shouldCancel);

    SaveOptions options;
    options.bitsPerSample = settings.format == RenderSettings::Format::flac ? juce::jmin (24, settings.bitsPerSample)
                                                                           : settings.bitsPerSample;
    options.dither = options.bitsPerSample == 16;
    return saveAudioFile (*source, target, options, progress, shouldCancel);
}
} // namespace pointwave
