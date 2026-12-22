#include "audio/PlaybackEngine.h"

namespace pointwave
{
namespace
{
// 4-point, 3rd-order Hermite interpolation. Returns x0 exactly when t == 0.
inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
{
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b = w + a;
    return ((((a * t) - b) * t + c) * t + x0);
}

inline void storeMax (std::atomic<float>& target, float value) noexcept
{
    auto prev = target.load (std::memory_order_relaxed);
    while (value > prev && ! target.compare_exchange_weak (prev, value, std::memory_order_relaxed)) {}
}
} // namespace

PlaybackEngine::PlaybackEngine() = default;

PlaybackEngine::~PlaybackEngine()
{
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
}

void PlaybackEngine::initialise (const juce::XmlElement* savedState)
{
    deviceManager.initialise (0, 2, savedState, true);
    deviceManager.addAudioCallback (this);
}

juce::String PlaybackEngine::getOutputDeviceName() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getName();
    return "No output device";
}

void PlaybackEngine::setSource (std::shared_ptr<const AudioData> newSource, std::shared_ptr<const Envelope> newEnvelope)
{
    stop();

    retire (std::move (current));
    current = std::move (newSource);
    source.store (current.get());
    setEnvelope (std::move (newEnvelope));
}

void PlaybackEngine::setEnvelope (std::shared_ptr<const Envelope> newEnvelope)
{
    if (newEnvelope != nullptr && newEnvelope->isEmpty())
        newEnvelope = nullptr;

    auto old = std::move (currentEnvelope);
    currentEnvelope = std::move (newEnvelope);
    envelope.store (currentEnvelope.get());
    retire (std::move (old));
}

void PlaybackEngine::setMix (std::shared_ptr<const MixSnapshot> newMix)
{
    if (newMix == nullptr && currentMix != nullptr)
        stop();

    auto old = std::move (currentMix);
    currentMix = std::move (newMix);
    mix.store (currentMix.get());
    retire (std::move (old));
}

void PlaybackEngine::retire (std::shared_ptr<const void> old)
{
    if (old == nullptr)
        return;

    // A callback that started before the swap may still be reading the old data;
    // once two more callbacks have completed it's safe to free.
    retired.push_back ({ std::move (old), callbackCount.load() + 2 });
    startTimer (50);
}

void PlaybackEngine::play (juce::int64 from, juce::int64 endAt)
{
    endPos.store (endAt);
    seekRequest.store (from);
    reportedPos.store ((double) from);
    reachedEnd.store (false);
    if (! playing.load())
        resetLiveMeter.store (true);
    playing.store (true);
}

void PlaybackEngine::stop()
{
    playing.store (false);
}

void PlaybackEngine::setLoop (bool enabled, juce::int64 start, juce::int64 end)
{
    loopStart.store (start);
    loopEnd.store (end);
    loopEnabled.store (enabled && end > start);
}

int PlaybackEngine::getDeviceBlockSize() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentBufferSizeSamples();
    return 512;
}

void PlaybackEngine::setInsert (std::shared_ptr<juce::AudioProcessor> processor)
{
    clearInsertAndWait();
    if (processor == nullptr)
        return;

    // Size the scratch buffer while nothing on the audio thread can be using it.
    const int channels = juce::jmax (2, processor->getTotalNumInputChannels(), processor->getTotalNumOutputChannels());
    insertBuffer.setSize (channels, juce::jmax (512, getDeviceBlockSize()), false, true, false);
    insertMidi.ensureSize (256);
    insertRate.store (deviceRate.load());

    insertOwner = std::move (processor);
    insert.store (insertOwner.get());
}

void PlaybackEngine::clearInsertAndWait()
{
    if (insertOwner == nullptr)
        return;

    insert.store (nullptr);

    // A callback that started before the store may still be inside processBlock: wait for
    // two more callbacks to complete (or the device to be stopped).
    const auto target = callbackCount.load() + 2;
    const auto startedAt = juce::Time::getMillisecondCounter();
    while (deviceRunning.load() && callbackCount.load() < target
           && juce::Time::getMillisecondCounter() - startedAt < 1000)
        juce::Thread::sleep (1);

    insertOwner.reset();
}

