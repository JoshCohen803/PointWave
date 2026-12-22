#include "audio/Recorder.h"

namespace pointwave
{
namespace
{
constexpr int maxInputChannels = 16;
constexpr double liveWaveformHours = 8.0;   // live waveform length kept; the file itself has no limit
constexpr const char* deviceTypeName = "Windows Audio";
} // namespace

Recorder::Recorder()
{
    deviceManager.addAudioCallback (this);
}

Recorder::~Recorder()
{
    if (isRecording())
        stop();
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
}

juce::StringArray Recorder::getInputDeviceNames()
{
    for (auto* type : deviceManager.getAvailableDeviceTypes())
        if (type->getTypeName() == deviceTypeName)
        {
            type->scanForDevices();
            return type->getDeviceNames (true);
        }
    return {};
}

juce::String Recorder::open (const juce::String& deviceName)
{
    if (isOpen() && (deviceName.isEmpty() || getDeviceName() == deviceName))
        return {};
    close();

    deviceManager.getAvailableDeviceTypes();   // creates the device types
    deviceManager.setCurrentAudioDeviceType (deviceTypeName, false);
    auto error = deviceManager.initialise (maxInputChannels, 0, nullptr, false, deviceName);
    if (error.isEmpty() && deviceManager.getCurrentAudioDevice() == nullptr)
        error = "No microphone or input was found.";
    if (error.isEmpty() && getInputChannelNames().isEmpty())
        error = "The input device has no channels.";
    if (error.isNotEmpty())
        close();
    return error;
}

void Recorder::close()
{
    jassert (! isRecording());
    deviceManager.closeAudioDevice();
}

bool Recorder::isOpen() const
{
    return deviceManager.getCurrentAudioDevice() != nullptr;
}

juce::String Recorder::getDeviceName() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getName();
    return {};
}

double Recorder::getSampleRate() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentSampleRate();
    return 0.0;
}

juce::StringArray Recorder::getInputChannelNames() const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr)
        return {};
    auto names = device->getInputChannelNames();
    const auto active = device->getActiveInputChannels();
    while (names.size() > active.countNumberOfSetBits())
        names.remove (names.size() - 1);
    return names;
}

juce::String Recorder::start (const std::vector<TakeSpec>& specs)
{
    jassert (! isRecording());
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr)
        return "The input device isn't open.";
    if (specs.empty())
        return "Nothing to record.";

    const auto rate = device->getCurrentSampleRate();
    const int channelsAvailable = getInputChannelNames().size();

    takes.clear();
    juce::WavAudioFormat wav;
    for (const auto& spec : specs)
    {
        if (spec.firstChannel < 0 || spec.firstChannel + spec.numChannels > channelsAvailable)
        {
            takes.clear();
            return "Input " + juce::String (spec.firstChannel + spec.numChannels) + " isn't available on "
                   + device->getName() + " (it has " + juce::String (channelsAvailable) + ").";
        }

        spec.file.getParentDirectory().createDirectory();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (spec.file);
        if (! static_cast<juce::FileOutputStream*> (stream.get())->openedOk())
        {
            takes.clear();
            return "Couldn't write to " + spec.file.getParentDirectory().getFullPathName();
        }
        static_cast<juce::FileOutputStream*> (stream.get())->setPosition (0);
        static_cast<juce::FileOutputStream*> (stream.get())->truncate();

        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                       .withSampleRate (rate)
                                                       .withNumChannels (spec.numChannels)
                                                       .withBitsPerSample (24));
        if (writer == nullptr)
        {
            takes.clear();
            return "Couldn't create " + spec.file.getFileName();
        }

        auto take = std::make_unique<Take>();
        take->spec = spec;
        // Ten seconds of buffer between the audio thread and the disk.
        take->writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, (int) (rate * 10.0));
        take->peaks.assign ((size_t) (liveWaveformHours * 3600.0 * rate / peakBlock), 0.0f);
        takes.push_back (std::move (take));
    }

    writerThread.startThread();
    recordedFrames.store (0);
    numPeaks.store (0);
    firstSampleTimeMs.store (0.0);
    overflow.store (false);
    lostDevice.store (false);
    framesInBlock = 0;
    recording.store (true);   // the audio thread starts writing from its next block
    return {};
}

