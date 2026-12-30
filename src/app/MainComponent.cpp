#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "app/CrashLog.h"
#include "app/ShortcutCard.h"
#include "app/UserGuide.h"
#include "app/SettingsComponent.h"
#include "util/TimeFormat.h"
#include "platform/NativeWindow.h"
#include "ui/PointWaveLookAndFeel.h"
#include "multitrack/SessionFile.h"

namespace pointwave
{
namespace
{
constexpr double jumpSeconds = 5.0;

// A greyed-out menu entry for a feature that hasn't been built yet.
void addPlaceholder (juce::PopupMenu& menu, const juce::String& text, const juce::String& shortcut = {})
{
    juce::PopupMenu::Item item (text);
    item.isEnabled = false;
    item.shortcutKeyDescription = shortcut;
    menu.addItem (std::move (item));
}

juce::String channelDescription (int numChannels)
{
    switch (numChannels)
    {
        case 1:  return "Mono";
        case 2:  return "Stereo";
        default: return juce::String (numChannels) + " channels";
    }
}
} // namespace

MainComponent::MainComponent (juce::ApplicationCommandManager& commandManager)
    : commands (commandManager)
{
    juce::PropertiesFile::Options options;
    options.applicationName = "PointWave";
    options.filenameSuffix = ".settings";
    options.folderName = "PointWave";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    formatManager.registerBasicFormats();
    pluginHost = std::make_unique<PluginHost> (*appProperties.getUserSettings());

    auto savedDevice = appProperties.getUserSettings()->getXmlValue ("audioDevice");
    engine.initialise (savedDevice.get());
    engine.getDeviceManager().addChangeListener (this);
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->audioDevicesChanged(); });

    // PointWave.exe --test-device-loss: close the output 6 s after starting, the way a device that
    // dies looks to the app, to check the watchdog pauses playback and reopens it.
    if (juce::JUCEApplication::getCommandLineParameters().contains ("--test-device-loss"))
        juce::Timer::callAfterDelay (6000, [safe = juce::Component::SafePointer<MainComponent> (this)]
        {
            if (safe != nullptr)
                safe->engine.getDeviceManager().closeAudioDevice();
        });

    addAndMakeVisible (toolbar);
    addAndMakeVisible (fileList);
    addAndMakeVisible (waveform);
    addChildComponent (recordingPanel);
    addAndMakeVisible (meter);
    addAndMakeVisible (outputPanel);
    addAndMakeVisible (statusBar);

    auto bind = [this] (juce::Button& b, juce::CommandID id) { b.onClick = [this, id] { commands.invokeDirectly (id, true); }; };
    bind (toolbar.open, CommandIDs::fileOpen);
    bind (toolbar.save, CommandIDs::fileSave);
    bind (toolbar.render, CommandIDs::fileRender);
    bind (toolbar.undo, CommandIDs::editUndo);
    bind (toolbar.envelope, CommandIDs::viewEnvelope);
    bind (toolbar.redo, CommandIDs::editRedo);
    bind (toolbar.toStart, CommandIDs::transportGoToStart);
    bind (toolbar.rewind, CommandIDs::transportRewind);
    bind (toolbar.play, CommandIDs::transportPlayStop);
    bind (toolbar.record, CommandIDs::transportRecord);
    bind (toolbar.stop, CommandIDs::transportStop);
    bind (toolbar.fastForward, CommandIDs::transportFastForward);
    bind (toolbar.toEnd, CommandIDs::transportGoToEnd);
    bind (toolbar.loop, CommandIDs::transportLoop);
    bind (toolbar.zoomIn, CommandIDs::viewZoomIn);
    bind (toolbar.zoomOut, CommandIDs::viewZoomOut);
    bind (toolbar.zoomFit, CommandIDs::viewZoomFit);
    bind (toolbar.settings, CommandIDs::editSettings);
    toolbar.waveformMode.onClick = [this] { commands.invokeDirectly (CommandIDs::viewWaveform, true); };
    toolbar.spectrogramMode.onClick = [this]
    {
        if (multitrack || ! waveform.isSpectrogram())
            commands.invokeDirectly (CommandIDs::viewSpectrogram, true);
        updateViewButtons();
    };
    toolbar.multitrackMode.onClick = [this] { setMultitrackMode (true); };

    fileList.onSelect = [this] (int index) { setActive (index); };
    fileList.onAdd = [this] { commands.invokeDirectly (CommandIDs::fileOpen, true); };
    fileList.onClose = [this] (int index)
    {
        if (juce::isPositiveAndBelow (index, (int) docs.size()))
            requestClose (docs[(size_t) index]);
    };
    fileList.onCloseMany = [this] (std::vector<int> rows)
    {
        std::vector<std::shared_ptr<AudioDocument>> files;
        for (auto row : rows)
            if (juce::isPositiveAndBelow (row, (int) docs.size()))
                files.push_back (docs[(size_t) row]);
        requestCloseFiles (std::move (files));
    };

    waveform.onCursorSet = [this] (juce::int64 sample)
    {
        publishEnvelope();   // clicking clears the selection, and any gain-bar change with it
        if (engine.isPlaying() && ! playingOther())
        {
            // Clicking while playing jumps playback there, like ocenaudio.
            playEnd = activeDoc()->getNumSamples();
            updateLoopRegion();
            engine.play (sample, playEnd);
        }
        updateLoopRegion();
        updateLcd();
    };
    waveform.onSelectionChanged = [this]
    {
        updateLoopRegion();
        updateLcd();
        updateStatus();
        publishEnvelope();   // a gain-bar change for the old selection no longer counts
    };

    // The volume bar over the selection: heard live through the envelope, applied as Gain.
    waveform.canAdjustSelection = [this] { return canEdit() && ! recorder.isRecording(); };
    waveform.onSelectionGain = [this] (float db)
    {
        if (auto* doc = activeDoc(); doc != nullptr && doc->hasSelection())
        {
            doc->setSelectionGain (db);
            publishEnvelope();
            waveform.repaint();
        }
    };
    waveform.onSelectionGainCancel = [this]
    {
        if (auto* doc = activeDoc())
        {
            doc->clearSelectionGain();
            publishEnvelope();
            waveform.repaint();
        }
    };
    waveform.onSelectionGainApply = [this]
    {
        auto* doc = activeDoc();
        if (doc == nullptr)
            return;
        const auto db = doc->hasSelectionGain() ? doc->selectionGainDb : 0.0f;
        doc->clearSelectionGain();
        publishEnvelope();
        waveform.repaint();
        if (std::abs (db) < 0.05f)
            return;
        const auto& effects = builtInEffects();
        for (size_t i = 0; i < effects.size(); ++i)
            if (effects[i] != nullptr && effects[i]->getName() == "Gain")
            {
                runEffect ((int) i, { { "gain", db } }, false);
                return;
            }
    };
    waveform.onEnvelopeChanging = [this] { publishEnvelope(); };
    waveform.onEnvelopeEdited = [this] (const juce::String& name, const Envelope& before)
    {
        if (auto* doc = activeDoc())
            pushEnvelopeEdit (*doc, name, before);
    };

    waveform.setSpectrogram (appProperties.getUserSettings()->getBoolValue ("spectrogram", false));
    applyThemeColours (appProperties.getUserSettings()->getBoolValue ("darkTheme", true));
    AppearanceSettingsPage::applySavedScale (*appProperties.getUserSettings());

    // Playback volume and speed (volume is remembered; speed always starts at 1x).
    outputPanel.onVolumeChange = [this] (double dB)
    {
        engine.setVolume (OutputPanel::gainForDb (dB));
        appProperties.getUserSettings()->setValue ("playbackVolumeDb", dB);
    };
    outputPanel.onSpeedChange = [this] (double x) { engine.setSpeed (x); updateLcd(); };
    outputPanel.setVolumeDb (appProperties.getUserSettings()->getDoubleValue ("playbackVolumeDb", 0.0));
    setupMultitrack();
    setupMarkers();
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->startRecovery(); });
    setupSplitters();

    addChildComponent (updateBar);
    updateBar.onDismiss = [this]
    {
        updateBar.setVisible (false);
        resized();
    };
    updates.addChangeListener (this);
    addDefaultRenderPresets (*appProperties.getUserSettings());
    updates.setAutoCheck (appProperties.getUserSettings()->getBoolValue ("autoCheckUpdates", true));

    setApplicationCommandManagerToWatch (&commands);
    setSize (1280, 800);

    updateStatus();
    updateLcd();
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    shuttingDown = true;
    stopPreview();
    engine.clearInsertAndWait(); // plug-in instances must go before the plug-in host
    loader.removeAllJobs (true, 10000);
    stopTimer();
    endAutosave(); // a clean exit: nothing to recover
    updates.removeChangeListener (this);
    engine.getDeviceManager().removeChangeListener (this);
    setApplicationCommandManagerToWatch (nullptr);
}

void MainComponent::saveSettings()
{
    // While the chosen output is unplugged, keep it as the choice (not the stand-in).
    if (missingOutput.isEmpty())
        if (auto xml = engine.getDeviceManager().createStateXml())
            appProperties.getUserSettings()->setValue ("audioDevice", xml.get());
    appProperties.saveIfNeeded();
}

// --- Layout --------------------------------------------------------------------------

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (theme::windowBg);
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    if (dragOver)
    {
        g.setColour (theme::accent);
        g.drawRect (getLocalBounds(), 3);
    }
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    toolbar.setBounds (r.removeFromTop (Toolbar::preferredHeight));
    if (updateBar.isVisible())
        updateBar.setBounds (r.removeFromTop (40).reduced (10, 2));
    statusBar.setBounds (r.removeFromBottom (StatusBar::preferredHeight));

    // Cards on the window background, with even gutters.
    r.reduce (10, 2);
    // Panel sizes can be dragged (the gutters are splitters); keep the workspace usable.
    const int filesW = juce::jlimit (180, juce::jmax (180, r.getWidth() * 45 / 100), filesWidth > 0 ? filesWidth : juce::jlimit (250, 340, getWidth() / 5));
    {
        auto column = r.removeFromLeft (filesW);
        if (markerPanelShown)
        {
            markerPanel.setBounds (column.removeFromBottom (juce::jlimit (150, juce::jmax (150, column.getHeight() - 200), column.getHeight() * 2 / 5)));
            column.removeFromBottom (10);
        }
        fileList.setBounds (column);
    }
    filesSplitter.setBounds (r.removeFromLeft (10));
    const int sideW = juce::jlimit (130, juce::jmax (130, juce::jmin (420, r.getWidth() - 400)), sideWidth > 0 ? sideWidth : 164);
    auto side = r.removeFromRight (sideW);
    const int outputH = juce::jlimit (OutputPanel::preferredHeight, juce::jmax (OutputPanel::preferredHeight, side.getHeight() - 150),
                                      outputHeight > 0 ? outputHeight : OutputPanel::preferredHeight);
    outputPanel.setBounds (side.removeFromBottom (outputH));
    outputSplitter.setBounds (side.removeFromBottom (10));
    meter.setBounds (side);
    sideSplitter.setBounds (r.removeFromRight (10));
    waveform.setBounds (r);
    {
        auto m = r;
        projectTabs.setBounds (m.removeFromTop (ProjectTabs::preferredHeight));
        multitrackView.setBounds (m);
    }
    recordingPanel.setBounds (r);
}

