#pragma once

namespace pointwave
{
// Application commands. Each one is a menu item and/or a keyboard shortcut;
// the shortcuts are assigned in MainComponent::getCommandInfo.
enum CommandIDs : int
{
    fileOpen = 0x2000,
    fileClose,
    fileNext,
    filePrevious,

    editSelectAll,
    editSelectNone,
    editSettings,

    viewZoomIn,
    viewZoomOut,
    viewZoomFit,
    viewZoomSelection,
    viewPageBack,
    viewPageForward,
    viewWaveform,
    viewSpectrogram,
    viewDarkTheme,

    transportPlayStop,
    transportStop,
    transportPause,
    transportCursorToPlayhead,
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
