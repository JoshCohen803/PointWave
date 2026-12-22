#include "analysis/Loudness.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
#include <cmath>

namespace pointwave
{
void LoudnessMeter::prepare (double sampleRate, int numChannels, bool remember)
{
    rate = sampleRate;
    channels = juce::jlimit (1, maxChannels, numChannels);
    subBlockLength = juce::jmax (1, juce::roundToInt (sampleRate * 0.1));
    keepHistory = remember;

    // K-weighting, stage 1: high shelf (+4 dB above ~1.7 kHz). Coefficients for any
    // sample rate, derived from the BS.1770 48 kHz filters.
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / sampleRate);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;

        Biquad b;
        b.b0 = (Vh + Vb * K / Q + K * K) / a0;
        b.b1 = 2.0 * (K * K - Vh) / a0;
        b.b2 = (Vh - Vb * K / Q + K * K) / a0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / Q + K * K) / a0;
        shelf.fill (b);
    }

    // Stage 2: RLB high-pass (~38 Hz).
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / sampleRate);
        const double a0 = 1.0 + K / Q + K * K;

        Biquad b;
        b.b0 = 1.0;
        b.b1 = -2.0;
        b.b2 = 1.0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / Q + K * K) / a0;
        highPass.fill (b);
    }

    // True peak: 4x interpolation filter (Kaiser-windowed sinc, 96 taps split into
    // 4 phases of 24). Flat to about 20 kHz at 44.1/48 kHz.
    {
        auto besselI0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };

        constexpr int total = tpPhases * tpTaps;
        constexpr double beta = 7.0;
        const double centre = (total - 1) * 0.5;
        for (int n = 0; n < total; ++n)
        {
            const double x = ((double) n - centre) / (double) tpPhases;
            const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
            const double r = ((double) n - centre) / centre;
            const double window = besselI0 (beta * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / besselI0 (beta);
            tpCoeffs[(size_t) (n % tpPhases)][(size_t) (n / tpPhases)] = (float) (sinc * window);
        }
    }

    history.clear();
    if (keepHistory)
        history.reserve (4096);

    reset();
}

void LoudnessMeter::reset()
{
    for (auto& b : shelf)    b.z1 = b.z2 = 0.0;
    for (auto& b : highPass) b.z1 = b.z2 = 0.0;
    for (auto& t : tp)       { t.history.fill (0.0f); t.pos = 0; }

    truePeak = 0.0f;
    subBlockSum = 0.0;
    subBlockCount = 0;
    ring.fill (0.0);
    ringPos = ringFilled = 0;
    momentary = shortTerm = maxMomentary = maxShortTerm = silence;
    history.clear();
}

float LoudnessMeter::energyToLufs (double energy) noexcept
{
    return energy > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (energy)) : silence;
}

float LoudnessMeter::getTruePeakDb() const noexcept
{
    return truePeak > 1.0e-6f ? 20.0f * std::log10 (truePeak) : silence;
}

void LoudnessMeter::process (const float* const* data, int numChannels, int numSamples) noexcept
{
    // The two halves keep separate state, so running them one after the other over the block
    // gives the same result as interleaving them sample by sample.
    processLoudness (data, numChannels, numSamples);
    processTruePeak (data, numChannels, numSamples);
}

void LoudnessMeter::processLoudness (const float* const* data, int numChannels, int numSamples) noexcept
{
    const int nch = juce::jmin (numChannels, channels);

    for (int i = 0; i < numSamples; ++i)
    {
        double sum = 0.0;

        // K-weighted mean square. BS.1770 weights surround channels (4th and 5th of a 5.1
        // layout) by 1.41.
        for (int ch = 0; ch < nch; ++ch)
        {
            const double y = highPass[(size_t) ch].process (shelf[(size_t) ch].process ((double) data[ch][i]));
            const double weight = (ch == 3 || ch == 4) && nch >= 5 ? 1.41 : 1.0;
            sum += weight * y * y;
        }

        subBlockSum += sum;
        if (++subBlockCount >= subBlockLength)
            finishSubBlock();
    }
}