void MainComponent::updateViewButtons()
{
    toolbar.waveformMode.setToggleState (! multitrack && ! waveform.isSpectrogram(), juce::dontSendNotification);
    toolbar.spectrogramMode.setToggleState (! multitrack && waveform.isSpectrogram(), juce::dontSendNotification);
    toolbar.multitrackMode.setToggleState (multitrack, juce::dontSendNotification);
    toolbar.envelope.setToggleState (multitrack ? multitrackView.isEnvelopeMode() : waveform.isEnvelopeMode(), juce::dontSendNotification);

    // Toolbar buttons follow their commands' enabled state.
    auto commandEnabled = [this] (juce::CommandID id)
    {
        juce::ApplicationCommandInfo info (id);
        return commands.getTargetForCommand (id, info) != nullptr && (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
    };
    toolbar.save.setEnabled (commandEnabled (CommandIDs::fileSave));
    toolbar.render.setEnabled (commandEnabled (CommandIDs::fileRender));
    toolbar.undo.setEnabled (commandEnabled (CommandIDs::editUndo));
    toolbar.redo.setEnabled (commandEnabled (CommandIDs::editRedo));
    toolbar.play.setEnabled (commandEnabled (CommandIDs::transportPlayStop));
    for (auto* b : { &toolbar.toStart, &toolbar.rewind, &toolbar.fastForward, &toolbar.toEnd })
        b->setEnabled (commandEnabled (CommandIDs::transportGoToStart));
}

// --- Documents -----------------------------------------------------------------------

AudioDocument* MainComponent::activeDoc() const
{
    return juce::isPositiveAndBelow (active, (int) docs.size()) ? docs[(size_t) active].get() : nullptr;
}

bool MainComponent::hasReadyDoc() const
{
    auto* doc = activeDoc();
    return doc != nullptr && doc->isReady();
}

std::vector<std::shared_ptr<AudioDocument>> MainComponent::openFiles (const juce::Array<juce::File>& files, bool activate)
{
    std::vector<std::shared_ptr<AudioDocument>> opened;
    int firstIndex = -1;

    for (const auto& file : files)
    {
        if (! file.existsAsFile())
            continue;

        if (file.hasFileExtension (sessionExtension))
        {
            openSession (file);
            continue;
        }

        auto existing = std::find_if (docs.begin(), docs.end(), [&] (const auto& d) { return d->file == file; });
        if (existing != docs.end())
        {
            opened.push_back (*existing);
            if (firstIndex < 0)
                firstIndex = (int) std::distance (docs.begin(), existing);
            continue;
        }

        auto doc = std::make_shared<AudioDocument> (file);
        docs.push_back (doc);
        opened.push_back (doc);
        if (firstIndex < 0)
            firstIndex = (int) docs.size() - 1;

        juce::Component::SafePointer<MainComponent> safeThis (this);
        auto* cancelFlag = &shuttingDown;

        loader.addJob ([doc, safeThis, cancelFlag]
        {
            auto result = loadAudioFile (doc->file, doc->loadProgress, [cancelFlag] { return cancelFlag->load(); });

            if (! cancelFlag->load())
                juce::MessageManager::callAsync ([doc, safeThis, result]
                {
                    if (auto* self = safeThis.getComponent())
                        self->onLoadFinished (doc, result);
                });
        });
    }

    if (! files.isEmpty())
        appProperties.getUserSettings()->setValue ("lastFolder", files.getFirst().getParentDirectory().getFullPathName());

    fileList.refresh();
    if (firstIndex >= 0 && activate)
        setActive (firstIndex);
    return opened;
}

void MainComponent::onLoadFinished (const std::shared_ptr<AudioDocument>& doc, LoadResult result)
{
    doc->loading = false;

    if (result.data != nullptr)
    {
        doc->data = std::move (result.data);
        doc->formatName = result.formatName;
        doc->bitsPerSample = result.bitsPerSample;
        doc->isCompressed = result.isCompressed;
        doc->markers = std::move (result.markers);
        markerPanel.refresh();
        finishRecoveredFile (*doc);
        startLoudnessAnalysis (doc);
    }
    else
    {
        doc->error = result.error.isNotEmpty() ? result.error : juce::String ("Couldn't read the file");
        crashlog::logProblem ("Couldn't open " + doc->file.getFullPathName() + " (" + juce::String (doc->file.getSize()) + " bytes): "
                              + doc->error + (result.details.isNotEmpty() ? "\n" + result.details : juce::String()));
        crashlog::noteAction ("Open failed: " + doc->file.getFileName());
    }

    if (activeDoc() == doc.get())
    {
        if (! multitrack && ! playingOther()) // the mix, or another file, is playing
            engine.setSource (doc->data, envelopeOf (doc.get()));
        waveform.documentChanged();
        updateLoopRegion();
    }

    addPendingClips (doc); // dropped onto the multitrack view while loading

    fileList.refresh();
    commands.commandStatusChanged();
    updateStatus();
    updateLcd();
}

void MainComponent::startLoudnessAnalysis (const std::shared_ptr<AudioDocument>& doc)
{
    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* cancelFlag = &shuttingDown;
    auto data = doc->data;

    loader.addJob ([doc, data, safeThis, cancelFlag]
    {
        auto stats = analyseLoudness (data->buffer, data->sampleRate, 0, data->numSamples,
                                      [cancelFlag] { return cancelFlag->load(); });
        if (cancelFlag->load())
            return;

        juce::MessageManager::callAsync ([doc, data, safeThis, stats]
        {
            if (doc->data != data)
                return; // the audio was edited meanwhile; a newer analysis is on its way
            doc->loudness = stats;
            if (auto* self = safeThis.getComponent())
                self->updateStatus();
        });
    });
}

void MainComponent::showLoudnessStatistics()
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    auto show = [] (const juce::String& what, const LoudnessStats& s)
    {
        juce::String text;
        text << what << "\n\n"
             << "Integrated loudness:  " << formatLufs (s.integrated) << " LUFS\n"
             << "Loudness range:  " << juce::String (s.loudnessRange, 1) << " LU\n"
             << "True peak:  " << formatLufs (s.truePeak) << " dBTP\n"
             << "Max momentary:  " << formatLufs (s.maxMomentary) << " LUFS\n"
             << "Max short-term:  " << formatLufs (s.maxShortTerm) << " LUFS";

        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                                         .withIconType (juce::MessageBoxIconType::InfoIcon)
                                                         .withTitle ("Loudness Statistics")
                                                         .withMessage (text)
                                                         .withButton ("OK", 1),
                                                     nullptr);
    };

    const auto name = doc->file.getFileName();

    if (! doc->hasSelection())
    {
        if (doc->loudness.has_value())
            show (name + " (whole file)", *doc->loudness);
        else
            show (name + "\n\nStill measuring, try again in a moment.", {});
        return;
    }

    // Measure the selection in the background, then show it.
    const auto sr = doc->getSampleRate();
    const auto what = name + " (selection, " + formatTimeShort ((double) (doc->selEnd - doc->selStart) / sr, 3) + ")";
    auto data = doc->data;
    const auto start = doc->selStart, end = doc->selEnd;
    auto* cancelFlag = &shuttingDown;

    loader.addJob ([data, start, end, what, show, cancelFlag]
    {
        auto stats = analyseLoudness (data->buffer, data->sampleRate, start, end,
                                      [cancelFlag] { return cancelFlag->load(); });
        if (! cancelFlag->load())
            juce::MessageManager::callAsync ([what, stats, show] { show (what, stats); });
    });
}

void MainComponent::setActive (int index)
{
    if (multitrack)
        setMultitrackMode (false); // picking a file shows it

    // Switching files while one plays keeps it playing (Josh: look at or edit the next file while
    // this one is on air). Previews and recordings still stop.
    const bool keepPlaying = engine.isPlaying() && ! previewing && ! recorder.isRecording() && playingDoc != nullptr;
    if (engine.isPlaying() && ! keepPlaying)
        stopPlayback();

    active = juce::isPositiveAndBelow (index, (int) docs.size()) ? index : -1;
    markerPanel.refresh();
    auto doc = active >= 0 ? docs[(size_t) active] : nullptr;

    if (! keepPlaying || doc == playingDoc)
        engine.setSource (doc != nullptr ? doc->data : nullptr, envelopeOf (doc.get()));
    if (keepPlaying)
        waveform.setPlayhead (-1);
    waveform.setDocument (doc);
    fileList.setActiveIndex (active);
    meter.reset();

    updateLoopRegion();
    commands.commandStatusChanged();
    updateStatus();
    updateLcd();
}

bool MainComponent::playingOther() const
{
    return engine.isPlaying() && ! multitrack && ! previewing && playingDoc != nullptr && playingDoc.get() != activeDoc();
}

void MainComponent::closeActive()
{
    // With several files selected in Files, File > Close (Ctrl+W) closes them all (like ocenaudio).
    if (const auto rows = fileList.getSelectedRows(); rows.size() > 1)
    {
        std::vector<std::shared_ptr<AudioDocument>> files;
        for (auto row : rows)
            files.push_back (docs[(size_t) row]);
        requestCloseFiles (std::move (files));
        return;
    }
    requestClose (activeDocPtr());
}

void MainComponent::requestCloseFiles (std::vector<std::shared_ptr<AudioDocument>> files)
{
    // Files still saving stay open (closing them would lose the save).
    std::vector<juce::String> busy;
    while (! files.empty() && (files.front() == nullptr || files.front()->saving))
    {
        if (files.front() != nullptr)
            busy.push_back (files.front()->file.getFileName());
        files.erase (files.begin());
    }
    if (! busy.empty())
        showEditError ("Wait for " + busy.front() + " to finish saving.");
    if (files.empty())
        return;

    auto doc = files.front();
    files.erase (files.begin());
    juce::Component::SafePointer<MainComponent> safeThis (this);
    confirmClose (doc, [safeThis, doc, rest = std::move (files)] (bool ok)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr || ! ok)
            return;   // Cancel: the rest stay open
        self->closeDocument (doc);
        self->requestCloseFiles (rest);
    });
}

// Close one file, asking about unsaved changes first (File > Close, or its X in Files).
void MainComponent::requestClose (std::shared_ptr<AudioDocument> doc)
{
    if (doc == nullptr)
        return;

    if (doc->saving)
    {
        showEditError ("Wait for " + doc->file.getFileName() + " to finish saving.");
        return;
    }

    juce::Component::SafePointer<MainComponent> safeThis (this);
    confirmClose (doc, [safeThis, doc] (bool ok)
    {
        if (auto* self = safeThis.getComponent(); self != nullptr && ok)
            self->closeDocument (doc);
    });
}

void MainComponent::showOpenDialog()
{
    const auto lastFolder = appProperties.getUserSettings()->getValue ("lastFolder");
    const auto start = lastFolder.isNotEmpty() ? juce::File (lastFolder)
                                               : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    chooser = std::make_unique<juce::FileChooser> ("Open audio files", start, (formatManager.getWildcardForAllFormats() + ";" + extraAudioWildcard()) + ";*" + sessionExtension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc) { openFiles (fc.getResults()); });
}

// --- Transport -----------------------------------------------------------------------

void MainComponent::togglePlay()
{
    if (recorder.isRecording())
    {
        stopRecording();
        return;
    }
    if (engine.isPlaying())
        stopPlayback();
    else
        startPlayback();
}

void MainComponent::startPlayback()
{
    if (multitrack)
    {
        startMultitrackPlayback();
        return;
    }

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto n = doc->getNumSamples();
    juce::int64 from = doc->cursor;
    playEnd = n;

    if (doc->hasSelection())
    {
        // With a selection, play just the selection.
        from = doc->selStart;
        playEnd = doc->selEnd;
    }
    else if (from >= n)
    {
        from = doc->cursor = 0;
    }

    if (playingDoc != nullptr && playingDoc.get() != doc)
        engine.setSource (doc->data, envelopeOf (doc));
    playingDoc = activeDocPtr();
    updateLoopRegion();
    engine.play (from, playEnd);
    waveform.setPlayhead (from);
    updateStatus();
}

void MainComponent::stopPlayback()
{
    engine.stop();
    if (playingDoc != nullptr && playingDoc.get() != activeDoc() && ! multitrack)
    {
        auto* doc = activeDoc();
        engine.setSource (doc != nullptr ? doc->data : nullptr, envelopeOf (doc));
    }
    playingDoc = nullptr;
    waveform.setPlayhead (-1);
    multitrackView.setPlayhead (-1.0);
    updateStatus();
    updateLcd();
}

