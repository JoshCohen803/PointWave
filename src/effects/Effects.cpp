#include "effects/Effect.h"
#include "effects/Dynamics.h"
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
            const float ceilingDb = value (v, "ceiling", -1.0f);
            float limitDb = ceilingDb - 0.3f;

            for (int pass = 0; pass < 4; ++pass)
            {
                const auto stats = analyseLoudness (audio, sampleRate, 0, n, stage (0.4f + 0.15f * (float) pass));
                if (cancelled)
                    return false;
                if (stats.truePeak <= ceilingDb)
                    break;

                if (pass > 0)
                    limitDb -= (stats.truePeak - ceilingDb) + 0.1f;

                if (! dynamics::limit (audio, sampleRate, dbToGain (limitDb), 5.0f, 60.0f, nullptr))
                    return false;
            }
        }
        return done (progress);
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
        e.push_back (nullptr);
        e.push_back (std::make_unique<CompressorEffect>());
        e.push_back (std::make_unique<LimiterEffect>());
        e.push_back (std::make_unique<NoiseGateEffect>());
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