void PlaybackEngine::getAndResetLevels (float peak[2], float rms[2]) noexcept
{
    for (int i = 0; i < 2; ++i)
    {
        peak[i] = peakLevel[i].exchange (0.0f);
        rms[i]  = rmsLevel[i].exchange (0.0f);
    }
}

void PlaybackEngine::timerCallback()
{
    const bool running = deviceRunning.load();
    const auto count = callbackCount.load();

    std::erase_if (retired, [&] (const Retired& r) { return ! running || count >= r.safeAfterCallback; });

    if (retired.empty())
        stopTimer();
}

void PlaybackEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    deviceRate.store (device->getCurrentSampleRate());
    outputLatencyMs.store (1000.0 * (device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples()) / juce::jmax (1.0, device->getCurrentSampleRate()));
    liveMeter.prepare (device->getCurrentSampleRate(), 2, false); // callbacks aren't running yet
    resetLiveMeter.store (true);
    deviceRunning.store (true);
}

void PlaybackEngine::audioDeviceStopped()
{
    deviceRunning.store (false);
}

void PlaybackEngine::audioDeviceIOCallbackWithContext (const float* const*, int,
                                                       float* const* outputChannelData, int numOutputChannels,
                                                       int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    const auto* mixSrc = mix.load();
    const auto* src = mixSrc == nullptr ? source.load() : nullptr;

    if ((src != nullptr || mixSrc != nullptr) && playing.load())
    {
        const auto seek = seekRequest.exchange (-1);
        if (seek >= 0)
            position = (double) seek;

        const auto n = mixSrc != nullptr ? mixSrc->numSamples : src->numSamples;
        const double ratio = (mixSrc != nullptr ? mixSrc->sampleRate : src->sampleRate) / deviceRate.load();
        const bool looping = loopEnabled.load();
        const auto ls = (double) loopStart.load();
        const auto le = (double) loopEnd.load();
        const auto endAt = juce::jlimit<juce::int64> (0, n, endPos.load() > 0 ? endPos.load() : n);
        const double playSpeed = speed.load();

        bool finished = false;
        int i = 0;
        const int meterChannels = mixSrc == nullptr && src->numChannels == 1 ? 1 : 2;

        float* mixL = mixScratch.getWritePointer (0);
        float* mixR = mixScratch.getWritePointer (1);
        const int capacity = mixScratch.getNumSamples();

        // Copies a rendered stereo chunk to the device outputs (folded to mono if needed).
        auto emit = [&] (int offset, int count) noexcept
        {
            if (numOutputChannels == 1 && outputChannelData[0] != nullptr)
            {
                juce::FloatVectorOperations::add (mixL, mixR, count);
                juce::FloatVectorOperations::copyWithMultiply (outputChannelData[0] + offset, mixL, 0.5f, count);
            }
            else
            {
                if (numOutputChannels > 0 && outputChannelData[0] != nullptr)
                    juce::FloatVectorOperations::copy (outputChannelData[0] + offset, mixL, count);
                if (numOutputChannels > 1 && outputChannelData[1] != nullptr)
                    juce::FloatVectorOperations::copy (outputChannelData[1] + offset, mixR, count);
            }
        };

        if (playSpeed != 1.0)
        {
            // Faster or slower, same pitch.
            if (! stretching || seek >= 0)
            {
                stretcher.reset (position);
                stretching = true;
            }

            StretchReader* reader = &sourceReader;
            if (mixSrc != nullptr) { mixReader.mix = mixSrc; reader = &mixReader; }
            else                   { sourceReader.data = src; sourceReader.env = envelope.load(); }

            while (i < numSamples && ! finished)
            {
                const int count = juce::jmin (numSamples - i, capacity);
                const int got = stretcher.process (*reader, ratio, playSpeed, looping, ls, le, (double) endAt,
                                                   mixL, mixR, count, finished);
                emit (i, got);
                i += got;
            }
            position = stretcher.getPosition (ratio, playSpeed);
        }
        else if (mixSrc != nullptr)
        {
            stretching = false;

            // Multitrack: mix in chunks that stop at the loop or end point.
            while (i < numSamples)
            {
                if (looping && position >= le)
                    position = ls + std::fmod (position - ls, le - ls);
                else if (! looping && position >= (double) endAt)
                {
                    finished = true;
                    break;
                }

                const double boundary = looping ? le : (double) endAt;
                int count = juce::jmin (numSamples - i, capacity);
                const double toBoundary = std::ceil ((boundary - position) / ratio);
                if (toBoundary < (double) count)
                    count = juce::jmax (1, (int) toBoundary);

                juce::FloatVectorOperations::clear (mixL, count);
                juce::FloatVectorOperations::clear (mixR, count);
                renderMix (*mixSrc, position, ratio, mixL, mixR, count);
                emit (i, count);

                position += ratio * count;
                i += count;
            }
        }
        else
        {
            stretching = false;

            const float* srcChannels[2] = { src->buffer.getReadPointer (0),
                                            src->buffer.getReadPointer (juce::jmin (1, src->numChannels - 1)) };
            const auto* env = envelope.load();
            size_t envHint = 0;

            auto sampleAt = [n] (const float* d, juce::int64 i) noexcept
            {
                return d[juce::jlimit<juce::int64> (0, n - 1, i)];
            };

            for (; i < numSamples; ++i)
            {
                if (looping && position >= le)
                    position = ls + std::fmod (position - ls, le - ls);
                else if (! looping && position >= (double) endAt)
                {
                    finished = true;
                    break;
                }

                const auto idx = (juce::int64) position;
                const auto t = (float) (position - (double) idx);
                const float gain = env != nullptr ? env->gainAt (position, envHint) : 1.0f;

                for (int ch = 0; ch < juce::jmin (numOutputChannels, 2); ++ch)
                {
                    if (outputChannelData[ch] == nullptr)
                        continue;

                    // Mono files play on both channels.
                    const float* d = srcChannels[src->numChannels == 1 ? 0 : ch];
                    outputChannelData[ch][i] = gain * hermite (sampleAt (d, idx - 1), sampleAt (d, idx),
                                                               sampleAt (d, idx + 1), sampleAt (d, idx + 2), t);
                }

                position += ratio;
            }
        }

        // Live insert effect (plugin preview). Prepared for this device rate before it was
        // published; skipped if the device has since changed rate.
        if (auto* fx = insert.load(); fx != nullptr && insertRate.load() == deviceRate.load() && numOutputChannels > 0)
        {
            const int scratchChannels = insertBuffer.getNumChannels();
            const int scratchSize = insertBuffer.getNumSamples();
            for (int offset = 0; offset < numSamples; offset += scratchSize)
            {
                const int len = juce::jmin (scratchSize, numSamples - offset);
                for (int ch = 0; ch < scratchChannels; ++ch)
                {
                    const float* out = ch < numOutputChannels ? outputChannelData[ch] : nullptr;
                    if (out != nullptr && ch < 2)
                        insertBuffer.copyFrom (ch, 0, out + offset, len);
                    else
                        insertBuffer.clear (ch, 0, len);
                }

                juce::AudioBuffer<float> view (insertBuffer.getArrayOfWritePointers(), scratchChannels, len);
                insertMidi.clear();
                fx->processBlock (view, insertMidi);

                for (int ch = 0; ch < juce::jmin (numOutputChannels, 2); ++ch)
                    if (outputChannelData[ch] != nullptr)
                        juce::FloatVectorOperations::copy (outputChannelData[ch] + offset, view.getReadPointer (ch), len);
            }
        }

        reportedPos.store (position);
        reportedTimeMs.store (juce::Time::getMillisecondCounterHiRes());
        reportedRate.store (ratio * playSpeed * deviceRate.load());

        // Live loudness of the output (no allocation: the meter was prepared up front).
        if (resetLiveMeter.exchange (false))
        {
            liveMeter.reset();
            liveShortTerm.store (LoudnessMeter::silence);
            liveMomentary.store (LoudnessMeter::silence);
        }
        if (numOutputChannels >= 1 && outputChannelData[0] != nullptr)
        {
            const float* meterInput[2] = { outputChannelData[0],
                                                numOutputChannels > 1 && outputChannelData[1] != nullptr ? outputChannelData[1] : outputChannelData[0] };
            liveMeter.process (meterInput, meterChannels, i);
            liveShortTerm.store (liveMeter.getShortTerm());
            liveMomentary.store (liveMeter.getMomentary());
        }

        if (finished)
        {
            playing.store (false);
            reachedEnd.store (true);
        }
    }

    for (int ch = 0; ch < juce::jmin (numOutputChannels, 2); ++ch)
    {
        const float* d = outputChannelData[ch];
        if (d == nullptr || numSamples <= 0)
            continue;

        const auto range = juce::FloatVectorOperations::findMinAndMax (d, numSamples);
        float sumSquares = 0.0f;
        for (int i = 0; i < numSamples; ++i)
            sumSquares += d[i] * d[i];

        storeMax (peakLevel[ch], juce::jmax (-range.getStart(), range.getEnd()));
        storeMax (rmsLevel[ch], std::sqrt (sumSquares / (float) numSamples));
    }

    // Master volume, after the meters (they show the material's real level). Ramped across
    // the block so moving the slider never clicks.
    const float targetVolume = volume.load();
    if (targetVolume != 1.0f || appliedVolume != 1.0f)
    {
        const float step = (targetVolume - appliedVolume) / (float) juce::jmax (1, numSamples);
        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            float* d = outputChannelData[ch];
            if (d == nullptr)
                continue;
            if (step == 0.0f)
                juce::FloatVectorOperations::multiply (d, targetVolume, numSamples);
            else
                for (int k = 0; k < numSamples; ++k)
                    d[k] *= appliedVolume + step * (float) (k + 1);
        }
        appliedVolume = targetVolume;
    }

    callbackCount.fetch_add (1);
}

