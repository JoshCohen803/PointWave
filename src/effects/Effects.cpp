#include "effects/Effect.h"
#include "effects/Dynamics.h"
#include "effects/NoiseReduction.h"
#include "analysis/Loudness.h"
#include <juce_dsp/juce_dsp.h>

namespace pointwave
{
namespace
{
float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }

float value (const ParamValues& v, const juce::String& id, float fallback = 0.0f)
{
    const auto it = v.find (id);
    return it != v.end() ? it->second : fallback;
}

float bufferPeak (const juce::AudioBuffer<float>& audio)
{
    float p = 0.0f;
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        p = juce::jmax (p, audio.getMagnitude (ch, 0, audio.getNumSamples()));
    return p;
}

bool done (const ProgressFn& progress) { return progress == nullptr || progress (1.0f); }

EffectParam param (juce::String id, juce::String name, juce::String unit, float min, float max, float def,
                   float step, bool log = false)
{
    EffectParam p;
    p.id = std::move (id);
    p.name = std::move (name);
    p.unit = std::move (unit);
    p.min = min;
    p.max = max;
    p.defaultValue = def;
    p.step = step;
    p.logarithmic = log;
    return p;
}

EffectParam choice (juce::String id, juce::String name, juce::StringArray choices, int def)
{
    EffectParam p;
    p.id = std::move (id);
    p.name = std::move (name);
    p.choices = std::move (choices);
    p.min = 0.0f;
    p.max = (float) (p.choices.size() - 1);
    p.defaultValue = (float) def;
    p.step = 1.0f;
    return p;
}

// --- Amplitude -----------------------------------------------------------------------

class FadeEffect final : public Effect
{
public:
    explicit FadeEffect (bool in) : fadeIn (in) {}
    juce::String getId() const override   { return fadeIn ? "fadeIn" : "fadeOut"; }
    juce::String getName() const override { return fadeIn ? "Fade In" : "Fade Out"; }

    bool process (juce::AudioBuffer<float>& audio, double, const ParamValues&, const ProgressFn& progress,
                  juce::String&) const override
    {
        const int n = audio.getNumSamples();
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            auto* d = audio.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float t = n > 1 ? (float) i / (float) (n - 1) : 1.0f;
                d[i] *= fadeIn ? t : 1.0f - t; // linear, like ocenaudio's default
            }
        }
        return done (progress);
    }

private:
    bool fadeIn;
};

class GainEffect final : public Effect
{
public:
    juce::String getId() const override   { return "gain"; }
    juce::String getName() const override { return "Gain"; }
    juce::String getDescription() const override { return "Make the audio louder or quieter by a fixed amount."; }
    std::vector<EffectParam> getParams() const override { return { param ("gain", "Gain", "dB", -48.0f, 48.0f, 0.0f, 0.1f) }; }

    bool process (juce::AudioBuffer<float>& audio, double, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        audio.applyGain (dbToGain (value (v, "gain")));
        return done (progress);
    }
};

class NormalizeEffect final : public Effect
{
public:
    juce::String getId() const override   { return "normalize"; }
    juce::String getName() const override { return "Normalize"; }
    juce::String getDescription() const override { return "Raise or lower the audio so its highest peak reaches this level."; }
    std::vector<EffectParam> getParams() const override { return { param ("peak", "Peak level", "dBFS", -60.0f, 0.0f, -1.0f, 0.1f) }; }

    bool process (juce::AudioBuffer<float>& audio, double, const ParamValues& v, const ProgressFn& progress,
                  juce::String& error) const override
    {
        const auto peak = bufferPeak (audio);
        if (peak <= 0.0f)
        {
            error = "There's nothing to normalize: the audio is silent.";
            return false;
        }
        audio.applyGain (dbToGain (value (v, "peak", -1.0f)) / peak);
        return done (progress);
    }
};

