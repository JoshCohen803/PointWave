// Checks on the volume envelope: interpolation, following edits, and writing it into audio.
#include "edit/Envelope.h"
#include <iostream>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok)
        ++failures;
}

bool near (float a, float b) { return std::abs (a - b) < 1.0e-4f; }
} // namespace

int runEnvelopeTests()
{
    using namespace pointwave;
    std::cout << "Volume envelope\n";

    Envelope env;
    check (near (env.gainAt (123.0), 1.0f), "no points: no change");

    env.add (1000, 1.0f);
    env.add (2000, 0.0f);
    env.add (1500, 0.5f);
    check (env.points.size() == 3 && env.points[1].sample == 1500, "points stay in order");
    check (near (env.gainAt (0.0), 1.0f), "before the first point: its level");
    check (near (env.gainAt (1250.0), 0.75f), "straight line between points");
    check (near (env.gainAt (5000.0), 0.0f), "after the last point: its level");

    size_t hint = 0;
    bool monotonic = true;
    for (int s = 0; s < 3000; s += 7)
        monotonic = monotonic && near (env.gainAt ((double) s, hint), env.gainAt ((double) s));
    check (monotonic, "the fast forward walk matches a fresh lookup");

    // Cutting 1100..1400 moves later points back by 300 and keeps the level continuous.
    auto cut = env;
    const auto before = cut.gainAt (1100.0), after = cut.gainAt (1400.0);
    cut.replaceRange (1100, 300, 0);
    check (near (cut.gainAt (1100.0), before) || near (cut.gainAt (1100.0), after), "level at the cut is kept");
    check (near (cut.gainAt (1700.0), 0.0f) && near (cut.gainAt (1200.0), env.gainAt (1500.0)),
           "points after a cut move back");

    // Pasting 500 samples at 0 moves everything along.
    auto pasted = env;
    pasted.replaceRange (0, 0, 500);
    check (pasted.points.front().sample == 1500 && pasted.points.back().sample == 2500, "points after a paste move on");

    // Writing into audio.
    AudioData d;
    d.sampleRate = 1000.0;
    d.numChannels = 2;
    d.numSamples = 3000;
    d.buffer.setSize (2, 3000);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill (d.buffer.getWritePointer (ch), 0.8f, 3000);
    const auto out = applyEnvelope (d, env);
    check (near (out->buffer.getSample (0, 500), 0.8f) && near (out->buffer.getSample (1, 1250), 0.6f)
               && near (out->buffer.getSample (0, 2500), 0.0f),
           "applying the envelope scales the samples");
    check (near (d.buffer.getSample (0, 2500), 0.8f), "the original is untouched");

    {
        // The selection volume bar: a gain over ranges, on top of the envelope, with hard edges.
        Envelope flat;
        const auto up = flat.withGainOver ({ { 1000, 2000 } }, 2.0f);
        check (near (up.gainAt (999.0), 1.0f) && near (up.gainAt (1000.0), 2.0f) && near (up.gainAt (1999.0), 2.0f)
                   && near (up.gainAt (2000.0), 1.0f) && near (up.gainAt (0.0), 1.0f) && near (up.gainAt (5000.0), 1.0f),
               "selection gain on no envelope: x2 inside [1000, 2000) only, boosts allowed");

        Envelope ramp;
        ramp.points = { { 0, 1.0f }, { 4000, 0.0f } };
        const auto both = ramp.withGainOver ({ { 1000, 2000 }, { 3000, 3500 } }, 0.5f);
        bool same = true;
        for (double s : { 0.0, 500.0, 999.0, 1000.0, 1500.0, 1999.0, 2000.0, 2500.0, 3000.0, 3200.0, 3499.0, 3500.0, 3900.0 })
        {
            const bool in = (s >= 1000 && s < 2000) || (s >= 3000 && s < 3500);
            same = same && near (both.gainAt (s), ramp.gainAt (s) * (in ? 0.5f : 1.0f));
        }
        check (same, "selection gain multiplies the envelope inside each part and leaves the rest");
    }

    std::cout << (failures == 0 ? "all envelope checks passed\n" : "SOME ENVELOPE CHECKS FAILED\n");
    return failures;
}
