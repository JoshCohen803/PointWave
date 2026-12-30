#pragma once

#include "audio/AudioDocument.h"
#include "edit/Silence.h"
#include "audio/AudioWriter.h"
#include "effects/Effect.h"
#include "plugins/PluginHost.h"
#include "audio/PlaybackEngine.h"
#include "audio/Render.h"
#include "audio/RenderPresets.h"
#include "audio/Recorder.h"
#include "ui/RecordingPanel.h"
#include "ui/FileList.h"
#include "ui/MarkerPanel.h"
#include "ui/LevelMeter.h"
#include "ui/OutputPanel.h"
#include "ui/StatusBar.h"
#include "ui/Toolbar.h"
#include "ui/UpdateBar.h"
#include "update/UpdateManager.h"
#include "ui/WaveformView.h"
#include "ui/MultitrackView.h"
#include "ui/ProjectTabs.h"
#include "ui/Splitter.h"

namespace pointwave
{
class RenderDialog;
}

namespace pointwave
{
// The window's content: owns the open files, the playback engine and all panels,
// and handles the menu bar and every command.
class MainComponent final : public juce::Component,
                            public juce::MenuBarModel,
                            public juce::ApplicationCommandTarget,
                            public juce::FileDragAndDropTarget,
                            public juce::DragAndDropContainer,
                            private juce::Timer,
                            private juce::ChangeListener
{
public:
    void restoreKeyMappings();   // the keys the user set (Help > Keyboard Shortcuts); call after registering commands
    explicit MainComponent (juce::ApplicationCommandManager& commandManager);
    ~MainComponent() override;

    // Opens the files (or finds them if already open). activate: show the first one.
    std::vector<std::shared_ptr<AudioDocument>> openFiles (const juce::Array<juce::File>& files, bool activate = true);
    void saveSettings();

    // Asks about unsaved changes, then quits (or doesn't, if the user cancels).
    void requestQuit();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int menuIndex, const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override;
    void getAllCommands (juce::Array<juce::CommandID>& commands) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void audioDevicesChanged();
    juce::String missingOutput; // the chosen output device, while it isn't connected
    // Device watchdog (see checkAudioDevices): what is wrong with the output, if anything.
    void checkAudioDevices (double nowSeconds);
    juce::String outputSection() const;   // "Output: ..." in the status bar
    juce::String outputProblem;
    juce::uint64 lastOutputCallbacks = 0, lastInputCallbacks = 0;
    double outputHeardAt = 0.0, inputHeardAt = 0.0, lastDeviceRestart = 0.0;

    AudioDocument* activeDoc() const;
    bool hasReadyDoc() const;
    void setActive (int index);
    void closeActive();
    void requestClose (std::shared_ptr<AudioDocument> doc);
    // Several files (selected in Files): asks about each unsaved one in turn; Cancel stops there.
    void requestCloseFiles (std::vector<std::shared_ptr<AudioDocument>> files);
    void onLoadFinished (const std::shared_ptr<AudioDocument>& doc, LoadResult result);
    void startLoudnessAnalysis (const std::shared_ptr<AudioDocument>& doc);
    void showLoudnessStatistics();

    void showOpenDialog();
    void showAbout();

    void togglePlay();
    void startPlayback();
    void stopPlayback();
    void pausePlayback();
    void cursorToPlayhead();
    void jumpBy (double seconds);
    void goTo (juce::int64 sample);
    void selectAll();
    void selectNone();
    void updateLoopRegion();

    void updateLcd();
    void updateViewButtons();
    void updateStatus();
    void refreshUpdateBar();
    void showSettings (int tab = 0);
    void applyThemeColours (bool dark);
    void setDarkTheme (bool dark);

    // Editing and saving (MainComponentEditing.cpp)
    std::shared_ptr<AudioDocument> activeDocPtr() const;
    bool canEdit() const;
    void setDocumentData (AudioDocument& doc, std::shared_ptr<const AudioData> newData);
    void applyEdit (AudioDocument& doc, const juce::String& name, juce::int64 start, juce::int64 removeLength,
                    const juce::AudioBuffer<float>& insert, juce::int64 cursorAfter,
                    juce::int64 selStartAfter, juce::int64 selEndAfter, bool isProcessing,
                    const MarkerList* markersAfter = nullptr, const Envelope* envelopeAfter = nullptr);
    // Volume envelope (MainComponentEditing.cpp).
    // What playback hears: the envelope plus a pending gain-bar change (see AudioDocument).
    static std::shared_ptr<const Envelope> envelopeOf (const AudioDocument* d)
    {
        if (d != nullptr && d->hasSelectionGain())
            return std::make_shared<const Envelope> (d->heardEnvelope());
        return savedEnvelopeOf (d);
    }
    // What is saved and rendered: the file's own envelope only.
    static std::shared_ptr<const Envelope> savedEnvelopeOf (const AudioDocument* d)
    {
        return d != nullptr && ! d->envelope.isEmpty() ? std::make_shared<const Envelope> (d->envelope) : nullptr;
    }
    void publishEnvelope();
    void envelopeStateChanged (AudioDocument&);
    void pushEnvelopeEdit (AudioDocument&, const juce::String& name, const Envelope& before);

    // Markers (MainComponentMarkers.cpp)
    MarkerList* activeMarkers();
    double markerRate() const;
    juce::int64 markerLength();
    juce::int64 markerCursor();
    void goToMarkerPosition (juce::int64 position);
    void changeMarkers (const juce::String& name, const std::function<void (MarkerList&)>& change);
    void pushMarkerEdit (AudioDocument&, const juce::String& name, const MarkerList& before);
    void markersChanged (AudioDocument&);
    void markersChanged();
    void addMarker();
    void selectNextSilence();
    void selectSilences();
    void invertSelection();
    void addMarkersAtSilences();
    const std::vector<SilenceRange>& silencesOf (const AudioDocument& doc, double minSeconds);
    std::vector<SilenceRange> silenceCache;
    const AudioData* silenceCacheData = nullptr;
    double silenceCacheMin = 0.0;
    void jumpToMarker (bool forward);
    void goToMarker (int index);
    int markerAtCursor();
    void renameMarker (int index);
    void deleteMarker (int index);
    void deleteAllMarkers();
    void showMarkerPanel (bool show);
    void setupMarkers();

    // Autosave and crash recovery (MainComponentRecovery.cpp)
    static juce::File recoveryFolder();
    void startRecovery();
    void recoverWork();
    void finishRecoveredFile (AudioDocument&);
    void beginAutosave();
    void autosaveTick();
    void writeRecoveryManifest();
    void showReportProblem();
public:
    void endAutosave();
private:
    struct RecoveredFile
    {
        juce::File original;
        bool untitled = false;
        juce::String formatName;
        int bitsPerSample = 24;
        juce::int64 cursor = 0;
        Envelope envelope;
    };
    std::map<AudioDocument*, RecoveredFile> recovering;
    bool autosaveReady = false, autosaveNow = false;
    double lastAutosaveMs = 0.0;
    int autosavedSessionVersion = -1;
    void clearEnvelope();
    void applyEnvelopeToAudio();
    // Recording (MainComponentRecord.cpp).
    void toggleRecording();
    void startRecording (bool toNewFile = false);
    void stopRecording();
    void updateRecording();
    struct ActiveTake
    {
        int track = -1;   // multitrack track, or -1 (Waveform view: a new file)
        juce::File file;
    };
    std::vector<ActiveTake> activeTakes;
    double recordStartSeconds = 0.0;
    bool recordStartKnown = false;
    // Recording into an open file (Waveform view): with a selection the take replaces it (punch-in);
    // without one it is inserted at the cursor (punchInsert, like ocenaudio).
    std::shared_ptr<AudioDocument> punchDoc;
    bool punchInsert = false;
    // Multitrack: the track Record armed by itself (none were armed); disarmed again when it stops.
    int autoArmedTrack = -1;
    juce::int64 punchStart = 0, punchEnd = 0;
    double punchTakeStart = -1.0;   // file position of the take's first sample, once known
    bool stoppingRecording = false;
    void applyPunchIn (AudioDocument&, const juce::File& take);
    // File > Render (MainComponentRender.cpp).
    void showRenderDialog (int presetIndex = -1);   // presetIndex: start from that render preset
    void renderPresetsChanged (const std::vector<RenderPreset>&);
    void showKeyboardShortcuts();
    void saveKeyMappings();
    void startRender (RenderSettings settings, juce::File target, RenderDialog* window);
    bool rendering = false;
    RenderProgress renderSteps;                       // read by the Render window and the status bar
    std::atomic<bool> renderCancelled { false };
    juce::Component::SafePointer<RenderDialog> renderDialog;
    juce::String renderName;

    void undo();
    void redo();
    void copySelection();
    void cutSelection();
    void paste();
    void deleteSelection();
    void trimToSelection();
    void showEffect (int effectIndex);
    void runEffect (int effectIndex, const ParamValues& values, bool rememberValues = true);   // rememberValues: as the dialog's next defaults
    void startPreview (int effectIndex, const ParamValues& values);
    void stopPreview();
    ParamValues loadEffectValues (const Effect& fx);
    void saveEffectValues (const Effect& fx, const ParamValues& values);
    void showEditError (const juce::String& message);

    // VST3 plug-ins (MainComponentPlugins.cpp)
    void showPluginEffect (const juce::PluginDescription& description);
    void runPluginEffect (std::shared_ptr<juce::AudioPluginInstance> plugin, const juce::PluginDescription& description);
    void addPluginMenu (juce::PopupMenu& menu);

    // Multitrack (MainComponentMultitrack.cpp)
    void setupMultitrack();
    void setMultitrackMode (bool on);
    double sessionRate() const;
    void pushSessionUndo (const juce::String& name);
    void undoSession();
    void redoSession();
    void sessionEdited();
    void addClip (const AudioDocument& doc, int track, double start, bool replaceUnder = false);   // replaceUnder: a recorded take (punch-in)
    void addClip (Clip clip, int track, bool replaceUnder = false);
    void openSession (const juce::File& file, std::function<void()> afterOpen = nullptr);
    void saveSession (bool askForName, std::function<void (bool)> onDone = {});
    bool isSessionModified() const;
    void addPendingClips (const std::shared_ptr<AudioDocument>& doc);
    void sendToMultitrack();
    void deleteSelectedClip();
    void exportMixdown();
    void startMultitrackPlayback();
    void multitrackGoTo (double seconds);
    void updateMultitrackLcd();
    void updateMultitrackStatus (juce::StringArray& sections);

    // Clip editing and projects (MainComponentClips.cpp)
    Clip* selectedClip();
    // Applies change to every selected clip (one undo step).
    void editSelectedClip (const juce::String& actionName, const std::function<void (Clip&)>& change);
    juce::String clipAction (const juce::String& verb) const; // "Mute Clip" or "Mute Clips"
    void selectClipsById (const std::vector<std::uint64_t>& ids);
    bool clearTimeRangeOfClips (const juce::String& actionName); // delete the range from the selected (or all unlocked) clips
    void copyTimeRange();
    void reselectClip (int track, const Clip& clip);
    void splitClipsAt (double seconds);
    void trimSelectedClipToCursor (bool start);
    void showClipProperties();
    void duplicateSelectedClip();
    void copySelectedClip (bool cut);
    void pasteClip();
    void insertFileAtCursor();
    void showClipMenu (MultitrackView::ClipRef clip, double seconds);
    void newSession();
    void resetSession();
    // Project tabs: several multitrack projects open at once. The active one lives in the
    // session members above; the others wait in projects[] (projects[activeProject] is empty).
    void addProject();
    void switchProject (int index);
    void closeProject (int index);
    void refreshProjectTabs();
    bool canSwitchProject();
    juce::String projectName() const;
    void addRecentSession (const juce::File& file);
    void addRecentSessionsMenu (juce::PopupMenu& menu);
    // Copied clips: their track relative to the first one and their start relative to the earliest.
    struct ClipboardClip { int trackOffset = 0; Clip clip; };
    std::vector<ClipboardClip> clipClipboard;
    void navigate (juce::CommandID command, bool bigStep);

    void save (std::shared_ptr<AudioDocument> doc, std::function<void (bool)> onDone = {});
    void saveAs (std::shared_ptr<AudioDocument> doc, std::function<void (bool)> onDone = {});
    void startSave (std::shared_ptr<AudioDocument> doc, juce::File target, SaveOptions options,
                    std::function<void (bool)> onDone);
    void confirmClose (std::shared_ptr<AudioDocument> doc, std::function<void (bool)> proceed);
    void closeDocument (const std::shared_ptr<AudioDocument>& doc);
    bool anyUnsaved() const;

    struct Clipboard
    {
        juce::AudioBuffer<float> audio;
        double sampleRate = 44100.0;
    };
    std::optional<Clipboard> clipboard;
    std::unique_ptr<juce::AlertWindow> dialog;
    juce::Component::SafePointer<juce::DialogWindow> effectWindow;
    bool previewing = false;
    bool pluginPreview = false;
    std::unique_ptr<PluginHost> pluginHost;
    juce::Array<juce::PluginDescription> menuPlugins;
    static constexpr int pluginScanMenuItem = 0x5fff, pluginMenuBase = 0x6000;
    juce::int64 previewOffset = 0;

    juce::ApplicationCommandManager& commands;
    juce::ApplicationProperties appProperties;
    juce::AudioFormatManager formatManager;
    PlaybackEngine engine;
    Recorder recorder;
    RecordingPanel recordingPanel { recorder };
    UpdateManager updates { POINTWAVE_VERSION, POINTWAVE_GITHUB_REPO };

    std::vector<std::shared_ptr<AudioDocument>> docs;
    int active = -1;

    Toolbar toolbar;
    UpdateBar updateBar { updates };
    FileList fileList { docs };
    MarkerPanel markerPanel;
    bool markerPanelShown = false, markerPanelClosedByUser = false;
    WaveformView waveform;
    Session session;
    MultitrackView multitrackView { session };
    bool multitrack = false;
    struct SessionStep
    {
        Session state;
        juce::String name;
    };
    std::vector<SessionStep> sessionUndo, sessionRedo;
    struct PendingClip
    {
        std::weak_ptr<AudioDocument> doc; // still loading
        int track = -1;
        double start = 0.0;
        bool replaceUnder = false;
    };
    std::vector<PendingClip> pendingClips;
    bool sessionDiscardConfirmed = false;
    juce::File sessionFile;              // where the session was last saved or opened from
    int sessionVersion = 0, sessionSavedVersion = 0;
    juce::String untitledProjectName { "Project 1" };
    int nextUntitledProject = 2;
    struct ProjectTab
    {
        Session session;
        std::vector<SessionStep> undo, redo;
        std::vector<PendingClip> pending;
        bool discardConfirmed = false;
        juce::File file;
        int version = 0, savedVersion = 0, autosaved = -1;
        juce::String untitledName;
        MultitrackView::ViewState view;
        bool isModified() const { return session.hasClips() && version != savedVersion; }
    };
    std::vector<ProjectTab> projects = std::vector<ProjectTab> (1);
    int activeProject = 0;
    ProjectTabs projectTabs;
    void stashProject (ProjectTab& tab);
    void restoreProject (ProjectTab& tab);
    LevelMeter meter;
    OutputPanel outputPanel;

    // Panel sizes the user dragged (pixels; < 0: the default). Saved in the settings.
    Splitter filesSplitter { true }, sideSplitter { true }, outputSplitter { false };
    int filesWidth = -1, sideWidth = -1, outputHeight = -1;
    int dragBase = 0;
    void setupSplitters();
    StatusBar statusBar;
    juce::TooltipWindow tooltips { this, 600 };

    std::unique_ptr<juce::FileChooser> chooser;
    bool loopOn = false;
    bool dragOver = false;
    juce::int64 playEnd = 0;
    // The file playing in Waveform view. It keeps playing when another file is shown; playingOther()
    // is true then, and the shown file is treated as stopped.
    std::shared_ptr<AudioDocument> playingDoc;
    bool playingOther() const;
    double lastTimerSeconds = 0.0;

    std::atomic<bool> shuttingDown { false };
    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withNumberOfThreads (2) }; // keep last: destroyed first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
} // namespace pointwave