void MainComponent::pausePlayback()
{
    if (multitrack)
    {
        if (! engine.isPlaying())
            return;
        const auto seconds = (double) engine.getPosition() / sessionRate();
        stopPlayback();
        multitrackView.setCursor (juce::jmin (seconds, session.lengthSeconds()));
        multitrackView.ensureVisible (multitrackView.getCursor());
        updateLcd();
        return;
    }

    if (playingOther())
    {
        // Pausing the file playing in the background leaves its cursor where it stopped.
        auto other = playingDoc;
        const auto at = engine.getPosition();
        stopPlayback();
        other->clearSelection();
        other->cursor = juce::jlimit<juce::int64> (0, other->getNumSamples(), at);
        return;
    }

    auto* doc = activeDoc();
    if (doc == nullptr || ! engine.isPlaying())
        return;

    const auto pos = engine.getPosition();
    stopPlayback();
    doc->clearSelection();
    doc->cursor = juce::jlimit<juce::int64> (0, doc->getNumSamples(), pos);
    updateLoopRegion();
    waveform.ensureVisible (doc->cursor);
    updateLcd();
    updateStatus();
}

void MainComponent::cursorToPlayhead()
{
    if (multitrack)
    {
        if (engine.isPlaying())
            multitrackView.setCursor ((double) engine.getPosition() / sessionRate());
        updateLcd();
        return;
    }

    if (engine.isPlaying() && ! playingOther())
        if (auto* doc = activeDoc())
        {
            doc->cursor = juce::jlimit<juce::int64> (0, doc->getNumSamples(), engine.getPosition());
            waveform.repaint();
            updateLcd();
        }
}

void MainComponent::jumpBy (double seconds)
{
    if (multitrack)
    {
        const auto from = engine.isPlaying() ? (double) engine.getPosition() / sessionRate() : multitrackView.getCursor();
        if (engine.isPlaying())
        {
            const auto target = juce::jlimit (0.0, session.lengthSeconds(), from + seconds);
            engine.play ((juce::int64) (target * sessionRate()), playEnd);
            multitrackView.setPlayhead (target);
            multitrackView.ensureVisible (target);
        }
        else
        {
            multitrackGoTo (from + seconds);
        }
        updateLcd();
        return;
    }

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto n = doc->getNumSamples();
    const auto delta = (juce::int64) (seconds * doc->getSampleRate());

    if (engine.isPlaying() && ! playingOther())
    {
        const auto target = juce::jlimit<juce::int64> (0, n, engine.getPosition() + delta);
        engine.play (target, playEnd);
        waveform.setPlayhead (target);
        waveform.ensureVisible (target);
    }
    else
    {
        doc->cursor = juce::jlimit<juce::int64> (0, n, doc->cursor + delta);
        waveform.ensureVisible (doc->cursor);
    }
    updateLcd();
}

void MainComponent::goTo (juce::int64 sample)
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    doc->cursor = juce::jlimit<juce::int64> (0, doc->getNumSamples(), sample);
    doc->clearSelection();

    if (engine.isPlaying() && ! playingOther())
    {
        playEnd = doc->getNumSamples();
        updateLoopRegion();
        engine.play (doc->cursor, playEnd);
    }
    updateLoopRegion();
    waveform.ensureVisible (doc->cursor);
    updateLcd();
    updateStatus();
}

void MainComponent::selectAll()
{
    if (multitrack)
    {
        multitrackView.selectAllClips();
        return;
    }

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    doc->extraSel.clear();
    doc->selStart = 0;
    doc->selEnd = doc->getNumSamples();
    doc->cursor = 0;
    waveform.repaint();
    updateLoopRegion();
    updateLcd();
    updateStatus();
}

void MainComponent::selectNone()
{
    if (multitrack)
    {
        multitrackView.selectClip ({});
        multitrackView.clearTimeRange();
        return;
    }

    if (auto* doc = activeDoc(); doc != nullptr && doc->processing.isNotEmpty())
    {
        doc->cancelProcessing = true; // Esc cancels a running effect
        return;
    }

    if (auto* doc = activeDoc())
    {
        doc->clearSelection();
        waveform.repaint();
        updateLoopRegion();
        updateLcd();
        updateStatus();
    }
}

void MainComponent::updateLoopRegion()
{
    if (multitrack)
    {
        engine.setLoop (loopOn, 0, session.lengthInSamples());
        return;
    }

    if (playingOther())
        return;   // the loop belongs to the file that is playing

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
    {
        engine.setLoop (false, 0, 0);
        return;
    }

    if (doc->hasSelection())
        engine.setLoop (loopOn, doc->selStart, doc->selEnd);
    else
        engine.setLoop (loopOn, 0, doc->getNumSamples());
}

// --- Periodic UI refresh -------------------------------------------------------------

void MainComponent::timerCallback()
{
    autosaveTick();
    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    checkAudioDevices (now);
    const auto dt = juce::jlimit (0.0, 0.2, now - lastTimerSeconds);
    lastTimerSeconds = now;

    if (engine.consumeReachedEnd())
        stopPlayback();

    const bool playing = engine.isPlaying();
    if (playing && multitrack)
        multitrackView.setPlayhead ((double) engine.getPosition() / sessionRate());
    else if (playing && ! playingOther())
        waveform.setPlayhead (engine.getPosition() + (previewing ? previewOffset : 0));

    float peak[2], rms[2];
    engine.getAndResetLevels (peak, rms);
    if (recorder.isRecording())
    {
        // While recording the meters show the input.
        recorder.getAndResetLevels (peak);
        rms[0] = peak[0] * 0.7f;
        rms[1] = peak[1] * 0.7f;
        updateRecording();
    }
    meter.push (peak, rms, dt);

    if (std::any_of (docs.begin(), docs.end(), [] (const auto& d) { return d->loading || d->saving || d->processing.isNotEmpty(); }))
    {
        fileList.refresh();
        if (auto* doc = activeDoc(); doc != nullptr && doc->loading)
            waveform.repaint();
    }

    {
        int playingIndex = -1;
        if (playing && ! multitrack && ! previewing && playingDoc != nullptr)
            if (const auto it = std::find (docs.begin(), docs.end(), playingDoc); it != docs.end())
                playingIndex = (int) std::distance (docs.begin(), it);
        fileList.setPlayingIndex (playingIndex);
    }
    toolbar.setPlaying (playing);
    toolbar.loop.setToggleState (loopOn, juce::dontSendNotification);
    updateViewButtons();

    // Download progress, and installing once playback stops.
    const auto updateState = updates.getState();
    if (updateState == UpdateManager::State::downloading || updateState == UpdateManager::State::readyToInstall)
        refreshUpdateBar();

    updateLcd();
    updateStatus();
}

void MainComponent::updateLcd()
{
    toolbar.lcd.setPlayback (engine.isPlaying(), engine.getSpeed());
    if (multitrack)
    {
        updateMultitrackLcd();
        return;
    }

    // While another file plays, the time display follows it (position, remaining, ENDS AT).
    auto* doc = playingOther() ? playingDoc.get() : activeDoc();
    if (doc == nullptr || ! doc->isReady())
    {
        toolbar.lcd.setTimes (0.0, 0.0, -1.0);
        return;
    }

    const auto sr = doc->getSampleRate();
    const auto n = doc->getNumSamples();
    const auto selLength = doc->hasSelection() ? (double) (doc->selEnd - doc->selStart) / sr : -1.0;

    if (engine.isPlaying())
    {
        const auto pos = juce::jmin (engine.getPosition() + (previewing ? previewOffset : 0), n);
        const auto end = (loopOn || previewing) ? n : playEnd;
        toolbar.lcd.setTimes ((double) pos / sr, (double) juce::jmax<juce::int64> (0, end - pos) / sr, selLength);
    }
    else
    {
        toolbar.lcd.setTimes ((double) doc->cursor / sr, (double) (n - doc->cursor) / sr, selLength);
    }
}

void MainComponent::updateStatus()
{
    juce::StringArray sections;
    auto* doc = activeDoc();

    if (multitrack)
    {
        updateMultitrackStatus (sections);
        if (recorder.isRecording() && ! sections.isEmpty())
            sections.set (0, "Recording " + juce::String ((int) activeTakes.size()) + (activeTakes.size() == 1 ? " track" : " tracks")
                                 + " from " + recorder.getDeviceName());
        sections.add (outputSection());
        if (rendering && ! sections.isEmpty())
            sections.set (0, "Rendering " + renderName + "... " + juce::String (juce::roundToInt (renderSteps.overall() * 100.0f)) + "%");
        statusBar.setSections (sections);
        return;
    }

    if (recorder.isRecording())
        sections.add (juce::String (punchDoc == nullptr ? "Recording from " : punchInsert ? "Recording into the file at the cursor from " : "Recording (punch-in over the selection) from ") + recorder.getDeviceName());
    else if (doc == nullptr)
        sections.add ("Ready");
    else if (doc->loading)
        sections.add ("Loading...");
    else if (doc->processing.isNotEmpty())
        sections.add ("Applying " + doc->processing + "... " + juce::String (juce::roundToInt (doc->processProgress.load() * 100.0f)) + "% (Esc to cancel)");
    else if (doc->saving)
        sections.add ("Saving... " + juce::String (juce::roundToInt (doc->saveProgress.load() * 100.0f)) + "%");
    else if (previewing)
        sections.add ("Previewing");
    else if (playingOther())
        sections.add ("Playing " + playingDoc->file.getFileName());
    else if (engine.isPlaying())
        sections.add (loopOn ? "Playing (loop)" : "Playing");
    else
        sections.add ("Stopped");

    if (doc != nullptr && doc->isReady())
    {
        const auto& data = *doc->data;
        const auto khz = data.sampleRate / 1000.0;
        juce::StringArray format;
        format.add (juce::String (khz, khz == std::floor (khz) ? 0 : 1) + " kHz");
        if (! doc->isCompressed && doc->bitsPerSample > 0)
            format.add (juce::String (doc->bitsPerSample) + "-bit");
        format.add (channelDescription (data.numChannels));
        format.add (doc->formatName.toUpperCase());
        sections.add (format.joinIntoString (", "));
        sections.add ("Length " + formatTimeShort (data.getLengthSeconds(), 3));

        if (doc->hasSelection())
        {
            if (doc->hasMultipleSelections())
            {
                juce::int64 total = 0;
                const auto parts = doc->selections();
                for (const auto& part : parts)
                    total += part.end - part.start;
                sections.add ("Selection " + formatTimeShort ((double) total / data.sampleRate, 3) + " in " + juce::String ((int) parts.size()) + " parts");
            }
            else
                sections.add ("Selection " + formatTimeShort ((double) (doc->selEnd - doc->selStart) / data.sampleRate, 3));
        }

        if (doc->loudness.has_value())
        {
            const auto shortTerm = engine.getLiveShortTerm();
            sections.add ("Integrated " + formatLufs (doc->loudness->integrated) + " LUFS");
            sections.add ("Short-term " + (engine.isPlaying() && shortTerm > LoudnessMeter::silence
                                               ? formatLufs (shortTerm) + " LUFS"
                                               : juce::String::fromUTF8 ("\xe2\x80\x93")));
            sections.add ("True peak " + formatLufs (doc->loudness->truePeak) + " dBTP");
        }
        else
        {
            sections.add ("Measuring loudness...");
        }
    }

    sections.add (outputSection());
    if (rendering && ! sections.isEmpty())
        sections.set (0, "Rendering " + renderName + "... " + juce::String (juce::roundToInt (renderSteps.overall() * 100.0f)) + "%");
    statusBar.setSections (sections);
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &updates)
    {
        refreshUpdateBar();
        return;
    }

    audioDevicesChanged();
}

