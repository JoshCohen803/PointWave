#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace pointwave
{
// Records from a Windows input device to WAV files, written to disk as it records (a crash
// keeps what was recorded). One take per armed track: each take is one input channel (mono)
// or a pair (stereo). No monitoring: nothing is sent to the outputs.
//
// It has its own device manager, separate from playback, so a missing or busy microphone can
// never stop playback, and the input is only opened while recording (Windows shows the
// microphone as in use only then).
//
// Real-time rules: the input callback never locks, allocates or touches files. Samples go
// through ThreadedWriter's lock-free FIFO to a background thread that writes the files.
class Recorder final : public juce::AudioIODeviceCallback
{
public:
    Recorder();
    ~Recorder() override;

    // Input devices (Windows Audio). Message thread.
    juce::StringArray getInputDeviceNames();

    // Opens the input device (empty name: the Windows default). Returns an error, or empty.
    juce::String open (const juce::String& deviceName);
    void close();
    bool isOpen() const;
    juce::String getDeviceName() const;
    double getSampleRate() const;
    juce::StringArray getInputChannelNames() const;

    struct TakeSpec
    {
        juce::File file;
        int firstChannel = 0;   // input channel (0 = input 1)
        int numChannels = 1;    // 1 (mono) or 2 (stereo pair)
    };

    // Starts writing the takes (the device must be open). Returns an error, or empty.
    juce::String start (const std::vector<TakeSpec>& specs);

    // Stops; the files are complete when it returns. Message thread.
    struct Result
    {
        juce::File file;
        juce::int64 numSamples = 0;
    };
    std::vector<Result> stop();

    bool isRecording() const noexcept                { return recording.load(); }
    juce::int64 getRecordedSamples() const noexcept  { return recordedFrames.load(); }
    double getRecordedSeconds() const noexcept       { return (double) recordedFrames.load() / juce::jmax (1.0, sampleRate.load()); }

    // Wall-clock time (juce::Time::getMillisecondCounterHiRes) the first sample was captured,
    // allowing for the input latency; 0 until the first block arrives.
    double getFirstSampleTimeMs() const noexcept     { return firstSampleTimeMs.load(); }

    // True if the disk couldn't keep up and audio was dropped.
    bool hadOverflow() const noexcept                { return overflow.load(); }

    // For the device watchdog: the input device stopped or restarted during the take (unplugged,
    // sleep), and a count that goes up with every input callback.
    bool lostDeviceDuringTake() const noexcept       { return lostDevice.load(); }
    juce::uint64 getCallbackCount() const noexcept   { return callbacks.load(); }

    // Live waveform: the largest absolute sample of each take in every block of peakBlock
    // samples. Entries below getNumPeaks() don't change while recording.
    static constexpr int peakBlock = 1024;
    int getNumPeaks() const noexcept                 { return numPeaks.load(); }
    int getNumTakes() const noexcept                 { return (int) takes.size(); }
    const float* getPeaks (int take) const noexcept  { return takes[(size_t) take]->peaks.data(); }

    // Highest input peak (linear) of the first take's channels since the last call.
    void getAndResetLevels (float peak[2]) noexcept;

    // AudioIODeviceCallback (audio thread)
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    struct Take
    {
        TakeSpec spec;
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
        std::vector<float> peaks;   // preallocated; written by the audio thread
        float blockPeak = 0.0f;     // audio thread only
    };

    juce::AudioDeviceManager deviceManager;
    juce::TimeSliceThread writerThread { "PointWave recorder" };
    std::vector<std::unique_ptr<Take>> takes;   // fixed while recording

    std::atomic<bool> recording { false }, inCallback { false }, overflow { false }, lostDevice { false };
    std::atomic<juce::uint64> callbacks { 0 };
    std::atomic<juce::int64> recordedFrames { 0 };
    std::atomic<int> numPeaks { 0 };
    std::atomic<double> firstSampleTimeMs { 0.0 }, sampleRate { 44100.0 }, inputLatencyMs { 0.0 };
    std::atomic<float> level[2] {};
    int framesInBlock = 0;   // audio thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Recorder)
};
} // namespace pointwave
