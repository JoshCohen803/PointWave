#include "audio/Render.h"
#include "audio/AudioWriter.h"
#include "edit/EditOps.h"
#include "platform/Mp3Encoder.h"
#include "effects/Effect.h"

namespace pointwave
{
juce::String RenderSettings::describe() const
{
    const auto level = loudness < 0.0f ? ", " + juce::String (loudness, 0) + " LUFS" : juce::String();
    if (format == Format::woAutomation)
        return "WO Automation WAV, 16-bit, 44.1 kHz stereo" + level + (splitAtMarkers ? ", split at markers" : "");
    juce::String s = format == Format::mp3  ? "MP3, " + juce::String (mp3Kbps) + " kbps"
                   : format == Format::flac ? "FLAC, " + juce::String (bitsPerSample) + "-bit"
                   : "WAV, " + (bitsPerSample == 32 ? juce::String ("32-bit float") : juce::String (bitsPerSample) + "-bit");
    s << ", " << (sampleRate > 0.0 ? juce::String (sampleRate / 1000.0, sampleRate == 44100.0 ? 1 : 0) + " kHz"
                                   : juce::String ("source rate"));
    s << level;
    if (splitAtMarkers)
        s << ", split at markers";
    return s;
}

juce::String RenderSettings::toString() const
{
    const char* f = format == Format::mp3 ? "mp3" : format == Format::woAutomation ? "wo" : format == Format::flac ? "flac" : "wav";
    return juce::String (f) + ";" + juce::String (bitsPerSample) + ";" + juce::String (mp3Kbps) + ";" + juce::String (sampleRate, 0) + ";" + juce::String (loudness, 1) + ";" + (splitAtMarkers ? "split" : "whole");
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
        s.loudness = parts.size() >= 5 ? juce::jlimit (-40.0f, 0.0f, parts[4].getFloatValue()) : 0.0f;
        s.splitAtMarkers = parts.size() >= 6 && parts[5] == "split";
    }
    return s;
}

std::shared_ptr<AudioData> renderSnapshot (const MixSnapshot& mix, std::atomic<float>& progress,
                                           const std::function<bool()>& shouldCancel)
{
    RenderProgress steps;
    steps.begin (0.0f, 0.5f);
    auto out = renderSnapshot (mix, steps, shouldCancel);
    progress.store (steps.overall());
    return out;
}

std::shared_ptr<AudioData> renderSnapshot (const MixSnapshot& mix, RenderProgress& progress,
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
        progress.step.store ((float) (pos + n) / (float) juce::jmax<juce::int64> (1, mix.numSamples));
    }
    return out;
}

juce::String renderToFile (const AudioData& audio, const RenderSettings& settings, const juce::File& target,
                           std::atomic<float>& progress, const std::function<bool()>& shouldCancel)
{
    RenderProgress steps;
    const auto error = renderToFile (audio, settings, target, steps, shouldCancel);
    progress.store (steps.overall());
    return error;
}

juce::String renderToFile (const AudioData& audio, const RenderSettings& settings, const juce::File& target,
                           RenderProgress& progress, const std::function<bool()>& shouldCancel)
{
    // This call's share of the whole render: levelling takes part of it, writing the rest.
    const float base = progress.base.load(), span = progress.span.load();
    // Levelling's share of this step (set from timings on a one-hour file, see bench).
    const float levelShare = renderLevelShare (settings);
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

    // Loudness: normalise to the target, with true peaks under -1 dBTP.
    AudioData levelled;
    if (settings.loudness < 0.0f)
    {
        progress.begin (base, span * levelShare);
        levelled.buffer = source->buffer;
        levelled.sampleRate = source->sampleRate;
        levelled.numChannels = source->numChannels;
        levelled.numSamples = source->numSamples;
        for (auto& effect : builtInEffects())
            if (effect != nullptr && effect->getId() == "loudnessNormalize") // nullptr = menu separator
            {
                juce::String error;
                const ParamValues values { { "target", settings.loudness }, { "ceiling", -1.0f }, { "limit", 0.0f } };
                if (! effect->process (levelled.buffer, levelled.sampleRate, values,
                                       [&] (float p) { progress.step.store (p); return ! shouldCancel(); }, error))
                    return error.isNotEmpty() ? "Loudness: " + error : juce::String ("Cancelled");
            }
        source = &levelled;
    }
    if (settings.loudness < 0.0f)
        progress.begin (base + span * levelShare, span * (1.0f - levelShare));
    else
        progress.begin (base, span);

    if (settings.format == RenderSettings::Format::mp3)
        return platform::writeMp3 (*source, target, settings.mp3Kbps, progress.step, shouldCancel);
    if (wo)
        return writeWoAutomationWav (*source, settings.scot, target, progress.step, shouldCancel);

    SaveOptions options;
    options.bitsPerSample = settings.format == RenderSettings::Format::flac ? juce::jmin (24, settings.bitsPerSample)
                                                                           : settings.bitsPerSample;
    options.dither = options.bitsPerSample == 16;
    return saveAudioFile (*source, target, options, progress.step, shouldCancel);
}
} // namespace pointwave

namespace pointwave
{
std::vector<RenderPart> splitRender (const MarkerList& markers, juce::int64 length, const juce::File& target)
{
    std::vector<juce::int64> starts { 0 };
    std::vector<juce::String> names { {} };
    for (const auto& m : markers.items)
    {
        if (m.position <= 0)
        {
            names[0] = m.name; // a marker at the very start names the first part
            continue;
        }
        if (m.position >= length || m.position == starts.back())
            continue;
        starts.push_back (m.position);
        names.push_back (m.name);
    }

    std::vector<RenderPart> parts;
    const auto base = target.getFileNameWithoutExtension();
    for (size_t i = 0; i < starts.size(); ++i)
    {
        RenderPart p;
        p.start = starts[i];
        p.end = i + 1 < starts.size() ? starts[i + 1] : length;
        p.title = base + " " + juce::String ((int) i + 1).paddedLeft ('0', 2) + (names[i].isNotEmpty() ? " - " + names[i] : juce::String());
        p.file = target.getSiblingFile (juce::File::createLegalFileName (p.title) + target.getFileExtension());
        parts.push_back (p);
    }
    return parts;
}
} // namespace pointwave