// The output device changed: chosen in Settings, or a device was plugged in or out. When the
// chosen device disappears (a USB interface unplugged), JUCE carries on with another one; keep
// the choice, say so in the status bar, and go back to it as soon as it is connected again.
void MainComponent::audioDevicesChanged()
{
    auto& dm = engine.getDeviceManager();
    auto* device = dm.getCurrentAudioDevice();
    const auto current = device != nullptr ? device->getName() : juce::String();
    const auto saved = appProperties.getUserSettings()->getXmlValue ("audioDevice");
    const auto wanted = saved != nullptr ? saved->getStringAttribute ("audioOutputDeviceName") : juce::String();

    bool wantedAvailable = false;
    if (auto* type = dm.getCurrentDeviceTypeObject())
        wantedAvailable = type->getDeviceNames (false).contains (wanted);

    if (wanted.isEmpty() || current == wanted)
    {
        missingOutput.clear();
        saveSettings();
    }
    else if (! wantedAvailable)
    {
        missingOutput = wanted; // playing on a stand-in: don't save it as the choice
    }
    else if (missingOutput == wanted)
    {
        // The chosen device is back: switch to it (playback carries on).
        auto setup = dm.getAudioDeviceSetup();
        setup.outputDeviceName = wanted;
        if (dm.setAudioDeviceSetup (setup, true).isEmpty())
            missingOutput.clear();
    }
    else
    {
        missingOutput.clear(); // a new choice in Settings
        saveSettings();
    }
    updateStatus();
}

juce::String MainComponent::outputSection() const
{
    if (outputProblem.isNotEmpty())
        return "Output: " + engine.getOutputDeviceName() + "  (" + outputProblem + ")";
    return "Output: " + engine.getOutputDeviceName() + (missingOutput.isNotEmpty() ? "  (" + missingOutput + " is not connected)" : juce::String());
}

// The device watchdog, run from the UI timer. An audio device can stop without telling anyone
// (Windows sleep and wake, a driver hiccup, a USB interface pulled mid-take): its callbacks just
// stop arriving. Playback would then look stuck and a take would look like it was recording.
// So watch the callback counts: when the output goes quiet, stop playback where it was, say so
// in the status bar and reopen the device every few seconds until it answers; when the input
// goes quiet or restarts during a take, stop the take and keep what was recorded.
void MainComponent::checkAudioDevices (double now)
{
    constexpr double quietLimit = 2.0, retryEvery = 3.0;
    if (outputHeardAt == 0.0)
        outputHeardAt = inputHeardAt = now;   // the first tick: give the devices time to start

    auto& dm = engine.getDeviceManager();
    if (const auto count = engine.getCallbackCount(); count != lastOutputCallbacks)
    {
        lastOutputCallbacks = count;
        outputHeardAt = now;
    }

    juce::String problem;
    if (dm.getCurrentAudioDevice() == nullptr)
        problem = "choose one in Settings > Audio";
    else if (now - outputHeardAt > quietLimit)
        problem = "not responding, reconnecting...";

    if (problem.isNotEmpty())
    {
        if (engine.isPlaying() && ! recorder.isRecording())
            pausePlayback();

        if (now - lastDeviceRestart > retryEvery)
        {
            lastDeviceRestart = now;
            juce::Logger::writeToLog ("Output watchdog: " + problem + " Reopening the device.");
            dm.closeAudioDevice();
            dm.restartLastAudioDevice();
            outputHeardAt = now;   // judge the reopened device afresh
        }
    }
    if (problem != outputProblem)
    {
        outputProblem = problem;
        updateStatus();
    }

    // The input, only while a take is recording.
    if (! recorder.isRecording() || stoppingRecording)
    {
        inputHeardAt = now;
        return;
    }
    if (const auto count = recorder.getCallbackCount(); count != lastInputCallbacks)
    {
        lastInputCallbacks = count;
        inputHeardAt = now;
    }
    if (recorder.lostDeviceDuringTake() || now - inputHeardAt > quietLimit)
    {
        const auto device = recorder.getDeviceName();
        const auto seconds = recorder.getRecordedSeconds();
        stopRecording();
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Recording stopped",
            "The input device (" + device + ") stopped sending audio, so PointWave stopped recording. "
            "Was it unplugged, or did the PC go to sleep?\n\nThe take was kept up to that point ("
            + formatTimeShort (seconds, 1) + ").", "OK", this);
    }
}

void MainComponent::refreshUpdateBar()
{
    const bool playing = engine.isPlaying();
    const bool unsaved = anyUnsaved();
    if (updateBar.refresh (playing, unsaved))
        resized();

    // Never interrupt playback or lose edits: the update installs only once playback has
    // stopped and every change is saved.
    if (updates.getState() == UpdateManager::State::readyToInstall && ! playing && ! unsaved)
    {
        saveSettings();
        updates.installAndRestart();
    }
}

void MainComponent::showSettings (int tab)
{
    SettingsComponent::show (engine.getDeviceManager(), updates, *appProperties.getUserSettings(), this, tab,
                             [this] (bool dark) { setDarkTheme (dark); }, *pluginHost, recorder);
}

// --- Theme ---------------------------------------------------------------------------

void MainComponent::applyThemeColours (bool dark)
{
    theme::setDark (dark);
    if (auto* lf = dynamic_cast<PointWaveLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        lf->refreshColours();
}

void MainComponent::setDarkTheme (bool dark)
{
    applyThemeColours (dark);
    appProperties.getUserSettings()->setValue ("darkTheme", dark);

    for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
    {
        auto* window = juce::TopLevelWindow::getTopLevelWindow (i);
        if (auto* resizable = dynamic_cast<juce::ResizableWindow*> (window))
            resizable->setBackgroundColour (theme::windowBg);
        if (auto* peer = window->getPeer())
            platform::setDarkTitleBar (peer->getNativeHandle(), dark, theme::windowBg.getARGB());
        window->sendLookAndFeelChange();
        window->repaint();
    }

    commands.commandStatusChanged();
}

// --- Drag and drop -------------------------------------------------------------------

bool MainComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (formatManager.findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr
            || juce::File (f).hasFileExtension (extraAudioExtensions())
            || juce::File (f).hasFileExtension (sessionExtension))
            return true;
    return false;
}

void MainComponent::fileDragEnter (const juce::StringArray&, int, int)
{
    dragOver = true;
    repaint();
}

void MainComponent::fileDragExit (const juce::StringArray&)
{
    dragOver = false;
    repaint();
}

void MainComponent::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    repaint();

    juce::Array<juce::File> toOpen;
    for (const auto& f : files)
        toOpen.add (juce::File (f));
    openFiles (toOpen);
}

// --- Menu bar ------------------------------------------------------------------------

juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "View", "Controls", "Effects", "Generate", "Analyze", "Help" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int menuIndex, const juce::String&)
{
    juce::PopupMenu menu;

    switch (menuIndex)
    {
        case 0: // File
            menu.addCommandItem (&commands, CommandIDs::fileOpen);
            menu.addCommandItem (&commands, CommandIDs::fileClose);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::fileSave);
            menu.addCommandItem (&commands, CommandIDs::fileSaveAs);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::fileNewSession);
            menu.addCommandItem (&commands, CommandIDs::fileOpenSession);
            addRecentSessionsMenu (menu);
            menu.addCommandItem (&commands, CommandIDs::fileCloseProject);
            if (! multitrack) // in multitrack, Save and Save As above save the project
            {
                menu.addCommandItem (&commands, CommandIDs::fileSaveSession);
                menu.addCommandItem (&commands, CommandIDs::fileSaveSessionAs);
            }
            menu.addCommandItem (&commands, CommandIDs::multitrackSend);
            menu.addCommandItem (&commands, CommandIDs::clipInsertFile);
            menu.addCommandItem (&commands, CommandIDs::fileRender);
            {
                const auto presets = loadRenderPresets (*appProperties.getUserSettings());
                juce::PopupMenu presetMenu;
                for (int i = 0; i < juce::jmin ((int) presets.size(), maxRenderPresets); ++i)
                    presetMenu.addCommandItem (&commands, renderPresetBase + i, presets[(size_t) i].name);
                if (presets.empty())
                    presetMenu.addItem (-1, "Save one from the Render window", false);
                menu.addSubMenu ("Render Preset", presetMenu);
            }
            menu.addCommandItem (&commands, CommandIDs::fileExportMixdown);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::filePrevious);
            menu.addCommandItem (&commands, CommandIDs::fileNext);
            menu.addSeparator();
            menu.addCommandItem (&commands, juce::StandardApplicationCommandIDs::quit);
            break;

        case 1: // Edit
            menu.addCommandItem (&commands, CommandIDs::editUndo);
            menu.addCommandItem (&commands, CommandIDs::editRedo);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::editCut);
            menu.addCommandItem (&commands, CommandIDs::editCopy);
            menu.addCommandItem (&commands, CommandIDs::editPaste);
            menu.addCommandItem (&commands, CommandIDs::editDelete);
            menu.addCommandItem (&commands, CommandIDs::editTrim);
            menu.addSeparator();
            {
                juce::PopupMenu clipMenu;
                for (auto id : { CommandIDs::clipProperties, CommandIDs::clipSplit, CommandIDs::clipTrimStartToCursor,
                                 CommandIDs::clipTrimEndToCursor, CommandIDs::clipDuplicate, CommandIDs::clipMute,
                                 CommandIDs::clipLock, CommandIDs::clipNormalize, CommandIDs::clipNudgeLeft,
                                 CommandIDs::clipNudgeRight, CommandIDs::clipClearEnvelope })
                    clipMenu.addCommandItem (&commands, id);
                menu.addSubMenu ("Clip", clipMenu, multitrack);
            }
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::editApplyEnvelope);
            menu.addCommandItem (&commands, CommandIDs::editClearEnvelope);
            menu.addSeparator();
            {
                juce::PopupMenu markerMenu;
                for (auto id : { CommandIDs::markerAdd, CommandIDs::markerRename, CommandIDs::markerDelete, CommandIDs::markerDeleteAll })
                    markerMenu.addCommandItem (&commands, id);
                markerMenu.addCommandItem (&commands, CommandIDs::markerAddAtSilences);
                markerMenu.addSeparator();
                markerMenu.addCommandItem (&commands, CommandIDs::markerPrevious);
                markerMenu.addCommandItem (&commands, CommandIDs::markerNext);
                for (int i = 0; i < maxMarkerGoto; ++i)
                    markerMenu.addCommandItem (&commands, markerGotoBase + i);
                markerMenu.addSeparator();
                markerMenu.addCommandItem (&commands, CommandIDs::viewMarkers);
                menu.addSubMenu ("Markers", markerMenu);
            }
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::editSelectAll);
            menu.addCommandItem (&commands, CommandIDs::editSelectNone);
            {
                juce::PopupMenu selectMenu;
                selectMenu.addCommandItem (&commands, CommandIDs::editSelectSilences);
                selectMenu.addCommandItem (&commands, CommandIDs::editSelectNextSilence);
                selectMenu.addSeparator();
                selectMenu.addCommandItem (&commands, CommandIDs::editInvertSelection);
                menu.addSubMenu ("Select", selectMenu, ! multitrack);
            }
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::editSettings);
            menu.addCommandItem (&commands, CommandIDs::helpKeyboardShortcuts);
            break;

        case 2: // View
            menu.addCommandItem (&commands, CommandIDs::viewZoomIn);
            menu.addCommandItem (&commands, CommandIDs::viewZoomOut);
            menu.addCommandItem (&commands, CommandIDs::viewZoomFit);
            menu.addCommandItem (&commands, CommandIDs::viewZoomSelection);
            menu.addCommandItem (&commands, CommandIDs::viewTallerTracks);
            menu.addCommandItem (&commands, CommandIDs::viewShorterTracks);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::viewWaveform);
            menu.addCommandItem (&commands, CommandIDs::viewSpectrogram);
            menu.addCommandItem (&commands, CommandIDs::viewMultitrack);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::viewEnvelope);
            menu.addCommandItem (&commands, CommandIDs::viewMarkers);
            menu.addCommandItem (&commands, CommandIDs::viewDarkTheme);
            break;

        case 3: // Controls
            menu.addCommandItem (&commands, CommandIDs::transportPlayStop);
            menu.addCommandItem (&commands, CommandIDs::transportStop);
            menu.addCommandItem (&commands, CommandIDs::transportPause);
            menu.addCommandItem (&commands, CommandIDs::transportRecord);
            menu.addCommandItem (&commands, CommandIDs::transportRecordNewFile);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::transportRewind);
            menu.addCommandItem (&commands, CommandIDs::transportFastForward);
            menu.addCommandItem (&commands, CommandIDs::transportGoToStart);
            menu.addCommandItem (&commands, CommandIDs::transportGoToEnd);
            menu.addCommandItem (&commands, CommandIDs::navPreviousEdge);
            menu.addCommandItem (&commands, CommandIDs::navNextEdge);
            menu.addCommandItem (&commands, CommandIDs::markerPrevious);
            menu.addCommandItem (&commands, CommandIDs::markerNext);
            menu.addCommandItem (&commands, CommandIDs::navCursorLeft);
            menu.addCommandItem (&commands, CommandIDs::navCursorRight);
            menu.addCommandItem (&commands, CommandIDs::navTrackUp);
            menu.addCommandItem (&commands, CommandIDs::navTrackDown);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::transportLoop);
            break;

        case 4: // Effects
        {
            const auto& effects = builtInEffects();
            for (size_t i = 0; i < effects.size(); ++i)
            {
                if (effects[i] == nullptr)
                    menu.addSeparator();
                else
                    menu.addCommandItem (&commands, effectBase + (int) i);
            }
            menu.addSeparator();
            addPluginMenu (menu);
            break;
        }
        case 5: addPlaceholder (menu, "(Generators arrive in a later version)"); break;
        case 6: // Analyze
            menu.addCommandItem (&commands, CommandIDs::analyzeLoudness);
            break;

        case 7: // Help
            menu.addCommandItem (&commands, CommandIDs::helpUserGuide);
            menu.addCommandItem (&commands, CommandIDs::helpKeyboardShortcuts);
            menu.addCommandItem (&commands, CommandIDs::helpShortcutCard);
            menu.addCommandItem (&commands, CommandIDs::helpCheckForUpdates);
            menu.addCommandItem (&commands, CommandIDs::helpReportProblem);
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::helpAbout);
            break;

        default: break;
    }

    return menu;
}