class LoudnessNormalizeEffect final : public Effect
{
public:
    juce::String getId() const override   { return "loudnessNormalize"; }
    juce::String getName() const override { return "Loudness Normalize"; }
    juce::String getDescription() const override
    {
        return "Set the integrated loudness (EBU R128 / ITU BS.1770), then keep true peaks under the ceiling with a limiter.";
    }
    std::vector<EffectParam> getParams() const override
    {
        return { param ("target", "Target loudness", "LUFS", -40.0f, -5.0f, -23.0f, 0.1f),
                 param ("ceiling", "True peak ceiling", "dBTP", -9.0f, 0.0f, -1.0f, 0.1f),
                 choice ("limit", "Limit peaks", { "Yes", "No" }, 0) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sampleRate, const ParamValues& v, const ProgressFn& progress,
                  juce::String& error) const override
    {
        const auto n = (juce::int64) audio.getNumSamples();
        bool cancelled = false;
        auto stage = [&] (float progressSoFar)
        {
            return [&, progressSoFar]
            {
                if (progress != nullptr && ! progress (progressSoFar))
                    cancelled = true;
                return cancelled;
            };
        };

        const auto before = analyseLoudness (audio, sampleRate, 0, n, stage (0.0f));
        if (cancelled)
            return false;
        if (before.integrated <= LoudnessMeter::silence + 1.0f)
        {
            error = "The audio is too quiet (or too short) to measure its loudness.";
            return false;
        }

        const float target = value (v, "target", -23.0f);
        audio.applyGain (dbToGain (target - before.integrated));

        if (value (v, "limit") < 0.5f) // "Yes"
        {
            // The limiter works on sample peaks; true peaks between samples can be a little
            // higher, so measure and tighten until the true peak is under the ceiling.
            // Limiting also lowers the loudness a little, so when the peaks are in line but the
            // loudness has dropped, make it up and limit again, until both are right.
            const float ceilingDb = value (v, "ceiling", -1.0f);
            float limitDb = ceilingDb - 0.3f;
            bool justLimited = false;

            for (int pass = 0; pass < 8; ++pass)
            {
                const auto stats = analyseLoudness (audio, sampleRate, 0, n, stage (0.3f + 0.08f * (float) pass));
                if (cancelled)
                    return false;

                const float peakOver = stats.truePeak - ceilingDb;
                const float shortBy = target - stats.integrated;
                if (peakOver <= 0.0f)
                {
                    if (std::abs (shortBy) < 0.2f || pass == 7)
                        break;
                    audio.applyGain (dbToGain (shortBy));
                    justLimited = false;
                    continue;
                }

                if (justLimited)
                    limitDb -= peakOver + 0.1f; // true peaks between samples got through: tighten

                if (! dynamics::limit (audio, sampleRate, dbToGain (limitDb), 5.0f, 60.0f, nullptr))
                    return false;
                justLimited = true;
            }
        }
        return done (progress);
    }
};

// Reduce Noise: removes steady background noise (hiss, hum, air conditioning) without a noise
// sample to pick. See NoiseReduction.h.
class ReduceNoiseEffect final : public Effect
{
public:
    juce::String getId() const override   { return "reduceNoise"; }
    juce::String getName() const override { return "Reduce Noise"; }
    juce::String getDescription() const override
    {
        return "Removes steady background noise such as hiss, hum, air conditioning or room tone. It learns the noise "
               "from the quietest parts by itself. Start with Medium; Strong can make voices sound thin.";
    }

    std::vector<EffectParam> getParams() const override
    {
        return { choice ("amount", "How much", { "Light (6 dB)", "Medium (12 dB)", "Strong (20 dB)" }, 1) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sampleRate, const ParamValues& v, const ProgressFn& progress,
                  juce::String& error) const override
    {
        const float amounts[] = { 6.0f, 12.0f, 20.0f };
        const auto index = juce::jlimit (0, 2, juce::roundToInt (v.count ("amount") != 0 ? v.at ("amount") : 1.0f));
        return reduceNoise (audio, sampleRate, amounts[index], progress, error);
    }
};

// Even Out Volume: a slow, automatic volume rider for talk (interviews, shows, phone-ins).
// Quiet passages come up and loud ones come down toward the file's overall loudness, over
// several seconds, so it doesn't pump like a compressor. Pauses keep the gain of the speech
// around them, so room noise isn't pushed up. Then the whole file is set to a loudness target
// with peaks kept under -1 dBTP.
class EvenOutVolumeEffect final : public Effect
{
public:
    juce::String getId() const override   { return "evenOutVolume"; }
    juce::String getName() const override { return "Even Out Volume"; }
    juce::String getDescription() const override
    {
        return "Brings quiet parts up and loud parts down so the whole recording sits at one steady level, "
               "then sets its loudness for air. Pauses and background noise aren't brought up.";
    }

