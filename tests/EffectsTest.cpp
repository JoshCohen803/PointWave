#include "tests/EffectsTest.h"
#include "effects/Effect.h"
#include "analysis/Loudness.h"
#include "effects/NoiseReduction.h"
#include <iostream>
#include <tuple>

using namespace pointwave;

namespace
{
const Effect& find (const juce::String& id)
{
    for (const auto& e : builtInEffects())
        if (e != nullptr && e->getId() == id)
            return *e;
    throw std::runtime_error ("no effect " + id.toStdString());
}

float peakDb (const juce::AudioBuffer<float>& b, int start = 0, int length = -1)
{
    if (length < 0)
        length = b.getNumSamples() - start;
    float p = 0.0f;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        p = juce::jmax (p, b.getMagnitude (ch, start, length));
    return p > 0.0f ? 20.0f * std::log10 (p) : -200.0f;
}

float rmsDb (const juce::AudioBuffer<float>& b, int start, int length)
{
    const float r = b.getRMSLevel (0, start, length);
    return r > 0.0f ? 20.0f * std::log10 (r) : -200.0f;
}

juce::AudioBuffer<float> programme (double rate, int seconds)
{
    // Noise with a slow level wobble plus occasional loud transients: something like speech/music.
    juce::Random random (42);
    juce::AudioBuffer<float> b (2, (int) rate * seconds);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float env = 0.25f + 0.2f * (float) std::sin (i / rate * 1.3);
        const bool hit = (i % (int) rate) < 200;
        for (int ch = 0; ch < 2; ++ch)
            b.setSample (ch, i, (random.nextFloat() * 2.0f - 1.0f) * env * (hit ? 4.0f : 1.0f));
    }
    return b;
}

int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok)
        ++failures;
}

bool run (const juce::String& id, juce::AudioBuffer<float>& b, double rate, ParamValues v)
{
    const auto& fx = find (id);
    auto values = fx.defaults();
    for (const auto& [k, x] : v)
        values[k] = x;
    juce::String error;
    const bool ok = fx.process (b, rate, values, nullptr, error);
    if (! ok)
        std::cout << "  " << id << " failed: " << error << "\n";
    return ok;
}
} // namespace