// --- Commands ------------------------------------------------------------------------

juce::ApplicationCommandTarget* MainComponent::getNextCommandTarget()
{
    return juce::JUCEApplication::getInstance();
}

void MainComponent::getAllCommands (juce::Array<juce::CommandID>& c)
{
    c.addArray ({ CommandIDs::fileOpen, CommandIDs::fileClose, CommandIDs::fileSave, CommandIDs::fileSaveAs,
                  CommandIDs::editUndo, CommandIDs::editRedo, CommandIDs::editCut, CommandIDs::editCopy, CommandIDs::editPaste,
                  CommandIDs::editDelete, CommandIDs::editTrim,
                  CommandIDs::fileNext, CommandIDs::filePrevious,
                  CommandIDs::viewZoomSelection, CommandIDs::viewPageBack, CommandIDs::viewPageForward, CommandIDs::viewWaveform,
                  CommandIDs::transportPause, CommandIDs::transportCursorToPlayhead,
                  CommandIDs::editSelectAll, CommandIDs::editSelectNone, CommandIDs::editSettings,
                  CommandIDs::viewZoomIn, CommandIDs::viewZoomOut, CommandIDs::viewZoomFit, CommandIDs::viewSpectrogram,
                  CommandIDs::viewDarkTheme, CommandIDs::viewMultitrack, CommandIDs::multitrackSend, CommandIDs::fileExportMixdown,
                  CommandIDs::fileOpenSession, CommandIDs::fileSaveSession, CommandIDs::fileSaveSessionAs,
                  CommandIDs::transportRecord,
                  CommandIDs::transportPlayStop, CommandIDs::transportStop,
                  CommandIDs::transportRewind, CommandIDs::transportFastForward,
                  CommandIDs::transportGoToStart, CommandIDs::transportGoToEnd, CommandIDs::transportLoop,
                  CommandIDs::viewEnvelope, CommandIDs::editApplyEnvelope, CommandIDs::editClearEnvelope,
                  CommandIDs::fileRender,
                  CommandIDs::clipSplit, CommandIDs::clipTrimStartToCursor, CommandIDs::clipTrimEndToCursor, CommandIDs::clipProperties,
                  CommandIDs::clipMute, CommandIDs::clipLock, CommandIDs::clipNormalize, CommandIDs::clipDuplicate, CommandIDs::clipInsertFile,
                  CommandIDs::fileNewSession,
                  CommandIDs::navNextEdge, CommandIDs::navPreviousEdge, CommandIDs::navTrackUp, CommandIDs::navTrackDown,
                  CommandIDs::navCursorLeft, CommandIDs::navCursorRight, CommandIDs::clipNudgeLeft, CommandIDs::clipNudgeRight,
                  CommandIDs::viewTallerTracks, CommandIDs::viewShorterTracks, CommandIDs::clipClearEnvelope,
                  CommandIDs::analyzeLoudness, CommandIDs::helpCheckForUpdates, CommandIDs::helpAbout });

    for (size_t i = 0; i < builtInEffects().size(); ++i)
        if (builtInEffects()[i] != nullptr)
            c.add (effectBase + (int) i);

    c.add (CommandIDs::helpKeyboardShortcuts);
    c.add (CommandIDs::helpReportProblem);
    c.add (CommandIDs::helpShortcutCard);
    c.add (CommandIDs::helpUserGuide);
    c.addArray ({ CommandIDs::fileCloseProject, CommandIDs::viewNextProject, CommandIDs::viewPreviousProject, CommandIDs::transportRecordNewFile });
    c.addArray ({ CommandIDs::markerAdd, CommandIDs::markerNext, CommandIDs::markerPrevious, CommandIDs::markerRename,
                  CommandIDs::markerDelete, CommandIDs::markerDeleteAll, CommandIDs::viewMarkers,
                  CommandIDs::markerAddAtSilences, CommandIDs::editSelectNextSilence,
                  CommandIDs::editSelectSilences, CommandIDs::editInvertSelection });
    for (int i = 0; i < maxMarkerGoto; ++i)
        c.add (markerGotoBase + i);
    const auto presets = loadRenderPresets (*appProperties.getUserSettings());
    for (int i = 0; i < juce::jmin ((int) presets.size(), maxRenderPresets); ++i)
        c.add (renderPresetBase + i);
}