void LoudnessMeter::processTruePeak (const float* const* data, int numChannels, int numSamples) noexcept
{
    const int nch = juce::jmin (numChannels, channels);

    for (int ch = 0; ch < nch; ++ch)
    {
        auto& state = tp[(size_t) ch];
        float peakSoFar = truePeak;

        for (int i = 0; i < numSamples; ++i)
        {
            // Push the sample, then evaluate every interpolation phase.
            const float x = data[ch][i];
            state.history[(size_t) state.pos] = x;
            state.history[(size_t) (state.pos + tpTaps)] = x;
            state.pos = (state.pos + 1) % tpTaps;

            const float* oldestFirst = state.history.data() + state.pos;
            float peak = std::abs (x);
            for (int phase = 0; phase < tpPhases; ++phase)
            {
                const auto& c = tpCoeffs[(size_t) phase];
                float acc = 0.0f;
                for (int t = 0; t < tpTaps; ++t)
                    acc += c[(size_t) (tpTaps - 1 - t)] * oldestFirst[t];
                peak = juce::jmax (peak, std::abs (acc));
            }
            peakSoFar = juce::jmax (peakSoFar, peak);
        }
        truePeak = peakSoFar;
    }
}

void LoudnessMeter::finishSubBlock() noexcept
{
    const double energy = subBlockSum / (double) subBlockCount;
    subBlockSum = 0.0;
    subBlockCount = 0;

    ring[(size_t) ringPos] = energy;
    ringPos = (ringPos + 1) % ringSize;
    ringFilled = juce::jmin (ringFilled + 1, ringSize);

    auto average = [this] (int count)
    {
        double s = 0.0;
        for (int k = 1; k <= count; ++k)
            s += ring[(size_t) ((ringPos - k + ringSize) % ringSize)];
        return s / (double) count;
    };

    if (ringFilled >= 4)
    {
        momentary = energyToLufs (average (4));
        maxMomentary = juce::jmax (maxMomentary, momentary);
    }
    if (ringFilled >= ringSize)
    {
        shortTerm = energyToLufs (average (ringSize));
        maxShortTerm = juce::jmax (maxShortTerm, shortTerm);
    }

    if (keepHistory)
        history.push_back (energy);
}

float LoudnessMeter::computeIntegrated() const
{
    // 400 ms blocks with 75% overlap = 4 consecutive 100 ms sub-blocks.
    std::vector<double> blocks;
    for (size_t i = 0; i + 4 <= history.size(); ++i)
        blocks.push_back ((history[i] + history[i + 1] + history[i + 2] + history[i + 3]) * 0.25);

    auto gatedMean = [&] (double thresholdLufs)
    {
        double sum = 0.0;
        int count = 0;
        for (auto e : blocks)
            if (energyToLufs (e) > thresholdLufs)
            {
                sum += e;
                ++count;
            }
        return count > 0 ? sum / count : 0.0;
    };

    const double absoluteGated = gatedMean (-70.0);
    if (absoluteGated <= 0.0)
        return silence;

    const double relativeGate = energyToLufs (absoluteGated) - 10.0;
    return energyToLufs (gatedMean (juce::jmax (-70.0, relativeGate)));
}

float LoudnessMeter::computeLoudnessRange() const
{
    // Short-term (3 s) loudness every 100 ms.
    std::vector<double> energies;
    for (size_t i = 0; i + ringSize <= history.size(); ++i)
    {
        double s = 0.0;
        for (size_t k = 0; k < (size_t) ringSize; ++k)
            s += history[i + k];
        energies.push_back (s / ringSize);
    }

    std::vector<double> aboveAbsolute;
    for (auto e : energies)
        if (energyToLufs (e) > -70.0f)
            aboveAbsolute.push_back (e);
    if (aboveAbsolute.empty())
        return 0.0f;

    double mean = 0.0;
    for (auto e : aboveAbsolute)
        mean += e;
    mean /= (double) aboveAbsolute.size();
    const float relativeGate = energyToLufs (mean) - 20.0f;

    std::vector<float> loudness;
    for (auto e : aboveAbsolute)
        if (energyToLufs (e) > relativeGate)
            loudness.push_back (energyToLufs (e));
    if (loudness.size() < 2)
        return 0.0f;

    std::sort (loudness.begin(), loudness.end());
    auto percentile = [&] (double p) { return loudness[(size_t) std::round (p * (double) (loudness.size() - 1))]; };
    return percentile (0.95) - percentile (0.10);
}