    static juce::StringArray targetNames()
    {
        return { "-16 LUFS (radio, streaming, podcasts)", "-14 LUFS (louder)", "-23 LUFS (EBU broadcast)",
                 "-24 LUFS (US broadcast, ATSC A/85)", "Keep its overall loudness" };
    }

    std::vector<EffectParam> getParams() const override
    {
        return { choice ("strength", "How much", { "Gentle", "Medium", "Strong" }, 1),
                 choice ("target", "Final loudness", targetNames(), 0) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sampleRate, const ParamValues& v, const ProgressFn& progress,
                  juce::String& error) const override
    {
        const auto n = audio.getNumSamples();
        const int channels = juce::jmin (audio.getNumChannels(), LoudnessMeter::maxChannels);
        const int block = juce::jmax (1, juce::roundToInt (sampleRate * 0.1)); // 100 ms
        const int numBlocks = (n + block - 1) / block;
        if (numBlocks < 30)
        {
            error = "Even Out Volume needs at least a few seconds of audio.";
            return false;
        }

        bool cancelled = false;
        auto report = [&] (float p) { if (progress != nullptr && ! progress (p)) cancelled = true; return ! cancelled; };

        // 1. Loudness every 100 ms (K-weighted, 400 ms window), centred on each block.
        LoudnessMeter meter;
        meter.prepare (sampleRate, channels, false);
        std::vector<float> momentary ((size_t) numBlocks);
        std::vector<const float*> ptrs ((size_t) channels);
        for (int b = 0; b < numBlocks; ++b)
        {
            const int start = b * block, len = juce::jmin (block, n - start);
            for (int ch = 0; ch < channels; ++ch)
                ptrs[(size_t) ch] = audio.getReadPointer (ch, start);
            meter.process (ptrs.data(), channels, len);
            momentary[(size_t) b] = meter.getMomentary();
            if (b % 200 == 0 && ! report (0.25f * (float) b / (float) numBlocks))
                return false;
        }
        std::vector<float> level ((size_t) numBlocks);
        for (int i = 0; i < numBlocks; ++i)
            level[(size_t) i] = momentary[(size_t) juce::jmin (numBlocks - 1, i + 2)]; // the window ends 2 blocks later

        const auto overall = analyseLoudness (audio, sampleRate, 0, n, [&] { return ! report (0.3f); }).integrated;
        if (cancelled)
            return false;
        if (overall <= LoudnessMeter::silence + 1.0f)
        {
            error = "The audio is too quiet to measure.";
            return false;
        }

        // 2. How far each stretch is from the overall level, averaged over a few seconds of speech.
        const int strength = juce::jlimit (0, 2, juce::roundToInt (value (v, "strength", 1.0f)));
        static constexpr int windowBlocks[] = { 60, 30, 16 };     // 6 s, 3 s, 1.6 s
        static constexpr float amount[]     = { 0.7f, 1.0f, 1.0f };
        static constexpr float maxBoost[]   = { 8.0f, 12.0f, 20.0f };
        static constexpr float maxCut[]     = { 8.0f, 12.0f, 20.0f };
        const float pauseBelow = juce::jmax (overall - 20.0f, -70.0f);

        std::vector<double> energy ((size_t) numBlocks + 1, 0.0), count ((size_t) numBlocks + 1, 0.0);
        for (int i = 0; i < numBlocks; ++i)
        {
            const bool speech = level[(size_t) i] >= pauseBelow;
            energy[(size_t) i + 1] = energy[(size_t) i] + (speech ? std::pow (10.0, level[(size_t) i] / 10.0) : 0.0);
            count[(size_t) i + 1] = count[(size_t) i] + (speech ? 1.0 : 0.0);
        }

        std::vector<float> gainDb ((size_t) numBlocks, std::numeric_limits<float>::quiet_NaN());
        const int half = windowBlocks[strength] / 2;
        for (int i = 0; i < numBlocks; ++i)
        {
            if (level[(size_t) i] < pauseBelow)
                continue; // a pause: filled in below
            const int a = juce::jmax (0, i - half), b = juce::jmin (numBlocks, i + half + 1);
            const auto c = count[(size_t) b] - count[(size_t) a];
            if (c <= 0.0)
                continue;
            const auto local = (float) (10.0 * std::log10 ((energy[(size_t) b] - energy[(size_t) a]) / c));
            gainDb[(size_t) i] = juce::jlimit (-maxCut[strength], maxBoost[strength], (overall - local) * amount[strength]);
        }

        // Pauses hold the gain of the speech before them (the start takes the first speech's).
        float last = std::numeric_limits<float>::quiet_NaN();
        for (auto& g : gainDb)
            if (std::isnan (g)) g = last; else last = g;
        float first = 0.0f;
        for (auto g : gainDb)
            if (! std::isnan (g)) { first = g; break; }
        for (auto& g : gainDb)
            if (std::isnan (g)) g = first;

        // Smooth over about a second so the level glides rather than steps.
        std::vector<float> smooth ((size_t) numBlocks);
        {
            constexpr int k = 5;
            for (int i = 0; i < numBlocks; ++i)
            {
                float sum = 0.0f;
                int m = 0;
                for (int j = juce::jmax (0, i - k); j <= juce::jmin (numBlocks - 1, i + k); ++j, ++m)
                    sum += gainDb[(size_t) j];
                smooth[(size_t) i] = sum / (float) m;
            }
        }
        if (! report (0.4f))
            return false;

        // 3. Apply, gliding between block centres.
        std::vector<float> lin ((size_t) numBlocks);
        for (int i = 0; i < numBlocks; ++i)
            lin[(size_t) i] = dbToGain (smooth[(size_t) i]);
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            auto* d = audio.getWritePointer (ch);
            for (int s = 0; s < n; ++s)
            {
                const double pos = (double) s / block - 0.5;
                const int i = juce::jlimit (0, numBlocks - 1, (int) std::floor (pos));
                const int j = juce::jmin (numBlocks - 1, i + 1);
                const auto t = (float) juce::jlimit (0.0, 1.0, pos - i);
                d[s] *= lin[(size_t) i] + (lin[(size_t) j] - lin[(size_t) i]) * t;
            }
        }
        if (! report (0.55f))
            return false;

        // 4. The final loudness, with true peaks under -1 dBTP.
        static constexpr float targets[] = { -16.0f, -14.0f, -23.0f, -24.0f };
        const int targetIndex = juce::jlimit (0, 4, juce::roundToInt (value (v, "target", 0.0f)));
        ParamValues norm { { "target", targetIndex < 4 ? targets[targetIndex] : overall }, { "ceiling", -1.0f }, { "limit", 0.0f } };
        LoudnessNormalizeEffect normalize;
        return normalize.process (audio, sampleRate, norm,
                                  [&] (float p) { return progress == nullptr || progress (0.55f + 0.45f * p); }, error);
    }
};

// --- Dynamics ------------------------------------------------------------------------

class CompressorEffect final : public Effect
{
public:
    juce::String getId() const override   { return "compressor"; }
    juce::String getName() const override { return "Compressor"; }
    juce::String getDescription() const override { return "Reduce the level of loud passages above the threshold."; }
    std::vector<EffectParam> getParams() const override
    {
        return { param ("threshold", "Threshold", "dB", -60.0f, 0.0f, -18.0f, 0.1f),
                 param ("ratio", "Ratio", ":1", 1.0f, 20.0f, 3.0f, 0.1f, true),
                 param ("knee", "Knee", "dB", 0.0f, 12.0f, 6.0f, 0.1f),
                 param ("attack", "Attack", "ms", 0.1f, 200.0f, 10.0f, 0.1f, true),
                 param ("release", "Release", "ms", 10.0f, 2000.0f, 150.0f, 1.0f, true),
                 param ("makeup", "Makeup gain", "dB", 0.0f, 24.0f, 0.0f, 0.1f) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sr, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        return dynamics::compress (audio, sr, value (v, "threshold"), value (v, "ratio", 3.0f), value (v, "knee"),
                                   value (v, "attack", 10.0f), value (v, "release", 150.0f), value (v, "makeup"), progress);
    }
};

class LimiterEffect final : public Effect
{
public:
    juce::String getId() const override   { return "limiter"; }
    juce::String getName() const override { return "Limiter"; }
    juce::String getDescription() const override { return "Stop any sample going above the ceiling (look-ahead brickwall limiter)."; }
    std::vector<EffectParam> getParams() const override
    {
        return { param ("ceiling", "Ceiling", "dBFS", -24.0f, 0.0f, -1.0f, 0.1f),
                 param ("input", "Input gain", "dB", 0.0f, 24.0f, 0.0f, 0.1f),
                 param ("release", "Release", "ms", 1.0f, 1000.0f, 50.0f, 1.0f, true),
                 param ("lookahead", "Look-ahead", "ms", 0.5f, 20.0f, 5.0f, 0.1f) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sr, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        audio.applyGain (dbToGain (value (v, "input")));
        return dynamics::limit (audio, sr, dbToGain (value (v, "ceiling", -1.0f)), value (v, "lookahead", 5.0f),
                                value (v, "release", 50.0f), progress);
    }
};

class NoiseGateEffect final : public Effect
{
public:
    juce::String getId() const override   { return "noiseGate"; }
    juce::String getName() const override { return "Noise Gate"; }
    juce::String getDescription() const override { return "Turn the audio down whenever it falls below the threshold."; }
    std::vector<EffectParam> getParams() const override
    {
        return { param ("threshold", "Threshold", "dB", -90.0f, 0.0f, -50.0f, 0.1f),
                 param ("range", "Reduction", "dB", -90.0f, 0.0f, -80.0f, 0.1f),
                 param ("attack", "Attack", "ms", 0.1f, 50.0f, 1.0f, 0.1f, true),
                 param ("hold", "Hold", "ms", 0.0f, 500.0f, 50.0f, 1.0f),
                 param ("release", "Release", "ms", 5.0f, 2000.0f, 200.0f, 1.0f, true) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sr, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        return dynamics::gate (audio, sr, value (v, "threshold", -50.0f), value (v, "attack", 1.0f), value (v, "hold", 50.0f),
                               value (v, "release", 200.0f), value (v, "range", -80.0f), progress);
    }
};

// --- Filters -------------------------------------------------------------------------

class FilterEffect final : public Effect
{
public:
    juce::String getId() const override   { return "filter"; }
    juce::String getName() const override { return "Filter / EQ"; }
    juce::String getDescription() const override { return "High-pass, low-pass, shelf, bell or notch filter."; }
    std::vector<EffectParam> getParams() const override
    {
        return { choice ("type", "Type", { "High-pass", "Low-pass", "Low shelf", "High shelf", "Bell", "Notch" }, 0),
                 param ("frequency", "Frequency", "Hz", 20.0f, 20000.0f, 100.0f, 1.0f, true),
                 param ("gain", "Gain (shelf, bell)", "dB", -24.0f, 24.0f, 0.0f, 0.1f),
                 param ("q", "Q", "", 0.1f, 10.0f, 0.707f, 0.001f, true),
                 choice ("slope", "Slope (high/low-pass)", { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sr, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        using Coefs = juce::dsp::IIR::Coefficients<float>;
        const int type = juce::roundToInt (value (v, "type"));
        const float freq = juce::jlimit (10.0f, (float) (sr * 0.49), value (v, "frequency", 100.0f));
        const float q = juce::jmax (0.05f, value (v, "q", 0.707f));
        const float gain = dbToGain (value (v, "gain"));
        const int stages = type <= 1 ? (1 << juce::roundToInt (value (v, "slope", 1.0f))) : 1; // 1, 2 or 4 biquads

        Coefs::Ptr coefs;
        switch (type)
        {
            case 0:  coefs = Coefs::makeHighPass (sr, freq, stages == 1 ? q : 0.7071f); break;
            case 1:  coefs = Coefs::makeLowPass (sr, freq, stages == 1 ? q : 0.7071f); break;
            case 2:  coefs = Coefs::makeLowShelf (sr, freq, q, gain); break;
            case 3:  coefs = Coefs::makeHighShelf (sr, freq, q, gain); break;
            case 4:  coefs = Coefs::makePeakFilter (sr, freq, q, gain); break;
            default: coefs = Coefs::makeNotch (sr, freq, q); break;
        }

        const int n = audio.getNumSamples();
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            for (int s = 0; s < stages; ++s)
            {
                juce::dsp::IIR::Filter<float> filter (coefs);
                auto* d = audio.getWritePointer (ch);
                for (int i = 0; i < n; ++i)
                    d[i] = filter.processSample (d[i]);
            }
            if (progress != nullptr && ! progress ((float) (ch + 1) / (float) audio.getNumChannels()))
                return false;
        }
        return true;
    }
};

// --- Time-based ----------------------------------------------------------------------

class ReverbEffect final : public Effect
{
public:
    juce::String getId() const override   { return "reverb"; }
    juce::String getName() const override { return "Reverb"; }
    std::vector<EffectParam> getParams() const override
    {
        return { param ("room", "Room size", "%", 0.0f, 100.0f, 50.0f, 1.0f),
                 param ("damping", "Damping", "%", 0.0f, 100.0f, 50.0f, 1.0f),
                 param ("wet", "Wet", "%", 0.0f, 100.0f, 25.0f, 1.0f),
                 param ("dry", "Dry", "%", 0.0f, 100.0f, 100.0f, 1.0f),
                 param ("width", "Width", "%", 0.0f, 100.0f, 100.0f, 1.0f) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sr, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        juce::Reverb reverb;
        juce::Reverb::Parameters p;
        p.roomSize = value (v, "room", 50.0f) / 100.0f;
        p.damping = value (v, "damping", 50.0f) / 100.0f;
        p.wetLevel = value (v, "wet", 25.0f) / 100.0f;
        p.dryLevel = value (v, "dry", 100.0f) / 100.0f;
        p.width = value (v, "width", 100.0f) / 100.0f;
        reverb.setParameters (p);
        reverb.setSampleRate (sr);

        const int n = audio.getNumSamples();
        constexpr int block = 4096;
        for (int pos = 0; pos < n; pos += block)
        {
            const int len = juce::jmin (block, n - pos);
            if (audio.getNumChannels() >= 2)
                reverb.processStereo (audio.getWritePointer (0, pos), audio.getWritePointer (1, pos), len);
            else
                reverb.processMono (audio.getWritePointer (0, pos), len);

            if (progress != nullptr && (pos / block) % 64 == 0 && ! progress ((float) pos / (float) n))
                return false;
        }
        return done (progress);
    }
};

class EchoEffect final : public Effect
{
public:
    juce::String getId() const override   { return "echo"; }
    juce::String getName() const override { return "Echo"; }
    std::vector<EffectParam> getParams() const override
    {
        return { param ("delay", "Delay", "ms", 1.0f, 2000.0f, 300.0f, 1.0f, true),
                 param ("feedback", "Feedback", "%", 0.0f, 95.0f, 35.0f, 1.0f),
                 param ("mix", "Echo level", "%", 0.0f, 100.0f, 30.0f, 1.0f) };
    }

    bool process (juce::AudioBuffer<float>& audio, double sr, const ParamValues& v, const ProgressFn& progress,
                  juce::String&) const override
    {
        const int delay = juce::jmax (1, (int) std::lround (value (v, "delay", 300.0f) * 0.001 * sr));
        const float feedback = value (v, "feedback", 35.0f) / 100.0f;
        const float mix = value (v, "mix", 30.0f) / 100.0f;
        const int n = audio.getNumSamples();

        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            std::vector<float> line ((size_t) delay, 0.0f);
            auto* d = audio.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                auto& slot = line[(size_t) (i % delay)];
                const float echoed = slot;
                slot = d[i] + echoed * feedback;
                d[i] += echoed * mix;
            }
            if (progress != nullptr && ! progress ((float) (ch + 1) / (float) audio.getNumChannels()))
                return false;
        }
        return true;
    }
};

// --- Simple transforms ---------------------------------------------------------------

class SimpleEffect final : public Effect
{
public:
    using Fn = std::function<void (juce::AudioBuffer<float>&)>;
    SimpleEffect (juce::String i, juce::String nm, Fn f) : id (std::move (i)), name (std::move (nm)), fn (std::move (f)) {}