void MainComponent::getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    const auto ctrl = juce::ModifierKeys::commandModifier;
    const bool ready = hasReadyDoc() && ! multitrack;                       // file commands
    const bool transport = multitrack ? session.hasClips() : hasReadyDoc(); // play, jump, zoom...

    switch (id)
    {
        case CommandIDs::fileOpen:
            info.setInfo ("Open...", "Open audio files", "File", 0);
            info.addDefaultKeypress ('o', ctrl);
            break;

        case CommandIDs::fileClose:
            if (const auto n = (int) fileList.getSelectedRows().size(); n > 1 && ! multitrack)
                info.setInfo ("Close " + juce::String (n) + " Selected Files", "Close the files selected in Files", "File", 0);
            else
                info.setInfo ("Close", "Close the current file", "File", 0);
            info.addDefaultKeypress ('w', ctrl);
            info.setActive (activeDoc() != nullptr && ! multitrack);
            break;

        case CommandIDs::fileSave:
            info.setInfo (multitrack ? "Save Project" : "Save", multitrack ? "Save the multitrack project" : "Save the current file", "File", 0);
            info.addDefaultKeypress ('s', ctrl);
            info.setActive (multitrack ? session.hasClips() : (ready && ! activeDoc()->saving));
            break;

        case CommandIDs::fileSaveAs:
            info.setInfo (multitrack ? "Save Project As..." : "Save As...", multitrack ? "Save the project under a new name" : "Save the current file under a new name or format", "File", 0);
            info.addDefaultKeypress ('s', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (multitrack ? session.hasClips() : (ready && ! activeDoc()->saving));
            break;

        case CommandIDs::editUndo:
        {
            if (multitrack)
            {
                const auto name = sessionUndo.empty() ? juce::String() : sessionUndo.back().name;
                info.setInfo (name.isNotEmpty() ? "Undo " + name : juce::String ("Undo"), "Undo the last change", "Edit", 0);
                info.addDefaultKeypress ('z', ctrl);
                info.setActive (! sessionUndo.empty());
                break;
            }
            const auto name = ready ? activeDoc()->history.undoName() : juce::String();
            info.setInfo (name.isNotEmpty() ? "Undo " + name : juce::String ("Undo"), "Undo the last edit", "Edit", 0);
            info.addDefaultKeypress ('z', ctrl);
            info.setActive (canEdit() && activeDoc()->history.canUndo());
            break;
        }

        case CommandIDs::editRedo:
        {
            if (multitrack)
            {
                const auto name = sessionRedo.empty() ? juce::String() : sessionRedo.back().name;
                info.setInfo (name.isNotEmpty() ? "Redo " + name : juce::String ("Redo"), "Redo the last undone change", "Edit", 0);
                info.addDefaultKeypress ('y', ctrl);
                info.addDefaultKeypress ('z', ctrl | juce::ModifierKeys::shiftModifier);
                info.setActive (! sessionRedo.empty());
                break;
            }
            const auto name = ready ? activeDoc()->history.redoName() : juce::String();
            info.setInfo (name.isNotEmpty() ? "Redo " + name : juce::String ("Redo"), "Redo the last undone edit", "Edit", 0);
            info.addDefaultKeypress ('y', ctrl);
            info.addDefaultKeypress ('z', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (canEdit() && activeDoc()->history.canRedo());
            break;
        }

        case CommandIDs::editCut:
            info.setInfo ("Cut", "Cut the selection (or the selected clip) to the clipboard", "Edit", 0);
            info.addDefaultKeypress ('x', ctrl);
            info.setActive (multitrack ? (multitrackView.hasSelectedClip() || multitrackView.hasTimeRange()) : (canEdit() && activeDoc()->hasSelection()));
            break;

        case CommandIDs::editCopy:
            info.setInfo ("Copy", "Copy the selection (or the selected clip) to the clipboard", "Edit", 0);
            info.addDefaultKeypress ('c', ctrl);
            info.setActive (multitrack ? (multitrackView.hasSelectedClip() || multitrackView.hasTimeRange()) : (ready && activeDoc()->hasSelection()));
            break;

        case CommandIDs::editPaste:
            info.setInfo ("Paste", "Insert the clipboard at the cursor, or replace the selection", "Edit", 0);
            info.addDefaultKeypress ('v', ctrl);
            info.setActive (multitrack ? ! clipClipboard.empty() : (canEdit() && clipboard.has_value()));
            break;

        case CommandIDs::editDelete:
            info.setInfo ("Delete", "Delete the selection (or the selected clip)", "Edit", 0);
            info.addDefaultKeypress (juce::KeyPress::deleteKey, 0);
            info.addDefaultKeypress (juce::KeyPress::backspaceKey, 0);
            info.setActive (multitrack ? (multitrackView.hasSelectedClip() || multitrackView.hasTimeRange()) : (canEdit() && activeDoc()->hasSelection()));
            break;

        case CommandIDs::editTrim:
            info.setInfo ("Trim", "Keep only the selection", "Edit", 0);
            info.addDefaultKeypress ('t', ctrl);
            info.setActive (canEdit() && activeDoc()->hasSelection());
            break;

        case CommandIDs::viewEnvelope:
            info.setInfo (multitrack ? "Clip Volume Points" : "Volume Envelope",
                          multitrack ? "Edit volume points on clips: click a clip to add a point, drag points to ramp the level"
                                     : "Show and edit the volume envelope: click the line to add points, drag them to ramp the level", "View", 0);
            info.addDefaultKeypress ('e', 0);
            info.setActive (multitrack || (activeDoc() != nullptr && activeDoc()->isReady()));
            info.setTicked (multitrack ? multitrackView.isEnvelopeMode() : waveform.isEnvelopeMode());
            break;

        case CommandIDs::editApplyEnvelope:
            info.setInfo ("Apply Volume Envelope", "Write the envelope into the audio now", "Edit", 0);
            info.setActive (canEdit() && ! activeDoc()->envelope.isEmpty());
            break;

        case CommandIDs::editClearEnvelope:
            info.setInfo ("Clear Volume Envelope", "Remove all envelope points", "Edit", 0);
            info.setActive (canEdit() && ! activeDoc()->envelope.isEmpty());
            break;

        case CommandIDs::editSelectAll:
            info.setInfo (multitrack ? "Select All Clips" : "Select All", multitrack ? "Select every clip in the project" : "Select the whole file", "Edit", 0);
            info.addDefaultKeypress ('a', ctrl);
            info.setActive (multitrack ? session.hasClips() : ready);
            break;

        case CommandIDs::editSelectNone:
            info.setInfo ("Select None", "Clear the selection", "Edit", 0);
            info.addDefaultKeypress (juce::KeyPress::escapeKey, 0);
            info.setActive (ready || multitrack);
            break;

        case CommandIDs::editSettings:
            info.setInfo ("Settings...", "Audio output and other settings", "Edit", 0);
            info.addDefaultKeypress (',', ctrl);
            break;

        case CommandIDs::viewZoomIn:
            info.setInfo ("Zoom In", "Zoom in", "View", 0);
            info.addDefaultKeypress ('=', ctrl);
            info.addDefaultKeypress (juce::KeyPress::numberPadAdd, ctrl);
            info.setActive (multitrack || transport);
            break;

        case CommandIDs::viewZoomOut:
            info.setInfo ("Zoom Out", "Zoom out", "View", 0);
            info.addDefaultKeypress ('-', ctrl);
            info.addDefaultKeypress (juce::KeyPress::numberPadSubtract, ctrl);
            info.setActive (multitrack || transport);
            break;

        case CommandIDs::viewZoomFit:
            info.setInfo ("Zoom to Fit", "Show the whole file", "View", 0);
            info.addDefaultKeypress ('0', ctrl);
            info.setActive (multitrack || transport);
            break;

        case CommandIDs::viewWaveform:
            info.setInfo ("Waveform", "Show the waveform", "View", 0);
            info.addDefaultKeypress ('1', ctrl);
            info.setTicked (! multitrack && ! waveform.isSpectrogram());
            break;

        case CommandIDs::viewZoomSelection:
            info.setInfo ("Zoom to Selection", "Fit the selection (or the selected clip) to the window", "View", 0);
            info.addDefaultKeypress ('/', ctrl);
            info.setActive (multitrack ? (multitrackView.hasSelectedClip() || multitrackView.hasTimeRange()) : (ready && activeDoc()->hasSelection()));
            break;

        case CommandIDs::viewPageBack:
            info.setInfo ("Scroll Back", "Scroll back one screen", "View", 0);
            info.addDefaultKeypress (juce::KeyPress::pageUpKey, 0);
            info.setActive (multitrack || transport);
            break;

        case CommandIDs::viewPageForward:
            info.setInfo ("Scroll Forward", "Scroll forward one screen", "View", 0);
            info.addDefaultKeypress (juce::KeyPress::pageDownKey, 0);
            info.setActive (multitrack || transport);
            break;

        case CommandIDs::fileNext:
            info.setInfo ("Next File", "Switch to the next open file", "File", 0);
            info.addDefaultKeypress (']', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (docs.size() > 1);
            break;

        case CommandIDs::filePrevious:
            info.setInfo ("Previous File", "Switch to the previous open file", "File", 0);
            info.addDefaultKeypress ('[', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (docs.size() > 1);
            break;

        case CommandIDs::transportPause:
            info.setInfo ("Pause", "Stop playback and leave the cursor where it stopped", "Controls", 0);
            info.addDefaultKeypress ('p', 0);
            info.setActive (transport);
            break;

        case CommandIDs::transportCursorToPlayhead:
            info.setInfo ("Cursor to Playhead", "Move the cursor to the playhead", "Controls", 0);
            info.addDefaultKeypress ('/', 0);
            info.setActive (transport);
            break;

        case CommandIDs::viewSpectrogram:
            info.setInfo ("Spectrogram", "Show the spectrogram instead of the waveform", "View", 0);
            info.addDefaultKeypress ('2', ctrl);
            info.setTicked (! multitrack && waveform.isSpectrogram());
            break;

        case CommandIDs::viewMultitrack:
            info.setInfo ("Multitrack", "Mix several files on tracks", "View", 0);
            info.addDefaultKeypress ('3', ctrl);
            info.setTicked (multitrack);
            break;

        case CommandIDs::multitrackSend:
            info.setInfo ("Send to Multitrack", "Add the file (or the selection) to the multitrack session as a new track", "File", 0);
            info.addDefaultKeypress ('m', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (ready);
            break;

        case CommandIDs::fileOpenSession:
            info.setInfo ("Open Project...", "Open a saved multitrack project", "File", 0);
            break;

        case CommandIDs::fileSaveSession:
            info.setInfo ("Save Project", "Save the multitrack project", "File", 0);
            info.setActive (session.hasClips());
            break;

        case CommandIDs::fileSaveSessionAs:
            info.setInfo ("Save Project As...", "Save the multitrack project under a new name", "File", 0);
            info.setActive (session.hasClips());
            break;

        case CommandIDs::fileRender:
            info.setInfo ("Render...", "Write the multitrack mix, or the current file, to WAV, FLAC, MP3 or WO Automation WAV", "File", 0);
            info.addDefaultKeypress ('r', ctrl | juce::ModifierKeys::altModifier);
            info.setActive (! rendering && (multitrack ? session.hasClips() : (activeDoc() != nullptr && activeDoc()->isReady())));
            break;

        case CommandIDs::fileExportMixdown:
            info.setInfo ("Export Mixdown", "Mix the multitrack session into a new file", "File", 0);
            info.addDefaultKeypress ('e', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (session.hasClips());
            break;

        case CommandIDs::viewDarkTheme:
            info.setInfo ("Dark Theme", "Switch between the light and dark theme", "View", 0);
            info.setTicked (theme::isDark());
            break;

        case CommandIDs::transportPlayStop:
            info.setInfo ("Play / Stop", "Start or stop playback", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::spaceKey, 0);
            info.setActive (transport);
            break;

        case CommandIDs::transportRecord:
            info.setInfo (recorder.isRecording() ? "Stop Recording" : "Record",
                          "Record from the input (Settings > Recording): into the open file at the cursor (or over the selection), "
                          "or in Multitrack onto the selected or armed tracks", "Controls", 0);
            info.addDefaultKeypress ('r', 0);
            info.setTicked (recorder.isRecording());
            info.setActive (! rendering);
            break;

        case CommandIDs::transportRecordNewFile:
            info.setInfo ("Record to New File", "Record from the input to a new file, even with a file open", "Controls", 0);
            info.addDefaultKeypress ('r', juce::ModifierKeys::shiftModifier);
            info.setActive (! rendering && (recorder.isRecording() || ! multitrack));
            break;

        case CommandIDs::transportStop:
            info.setInfo ("Stop", "Stop playback", "Controls", 0);
            info.setActive (transport);
            break;

        case CommandIDs::transportRewind:
            info.setInfo ("Rewind", "Jump back 5 seconds", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::leftKey, ctrl);
            info.setActive (transport);
            break;

        case CommandIDs::transportFastForward:
            info.setInfo ("Fast Forward", "Jump ahead 5 seconds", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::rightKey, ctrl);
            info.setActive (transport);
            break;

        case CommandIDs::transportGoToStart:
            info.setInfo ("Go to Start", "Move to the start of the file", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::homeKey, 0);
            info.setActive (transport);
            break;

        case CommandIDs::transportGoToEnd:
            info.setInfo ("Go to End", "Move to the end of the file", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::endKey, 0);
            info.setActive (transport);
            break;

        case CommandIDs::transportLoop:
            info.setInfo ("Loop", "Loop the selection (or the whole file)", "Controls", 0);
            info.addDefaultKeypress ('l', ctrl);
            info.setTicked (loopOn);
            break;

        case CommandIDs::analyzeLoudness:
            info.setInfo ("Loudness Statistics...", "Measure loudness (EBU R128) of the file or selection", "Analyze", 0);
            info.addDefaultKeypress ('l', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (ready);
            break;

        case CommandIDs::clipSplit:
            info.setInfo ("Split at Cursor", "Split the selected clip (or every clip) at the cursor", "Clip", 0);
            info.addDefaultKeypress ('s', 0);
            info.setActive (multitrack && session.hasClips());
            break;

        case CommandIDs::clipTrimStartToCursor:
            info.setInfo ("Trim Start to Cursor", "Cut off the selected clip before the cursor", "Clip", 0);
            info.addDefaultKeypress ('[', 0);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::clipTrimEndToCursor:
            info.setInfo ("Trim End to Cursor", "Cut off the selected clip after the cursor", "Clip", 0);
            info.addDefaultKeypress (']', 0);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::clipProperties:
            info.setInfo ("Clip Properties...", "Position, length, trim, fades and volume of the selected clip", "Clip", 0);
            info.addDefaultKeypress (juce::KeyPress::F2Key, 0);
            info.addDefaultKeypress (juce::KeyPress::returnKey, juce::ModifierKeys::altModifier);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::clipMute:
            info.setInfo ("Mute Clip", "Silence the selected clip", "Clip", 0);
            info.addDefaultKeypress ('m', juce::ModifierKeys::altModifier);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            info.setTicked (multitrack && multitrackView.hasSelectedClip()
                            && session.tracks[(size_t) multitrackView.getSelectedClip().track].clips[(size_t) multitrackView.getSelectedClip().clip].mute);
            break;

        case CommandIDs::clipLock:
            info.setInfo ("Lock Clip", "Stop the selected clip from being moved or trimmed by mouse", "Clip", 0);
            info.addDefaultKeypress ('l', juce::ModifierKeys::altModifier);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            info.setTicked (multitrack && multitrackView.hasSelectedClip()
                            && session.tracks[(size_t) multitrackView.getSelectedClip().track].clips[(size_t) multitrackView.getSelectedClip().clip].locked);
            break;

        case CommandIDs::clipNormalize:
            info.setInfo ("Normalize Clip", "Set the clip volume so its loudest peak reaches 0 dBFS", "Clip", 0);
            info.addDefaultKeypress ('n', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::clipDuplicate:
            info.setInfo ("Duplicate Clip", "Put a copy of the selected clip right after it", "Clip", 0);
            info.addDefaultKeypress ('d', ctrl);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::clipInsertFile:
            info.setInfo ("Insert Audio File...", "Add an audio file to the project at the cursor, on the selected track", "File", 0);
            info.addDefaultKeypress (juce::KeyPress::insertKey, 0);
            break;

        case CommandIDs::fileNewSession:
            info.setInfo ("New Project", "Start an empty multitrack project", "File", 0);
            info.addDefaultKeypress ('n', ctrl);
            break;

        case CommandIDs::navNextEdge:
            info.setInfo ("Go to Next Clip Edge", "Move the cursor to the next clip start or end", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::tabKey, 0);
            info.setActive (multitrack && session.hasClips());
            break;

        case CommandIDs::navPreviousEdge:
            info.setInfo ("Go to Previous Clip Edge", "Move the cursor to the previous clip start or end", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::tabKey, juce::ModifierKeys::shiftModifier);
            info.setActive (multitrack && session.hasClips());
            break;

        case CommandIDs::navTrackUp:
            info.setInfo (multitrack ? "Select Track Above" : "Previous File",
                          multitrack ? "Select the track above (and its clip at the cursor)" : "Switch to the previous open file", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::upKey, 0);
            info.setActive (multitrack ? ! session.tracks.empty() : docs.size() > 1);
            break;

        case CommandIDs::navTrackDown:
            info.setInfo (multitrack ? "Select Track Below" : "Next File",
                          multitrack ? "Select the track below (and its clip at the cursor)" : "Switch to the next open file", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::downKey, 0);
            info.setActive (multitrack ? ! session.tracks.empty() : docs.size() > 1);
            break;

        case CommandIDs::navCursorLeft:
            info.setInfo ("Cursor Left", "Move the cursor left a little (Shift: a fine step)", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::leftKey, 0);
            info.addDefaultKeypress (juce::KeyPress::leftKey, juce::ModifierKeys::shiftModifier);
            info.setActive (transport);
            break;

        case CommandIDs::navCursorRight:
            info.setInfo ("Cursor Right", "Move the cursor right a little (Shift: a fine step)", "Controls", 0);
            info.addDefaultKeypress (juce::KeyPress::rightKey, 0);
            info.addDefaultKeypress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier);
            info.setActive (transport);
            break;

        case CommandIDs::clipNudgeLeft:
            info.setInfo ("Nudge Clip Left", "Move the selected clip 10 ms earlier (Shift: 100 ms)", "Clip", 0);
            info.addDefaultKeypress (juce::KeyPress::leftKey, juce::ModifierKeys::altModifier);
            info.addDefaultKeypress (juce::KeyPress::leftKey, juce::ModifierKeys::altModifier | juce::ModifierKeys::shiftModifier);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::clipNudgeRight:
            info.setInfo ("Nudge Clip Right", "Move the selected clip 10 ms later (Shift: 100 ms)", "Clip", 0);
            info.addDefaultKeypress (juce::KeyPress::rightKey, juce::ModifierKeys::altModifier);
            info.addDefaultKeypress (juce::KeyPress::rightKey, juce::ModifierKeys::altModifier | juce::ModifierKeys::shiftModifier);
            info.setActive (multitrack && multitrackView.hasSelectedClip());
            break;

        case CommandIDs::viewTallerTracks:
            info.setInfo ("Taller Tracks", "Make the multitrack tracks taller (or Alt+wheel)", "View", 0);
            info.addDefaultKeypress (juce::KeyPress::upKey, ctrl);
            info.setActive (multitrack && multitrackView.getTrackHeight() < MultitrackView::maxTrackHeight);
            break;

        case CommandIDs::viewShorterTracks:
            info.setInfo ("Shorter Tracks", "Make the multitrack tracks shorter (or Alt+wheel)", "View", 0);
            info.addDefaultKeypress (juce::KeyPress::downKey, ctrl);
            info.setActive (multitrack && multitrackView.getTrackHeight() > MultitrackView::minTrackHeight);
            break;

        case CommandIDs::clipClearEnvelope:
            info.setInfo ("Clear Volume Points", "Remove the selected clip's volume points", "Clip", 0);
            info.setActive (multitrack && multitrackView.hasSelectedClip()
                            && ! session.tracks[(size_t) multitrackView.getSelectedClip().track].clips[(size_t) multitrackView.getSelectedClip().clip].envelope.isEmpty());
            break;

        case CommandIDs::helpCheckForUpdates:
            info.setInfo ("Check for Updates...", "Check GitHub for a newer version", "Help", 0);
            break;

        case CommandIDs::helpUserGuide:
            info.setInfo ("User Guide...", "Open a short guide to PointWave in your browser", "Help", 0);
            break;

        case CommandIDs::helpShortcutCard:
            info.setInfo ("Print Shortcut Card...", "Open a printable card of the current keyboard shortcuts in your browser", "Help", 0);
            break;

        case CommandIDs::helpReportProblem:
            info.setInfo ("Report a Problem...", "Copy the details Josh needs (version, Windows, the last crash report) to send him", "Help", 0);
            break;

        case CommandIDs::helpAbout:
            info.setInfo ("About PointWave", "Show version information", "Help", 0);
            break;

        case CommandIDs::helpKeyboardShortcuts:
            info.setInfo ("Keyboard Shortcuts...", "See every action and change its keys; import keys from Reaper or ocenaudio", "Help", 0);
            break;

        case CommandIDs::markerAdd:
            info.setInfo ("Add Marker", "Add a marker at the cursor (or where you are listening, while playing)", "Markers", 0);
            info.addDefaultKeypress ('m', 0);
            info.setActive (activeMarkers() != nullptr);
            break;
        case CommandIDs::markerNext:
            info.setInfo ("Next Marker", "Move the cursor to the next marker", "Markers", 0);
            info.addDefaultKeypress (juce::KeyPress::rightKey, ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (activeMarkers() != nullptr && ! activeMarkers()->isEmpty());
            break;
        case CommandIDs::markerPrevious:
            info.setInfo ("Previous Marker", "Move the cursor to the previous marker", "Markers", 0);
            info.addDefaultKeypress (juce::KeyPress::leftKey, ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (activeMarkers() != nullptr && ! activeMarkers()->isEmpty());
            break;
        case CommandIDs::markerRename:
            info.setInfo ("Rename Marker...", "Rename the marker at the cursor (or the last one before it)", "Markers", 0);
            info.addDefaultKeypress ('m', juce::ModifierKeys::shiftModifier);
            info.setActive (markerAtCursor() >= 0);
            break;
        case CommandIDs::markerDelete:
            info.setInfo ("Delete Marker", "Delete the marker at the cursor (or the last one before it)", "Markers", 0);
            info.setActive (markerAtCursor() >= 0);
            break;
        case CommandIDs::markerDeleteAll:
            info.setInfo ("Delete All Markers", "Delete every marker in this file (or project)", "Markers", 0);
            info.setActive (activeMarkers() != nullptr && ! activeMarkers()->isEmpty());
            break;
        case CommandIDs::markerAddAtSilences:
            info.setInfo ("Add Markers at Silences...", "Put a marker in every pause (e.g. between the questions of a press conference)", "Markers", 0);
            info.setActive (ready && ! multitrack);
            break;
        case CommandIDs::editSelectSilences:
            info.setInfo ("Select Silences", "Select every pause at once (then Delete removes them all)", "Edit", 0);
            info.setActive (ready && ! multitrack);
            break;
        case CommandIDs::fileCloseProject:
            info.setInfo ("Close Project", "Close the multitrack project in the current tab", "File", 0);
            info.addDefaultKeypress (juce::KeyPress::F4Key, ctrl);
            info.setActive (multitrack);
            break;
        case CommandIDs::viewNextProject:
            info.setInfo ("Next Project Tab", "Switch to the next multitrack project", "View", 0);
            info.addDefaultKeypress (juce::KeyPress::tabKey, ctrl);
            info.setActive (multitrack && projects.size() > 1);
            break;
        case CommandIDs::viewPreviousProject:
            info.setInfo ("Previous Project Tab", "Switch to the previous multitrack project", "View", 0);
            info.addDefaultKeypress (juce::KeyPress::tabKey, ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (multitrack && projects.size() > 1);
            break;
        case CommandIDs::editInvertSelection:
            info.setInfo ("Invert Selection", "Select everything that isn't selected", "Edit", 0);
            info.addDefaultKeypress ('i', ctrl | juce::ModifierKeys::shiftModifier);
            info.setActive (ready && ! multitrack);
            break;
        case CommandIDs::editSelectNextSilence:
            info.setInfo ("Select Next Silence", "Select the next pause after the cursor (press Delete to remove it)", "Edit", 0);
            info.addDefaultKeypress ('s', juce::ModifierKeys::altModifier);
            info.setActive (ready && ! multitrack);
            break;
        case CommandIDs::viewMarkers:
            info.setInfo ("Markers List", "Show or hide the list of markers under Files", "View", 0);
            info.addDefaultKeypress ('m', ctrl | juce::ModifierKeys::altModifier);
            info.setTicked (markerPanelShown);
            break;

        default:
        {
            if (juce::isPositiveAndBelow (id - markerGotoBase, maxMarkerGoto))
            {
                const int n = id - markerGotoBase;
                info.setInfo ("Go to Marker " + juce::String (n + 1), "Move the cursor to marker " + juce::String (n + 1), "Markers", 0);
                info.addDefaultKeypress ('1' + n, 0);
                info.setActive (activeMarkers() != nullptr && n < activeMarkers()->size());
                break;
            }
            if (juce::isPositiveAndBelow (id - renderPresetBase, maxRenderPresets))
            {
                const auto presets = loadRenderPresets (*appProperties.getUserSettings());
                const int p = id - renderPresetBase;
                if (p < (int) presets.size())
                    info.setInfo ("Render Preset: " + presets[(size_t) p].name,
                                  "Open Render with the " + presets[(size_t) p].name + " preset (" + presets[(size_t) p].settings.describe() + "); Enter renders",
                                  "Render Presets", 0);
                if (p < (int) presets.size() && presets[(size_t) p].name.equalsIgnoreCase ("Guests"))
                    info.addDefaultKeypress (juce::KeyPress::F3Key, 0);   // as in Josh's Reaper setup
                if (p < (int) presets.size() && presets[(size_t) p].name.equalsIgnoreCase ("FullShow"))
                    info.addDefaultKeypress (juce::KeyPress::F4Key, 0);
                info.setActive (! rendering && (multitrack ? session.hasClips() : (activeDoc() != nullptr && activeDoc()->isReady())));
                break;
            }
            const int index = id - effectBase;
            const auto& effects = builtInEffects();
            if (juce::isPositiveAndBelow (index, (int) effects.size()) && effects[(size_t) index] != nullptr)
            {
                const auto& fx = *effects[(size_t) index];
                info.setInfo (fx.getName() + (fx.hasDialog() ? "..." : ""), fx.getDescription(), "Effects", 0);
                if (fx.getId() == "evenOutVolume")
                    info.addDefaultKeypress ('l', ctrl | juce::ModifierKeys::altModifier);
                info.setActive (canEdit());
            }
            break;
        }
    }
}

bool MainComponent::perform (const InvocationInfo& invocation)
{
    crashlog::noteAction (commands.getNameOfCommand (invocation.commandID));

    switch (invocation.commandID)
    {
        case CommandIDs::fileOpen:              showOpenDialog(); return true;
        case CommandIDs::fileClose:             closeActive(); return true;
        case CommandIDs::fileSave:              if (multitrack) saveSession (false); else save (activeDocPtr()); return true;
        case CommandIDs::fileSaveAs:            if (multitrack) saveSession (true); else saveAs (activeDocPtr()); return true;
        case CommandIDs::editUndo:              if (multitrack) undoSession(); else undo(); return true;
        case CommandIDs::editRedo:              if (multitrack) redoSession(); else redo(); return true;
        case CommandIDs::editCut:               if (multitrack) copySelectedClip (true); else cutSelection(); return true;
        case CommandIDs::editCopy:              if (multitrack) copySelectedClip (false); else copySelection(); return true;
        case CommandIDs::editPaste:             if (multitrack) pasteClip(); else paste(); return true;
        case CommandIDs::clipSplit:             splitClipsAt (multitrackView.getCursor()); return true;
        case CommandIDs::clipTrimStartToCursor: trimSelectedClipToCursor (true); return true;
        case CommandIDs::clipTrimEndToCursor:   trimSelectedClipToCursor (false); return true;
        case CommandIDs::clipProperties:        showClipProperties(); return true;
        case CommandIDs::clipDuplicate:         duplicateSelectedClip(); return true;
        case CommandIDs::clipInsertFile:        insertFileAtCursor(); return true;
        case CommandIDs::fileNewSession:        newSession(); return true;
        case CommandIDs::navNextEdge:
        case CommandIDs::navPreviousEdge:
        case CommandIDs::navTrackUp:
        case CommandIDs::navTrackDown:
        case CommandIDs::navCursorLeft:
        case CommandIDs::navCursorRight:
        case CommandIDs::clipNudgeLeft:
        case CommandIDs::clipNudgeRight:
        case CommandIDs::viewTallerTracks:
        case CommandIDs::viewShorterTracks:
        case CommandIDs::clipClearEnvelope:
            navigate (invocation.commandID, invocation.keyPress.getModifiers().isShiftDown());
            return true;
        case CommandIDs::clipMute:
            if (auto* c = selectedClip())
            {
                const bool on = ! c->mute; // all the selected clips follow the clicked one
                editSelectedClip (clipAction (on ? "Mute" : "Unmute"), [on] (Clip& clip) { clip.mute = on; });
            }
            return true;
        case CommandIDs::clipLock:
            if (auto* c = selectedClip())
            {
                const bool on = ! c->locked;
                editSelectedClip (clipAction (on ? "Lock" : "Unlock"), [on] (Clip& clip) { clip.locked = on; });
            }
            return true;
        case CommandIDs::clipNormalize:
            editSelectedClip (clipAction ("Normalize"), [] (Clip& clip)
            {
                if (const auto peak = clipPeak (clip); peak > 0.0f)
                    clip.gainDb = (float) juce::jlimit ((double) Clip::minGainDb, (double) Clip::maxGainDb, -20.0 * std::log10 ((double) peak));
            });
            return true;
        case CommandIDs::editDelete:            if (multitrack) deleteSelectedClip(); else deleteSelection(); return true;
        case CommandIDs::editTrim:              trimToSelection(); return true;
        case CommandIDs::viewEnvelope:
            if (multitrack)
            {
                multitrackView.setEnvelopeMode (! multitrackView.isEnvelopeMode());
                updateViewButtons();
                commands.commandStatusChanged();
                return true;
            }
            waveform.setEnvelopeMode (! waveform.isEnvelopeMode());
            updateViewButtons();
            commands.commandStatusChanged();
            return true;
        case CommandIDs::editApplyEnvelope:     applyEnvelopeToAudio(); return true;
        case CommandIDs::editClearEnvelope:     clearEnvelope(); return true;
        case CommandIDs::editSelectAll:         selectAll(); return true;
        case CommandIDs::editSelectNone:        selectNone(); return true;
        case CommandIDs::editSettings:          showSettings(); return true;
        case CommandIDs::viewZoomIn:            if (multitrack) multitrackView.zoomIn(); else waveform.zoomIn(); return true;
        case CommandIDs::viewZoomOut:           if (multitrack) multitrackView.zoomOut(); else waveform.zoomOut(); return true;
        case CommandIDs::viewZoomFit:           if (multitrack) multitrackView.zoomToFit(); else waveform.zoomToFit(); return true;

        case CommandIDs::viewWaveform:
            setMultitrackMode (false);
            if (waveform.isSpectrogram())
                commands.invokeDirectly (CommandIDs::viewSpectrogram, false);
            return true;

        case CommandIDs::viewZoomSelection:
            if (multitrack)
            {
                if (multitrackView.hasTimeRange())
                    multitrackView.zoomToRange (multitrackView.getRangeStart(), multitrackView.getRangeEnd());
                else if (const auto refs = multitrackView.getSelectedClips(); ! refs.empty())
                {
                    double from = std::numeric_limits<double>::max(), to = 0.0;
                    for (const auto& r : refs)
                    {
                        const auto& c = session.tracks[(size_t) r.track].clips[(size_t) r.clip];
                        from = juce::jmin (from, c.start);
                        to = juce::jmax (to, c.end());
                    }
                    multitrackView.zoomToRange (from, to);
                }
            }
            else
            {
                waveform.zoomToSelection();
            }
            return true;
        case CommandIDs::viewPageBack:          if (multitrack) multitrackView.scrollByPages (-1.0); else waveform.scrollByPages (-1.0); return true;
        case CommandIDs::viewPageForward:       if (multitrack) multitrackView.scrollByPages (1.0); else waveform.scrollByPages (1.0); return true;
        case CommandIDs::viewMultitrack:        setMultitrackMode (! multitrack); return true;
        case CommandIDs::multitrackSend:        sendToMultitrack(); return true;
        case CommandIDs::fileExportMixdown:     exportMixdown(); return true;
        case CommandIDs::fileRender:            showRenderDialog(); return true;
        case CommandIDs::fileSaveSession:       saveSession (false); return true;
        case CommandIDs::fileSaveSessionAs:     saveSession (true); return true;

        case CommandIDs::fileOpenSession:
        {
            const auto lastFolder = appProperties.getUserSettings()->getValue ("lastFolder");
            chooser = std::make_unique<juce::FileChooser> ("Open project",
                                                           lastFolder.isNotEmpty() ? juce::File (lastFolder) : juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           "*" + juce::String (sessionExtension));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) openSession (fc.getResult()); });
            return true;
        }
        case CommandIDs::fileNext:              if (docs.size() > 1) setActive ((active + 1) % (int) docs.size()); return true;
        case CommandIDs::filePrevious:          if (docs.size() > 1) setActive ((active + (int) docs.size() - 1) % (int) docs.size()); return true;
        case CommandIDs::transportPause:        pausePlayback(); return true;
        case CommandIDs::transportCursorToPlayhead: cursorToPlayhead(); return true;

        case CommandIDs::viewSpectrogram:
            if (multitrack)
            {
                setMultitrackMode (false);
                if (waveform.isSpectrogram())
                    return true;
            }
            waveform.setSpectrogram (! waveform.isSpectrogram());
            appProperties.getUserSettings()->setValue ("spectrogram", waveform.isSpectrogram());
            commands.commandStatusChanged();
            return true;

        case CommandIDs::viewDarkTheme:         setDarkTheme (! theme::isDark()); return true;

        case CommandIDs::transportRecord:       toggleRecording(); return true;
        case CommandIDs::transportRecordNewFile: if (recorder.isRecording()) stopRecording(); else startRecording (true); return true;
        case CommandIDs::transportPlayStop:     togglePlay(); return true;
        case CommandIDs::transportStop:         stopPlayback(); return true;
        case CommandIDs::transportRewind:       jumpBy (-jumpSeconds); return true;
        case CommandIDs::transportFastForward:  jumpBy (jumpSeconds); return true;
        case CommandIDs::transportGoToStart:    if (multitrack) multitrackGoTo (0.0); else goTo (0); return true;

        case CommandIDs::transportGoToEnd:
            if (multitrack)
                multitrackGoTo (session.lengthSeconds());
            else if (auto* d = activeDoc())
                goTo (d->getNumSamples());
            return true;

        case CommandIDs::transportLoop:
            loopOn = ! loopOn;
            updateLoopRegion();
            commands.commandStatusChanged();
            updateStatus();
            return true;

        case CommandIDs::analyzeLoudness:       showLoudnessStatistics(); return true;
        case CommandIDs::helpCheckForUpdates:   updates.checkNow(); showSettings (1); return true;
        case CommandIDs::helpKeyboardShortcuts: showKeyboardShortcuts(); return true;
        case CommandIDs::markerAdd:             addMarker(); return true;
        case CommandIDs::markerNext:            jumpToMarker (true); return true;
        case CommandIDs::markerPrevious:        jumpToMarker (false); return true;
        case CommandIDs::markerRename:          renameMarker (markerAtCursor()); return true;
        case CommandIDs::markerDelete:          deleteMarker (markerAtCursor()); return true;
        case CommandIDs::markerDeleteAll:       deleteAllMarkers(); return true;
        case CommandIDs::markerAddAtSilences:   addMarkersAtSilences(); return true;
        case CommandIDs::editSelectNextSilence: selectNextSilence(); return true;
        case CommandIDs::editSelectSilences:    selectSilences(); return true;
        case CommandIDs::editInvertSelection:   invertSelection(); return true;
        case CommandIDs::fileCloseProject:      closeProject (activeProject); return true;
        case CommandIDs::viewNextProject:       switchProject ((activeProject + 1) % (int) projects.size()); return true;
        case CommandIDs::viewPreviousProject:   switchProject ((activeProject + (int) projects.size() - 1) % (int) projects.size()); return true;
        case CommandIDs::viewMarkers:           markerPanelClosedByUser = markerPanelShown; showMarkerPanel (! markerPanelShown); return true;
        case CommandIDs::helpReportProblem:     showReportProblem(); return true;
        case CommandIDs::helpUserGuide:         writeUserGuide (commands, POINTWAVE_VERSION).startAsProcess(); return true;
        case CommandIDs::helpShortcutCard:      writeShortcutCard (commands, POINTWAVE_VERSION).startAsProcess(); return true;
        case CommandIDs::helpAbout:             showAbout(); return true;
        default:
            if (juce::isPositiveAndBelow (invocation.commandID - markerGotoBase, maxMarkerGoto))
            {
                goToMarker (invocation.commandID - markerGotoBase);
                return true;
            }
            if (juce::isPositiveAndBelow (invocation.commandID - renderPresetBase, maxRenderPresets))
            {
                showRenderDialog (invocation.commandID - renderPresetBase);
                return true;
            }
            if (juce::isPositiveAndBelow (invocation.commandID - effectBase, (int) builtInEffects().size()))
            {
                showEffect (invocation.commandID - effectBase);
                return true;
            }
            return false;
    }
}

void MainComponent::showAbout()
{
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                                     .withIconType (juce::MessageBoxIconType::InfoIcon)
                                                     .withTitle ("About PointWave")
                                                     .withMessage ("PointWave " + juce::String (POINTWAVE_VERSION)
                                                                   + "\nAudio editor for radio production.")
                                                     .withButton ("OK", 1),
                                                 nullptr);
}
} // namespace pointwave

namespace pointwave
{
void MainComponent::setupSplitters()
{
    auto* settings = appProperties.getUserSettings();
    filesWidth = settings->getIntValue ("layoutFilesWidth", -1);
    sideWidth = settings->getIntValue ("layoutSideWidth", -1);
    outputHeight = settings->getIntValue ("layoutOutputHeight", -1);

    // Each splitter drags one size: the Files list (from its left edge), the meter column and
    // the output panel (from the window's right and bottom, so they grow toward the workspace).
    struct Binding
    {
        Splitter& splitter;
        int& size;
        std::function<int()> current;
        int direction;
        const char* key;
    };
    const Binding bindings[] = {
        { filesSplitter, filesWidth, [this] { return fileList.getWidth(); }, 1, "layoutFilesWidth" },
        { sideSplitter, sideWidth, [this] { return meter.getWidth(); }, -1, "layoutSideWidth" },
        { outputSplitter, outputHeight, [this] { return outputPanel.getHeight(); }, -1, "layoutOutputHeight" },
    };

    for (const auto& b : bindings)
    {
        auto* size = &b.size;
        auto current = b.current;
        const auto direction = b.direction;
        const juce::String key (b.key);

        b.splitter.onDragStart = [this, current] { dragBase = current(); };
        b.splitter.onDrag = [this, size, direction] (int pixels)
        {
            *size = dragBase + direction * pixels;
            resized();
        };
        b.splitter.onDragEnd = [this, size, current, key]
        {
            *size = current(); // what the limits allowed
            appProperties.getUserSettings()->setValue (key, *size);
        };
        b.splitter.onReset = [this, size, key]
        {
            *size = -1;
            appProperties.getUserSettings()->removeValue (key);
            resized();
        };
        addAndMakeVisible (b.splitter);
    }
}
} // namespace pointwave
