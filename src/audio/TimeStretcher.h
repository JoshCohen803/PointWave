#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace pointwave
{
// Supplies audio for the time stretcher: fills 'n' samples starting at content position 'pos',
// stepping 'step' content samples per output sample (that step does the rate conversion).
// Writes silence outside the material. Audio thread: must not lock or allocate.
struct StretchReader
{
    virtual ~StretchReader() = default;
    virtual void read (double pos, double step, float* left, float* right, int n) noexcept = 0;
};

// Changes playback speed without changing pitch (WSOLA: overlapping Hann-windowed grains, each
// placed where it best lines up with the one before). Everything is allocated in the
// constructor; process() is real-time safe.
class TimeStretcher
{
public:
    static constexpr int hop = 1024;               // output samples between grains
    static constexpr int grain = 2 * hop;          // grain length (50% overlap)
    static constexpr int tolerance = 384;          // how far a grain may move to line up
    static constexpr int regionLength = grain + 2 * tolerance;

    TimeStretcher();

    // Starts again at content position 'pos' (after a seek, or when speed changes from 1x).
    void reset (double pos) noexcept;

    // Writes up to n stereo samples. 'ratio' is content samples per output sample at 1x; the
    // content moves 'speed' times faster than that. Stops early (and sets finished) when the
    // content reaches endAt without looping. Returns the number of samples written.
    int process (StretchReader& reader, double ratio, double speed, bool looping, double loopStart,
                 double loopEnd, double endAt, float* left, float* right, int n, bool& finished) noexcept;

    // Content position of the next output sample.
    double getPosition (double ratio, double speed) const noexcept { return grainPos + olaPos * ratio * speed; }

private:
    void addGrain (StretchReader& reader, double ratio) noexcept;
    int findBestOffset() const noexcept;

    juce::AudioBuffer<float> ola { 2, grain }, region { 2, regionLength }, prevTail { 2, hop };
    juce::HeapBlock<float> window, regionMono, tailMono;
    double nextPos = 0.0, grainPos = 0.0;
    int olaPos = hop;
    bool havePrev = false;
};
} // namespace pointwave