int runEffectTests()
{
    const double rate = 48000.0;

    {
        auto b = programme (rate, 10);
        run ("limiter", b, rate, { { "ceiling", -1.0f } });
        const float p = peakDb (b);
        check (p <= -1.0f + 0.001f, "limiter keeps peaks under -1 dBFS (got " + juce::String (p, 3) + ")");
    }

    {
        auto b = programme (rate, 20);
        run ("loudnessNormalize", b, rate, { { "target", -16.0f }, { "ceiling", -1.0f } });
        const auto s = analyseLoudness (b, rate, 0, b.getNumSamples());
        check (std::abs (s.integrated + 16.0f) < 0.5f, "loudness normalize reaches -16 LUFS (got " + formatLufs (s.integrated) + ")");
        check (s.truePeak <= -1.0f + 0.05f, "loudness normalize keeps true peak under -1 dBTP (got " + formatLufs (s.truePeak) + ")");
    }

    {
        auto b = programme (rate, 20);
        run ("loudnessNormalize", b, rate, { { "target", -23.0f }, { "limit", 1.0f } });
        const auto s = analyseLoudness (b, rate, 0, b.getNumSamples());
        check (std::abs (s.integrated + 23.0f) < 0.05f, "loudness normalize without limiting is exact (got " + formatLufs (s.integrated) + ")");
    }

    {
        juce::AudioBuffer<float> b (1, (int) rate * 2);
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
        run ("compressor", b, rate, { { "threshold", -20.0f }, { "ratio", 4.0f }, { "knee", 0.0f } });
        const float p = peakDb (b, (int) rate, (int) rate);
        // -6 dBFS in, 14 dB over a -20 dB threshold at 4:1 -> about -16.5 dBFS out.
        check (std::abs (p + 16.5f) < 1.5f, "compressor 4:1 at -20 dB brings a -6 dBFS tone to about -16.5 (got " + juce::String (p, 2) + ")");
    }

    {
        juce::AudioBuffer<float> b (1, (int) rate * 2);
        juce::Random random (7);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float level = i < (int) rate ? 0.3f : 0.0003f; // loud second, then -70 dB noise
            b.setSample (0, i, (random.nextFloat() * 2.0f - 1.0f) * level);
        }
        run ("noiseGate", b, rate, { { "threshold", -50.0f }, { "range", -80.0f } });
        const float quiet = rmsDb (b, (int) (rate * 1.6), (int) (rate * 0.4));
        const float loud = rmsDb (b, (int) (rate * 0.2), (int) (rate * 0.6));
        check (quiet < -130.0f, "noise gate silences -70 dB noise (got " + juce::String (quiet, 1) + " dB)");
        check (loud > -16.0f, "noise gate leaves loud audio alone (got " + juce::String (loud, 1) + " dB)");
    }

    {
        juce::AudioBuffer<float> b (1, (int) rate);
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 100.0 * i / rate));
        run ("filter", b, rate, { { "type", 0.0f }, { "frequency", 1000.0f }, { "slope", 1.0f } });
        const float p = peakDb (b, (int) (rate * 0.5), (int) (rate * 0.5));
        check (p < -6.0f - 60.0f, "high-pass at 1 kHz (24 dB/oct) removes a 100 Hz tone (got " + juce::String (p, 1) + " dBFS)");
    }

    {
        juce::AudioBuffer<float> b (2, 1000);
        for (int i = 0; i < 1000; ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, (float) i / 1000.0f);
        auto original = b;
        run ("gain", b, rate, { { "gain", -6.0206f } });
        check (std::abs (b.getSample (0, 999) - original.getSample (0, 999) * 0.5f) < 1.0e-5f, "gain -6.02 dB halves the level");
        run ("reverse", b, rate, {});
        check (std::abs (b.getSample (1, 0) - original.getSample (1, 999) * 0.5f) < 1.0e-5f, "reverse");
    }

    for (const auto [jumpDb, strength, allowed] : { std::tuple { 10.0f, 1.0f, 2.0f }, std::tuple { 18.0f, 2.0f, 3.0f } })
    {
        // Even Out Volume on a talk-like recording: 30 s quiet then 30 s loud, phrases of 2 s
        // with 0.5 s pauses that only hold faint room noise.
        juce::Random random (7);
        const float quietLevel = 0.24f * std::pow (10.0f, -jumpDb / 20.0f);
        juce::AudioBuffer<float> b (2, (int) rate * 60);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / rate;
            const bool pause = std::fmod (t, 2.5) >= 2.0;
            const float level = pause ? 0.0005f : (t < 30.0 ? quietLevel : 0.24f);
            const float x = level * (random.nextFloat() * 2.0f - 1.0f) * (pause ? 1.0f : (0.6f + 0.4f * (float) std::sin (t * 9.0)));
            b.setSample (0, i, x);
            b.setSample (1, i, x);
        }
        const auto noiseBefore = rmsDb (b, (int) (rate * 2.1), (int) (rate * 0.3));

        run ("evenOutVolume", b, rate, { { "strength", strength }, { "target", 0.0f } });
        const auto quiet = analyseLoudness (b, rate, (juce::int64) (rate * 5), (juce::int64) (rate * 25));
        const auto loud = analyseLoudness (b, rate, (juce::int64) (rate * 35), (juce::int64) (rate * 55));
        const auto whole = analyseLoudness (b, rate, 0, b.getNumSamples());
        const auto difference = std::abs (loud.integrated - quiet.integrated);
        check (difference < allowed, (strength > 1.5f ? "strong" : "medium") + juce::String (": even out volume brings a ") + juce::String (jumpDb, 0)
                                         + " dB jump to under " + juce::String (allowed, 0) + " LU (got " + juce::String (difference, 1) + " LU)");
        check (std::abs (whole.integrated + 16.0f) < 0.6f, "even out volume ends at -16 LUFS (got " + formatLufs (whole.integrated) + ")");
        check (whole.truePeak <= -1.0f + 0.05f, "even out volume keeps true peak under -1 dBTP (got " + formatLufs (whole.truePeak) + ")");

        // The pauses come up no more than the speech around them.
        const auto speechGain = quiet.integrated - (-16.0f - jumpDb); // rough: the quiet speech started about jumpDb under
        const auto noiseAfter = rmsDb (b, (int) (rate * 2.1), (int) (rate * 0.3));
        check (noiseAfter - noiseBefore <= speechGain + 6.0f, "pauses aren't pushed up more than the speech (noise +"
                                                                  + juce::String (noiseAfter - noiseBefore, 1) + " dB)");
    }

    // Reduce Noise: with no reduction the audio comes back unchanged (the FFT round trip is exact);
    // with Medium, hiss between tone bursts drops a lot and the tone keeps its level.
    {
        const double rate = 44100.0;
        juce::AudioBuffer<float> b (2, (int) (rate * 10));
        juce::Random random (7);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const bool toneOn = (i / (int) rate) % 2 == 0;
            const float tone = toneOn ? 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate) : 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, tone + 0.006f * (random.nextFloat() * 2.0f - 1.0f));
        }

        juce::AudioBuffer<float> same (b);
        juce::String error;
        reduceNoise (same, rate, 0.0f, nullptr, error);
        float worst = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                worst = juce::jmax (worst, std::abs (same.getSample (ch, i) - b.getSample (ch, i)));
        check (worst < 1.0e-4f, "reduce noise with no reduction returns the audio unchanged (worst difference " + juce::String (worst, 6) + ")");

        const auto noiseBefore = rmsDb (b, (int) (rate * 1.3), (int) (rate * 0.4));
        const auto toneBefore = rmsDb (b, (int) (rate * 2.3), (int) (rate * 0.4));
        run ("reduceNoise", b, rate, { { "amount", 1.0f } });
        const auto noiseAfter = rmsDb (b, (int) (rate * 1.3), (int) (rate * 0.4));
        const auto toneAfter = rmsDb (b, (int) (rate * 2.3), (int) (rate * 0.4));
        check (noiseBefore - noiseAfter > 9.0f, "reduce noise (medium) lowers hiss in the gaps by over 9 dB (got " + juce::String (noiseBefore - noiseAfter, 1) + " dB)");
        check (std::abs (toneAfter - toneBefore) < 0.5f, "reduce noise keeps the tone level (changed " + juce::String (toneAfter - toneBefore, 2) + " dB)");
    }

    std::cout << (failures == 0 ? "all effect checks passed\n" : "effect checks FAILED\n");
    return failures;
}
