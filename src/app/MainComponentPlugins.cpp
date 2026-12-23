// MainComponent: VST3 plug-ins as offline effects.
//
// Preview runs the plug-in live as the playback engine's insert (prepared for the
// output device). Apply renders the selection through the plug-in offline, at the
// file's sample rate, on a background thread, and makes it one undoable edit.

#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "edit/EditOps.h"
#include "platform/NativeWindow.h"
#include "ui/PluginPanel.h"
#include "util/TimeFormat.h"

namespace pointwave
{
void MainComponent::addPluginMenu (juce::PopupMenu& menu)
{
    menuPlugins = pluginHost->getEffects();

    juce::PopupMenu plugins;
    juce::String lastMaker;
    for (int i = 0; i < menuPlugins.size(); ++i)
    {
        const auto& d = menuPlugins.getReference (i);
        if (d.manufacturerName != lastMaker)
        {
            plugins.addSectionHeader (d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other"));
            lastMaker = d.manufacturerName;
        }
        plugins.addItem (pluginMenuBase + i, d.name, canEdit());
    }

    if (menuPlugins.isEmpty())
        plugins.addItem (pluginScanMenuItem + 1, "No plug-ins found yet", false);

    plugins.addSeparator();
    plugins.addItem (pluginScanMenuItem, "Find Plug-ins...");
    menu.addSubMenu ("VST3 Plug-ins", plugins);
}

void MainComponent::menuItemSelected (int menuItemID, int)
{
    if (menuItemID == pluginScanMenuItem)
        showSettings (3);
    else if (juce::isPositiveAndBelow (menuItemID - pluginMenuBase, menuPlugins.size()))
        showPluginEffect (menuPlugins[menuItemID - pluginMenuBase]);
    else if (juce::isPositiveAndBelow (menuItemID - recentSessionBase, 10))
    {
        juce::RecentlyOpenedFilesList recent;
        recent.setMaxNumberOfItems (10);
        recent.restoreFromString (appProperties.getUserSettings()->getValue ("recentSessions"));
        recent.removeNonExistentFiles();
        const auto file = recent.getFile (menuItemID - recentSessionBase);
        if (file.existsAsFile())
            openSession (file);
    }
}

void MainComponent::showPluginEffect (const juce::PluginDescription& description)
{
    auto doc = activeDocPtr();
    if (doc == nullptr || ! canEdit())
        return;

    if (engine.isPlaying())
        stopPlayback();

    // An instance prepared for the output device, for previewing.
    const auto rate = engine.getDeviceSampleRate();
    const auto block = engine.getDeviceBlockSize();
    juce::String error;
    std::shared_ptr<juce::AudioPluginInstance> plugin = pluginHost->create (description, rate, block, error);
    if (plugin == nullptr)
    {
        showEditError (error);
        return;
    }
    pluginHost->restoreState (description, *plugin);
    plugin->setNonRealtime (false);
    plugin->prepareToPlay (rate, block);

    const auto scope = doc->hasSelection()
                         ? "the selection (" + formatTimeShort ((double) (doc->selEnd - doc->selStart) / doc->getSampleRate(), 3) + ")"
                         : juce::String ("the whole file");

    auto* panel = new PluginPanel (plugin, scope);
    juce::Component::SafePointer<MainComponent> safeThis (this);

    auto close = [safeThis]
    {
        if (auto* self = safeThis.getComponent())
        {
            self->stopPreview();
            if (auto* w = self->effectWindow.getComponent())
                w->exitModalState (0);
        }
    };

    panel->onPreview = [safeThis, plugin] (bool on)
    {
        auto* self = safeThis.getComponent();
        auto* d = self != nullptr ? self->activeDoc() : nullptr;
        if (d == nullptr)
            return;

        if (! on)
        {
            self->stopPreview();
            return;
        }

        // Play the file itself (looping the selection) through the plug-in.
        if (self->playingOther())
            self->stopPlayback();   // the engine must hold this file
        self->engine.setInsert (plugin);
        self->pluginPreview = self->previewing = true;
        self->previewOffset = 0;
        const auto from = d->hasSelection() ? d->selStart : d->cursor;
        const auto to = d->hasSelection() ? d->selEnd : d->getNumSamples();
        self->engine.setLoop (true, from, to);
        self->engine.play (from, to);
        self->updateStatus();
    };

    panel->onApply = [safeThis, plugin, description, close]
    {
        if (auto* self = safeThis.getComponent())
        {
            self->stopPreview();
            self->pluginHost->saveState (description, *plugin);
        }
        close();
        if (auto* self = safeThis.getComponent())
            self->runPluginEffect (plugin, description);
    };
    panel->onCancel = close;

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (panel);
    options.dialogTitle = description.name;
    options.dialogBackgroundColour = theme::windowBg;
    options.componentToCentreAround = this;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.escapeKeyTriggersCloseButton = true;
    effectWindow = options.launchAsync();

    if (auto* w = effectWindow.getComponent())
    {
        if (auto* peer = w->getPeer())
            platform::setDarkTitleBar (peer->getNativeHandle(), theme::isDark(), theme::windowBg.getARGB());

        juce::ModalComponentManager::getInstance()->attachCallback (w, juce::ModalCallbackFunction::create ([safeThis] (int)
        {
            if (auto* self = safeThis.getComponent())
                self->stopPreview();
        }));
    }
}

void MainComponent::runPluginEffect (std::shared_ptr<juce::AudioPluginInstance> plugin,
                                     const juce::PluginDescription& description)
{
    auto doc = activeDocPtr();
    if (doc == nullptr || ! canEdit() || plugin == nullptr)
        return;

    const auto start = doc->hasSelection() ? doc->selStart : 0;
    const auto length = doc->hasSelection() ? doc->selEnd - doc->selStart : doc->getNumSamples();
    if (length <= 0)
        return;

    // Re-prepare for offline rendering at the file's own rate (on the message thread,
    // where plug-ins expect it). The preview insert is already gone.
    constexpr int blockSize = 4096;
    const auto data = doc->data;
    plugin->releaseResources();
    plugin->setNonRealtime (true);
    plugin->setPlayConfigDetails (plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels(),
                                  data->sampleRate, blockSize);
    plugin->prepareToPlay (data->sampleRate, blockSize);

    doc->processing = description.name;
    doc->processProgress = 0.0f;
    doc->cancelProcessing = false;
    commands.commandStatusChanged();
    updateStatus();

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* shutdown = &shuttingDown;
    const auto name = description.name;

    loader.addJob ([doc, data, start, length, plugin, name, safeThis, shutdown]() mutable
    {
        juce::String error;
        juce::AudioBuffer<float> out;
        bool ok = true;

        try
        {
            const int docChannels = data->numChannels;
            const int inChannels = plugin->getTotalNumInputChannels();
            const int outChannels = plugin->getTotalNumOutputChannels();
            const int work = juce::jmax (inChannels, outChannels, 1);
            const auto latency = (juce::int64) juce::jmax (0, plugin->getLatencySamples());

            out.setSize (docChannels, (int) length);
            out.clear();
            juce::AudioBuffer<float> block (work, blockSize);
            juce::MidiBuffer midi;

            // Feed the selection plus 'latency' samples of silence, and drop the first
            // 'latency' output samples, so the result lines up with the original.
            for (juce::int64 pos = 0; pos < length + latency && ok; pos += blockSize)
            {
                const int n = blockSize;
                block.clear();

                for (int ch = 0; ch < inChannels; ++ch)
                {
                    const int src = docChannels == 1 ? 0 : juce::jmin (ch, docChannels - 1);
                    const auto available = juce::jlimit<juce::int64> (0, n, length - pos);
                    if (available > 0)
                        block.copyFrom (ch, 0, data->buffer, src, (int) (start + pos), (int) available);
                }

                midi.clear();
                plugin->processBlock (block, midi);

                for (int i = 0; i < n; ++i)
                {
                    const auto target = pos + i - latency;
                    if (target < 0 || target >= length)
                        continue;

                    if (docChannels == 1 && outChannels > 1)
                        out.setSample (0, (int) target, 0.5f * (block.getSample (0, i) + block.getSample (1, i)));
                    else
                        for (int ch = 0; ch < docChannels; ++ch)
                            out.setSample (ch, (int) target, block.getSample (juce::jmin (ch, outChannels - 1), i));
                }

                doc->processProgress = (float) juce::jmin (1.0, (double) (pos + n) / (double) (length + latency));
                if (doc->cancelProcessing.load() || shutdown->load())
                    ok = false;
            }
        }
        catch (const std::bad_alloc&)
        {
            ok = false;
            error = "There isn't enough memory to apply " + name + ".";
        }

        if (shutdown->load())
            return;

        // The plug-in is released on the message thread, like it was created.
        juce::MessageManager::callAsync ([doc, data, start, length, name, safeThis, ok, error,
                                          out = std::move (out), plugin = std::move (plugin)]() mutable
        {
            doc->processing.clear();
            plugin->releaseResources();
            plugin.reset();

            auto* self = safeThis.getComponent();
            if (self == nullptr)
                return;

            if (ok && doc->data == data)
                self->applyEdit (*doc, name, start, length, out, doc->cursor, doc->selStart, doc->selEnd, true);
            else if (error.isNotEmpty())
                self->showEditError (error);

            self->fileList.refresh();
            self->commands.commandStatusChanged();
            self->updateStatus();
        });
    });
}
} // namespace pointwave
