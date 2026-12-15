#pragma once

namespace pointwave
{
// Application commands. Each one is a menu item and/or a keyboard shortcut;
// the shortcuts are assigned in MainComponent::getCommandInfo.
enum CommandIDs : int
{
    fileOpen = 0x2000,
    fileClose,

    editSelectAll,
    editSelectNone,
    editSettings,

    viewZoomIn,
    viewZoomOut,
    viewZoomFit,
    viewSpectrogram,
    viewDarkTheme,

    transportPlayStop,
    transportStop,
    transportRewind,
    transportFastForward,
    transportGoToStart,
    transportGoToEnd,
    transportLoop,

    analyzeLoudness,

    helpCheckForUpdates,
    helpAbout,
};
} // namespace pointwave
