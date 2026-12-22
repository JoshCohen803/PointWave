#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <memory>
#include <vector>

namespace pointwave
{
// Checks GitHub for a newer release, downloads and verifies its installer, and
// runs it silently. Network work happens on a background thread; state changes
// are broadcast (asynchronously) as change messages on the message thread.
class UpdateManager final : public juce::ChangeBroadcaster,
                            private juce::Timer
{
public:
    enum class State
    {
        idle,           // never checked
        checking,
        upToDate,
        available,      // a newer release exists
        downloading,
        readyToInstall, // installer downloaded and verified
        failed
    };

    struct Release
    {
        juce::String version;      // "1.2.3"
        juce::String pageUrl;      // GitHub release page
        juce::String installerUrl;
        juce::String checksumUrl;
        juce::String installerName;
        bool prerelease = false;   // marked "pre-release" on GitHub: offered only on the beta channel
    };

    UpdateManager (juce::String currentVersion, juce::String githubRepo);
    ~UpdateManager() override;

    // Automatic checks: shortly after launch, then every few hours.
    void setAutoCheck (bool enabled);
    bool isAutoCheckEnabled() const noexcept { return autoCheck; }

    void checkNow();
    void startDownload();

    // Update channel. Stable (the default) ignores releases marked "pre-release" on GitHub; beta
    // includes them. Takes effect at the next check.
    void setBetaChannel (bool beta) noexcept      { betaChannel = beta; }
    bool isBetaChannel() const noexcept           { return betaChannel; }

    // Releases older than this one (newest first, on this channel, with their installers), from
    // the last check. For going back to an earlier version when a new one causes trouble.
    const std::vector<Release>& getEarlierReleases() const noexcept { return earlier; }

    // Downloads and verifies a chosen (older) release, then installs it like an update.
    void installRelease (const Release& chosen);

    // Runs the installer silently (it relaunches PointWave when done) and quits.
    // Call only when playback is stopped.
    void installAndRestart();

    State getState() const noexcept                 { return state; }
    const Release& getRelease() const noexcept      { return release; }
    float getDownloadProgress() const noexcept      { return progress.load(); }
    const juce::String& getError() const noexcept   { return error; }
    juce::Time getLastChecked() const noexcept      { return lastChecked; }
    const juce::String& getCurrentVersion() const   { return currentVersion; }


    static constexpr int checkIntervalHours = 4;

private:
    void timerCallback() override;
    void setState (State newState);
    void finishCheck (State newState, Release newRelease, juce::String newError, std::vector<Release> newEarlier);
    void finishDownload (bool ok, juce::String newError);

    juce::String currentVersion, repo;
    bool autoCheck = false;
    bool betaChannel = false;
    std::vector<Release> earlier;
    State state = State::idle;
    Release release;
    juce::String error;
    juce::Time lastChecked;
    juce::File installerFile;
    std::atomic<float> progress { 0.0f };

    // Shared with background jobs so they can tell if this object has gone away.
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::ThreadPool pool { juce::ThreadPoolOptions {}.withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateManager)
};
} // namespace pointwave
