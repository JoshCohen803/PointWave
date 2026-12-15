#include "ui/SpectrogramRenderer.h"
#include <juce_dsp/juce_dsp.h>

namespace pointwave
{
namespace
{
constexpr int fftOrder = 12;
constexpr int fftSize = 1 << fftOrder; // 4096
constexpr float floorDb = -110.0f;
} // namespace

SpectrogramRenderer::SpectrogramRenderer() : juce::Thread ("Spectrogram")
{
    juce::ColourGradient gradient;
    gradient.addColour (0.00, juce::Colour (0xff000004));
    gradient.addColour (0.18, juce::Colour (0xff1b0c41));
    gradient.addColour (0.38, juce::Colour (0xff6a176e));
    gradient.addColour (0.58, juce::Colour (0xffbb3754));
    gradient.addColour (0.76, juce::Colour (0xfff1711f));
    gradient.addColour (0.90, juce::Colour (0xfffbbf29));
    gradient.addColour (1.00, juce::Colour (0xfffcffa4));

    for (size_t i = 0; i < palette.size(); ++i)
        palette[i] = gradient.getColourAtPosition ((double) i / (double) (palette.size() - 1)).getPixelARGB();

    startThread (juce::Thread::Priority::low);
}

SpectrogramRenderer::~SpectrogramRenderer()
{
    alive->store (false);
    signalThreadShouldExit();
    notify();
    stopThread (3000);
}

void SpectrogramRenderer::request (const View& view)
{
    {
        const juce::ScopedLock sl (lock);
        pending = view;
        hasPending = true;
    }
    notify();
}

float SpectrogramRenderer::yForFrequency (double frequency, double sampleRate, float height)
{
    const double maxFrequency = sampleRate * 0.5;
    const double t = std::log (juce::jmax (frequency, minFrequency) / minFrequency) / std::log (maxFrequency / minFrequency);
    return (float) (1.0 - t) * height;
}

void SpectrogramRenderer::run()
{
    while (! threadShouldExit())
    {
        wait (-1);

        for (;;)
        {
            View view;
            {
                const juce::ScopedLock sl (lock);
                if (! hasPending)
                    break;
                view = pending;
                hasPending = false;
            }

            if (view.data == nullptr || view.width <= 0 || view.laneHeight <= 0)
                continue;

            Result result { view, {} };
            bool aborted = false;

            for (int ch = 0; ch < view.data->numChannels; ++ch)
            {
                auto image = renderChannel (view, ch);
                if (image.isNull())
                {
                    aborted = true;
                    break;
                }
                result.channels.push_back (image);
            }

            if (aborted || threadShouldExit())
                continue;

            juce::MessageManager::callAsync ([this, aliveFlag = alive, result]
            {
                if (aliveFlag->load() && onRendered != nullptr)
                    onRendered (result);
            });
        }
    }
}

juce::Image SpectrogramRenderer::renderChannel (const View& view, int channel)
{
    const auto& data = *view.data;
    const int width = view.width, height = view.laneHeight;
    const auto n = data.numSamples;
    const float* samples = data.buffer.getReadPointer (channel);

    juce::dsp::FFT fft (fftOrder);
    std::vector<float> window ((size_t) fftSize), buffer ((size_t) fftSize * 2), magnitudesDb ((size_t) fftSize / 2 + 1);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1));

    // Which FFT bins each pixel row covers (log frequency scale, top = Nyquist).
    const double binWidth = data.sampleRate / fftSize;
    const double maxFrequency = data.sampleRate * 0.5;
    std::vector<float> rowLow ((size_t) height), rowHigh ((size_t) height);
    for (int y = 0; y < height; ++y)
    {
        auto freqAt = [&] (double row) { return minFrequency * std::pow (maxFrequency / minFrequency, 1.0 - row / height); };
        rowHigh[(size_t) y] = (float) (freqAt (y) / binWidth);
        rowLow[(size_t) y] = (float) (freqAt (y + 1) / binWidth);
    }

    juce::Image image (juce::Image::RGB, width, height, false, juce::SoftwareImageType());
    juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);

    // A full-scale sine peaks at fftSize/4 with a Hann window.
    const float normalise = 4.0f / (float) fftSize;

    for (int x = 0; x < width; ++x)
    {
        if ((x & 31) == 0)
        {
            if (threadShouldExit())
                return {};
            const juce::ScopedLock sl (lock);
            if (hasPending)
                return {}; // the view changed: start again with the new one
        }

        const auto centre = (juce::int64) (view.viewStart + ((double) x + 0.5) * view.samplesPerPixel);
        if (centre < 0 || centre >= n)
        {
            for (int y = 0; y < height; ++y)
                pixels.setPixelColour (x, y, juce::Colour (palette[0]));
            continue;
        }

        // Keep the window inside the file where possible: a hard cut at either end smears
        // energy across every bin.
        auto start = centre - fftSize / 2;
        if (n >= fftSize)
            start = juce::jlimit ((decltype (start)) 0, (decltype (start)) (n - fftSize), start);
        for (int i = 0; i < fftSize; ++i)
        {
            const auto s = start + i;
            buffer[(size_t) i] = (s >= 0 && s < n) ? samples[s] * window[(size_t) i] : 0.0f;
        }
        std::fill (buffer.begin() + fftSize, buffer.end(), 0.0f);

        fft.performFrequencyOnlyForwardTransform (buffer.data(), true);

        for (size_t b = 0; b < magnitudesDb.size(); ++b)
            magnitudesDb[b] = 20.0f * std::log10 (juce::jmax (1.0e-9f, buffer[b] * normalise));

        for (int y = 0; y < height; ++y)
        {
            const float lo = rowLow[(size_t) y], hi = rowHigh[(size_t) y];
            float db;

            if (hi - lo >= 1.0f)
            {
                // Several bins in this row: take the loudest.
                db = floorDb;
                for (int b = (int) lo; b <= juce::jmin ((int) hi, (int) magnitudesDb.size() - 1); ++b)
                    db = juce::jmax (db, magnitudesDb[(size_t) b]);
            }
            else
            {
                // Less than one bin per row: interpolate.
                const float pos = juce::jlimit (0.0f, (float) magnitudesDb.size() - 1.001f, (lo + hi) * 0.5f);
                const auto i0 = (size_t) pos;
                const float t = pos - (float) i0;
                db = magnitudesDb[i0] + (magnitudesDb[i0 + 1] - magnitudesDb[i0]) * t;
            }

            const float level = juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb);
            pixels.setPixelColour (x, y, juce::Colour (palette[(size_t) (level * (float) (palette.size() - 1))]));
        }
    }

    return image;
}
} // namespace pointwave
