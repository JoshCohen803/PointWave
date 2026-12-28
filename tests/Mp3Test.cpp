// Checks on the parallel MP3 encoder (LAME): pieces encoded on several cores must join without a
// seam, have the same length as a one-piece encode, and sound as good.
#include "audio/Mp3Lame.h"
#include <iostream>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok)
        ++failures;
}

// A test programme: a slow sweep on the left, bursts of shaped noise (like speech) on the right,
// and a short silence, so joins land on all kinds of material.
std::shared_ptr<pointwave::AudioData> programme (double rate, double seconds)
{
    auto d = std::make_shared<pointwave::AudioData>();
    d->sampleRate = rate;
    d->numChannels = 2;
    d->numSamples = (juce::int64) (rate * seconds);
    d->buffer.setSize (2, (int) d->numSamples);
    juce::Random random (42);
    double phase = 0.0;
    float lowpass = 0.0f;
    for (int i = 0; i < (int) d->numSamples; ++i)
    {
        const double t = i / rate;
        const double freq = 100.0 * std::pow (60.0, std::fmod (t, 40.0) / 40.0); // 100 Hz to 6 kHz every 40 s
        phase += juce::MathConstants<double>::twoPi * freq / rate;
        const bool silent = t > 95.0 && t < 96.5;
        d->buffer.setSample (0, i, silent ? 0.0f : 0.4f * (float) std::sin (phase));
        lowpass += 0.2f * ((random.nextFloat() * 2.0f - 1.0f) - lowpass);
        const float envelope = (float) (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 3.0 * t));
        d->buffer.setSample (1, i, silent ? 0.0f : 0.6f * lowpass * envelope);
    }
    return d;
}

std::unique_ptr<juce::AudioBuffer<float>> decode (const juce::File& f)
{
    juce::MP3AudioFormat mp3;
    std::unique_ptr<juce::AudioFormatReader> reader (mp3.createReaderFor (new juce::FileInputStream (f), true));
    if (reader == nullptr)
        return nullptr;
    auto b = std::make_unique<juce::AudioBuffer<float>> ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (b.get(), 0, (int) reader->lengthInSamples, 0, true, true);
    return b;
}

// The decoder's delay (encoder + decoder), found by matching the decode against the original.
int findDelay (const juce::AudioBuffer<float>& decoded, const pointwave::AudioData& original)
{
    int best = 0;
    double bestError = 1.0e30;
    const int from = 44100 * 10, len = 44100;
    for (int d = 0; d < 3000; ++d)
    {
        double e = 0.0;
        for (int i = 0; i < len; i += 3)
        {
            const float diff = decoded.getSample (0, from + i + d) - original.buffer.getSample (0, from + i);
            e += diff * diff;
        }
        if (e < bestError)
        {
            bestError = e;
            best = d;
        }
    }
    return best;
}

// RMS error against the original in windows of `window` samples (both channels).
std::vector<double> windowErrors (const juce::AudioBuffer<float>& decoded, int delay, const pointwave::AudioData& original, int window)
{
    std::vector<double> errors;
    const auto n = (int) juce::jmin<juce::int64> (original.numSamples, decoded.getNumSamples() - delay);
    for (int start = 0; start + window <= n; start += window)
    {
        double e = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = start; i < start + window; ++i)
            {
                const float diff = decoded.getSample (ch, i + delay) - original.buffer.getSample (ch, i);
                e += diff * diff;
            }
        errors.push_back (std::sqrt (e / (2.0 * window)));
    }
    return errors;
}

double snrDb (const juce::AudioBuffer<float>& decoded, int delay, const pointwave::AudioData& original)
{
    double signal = 0.0, noise = 0.0;
    const auto n = (int) juce::jmin<juce::int64> (original.numSamples, decoded.getNumSamples() - delay);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < n; ++i)
        {
            const float s = original.buffer.getSample (ch, i), diff = decoded.getSample (ch, i + delay) - s;
            signal += s * s;
            noise += diff * diff;
        }
    return 10.0 * std::log10 (signal / juce::jmax (1.0e-20, noise));
}
} // namespace

int runMp3Tests()
{
    const double rate = 44100.0, seconds = 200.0;
    const auto original = programme (rate, seconds);
    const auto source = pointwave::RenderSource::fromData (original);
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const auto onePiece = temp.getChildFile ("pw-mp3-one.mp3"), pieces = temp.getChildFile ("pw-mp3-pieces.mp3");
    std::atomic<float> progress { 0.0f };
    const auto never = [] { return false; };

    auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto e1 = pointwave::encodeMp3 (source, 192, onePiece, progress, never, 1);
    auto t1 = juce::Time::getMillisecondCounterHiRes();
    const auto e2 = pointwave::encodeMp3 (source, 192, pieces, progress, never, 4);
    auto t2 = juce::Time::getMillisecondCounterHiRes();
    check (e1.isEmpty() && e2.isEmpty(), "both encodes finish (" + e1 + e2 + ")");
    std::cout << "        one piece " << (t1 - t0) / 1000.0 << " s, four pieces " << (t2 - t1) / 1000.0 << " s for " << seconds << " s of audio\n";

    const auto a = decode (onePiece), b = decode (pieces);
    check (a != nullptr && b != nullptr, "both decode");
    if (a == nullptr || b == nullptr)
        return 1;
    check (a->getNumSamples() == b->getNumSamples(),
           "same length as a one-piece encode (" + juce::String (a->getNumSamples()) + " / " + juce::String (b->getNumSamples()) + " samples)");

    const int delayA = findDelay (*a, *original), delayB = findDelay (*b, *original);
    check (delayA == delayB, "the same delay (" + juce::String (delayA) + " / " + juce::String (delayB) + " samples): the pieces line up");

    const auto snrA = snrDb (*a, delayA, *original), snrB = snrDb (*b, delayB, *original);
    check (snrB > 20.0 && snrB > snrA - 1.0, "as good as one piece (SNR " + juce::String (snrB, 1) + " dB vs " + juce::String (snrA, 1) + " dB)");

    // No seam: the error in the windows at the joins is like the error anywhere else.
    constexpr int window = 2048;
    const auto errors = windowErrors (*b, delayB, *original, window);
    auto sorted = errors;
    std::sort (sorted.begin(), sorted.end());
    const auto typical = sorted[sorted.size() * 9 / 10];
    const auto totalFrames = (original->numSamples + 1151) / 1152;
    const auto framesPerPiece = (totalFrames + 3) / 4;
    double worstAtJoin = 0.0;
    for (int k = 1; k < 4; ++k)
    {
        const auto join = (int) (k * framesPerPiece * 1152);
        for (int w = join / window - 1; w <= join / window + 1; ++w)
            if (juce::isPositiveAndBelow (w, (int) errors.size()))
                worstAtJoin = juce::jmax (worstAtJoin, errors[(size_t) w]);
    }
    check (worstAtJoin <= typical * 1.5 + 1.0e-4,
           "no seam at the joins (worst error there " + juce::String (worstAtJoin, 5) + ", 90% of windows under " + juce::String (typical, 5) + ")");

    onePiece.deleteFile();
    pieces.deleteFile();
    std::cout << (failures == 0 ? "all mp3 checks passed\n" : juce::String (failures) + " mp3 checks FAILED\n");
    return failures;
}
