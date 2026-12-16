#include "audio/TimeStretcher.h"

namespace pointwave
{
TimeStretcher::TimeStretcher()
{
    window.allocate ((size_t) grain, true);
    regionMono.allocate ((size_t) regionLength, true);
    tailMono.allocate ((size_t) hop, true);

    // Periodic Hann: two windows half a grain apart sum to exactly 1.
    for (int k = 0; k < grain; ++k)
        window[k] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) k / (float) grain);
    reset (0.0);
}

void TimeStretcher::reset (double pos) noexcept
{
    nextPos = grainPos = pos;
    ola.clear();
    olaPos = hop;
    havePrev = false;
}

int TimeStretcher::process (StretchReader& reader, double ratio, double speed, bool looping, double loopStart,
                            double loopEnd, double endAt, float* left, float* right, int n, bool& finished) noexcept
{
    int written = 0;
    while (written < n)
    {
        if (olaPos >= hop)
        {
            if (looping && nextPos >= loopEnd)
                nextPos = loopStart + std::fmod (nextPos - loopStart, loopEnd - loopStart);
            else if (! looping && nextPos >= endAt)
            {
                finished = true;
                return written;
            }

            addGrain (reader, ratio);
            grainPos = nextPos;
            nextPos += speed * ratio * hop;
            olaPos = 0;
        }

        const int count = juce::jmin (n - written, hop - olaPos);
        juce::FloatVectorOperations::copy (left + written, ola.getReadPointer (0, olaPos), count);
        juce::FloatVectorOperations::copy (right + written, ola.getReadPointer (1, olaPos), count);
        written += count;
        olaPos += count;
    }
    return written;
}

void TimeStretcher::addGrain (StretchReader& reader, double ratio) noexcept
{
    // Drop the half that has been played; the second half of the last grain moves to the front.
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = ola.getWritePointer (ch);
        std::memmove (d, d + hop, sizeof (float) * (size_t) hop);
        juce::FloatVectorOperations::clear (d + hop, hop);
    }

    // The audio around the grain's nominal position, with room to slide it either way.
    region.clear();
    reader.read (nextPos - tolerance * ratio, ratio, region.getWritePointer (0), region.getWritePointer (1), regionLength);

    int offset = tolerance;
    if (havePrev)
    {
        juce::FloatVectorOperations::add (regionMono.get(), region.getReadPointer (0), region.getReadPointer (1), regionLength);
        offset = findBestOffset();
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        const float* src = region.getReadPointer (ch, offset);
        float* dst = ola.getWritePointer (ch);
        for (int k = 0; k < grain; ++k)
            dst[k] += window[k] * src[k];

        // What naturally follows this grain: the next one should line up with it.
        prevTail.copyFrom (ch, 0, region, ch, offset + hop, hop);
    }
    juce::FloatVectorOperations::add (tailMono.get(), prevTail.getReadPointer (0), prevTail.getReadPointer (1), hop);
    havePrev = true;
}

int TimeStretcher::findBestOffset() const noexcept
{
    // Normalised cross-correlation of the previous grain's continuation against each candidate
    // start: a coarse pass, then a fine pass around the winner.
    auto score = [this] (int candidate, int step) noexcept
    {
        float corr = 0.0f, energy = 1.0e-9f;
        const float* r = regionMono.get() + candidate;
        for (int k = 0; k < hop; k += step)
        {
            corr += tailMono[k] * r[k];
            energy += r[k] * r[k];
        }
        return corr / std::sqrt (energy);
    };

    int best = tolerance;
    float bestScore = -1.0e30f;
    for (int c = 0; c <= 2 * tolerance; c += 4)
        if (const auto s = score (c, 4); s > bestScore) { bestScore = s; best = c; }

    const int coarse = best;
    bestScore = -1.0e30f;
    for (int c = juce::jmax (0, coarse - 3); c <= juce::jmin (2 * tolerance, coarse + 3); ++c)
        if (const auto s = score (c, 2); s > bestScore) { bestScore = s; best = c; }
    return best;
}
} // namespace pointwave