    juce::String getId() const override   { return id; }
    juce::String getName() const override { return name; }

    bool process (juce::AudioBuffer<float>& audio, double, const ParamValues&, const ProgressFn& progress,
                  juce::String&) const override
    {
        fn (audio);
        return done (progress);
    }

private:
    juce::String id, name;
    Fn fn;
};
} // namespace

const std::vector<std::unique_ptr<Effect>>& builtInEffects()
{
    static const auto effects = []
    {
        std::vector<std::unique_ptr<Effect>> e;
        e.push_back (std::make_unique<FadeEffect> (true));
        e.push_back (std::make_unique<FadeEffect> (false));
        e.push_back (nullptr);
        e.push_back (std::make_unique<GainEffect>());
        e.push_back (std::make_unique<NormalizeEffect>());
        e.push_back (std::make_unique<LoudnessNormalizeEffect>());
        e.push_back (std::make_unique<EvenOutVolumeEffect>());
        e.push_back (nullptr);
        e.push_back (std::make_unique<CompressorEffect>());
        e.push_back (std::make_unique<LimiterEffect>());
        e.push_back (std::make_unique<NoiseGateEffect>());
        e.push_back (std::make_unique<ReduceNoiseEffect>());
        e.push_back (nullptr);
        e.push_back (std::make_unique<FilterEffect>());
        e.push_back (nullptr);
        e.push_back (std::make_unique<ReverbEffect>());
        e.push_back (std::make_unique<EchoEffect>());
        e.push_back (nullptr);
        e.push_back (std::make_unique<SimpleEffect> ("reverse", "Reverse", [] (juce::AudioBuffer<float>& a)
        {
            a.reverse (0, a.getNumSamples());
        }));
        e.push_back (std::make_unique<SimpleEffect> ("invert", "Invert Polarity", [] (juce::AudioBuffer<float>& a)
        {
            a.applyGain (-1.0f);
        }));
        e.push_back (std::make_unique<SimpleEffect> ("removeDc", "Remove DC Offset", [] (juce::AudioBuffer<float>& a)
        {
            for (int ch = 0; ch < a.getNumChannels(); ++ch)
            {
                double sum = 0.0;
                const auto* d = a.getReadPointer (ch);
                for (int i = 0; i < a.getNumSamples(); ++i)
                    sum += d[i];
                const auto mean = (float) (sum / juce::jmax (1, a.getNumSamples()));
                juce::FloatVectorOperations::add (a.getWritePointer (ch), -mean, a.getNumSamples());
            }
        }));
        e.push_back (std::make_unique<SimpleEffect> ("silence", "Silence", [] (juce::AudioBuffer<float>& a)
        {
            a.clear();
        }));
        return e;
    }();
    return effects;
}
} // namespace pointwave
