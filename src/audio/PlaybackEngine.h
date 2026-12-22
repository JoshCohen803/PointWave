#pragma once

#include "audio/AudioData.h"
#include "analysis/Loudness.h"
#include "multitrack/Session.h"
#include "audio/TimeStretcher.h"
#include "edit/Envelope.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace pointwave
{
// Plays one in-memory AudioData through the Windows output device.
//
// Real-time rules: the audio callback never locks, allocates or touches files.
// The message thread talks to it only through atomics. A source that is swapped
// out is kept alive on the message thread until the audio thread can no longer
// be reading it.
class PlaybackEngine final : public juce::AudioIODeviceCallback,
                             private juce::Timer
{
public:
    PlaybackEngine();
    ~PlaybackEngine() override;

    // Opens the output device, restoring the saved device settings if there are any.
    void initialise (const juce::XmlElement* savedState);
    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
    juce::String getOutputDeviceName() const;

    // Message thread only. Stops playback. The envelope (if any) shapes the source's volume.
    void setSource (std::shared_ptr<const AudioData> newSource, std::shared_ptr<const Envelope> envelope = nullptr);

    // Replaces the volume envelope of the current source; playback carries on. Message thread.
    void setEnvelope (std::shared_ptr<const Envelope> envelope);

    // Multitrack: while a mix is set it plays instead of the source, and positions are in
    // session samples. Replacing the mix (a fader moved, a clip dragged) keeps playing. Message thread.
    void setMix (std::shared_ptr<const MixSnapshot> newMix);
    bool hasMix() const noexcept                  { return currentMix != nullptr; }

    // Starts (or, while playing, jumps) playback at 'from', stopping at 'endAt'.
    void play (juce::int64 from, juce::int64 endAt);
    void stop();
    void setPlayEnd (juce::int64 endAt) noexcept  { endPos.store (endAt); }
    void setLoop (bool enabled, juce::int64 start, juce::int64 end);

    bool isPlaying() const noexcept               { return playing.load(); }
    juce::int64 getPosition() const noexcept      { return (juce::int64) reportedPos.load(); }
    bool consumeReachedEnd() noexcept             { return reachedEnd.exchange (false); }

    // While playing: the position (source or session samples) heard at wall-clock time ms
    // (juce::Time::getMillisecondCounterHiRes), allowing for the output latency. Lines up recordings.
    double positionHeardAt (double ms) const noexcept
    {
        return reportedPos.load() + (ms - reportedTimeMs.load() - outputLatencyMs.load()) * 0.001 * reportedRate.load();
    }

    // Live loudness of what has played since playback started (LUFS).
    float getLiveShortTerm() const noexcept       { return liveShortTerm.load(); }
    float getLiveMomentary() const noexcept       { return liveMomentary.load(); }

    // Live insert effect (VST3 preview), applied to the output while playing. Message thread.
    // The processor must already be prepared for getDeviceSampleRate() / getDeviceBlockSize().
    void setInsert (std::shared_ptr<juce::AudioProcessor> processor);
    // Removes the insert and waits (briefly) until the audio thread can no longer be using it.
    void clearInsertAndWait();
    double getDeviceSampleRate() const noexcept   { return deviceRate.load(); }

    // For the device watchdog (message thread): the count goes up with every audio callback.
    juce::uint64 getCallbackCount() const noexcept { return callbackCount.load(); }
    bool isDeviceRunning() const noexcept          { return deviceRunning.load(); }
    int getDeviceBlockSize() const;

    // Master volume (linear gain, smoothed on the audio thread). The level meters and loudness
    // read the audio before it, so they always show the material's real level.
    void setVolume (float gain) noexcept          { volume.store (juce::jlimit (0.0f, 2.0f, gain)); }
    float getVolume() const noexcept              { return volume.load(); }

    // Playback speed (0.5 to 3); pitch stays the same. Takes effect immediately, even while playing.
    void setSpeed (double newSpeed) noexcept      { speed.store (juce::jlimit (minSpeed, maxSpeed, newSpeed)); }
    double getSpeed() const noexcept              { return speed.load(); }
    static constexpr double minSpeed = 0.5, maxSpeed = 3.0;

    // Highest peak and RMS (linear) per output channel since the last call.
    void getAndResetLevels (float peak[2], float rms[2]) noexcept;

    // AudioIODeviceCallback (audio thread)
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    void timerCallback() override;
    void retire (std::shared_ptr<const void> old);

    juce::AudioDeviceManager deviceManager;

    // Message-thread ownership of the current and retired sources.
    std::shared_ptr<const AudioData> current;
    struct Retired
    {
        std::shared_ptr<const void> data;
        juce::uint64 safeAfterCallback;
    };
    std::vector<Retired> retired;
    struct RetiredProcessor
    {
        std::shared_ptr<juce::AudioProcessor> processor;
        juce::uint64 safeAfterCallback;
    };
    std::vector<RetiredProcessor> retiredProcessors;

    // Shared with the audio thread.
    std::atomic<const AudioData*> source { nullptr };
    std::shared_ptr<const Envelope> currentEnvelope;   // message thread
    std::atomic<const Envelope*> envelope { nullptr };
    std::shared_ptr<const MixSnapshot> currentMix;     // message thread
    std::atomic<const MixSnapshot*> mix { nullptr };
    juce::AudioBuffer<float> mixScratch { 2, 4096 };  // audio thread only
    std::atomic<bool> playing { false }, reachedEnd { false }, loopEnabled { false }, deviceRunning { false };
    std::atomic<juce::int64> seekRequest { -1 }, endPos { 0 }, loopStart { 0 }, loopEnd { 0 };
    std::atomic<double> reportedPos { 0.0 }, deviceRate { 44100.0 };
    std::atomic<double> reportedTimeMs { 0.0 }, reportedRate { 0.0 }, outputLatencyMs { 0.0 };
    std::atomic<juce::uint64> callbackCount { 0 };
    std::atomic<float> peakLevel[2] {}, rmsLevel[2] {};

    // Insert effect: published through the atomic once its buffer is ready.
    std::shared_ptr<juce::AudioProcessor> insertOwner;   // message thread
    std::atomic<juce::AudioProcessor*> insert { nullptr };
    std::atomic<double> insertRate { 0.0 };
    juce::AudioBuffer<float> insertBuffer;               // sized before publishing; then audio thread only
    juce::MidiBuffer insertMidi;

    double position = 0.0; // audio thread only

    // Master volume and speed.
    std::atomic<float> volume { 1.0f };
    float appliedVolume = 1.0f;                          // audio thread only
    std::atomic<double> speed { 1.0 };

    // Readers the time stretcher pulls audio from (audio thread only).
    struct SourceReader final : StretchReader
    {
        const AudioData* data = nullptr;
        const Envelope* env = nullptr;
        void read (double pos, double step, float* left, float* right, int n) noexcept override;
    };
    struct MixReader final : StretchReader
    {
        const MixSnapshot* mix = nullptr;
        void read (double pos, double step, float* left, float* right, int n) noexcept override;
    };
    TimeStretcher stretcher;                             // audio thread only after construction
    SourceReader sourceReader;
    MixReader mixReader;
    bool stretching = false;                             // audio thread only
    LoudnessMeter liveMeter; // audio thread only (prepared before the device starts)
    std::atomic<bool> resetLiveMeter { true };
    std::atomic<float> liveShortTerm { LoudnessMeter::silence }, liveMomentary { LoudnessMeter::silence };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlaybackEngine)
};
} // namespace pointwave