LoudnessStats analyseLoudness (const juce::AudioBuffer<float>& buffer, double sampleRate,
                               juce::int64 start, juce::int64 end,
                               const std::function<bool()>& shouldCancel)
{
    LoudnessStats stats;
    const int numChannels = juce::jmin (buffer.getNumChannels(), LoudnessMeter::maxChannels);
    start = juce::jlimit<juce::int64> (0, buffer.getNumSamples(), start);
    end = juce::jlimit<juce::int64> (start, buffer.getNumSamples(), end);
    if (numChannels == 0 || end <= start)
        return stats;

    // Loudness needs one pass in order (its filters carry state from sample to sample), but
    // true peak is a maximum over a short FIR filter, so it splits exactly into slices that each
    // warm up on the samples just before them. Slices run on the other cores while this thread
    // does the loudness: a 1-hour stereo file takes about a second instead of seven.
    const auto length = end - start;
    const int cores = (int) juce::jlimit (1u, 16u, std::thread::hardware_concurrency());
    constexpr juce::int64 minSlice = 1 << 20;
    const int slices = (int) juce::jlimit<juce::int64> (1, juce::jmax (1, cores - 1), length / minSlice);
    std::atomic<bool> cancelled { false };
    constexpr int chunk = 1 << 15;

    auto pointersAt = [&] (const float** pointers, juce::int64 pos)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            pointers[ch] = buffer.getReadPointer (ch, (int) pos);
    };

    std::vector<float> slicePeaks ((size_t) slices, 0.0f);
    auto truePeakSlice = [&] (int index)
    {
        const auto from = start + length * index / slices;
        const auto to = start + length * (index + 1) / slices;
        LoudnessMeter tpMeter;
        tpMeter.prepare (sampleRate, numChannels, false);

        const float* pointers[LoudnessMeter::maxChannels] {};
        const auto warmFrom = juce::jmax (start, from - LoudnessMeter::truePeakWarmUp);
        if (warmFrom < from)
        {
            pointersAt (pointers, warmFrom);
            tpMeter.processTruePeak (pointers, numChannels, (int) (from - warmFrom));
            tpMeter.resetTruePeak();   // those samples belong to the slice before
        }

        for (auto pos = from; pos < to && ! cancelled.load(); pos += chunk)
        {
            pointersAt (pointers, pos);
            tpMeter.processTruePeak (pointers, numChannels, (int) juce::jmin<juce::int64> (chunk, to - pos));
        }
        slicePeaks[(size_t) index] = tpMeter.getTruePeakGain();
    };

    std::vector<std::thread> workers;
    for (int i = 0; i < slices; ++i)
        workers.emplace_back (truePeakSlice, i);

    LoudnessMeter meter;
    meter.prepare (sampleRate, numChannels, true);
    const float* pointers[LoudnessMeter::maxChannels] {};
    for (auto pos = start; pos < end; pos += chunk)
    {
        if (shouldCancel && shouldCancel())
        {
            cancelled.store (true);
            break;
        }
        pointersAt (pointers, pos);
        meter.processLoudness (pointers, numChannels, (int) juce::jmin<juce::int64> (chunk, end - pos));
    }

    for (auto& w : workers)
        w.join();
    if (cancelled.load())
        return {};

    float peakGain = 0.0f;
    for (auto p : slicePeaks)
        peakGain = juce::jmax (peakGain, p);

    stats.integrated = meter.computeIntegrated();
    stats.loudnessRange = meter.computeLoudnessRange();
    stats.truePeak = peakGain > 1.0e-6f ? 20.0f * std::log10 (peakGain) : LoudnessMeter::silence;
    stats.maxMomentary = meter.getMaxMomentary();
    stats.maxShortTerm = meter.getMaxShortTerm();
    return stats;
}

juce::String formatLufs (float lufs)
{
    return lufs <= LoudnessMeter::silence + 0.5f ? juce::String ("-inf") : juce::String (lufs, 1);
}
} // namespace pointwave
