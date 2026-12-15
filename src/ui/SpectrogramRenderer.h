#pragma once

#include "audio/AudioData.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace pointwave
{
// Renders spectrogram images for the visible part of a file on a background
// thread, so zooming and scrolling never block the UI.
class SpectrogramRenderer final : private juce::Thread
{
public:
    struct View
    {
        std::shared_ptr<const AudioData> data;
        double viewStart = 0.0;       // first sample at x = 0
        double samplesPerPixel = 1.0;
        int width = 0;
        int laneHeight = 0;

        bool operator== (const View& o) const
        {
            return data == o.data && viewStart == o.viewStart && samplesPerPixel == o.samplesPerPixel
                && width == o.width && laneHeight == o.laneHeight;
        }
    };

    struct Result
    {
        View view;
        std::vector<juce::Image> channels;
    };

    // Called on the message thread with each finished render.
    std::function<void (Result)> onRendered;

    SpectrogramRenderer();
    ~SpectrogramRenderer() override;

    void request (const View& view); // replaces any pending request

    static constexpr double minFrequency = 20.0;

    // Vertical position (0 = top) of a frequency in a lane of the given height.
    static float yForFrequency (double frequency, double sampleRate, float height);

private:
    void run() override;
    juce::Image renderChannel (const View& view, int channel);

    juce::CriticalSection lock;
    View pending;
    bool hasPending = false;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    std::array<juce::PixelARGB, 256> palette;
};
} // namespace pointwave
