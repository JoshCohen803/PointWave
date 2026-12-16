// Checks on the time stretcher: speed changes length, not pitch.
#include "audio/TimeStretcher.h"
#include <iostream>
#include <vector>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok)
        ++failures;
}

struct SineReader final : pointwave::StretchReader
{
    double rate = 48000.0, freq = 1000.0;
    juce::int64 length = 0;
    void read (double pos, double step, float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double p = pos + step * i;
            if (p < 0.0 || p >= (double) length)
                continue;
            l[i] = r[i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * freq * p / rate);
        }
    }
};

// Frequency from upward zero crossings, ignoring the first and last 0.2 s.
double measureFrequency (const std::vector<float>& x, double rate)
{
    const auto skip = (size_t) (rate * 0.2);
    int crossings = 0;
    size_t first = 0, last = 0;
    for (size_t i = skip + 1; i + skip < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            if (crossings == 0) first = i;
            last = i;
            ++crossings;
        }
    return crossings > 1 ? (crossings - 1) * rate / (double) (last - first) : 0.0;
}
} // namespace

int runStretchTests()
{
    std::cout << "Time stretcher\n";

    for (double speed : { 0.5, 0.8, 1.25, 1.5, 2.0, 3.0 })
    {
        SineReader reader;
        reader.length = (juce::int64) (reader.rate * 4.0); // 4 seconds of 1 kHz
        pointwave::TimeStretcher stretcher;
        stretcher.reset (0.0);

        std::vector<float> out;
        std::vector<float> l (512), r (512);
        bool finished = false;
        while (! finished && out.size() < 48000 * 20)
        {
            const int got = stretcher.process (reader, 1.0, speed, false, 0.0, 0.0, (double) reader.length,
                                               l.data(), r.data(), 512, finished);
            out.insert (out.end(), l.begin(), l.begin() + got);
        }

        const double seconds = (double) out.size() / reader.rate;
        const double expected = 4.0 / speed;
        const double freq = measureFrequency (out, reader.rate);

        check (std::abs (seconds - expected) < 0.05, juce::String (speed) + "x: plays for " + juce::String (seconds, 2)
                                                        + " s (expected " + juce::String (expected, 2) + ")");
        check (std::abs (freq - 1000.0) < 5.0, juce::String (speed) + "x: pitch stays 1 kHz (measured "
                                                  + juce::String (freq, 1) + " Hz)");

        // Steady level (no dropouts or doubling from the overlap) in the middle.
        float lo = 1.0f, hi = 0.0f;
        const size_t blockLen = 480;
        for (size_t b = (size_t) (reader.rate * 0.2); b + blockLen < out.size() - (size_t) (reader.rate * 0.2); b += blockLen)
        {
            float peak = 0.0f;
            for (size_t i = b; i < b + blockLen; ++i)
                peak = juce::jmax (peak, std::abs (out[i]));
            lo = juce::jmin (lo, peak);
            hi = juce::jmax (hi, peak);
        }
        check (lo > 0.40f && hi < 0.60f, juce::String (speed) + "x: level stays steady (peaks "
                                            + juce::String (lo, 2) + " to " + juce::String (hi, 2) + ")");
    }

    std::cout << (failures == 0 ? "all stretch checks passed\n" : "SOME STRETCH CHECKS FAILED\n");
    return failures;
}
