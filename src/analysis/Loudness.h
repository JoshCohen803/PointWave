#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <functional>
#include <vector>

namespace pointwave
{
// ITU-R BS.1770-4 / EBU R128 loudness measurement.
//
// prepare() allocates; process() and the getters never allocate or lock, so the
// same class runs on the audio thread (live meter) and offline (file analysis).
class LoudnessMeter
{
public:
    static constexpr int maxChannels = 8;
    static constexpr float silence = -100.0f;

    // keepHistory: remember every 100 ms block, needed for integrated loudness
    // and loudness range. Offline only (it grows).
    void prepare (double sampleRate, int numChannels, bool keepHistory);
    void reset();

    void process (const float* const* channels, int numChannels, int numSamples) noexcept;
    // The two halves of process(), for offline analysis that runs them on different threads.
    void processLoudness (const float* const* channels, int numChannels, int numSamples) noexcept;
    void processTruePeak (const float* const* channels, int numChannels, int numSamples) noexcept;
    void resetTruePeak() noexcept   { truePeak = 0.0f; }
    float getTruePeakGain() const noexcept { return truePeak; }
    static constexpr int truePeakWarmUp = 24;   // samples of history the true-peak filter needs

    float getMomentary() const noexcept  { return momentary; }   // 400 ms, LUFS
    float getShortTerm() const noexcept  { return shortTerm; }   // 3 s, LUFS
    float getMaxMomentary() const noexcept { return maxMomentary; }
    float getMaxShortTerm() const noexcept { return maxShortTerm; }
    float getTruePeakDb() const noexcept;                         // dBTP

    // Need keepHistory.
    float computeIntegrated() const;   // gated, LUFS
    float computeLoudnessRange() const; // EBU Tech 3342, LU

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;

        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // 4x oversampling true-peak detector (polyphase windowed-sinc FIR).
    static constexpr int tpPhases = 4, tpTaps = 24;
    struct TruePeakState
    {
        std::array<float, tpTaps * 2> history {}; // each sample stored twice, so reads never wrap
        int pos = 0;
    };

    void finishSubBlock() noexcept;
    static float energyToLufs (double energy) noexcept;

    double rate = 48000.0;
    int channels = 0;
    int subBlockLength = 4800; // 100 ms

    std::array<Biquad, maxChannels> shelf {}, highPass {};
    std::array<TruePeakState, maxChannels> tp {};
    std::array<std::array<float, tpTaps>, tpPhases> tpCoeffs {};
    float truePeak = 0.0f;

    double subBlockSum = 0.0;
    int subBlockCount = 0;

    // Last 30 sub-blocks (3 s) as a ring, for momentary and short-term.
    static constexpr int ringSize = 30;
    std::array<double, ringSize> ring {};
    int ringPos = 0, ringFilled = 0;

    float momentary = silence, shortTerm = silence;
    float maxMomentary = silence, maxShortTerm = silence;

    bool keepHistory = false;
    std::vector<double> history; // energy of every 100 ms sub-block
};

struct LoudnessStats
{
    float integrated = LoudnessMeter::silence;  // LUFS
    float loudnessRange = 0.0f;                 // LU
    float truePeak = LoudnessMeter::silence;    // dBTP
    float maxMomentary = LoudnessMeter::silence;
    float maxShortTerm = LoudnessMeter::silence;
};

// Measures a whole buffer (or a range of it). Safe to call on a background thread.
LoudnessStats analyseLoudness (const juce::AudioBuffer<float>& buffer, double sampleRate,
                               juce::int64 start, juce::int64 end,
                               const std::function<bool()>& shouldCancel = {});

juce::String formatLufs (float lufs); // "-16.2" or "-inf"
} // namespace pointwave
