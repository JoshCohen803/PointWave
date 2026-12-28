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

    // Multitrack clips and projects (6.4)
    clipSplit,
    clipTrimStartToCursor,
    clipTrimEndToCursor,
    clipProperties,
    clipMute,
    clipLock,
    clipNormalize,
    clipDuplicate,
    clipInsertFile,
    fileNewSession,

    // Moving around and clip volume points (6.5)
    navNextEdge,
    navPreviousEdge,
    navTrackUp,
    navTrackDown,
    navCursorLeft,
    navCursorRight,
    clipNudgeLeft,
    clipNudgeRight,
    viewTallerTracks,
    viewShorterTracks,
    clipClearEnvelope,

    // Recording (6.8)
    transportRecord,

    // Keyboard shortcuts (6.9)
    helpKeyboardShortcuts,
    // Markers (6.10)
    markerAdd,
    markerNext,
    markerPrevious,
    markerRename,
    markerDelete,
    markerDeleteAll,
    markerAddAtSilences,
    editSelectNextSilence,
    editSelectSilences,
    editInvertSelection,
    viewMarkers,
    // Crash reports (6.14)
    helpReportProblem,
    helpShortcutCard,
    helpUserGuide,
    // Project tabs (6.26)
    fileCloseProject,
    viewNextProject,
    viewPreviousProject,
    // Record to a new file even with a file open (6.30)
    transportRecordNewFile,
};

// Effects > (built-in effect N) is effectBase + N (index into builtInEffects()).
constexpr int effectBase = 0x3000;
// File > Recent Projects > (N) is recentSessionBase + N.
constexpr int recentSessionBase = 0x7000;
// File > Render Preset > (N) is renderPresetBase + N (an action that can go on a key).
constexpr int renderPresetBase = 0x7100;
constexpr int maxRenderPresets = 64;
// Go to marker N (keys 1-9, as in Reaper) is markerGotoBase + N - 1.
constexpr int markerGotoBase = 0x7200;
constexpr int maxMarkerGoto = 9;
} // namespace pointwave
