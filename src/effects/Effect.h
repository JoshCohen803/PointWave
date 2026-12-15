#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace pointwave
{
// One adjustable setting of an effect.
struct EffectParam
{
    juce::String id;            // stable key, used to remember the last value
    juce::String name;          // label in the dialog
    juce::String unit;          // "dB", "ms", "Hz", ":1", "%", ...
    float min = 0.0f, max = 1.0f, defaultValue = 0.0f, step = 0.01f;
    bool logarithmic = false;   // slider skew for frequencies and times
    juce::StringArray choices;  // non-empty: a drop-down; the value is the index
};

using ParamValues = std::map<juce::String, float>;

// Called during processing with 0..1; return false to cancel.
using ProgressFn = std::function<bool (float)>;

// An offline effect: processes a copy of the selected audio in place.
// process() runs on a background thread and must not touch the UI.
class Effect
{
public:
    virtual ~Effect() = default;

    virtual juce::String getId() const = 0;
    virtual juce::String getName() const = 0;
    virtual juce::String getDescription() const { return {}; }
    virtual std::vector<EffectParam> getParams() const { return {}; }

    // Returns false if cancelled. 'error' may explain why nothing was done.
    virtual bool process (juce::AudioBuffer<float>& audio, double sampleRate, const ParamValues& values,
                          const ProgressFn& progress, juce::String& error) const = 0;

    bool hasDialog() const { return ! getParams().empty(); }

    ParamValues defaults() const
    {
        ParamValues v;
        for (const auto& p : getParams())
            v[p.id] = p.defaultValue;
        return v;
    }
};

// Every built-in effect, in menu order. nullptr entries are menu separators.
const std::vector<std::unique_ptr<Effect>>& builtInEffects();
} // namespace pointwave
