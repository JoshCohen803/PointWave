#include "audio/Render.h"
#include "audio/AudioWriter.h"
#include "edit/EditOps.h"
#include "platform/Mp3Encoder.h"
#include "audio/Mp3Lame.h"
#include <thread>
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
    // Not owned: the caller keeps `audio` alive for the call.
    const std::shared_ptr<const AudioData> borrowed (std::shared_ptr<const AudioData>(), &audio);
    return renderToFile (RenderSource::fromData (borrowed), settings, target, progress, shouldCancel);
}

namespace
{
// Reads a whole source into one buffer, in parallel slices (mixing a session is the slow part).
std::shared_ptr<AudioData> readAll (const RenderSource& source, RenderProgress& progress, const std::function<bool()>& shouldCancel)
{
    if (source.numSamples > std::numeric_limits<int>::max())
        throw std::bad_alloc();
    auto out = std::make_shared<AudioData>();
    out->sampleRate = source.sampleRate;
    out->numChannels = source.numChannels;
    out->numSamples = source.numSamples;
    out->buffer.setSize (source.numChannels, (int) source.numSamples);

    const int threads = (int) juce::jlimit (1u, 16u, std::thread::hardware_concurrency());
    const auto slice = (source.numSamples + threads - 1) / threads;
    std::atomic<juce::int64> done { 0 };
    std::atomic<bool> cancelled { false };
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t)
        workers.emplace_back ([&, t]
        {
            constexpr int chunk = 1 << 15;
            std::vector<float*> channels ((size_t) source.numChannels);
            const auto end = juce::jmin (source.numSamples, (t + 1) * slice);
            for (auto pos = t * slice; pos < end && ! cancelled; pos += chunk)
            {
                const int n = (int) juce::jmin<juce::int64> (chunk, end - pos);
                for (int ch = 0; ch < source.numChannels; ++ch)
                    channels[(size_t) ch] = out->buffer.getWritePointer (ch, (int) pos);
                source.read (pos, n, channels.data());
                done += n;
            }
        });
    while (done.load() < source.numSamples && ! cancelled)
    {
        if (shouldCancel())
            cancelled = true;
        progress.step.store ((float) done.load() / (float) source.numSamples);
        juce::Thread::sleep (30);
    }
    for (auto& w : workers)
        w.join();
    return cancelled ? nullptr : out;
}
} // namespace

juce::String renderToFile (const RenderSource& input, const RenderSettings& settings, const juce::File& target,
                           RenderProgress& progress, const std::function<bool()>& shouldCancel)
{
    if (! input.isValid())
        return "Nothing to render";

    // This call's share of the whole render, divided between its steps by how long each takes.
    const float base = progress.base.load(), span = progress.span.load();

    double rate = settings.sampleRate > 0.0 ? settings.sampleRate : input.sampleRate;
    if (settings.format == RenderSettings::Format::mp3 && ! platform::mp3SupportsRate (rate))
        rate = 44100.0;
    const bool wo = settings.format == RenderSettings::Format::woAutomation;
    if (wo)
        rate = 44100.0;
    const int channels = wo ? 2 : settings.format == RenderSettings::Format::mp3 ? juce::jmin (2, input.numChannels) : input.numChannels;
    const bool convert = rate != input.sampleRate || channels != input.numChannels;
    const bool level = settings.loudness < 0.0f;

    // Streamed straight into the file when nothing needs all of it at once (the usual case:
    // same rate, level as it is), so even a long mix needs no memory of its own. Otherwise it is
    // read into one buffer, converted, and levelled in place.
    RenderSource source = input;
    std::shared_ptr<AudioData> held;
    if (convert || level || wo)
    {
        const auto readCost = 1.0f, levelCost = level ? renderLevelCost : 0.0f, writeCost = renderWriteCost (settings);
        const auto total = readCost + levelCost + writeCost;
        progress.begin (base, span * readCost / total);
        held = readAll (input, progress, shouldCancel);
        if (held == nullptr)
            return "Cancelled";

        if (convert)
        {
            held->buffer = edit::conform (held->buffer, held->sampleRate, channels, rate);
            held->sampleRate = rate;
            held->numChannels = channels;
            held->numSamples = held->buffer.getNumSamples();
        }

        if (level)
        {
            // Normalise to the target with true peaks under -1 dBTP.
            progress.begin (base + span * readCost / total, span * levelCost / total);
            for (auto& effect : builtInEffects())
                if (effect != nullptr && effect->getId() == "loudnessNormalize") // nullptr = menu separator
                {
                    juce::String error;
                    const ParamValues values { { "target", settings.loudness }, { "ceiling", -1.0f }, { "limit", 0.0f } };
                    if (! effect->process (held->buffer, held->sampleRate, values,
                                           [&] (float p) { progress.step.store (p); return ! shouldCancel(); }, error))
                        return error.isNotEmpty() ? "Loudness: " + error : juce::String ("Cancelled");
                }
        }
        progress.begin (base + span * (readCost + levelCost) / total, span * writeCost / total);
        source = RenderSource::fromData (held);
    }
    else
    {
        progress.begin (base, span);
    }

    if (settings.format == RenderSettings::Format::mp3)
        return encodeMp3 (source, settings.mp3Kbps, target, progress.step, shouldCancel);
    if (wo)
        return writeWoAutomationWav (*held, settings.scot, target, progress.step, shouldCancel);

    SaveOptions options;
    options.bitsPerSample = settings.format == RenderSettings::Format::flac ? juce::jmin (24, settings.bitsPerSample)
                                                                           : settings.bitsPerSample;
    options.dither = options.bitsPerSample == 16;
    return saveAudioFile (source, target, options, progress.step, shouldCancel);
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

juce::File numberedRenderName (const juce::File& target, int n)
{
    if (n <= 0)
        return target;
    auto base = target.getFileNameWithoutExtension();
    // "Report-001" already numbered: count on from the same base, not "Report-001-001".
    if (base.length() > 4 && base[base.length() - 4] == '-' && base.getLastCharacters (3).containsOnly ("0123456789"))
        base = base.dropLastCharacters (4);
    return target.getSiblingFile (base + "-" + juce::String (n).paddedLeft ('0', 3) + target.getFileExtension());
}

juce::File freeRenderName (const juce::File& target, const std::function<bool (const juce::File&)>& taken)
{
    const std::function<bool (const juce::File&)> isTaken = taken ? taken : std::function<bool (const juce::File&)> ([] (const juce::File& f) { return f.exists(); });
    if (! isTaken (target))
        return target;
    // Like Reaper: never overwrite, use the first free -001, -002...
    for (int n = 1; n < 100000; ++n)
        if (const auto f = numberedRenderName (target, n); ! isTaken (f))
            return f;
    return target;
}
} // namespace pointwave
