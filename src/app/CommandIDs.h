#pragma once

namespace pointwave
{
// Application commands. Each one is a menu item and/or a keyboard shortcut;
// the shortcuts are assigned in MainComponent::getCommandInfo.
enum CommandIDs : int
{
    fileOpen = 0x2000,
    fileClose,
    fileSave,
    fileSaveAs,
    fileNext,
    filePrevious,

    editUndo,
    editRedo,
    editCut,
    editCopy,
    editPaste,
    editDelete,
    editTrim,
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
    viewMultitrack,
    multitrackSend,
    fileExportMixdown,
    fileOpenSession,
    fileSaveSession,
    fileSaveSessionAs,
    fileRender,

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

    viewEnvelope,
    editApplyEnvelope,
    editClearEnvelope,

    helpCheckForUpdates,
    helpAbout,
};

// Effects > (built-in effect N) is effectBase + N (index into builtInEffects()).
constexpr int effectBase = 0x3000;
} // namespace pointwave
