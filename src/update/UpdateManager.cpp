#include "update/UpdateManager.h"
#include "update/Version.h"
#include <juce_cryptography/juce_cryptography.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>

namespace pointwave
{
namespace
{
std::unique_ptr<juce::InputStream> openUrl (const juce::String& address, int& statusCode, int timeoutMs)
{
    return juce::URL (address).createInputStream (
        juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
            .withExtraHeaders ("User-Agent: PointWave-Updater\r\nAccept: application/vnd.github+json")
            .withConnectionTimeoutMs (timeoutMs)
            .withNumRedirectsToFollow (5)
            .withStatusCode (&statusCode));
}
} // namespace

UpdateManager::UpdateManager (juce::String current, juce::String githubRepo)
    : currentVersion (std::move (current)), repo (std::move (githubRepo))
{
    // Remove installers left over from a previous update.
    juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWave-update").deleteRecursively();
}

UpdateManager::~UpdateManager()
{
    stopTimer();
    alive->store (false);
    pool.removeAllJobs (true, 3000);
}

void UpdateManager::setAutoCheck (bool enabled)
{
    autoCheck = enabled;
    if (enabled)
        startTimer (5000); // first check shortly after launch
    else
        stopTimer();
}

void UpdateManager::timerCallback()
{
    checkNow();
    startTimer (checkIntervalHours * 60 * 60 * 1000);
}

void UpdateManager::setState (State newState)
{
    state = newState;
    sendChangeMessage();
}

void UpdateManager::checkNow()
{
    if (state == State::checking || state == State::downloading || state == State::readyToInstall)
        return;

    error.clear();
    setState (State::checking);

    pool.addJob ([this, aliveFlag = alive, repoName = repo, current = currentVersion, beta = betaChannel]
    {
        Release found;
        std::vector<Release> older;
        juce::String err;
        State result = State::failed;

        int status = 0;
        auto stream = openUrl ("https://api.github.com/repos/" + repoName + "/releases?per_page=30", status, 15000);

        if (stream == nullptr)
        {
            err = "Couldn't reach GitHub. Check the internet connection.";
        }
        else if (status == 404)
        {
            result = State::upToDate; // no releases published yet
        }
        else if (status != 200)
        {
            err = "GitHub returned an error (HTTP " + juce::String (status) + ").";
        }
        else
        {
            // Every published release on this channel that has its installer and checksum.
            std::vector<std::pair<Version, Release>> releases;
            bool newerWithoutInstaller = false;
            juce::String newerVersion;
            const auto installed = Version::parse (current);

            const auto parsed = juce::JSON::parse (stream->readEntireStreamAsString());   // kept alive while the list is read
            if (auto* list = parsed.getArray())
            {
                for (const auto& json : *list)
                {
                    const bool prerelease = (bool) json["prerelease"];
                    if ((bool) json["draft"] || (prerelease && ! beta))
                        continue;
                    const auto version = Version::parse (json["tag_name"].toString());
                    if (! version.valid)
                        continue;

                    Release r;
                    r.version = version.toString();
                    r.pageUrl = json["html_url"].toString();
                    r.prerelease = prerelease;
                    if (auto* assets = json["assets"].getArray())
                        for (const auto& asset : *assets)
                        {
                            const auto name = asset["name"].toString();
                            const auto url = asset["browser_download_url"].toString();
                            if (name.endsWithIgnoreCase ("-Setup.exe"))
                            {
                                r.installerName = name;
                                r.installerUrl = url;
                            }
                            else if (name.endsWithIgnoreCase ("-Setup.exe.sha256"))
                            {
                                r.checksumUrl = url;
                            }
                        }

                    if (r.installerUrl.isNotEmpty() && r.checksumUrl.isNotEmpty())
                        releases.emplace_back (version, r);
                    else if (version > installed)
                    {
                        newerWithoutInstaller = true;   // CI is still building it
                        newerVersion = r.version;
                    }
                }
            }

            std::sort (releases.begin(), releases.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
            for (const auto& [version, r] : releases)
                if (installed > version && older.size() < 10)
                    older.push_back (r);

            if (! releases.empty() && releases.front().first > installed)
            {
                found = releases.front().second;
                result = State::available;
            }
            else if (newerWithoutInstaller)
            {
                err = "PointWave " + newerVersion + " is out, but its installer isn't attached yet.";
            }
            else
            {
                result = State::upToDate;
            }
        }

        juce::MessageManager::callAsync ([this, aliveFlag, result, found, err, older]
        {
            if (aliveFlag->load())
                finishCheck (result, found, err, older);
        });
    });
}

void UpdateManager::finishCheck (State newState, Release newRelease, juce::String newError, std::vector<Release> newEarlier)
{
    lastChecked = juce::Time::getCurrentTime();
    if (newState == State::available)
        release = std::move (newRelease);
    error = std::move (newError);
    if (newState != State::failed)
        earlier = std::move (newEarlier);
    setState (newState);
}

void UpdateManager::installRelease (const Release& chosen)
{
    if (state == State::checking || state == State::downloading || state == State::readyToInstall)
        return;
    release = chosen;
    state = State::available;
    startDownload();
}

void UpdateManager::startDownload()
{
    if (state != State::available)
        return;

    progress = 0.0f;
    error.clear();
    setState (State::downloading);

    auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWave-update");
    installerFile = folder.getChildFile (release.installerName);

    pool.addJob ([this, aliveFlag = alive, rel = release, target = installerFile, folder]
    {
        auto fail = [&] (const juce::String& message)
        {
            target.deleteFile();
            juce::MessageManager::callAsync ([this, aliveFlag, message]
            {
                if (aliveFlag->load())
                    finishDownload (false, message);
            });
        };

        folder.createDirectory();
        target.deleteFile();

        // 1. The installer
        int status = 0;
        auto stream = openUrl (rel.installerUrl, status, 20000);
        if (stream == nullptr || status != 200)
            return fail ("The download failed (HTTP " + juce::String (status) + ").");

        {
            juce::FileOutputStream out (target);
            if (! out.openedOk())
                return fail ("Couldn't save the download to " + folder.getFullPathName());

            const auto total = stream->getTotalLength();
            juce::int64 done = 0;
            juce::HeapBlock<char> buffer (64 * 1024);

            while (! stream->isExhausted())
            {
                if (! aliveFlag->load())
                    return;

                const auto n = stream->read (buffer, 64 * 1024);
                if (n < 0)
                    return fail ("The download was interrupted.");
                if (n == 0)
                    break;

                out.write (buffer, (size_t) n);
                done += n;
                if (total > 0)
                    progress = (float) done / (float) total;
            }

            out.flush();
            if (total > 0 && done != total)
                return fail ("The download was incomplete.");
        }

        // 2. Its published checksum, to make sure the file is intact
        status = 0;
        auto sumStream = openUrl (rel.checksumUrl, status, 15000);
        if (sumStream == nullptr || status != 200)
            return fail ("Couldn't download the installer's checksum.");

        const auto expected = juce::StringArray::fromTokens (sumStream->readEntireStreamAsString(), true)[0];
        const auto actual = juce::SHA256 (target).toHexString();

        if (expected.isEmpty() || ! actual.equalsIgnoreCase (expected))
            return fail ("The downloaded installer failed its integrity check.");

        juce::MessageManager::callAsync ([this, aliveFlag]
        {
            if (aliveFlag->load())
                finishDownload (true, {});
        });
    });
}

void UpdateManager::finishDownload (bool ok, juce::String newError)
{
    progress = ok ? 1.0f : 0.0f;
    error = std::move (newError);
    setState (ok ? State::readyToInstall : State::failed);
}

void UpdateManager::installAndRestart()
{
    if (state != State::readyToInstall || ! installerFile.existsAsFile())
        return;

#if JUCE_WINDOWS
    // Inno Setup: install silently, close PointWave if needed, then /RELAUNCH it.
    if (installerFile.startAsProcess ("/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS /RELAUNCH"))
    {
        juce::JUCEApplicationBase::quit();
        return;
    }
    error = "Couldn't start the installer.";
#else
    error = "Automatic install isn't supported on this platform yet.";
#endif
    setState (State::failed);
}
} // namespace pointwave
