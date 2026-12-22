#include "ui/UpdateBar.h"

namespace pointwave
{
UpdateBar::UpdateBar (UpdateManager& manager) : updates (manager)
{
    for (auto* b : std::initializer_list<juce::Button*> { &primary, &secondary, &close })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        addChildComponent (b);
    }

    close.setTooltip ("Hide");
    close.onClick = [this]
    {
        dismissedVersion = updates.getRelease().version;
        showErrors = false;
        if (onDismiss != nullptr)
            onDismiss();
    };
}

bool UpdateBar::refresh (bool isPlaying, bool hasUnsavedChanges)
{
    const bool wasVisible = isVisible();
    const auto& rel = updates.getRelease();
    bool show = false;
    bool showPrimary = false, showSecondary = false, showClose = true;

    switch (updates.getState())
    {
        case UpdateManager::State::available:
            show = rel.version != dismissedVersion || installRequested;
            installRequested = false;
            message = "PointWave " + rel.version + " is available. You have " + updates.getCurrentVersion() + ".";
            primary.setButtonText ("Update now");
            primary.onClick = [this]
            {
                installRequested = true;
                showErrors = true;
                updates.startDownload();
            };
            secondary.setButtonText ("What's new");
            secondary.onClick = [this] { juce::URL (updates.getRelease().pageUrl).launchInDefaultBrowser(); };
            showPrimary = showSecondary = true;
            break;

        case UpdateManager::State::downloading:
            show = true;   // only a click (Update now, or going back to an earlier version) starts a download
            message = "Downloading PointWave " + rel.version + "...  "
                    + juce::String (juce::roundToInt (updates.getDownloadProgress() * 100.0f)) + "%";
            showClose = false;
            break;

        case UpdateManager::State::readyToInstall:
            show = true;
            if (isPlaying)
                message = "PointWave " + rel.version + " is ready. It will install when playback stops.";
            else if (hasUnsavedChanges)
                message = "PointWave " + rel.version + " is ready. It will install once your changes are saved (or the edited files are closed).";
            else
                message = "Installing PointWave " + rel.version + ". PointWave will restart...";
            showClose = false;
            break;

        case UpdateManager::State::failed:
            show = showErrors;
            message = "Update failed: " + updates.getError();
            primary.setButtonText ("Try again");
            primary.onClick = [this] { updates.checkNow(); };
            showPrimary = true;
            break;

        case UpdateManager::State::idle:
        case UpdateManager::State::checking:
        case UpdateManager::State::upToDate:
            break;
    }

    primary.setVisible (showPrimary);
    secondary.setVisible (showSecondary);
    close.setVisible (showClose);
    setVisible (show);
    resized();
    repaint();

    return wasVisible != show;
}

void UpdateBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::infoBarFill);
    g.setColour (theme::infoBarEdge);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    auto r = getLocalBounds().reduced (12, 0);

    // Info glyph
    auto glyph = r.removeFromLeft (16).withSizeKeepingCentre (16, 16).toFloat();
    g.setColour (theme::infoGlyph);
    g.fillEllipse (glyph);
    g.setColour (theme::infoBarFill);
    g.setFont (theme::uiFont (11.0f, true));
    g.drawText ("i", glyph, juce::Justification::centred);

    r.removeFromLeft (8);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (13.0f));
    g.drawText (message, r, juce::Justification::centredLeft, true);
}

void UpdateBar::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    if (close.isVisible())
        close.setBounds (r.removeFromRight (r.getHeight()));
    r.removeFromRight (6);
    if (secondary.isVisible())
    {
        secondary.setBounds (r.removeFromRight (100));
        r.removeFromRight (6);
    }
    if (primary.isVisible())
        primary.setBounds (r.removeFromRight (100));
}
} // namespace pointwave
