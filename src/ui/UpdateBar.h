#pragma once

#include "ui/Theme.h"
#include "update/UpdateManager.h"

namespace pointwave
{
// Thin information bar under the toolbar: "update available", download progress,
// "will install when playback stops", or an update error.
class UpdateBar final : public juce::Component
{
public:
    explicit UpdateBar (UpdateManager& manager);

    // Called by the owner whenever the update state or playback state changes.
    // Returns true if the bar's visibility changed (so the owner can re-layout).
    bool refresh (bool isPlaying);

    // True once the user has asked to update: install as soon as playback stops.
    bool isInstallRequested() const noexcept { return installRequested; }

    std::function<void()> onDismiss;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    UpdateManager& updates;
    juce::String message;
    juce::TextButton primary, secondary;
    juce::TextButton close { juce::String::fromUTF8 ("\xc3\x97") }; // multiplication sign
    juce::String dismissedVersion;
    bool installRequested = false;
    bool showErrors = false;
};
} // namespace pointwave