void PlaybackEngine::SourceReader::read (double pos, double step, float* left, float* right, int n) noexcept
{
    if (data == nullptr)
        return;

    const auto len = data->numSamples;
    const float* l = data->buffer.getReadPointer (0);
    const float* r = data->buffer.getReadPointer (juce::jmin (1, data->numChannels - 1));
    size_t hint = 0;
    auto at = [len] (const float* d, juce::int64 i) noexcept { return d[juce::jlimit<juce::int64> (0, len - 1, i)]; };

    for (int i = 0; i < n; ++i)
    {
        const double p = pos + step * i;
        if (p < 0.0)
            continue;          // before the start: silence (the caller cleared the buffers)
        const auto idx = (juce::int64) p;
        if (idx >= len)
            break;             // past the end: silence
        const auto t = (float) (p - (double) idx);
        const float gain = env != nullptr ? env->gainAt (p, hint) : 1.0f;
        left[i]  = gain * hermite (at (l, idx - 1), at (l, idx), at (l, idx + 1), at (l, idx + 2), t);
        right[i] = gain * hermite (at (r, idx - 1), at (r, idx), at (r, idx + 1), at (r, idx + 2), t);
    }
}

void PlaybackEngine::MixReader::read (double pos, double step, float* left, float* right, int n) noexcept
{
    if (mix != nullptr)
        renderMix (*mix, pos, step, left, right, n);
}
} // namespace pointwave