std::vector<Recorder::Result> Recorder::stop()
{
    std::vector<Result> results;
    if (! recording.exchange (false))
        return results;

    // Wait until the audio thread can no longer be using the takes.
    for (int i = 0; i < 500 && inCallback.load(); ++i)
        juce::Thread::sleep (1);

    const auto frames = recordedFrames.load();
    for (auto& take : takes)
    {
        take->writer.reset();   // writes what's left in the buffer and closes the file
        results.push_back ({ take->spec.file, frames });
    }
    takes.clear();
    writerThread.stopThread (2000);
    return results;
}

void Recorder::getAndResetLevels (float peak[2]) noexcept
{
    for (int ch = 0; ch < 2; ++ch)
        peak[ch] = level[ch].exchange (0.0f);
}

void Recorder::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    sampleRate.store (device->getCurrentSampleRate());
    inputLatencyMs.store (1000.0 * device->getInputLatencyInSamples() / juce::jmax (1.0, device->getCurrentSampleRate()));
}

void Recorder::audioDeviceStopped()
{
    if (recording.load())
        lostDevice.store (true);
}

void Recorder::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                 float* const* outputChannelData, int numOutputChannels,
                                                 int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    inCallback.store (true);
    callbacks.fetch_add (1);

    // Input level (the first take's channels, or inputs 1 and 2).
    {
        int first = 0, count = juce::jmin (2, numInputChannels);
        if (recording.load() && ! takes.empty())
        {
            first = takes.front()->spec.firstChannel;
            count = takes.front()->spec.numChannels;
        }
        for (int i = 0; i < count && i < 2; ++i)
            if (first + i < numInputChannels && inputChannelData[first + i] != nullptr)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (inputChannelData[first + i], numSamples);
                const auto p = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));
                if (p > level[i].load())
                    level[i].store (p);
                if (count == 1 && p > level[1].load())
                    level[1].store (p);
            }
    }

    if (recording.load())
    {
        if (recordedFrames.load() == 0)
            firstSampleTimeMs.store (juce::Time::getMillisecondCounterHiRes()
                                     - 1000.0 * numSamples / juce::jmax (1.0, sampleRate.load()) - inputLatencyMs.load());

        for (auto& take : takes)
        {
            const float* channels[2] = { nullptr, nullptr };
            for (int i = 0; i < take->spec.numChannels; ++i)
            {
                const int ch = take->spec.firstChannel + i;
                channels[i] = ch < numInputChannels ? inputChannelData[ch] : nullptr;
            }
            if (channels[0] == nullptr || (take->spec.numChannels == 2 && channels[1] == nullptr))
                continue;
            if (! take->writer->write (channels, numSamples))
                overflow.store (true);
        }

        // Live waveform peaks, one per peakBlock samples.
        int done = 0;
        while (done < numSamples)
        {
            const int n = juce::jmin (numSamples - done, peakBlock - framesInBlock);
            for (auto& take : takes)
                for (int i = 0; i < take->spec.numChannels; ++i)
                {
                    const int ch = take->spec.firstChannel + i;
                    if (ch < numInputChannels && inputChannelData[ch] != nullptr)
                    {
                        const auto range = juce::FloatVectorOperations::findMinAndMax (inputChannelData[ch] + done, n);
                        take->blockPeak = juce::jmax (take->blockPeak, std::abs (range.getStart()), std::abs (range.getEnd()));
                    }
                }
            framesInBlock += n;
            done += n;
            if (framesInBlock == peakBlock)
            {
                const int index = numPeaks.load();
                for (auto& take : takes)
                {
                    if (index < (int) take->peaks.size())
                        take->peaks[(size_t) index] = take->blockPeak;
                    take->blockPeak = 0.0f;
                }
                if (! takes.empty() && index < (int) takes.front()->peaks.size())
                    numPeaks.store (index + 1);
                framesInBlock = 0;
            }
        }
        recordedFrames.fetch_add (numSamples);
    }

    inCallback.store (false);
}
} // namespace pointwave
