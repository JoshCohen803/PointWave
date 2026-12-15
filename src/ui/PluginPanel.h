#pragma once

#include "ui/Theme.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace pointwave
{
// A VST3 plug-in's own editor (or a generic one if it has none) with
// Preview / Apply / Cancel underneath. Follows the editor's size.
class PluginPanel final : public juce::Component,
                          private juce::ComponentListener
{
public:
    PluginPanel (std::shared_ptr<juce::AudioPluginInstance> instance, juce::String scopeText)
        : plugin (std::move (instance)), scope (std::move (scopeText))
    {
        if (plugin->hasEditor())
            editor.reset (plugin->createEditorAndMakeActive());
        if (editor == nullptr)
            editor = std::make_unique<juce::GenericAudioProcessorEditor> (*plugin);

        addAndMakeVisible (*editor);
        editor->addComponentListener (this);

        preview.setClickingTogglesState (true);
        preview.onClick = [this] { if (onPreview) onPreview (preview.getToggleState()); };
        apply.onClick = [this] { if (onApply) onApply(); };
        cancel.onClick = [this] { if (onCancel) onCancel(); };
        for (auto* b : { &preview, &apply, &cancel })
            addAndMakeVisible (b);

        updateSize();
    }

    ~PluginPanel() override
    {
        if (editor != nullptr)
        {
            editor->removeComponentListener (this);
            editor.reset(); // before the plug-in can go away
        }
    }

    std::function<void (bool on)> onPreview;
    std::function<void()> onApply, onCancel;

    void setPreviewing (bool on) { preview.setToggleState (on, juce::dontSendNotification); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::border);
        g.drawHorizontalLine (getHeight() - barHeight, 0.0f, (float) getWidth());
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.5f));
        auto bar = getLocalBounds().removeFromBottom (barHeight).reduced (12, 8);
        bar.removeFromLeft (90 + 12);
        bar.removeFromRight (2 * 90 + 8 + 12);
        g.drawText ("Applies to " + scope, bar, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromBottom (barHeight).reduced (12, 8);
        if (editor != nullptr)
            editor->setBounds (editor->getBounds().withPosition (0, 0));

        cancel.setBounds (bar.removeFromRight (90));
        bar.removeFromRight (8);
        apply.setBounds (bar.removeFromRight (90));
        preview.setBounds (bar.removeFromLeft (90));
    }

private:
    static constexpr int barHeight = 44;

    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override
    {
        if (wasResized)
            updateSize();
    }

    void updateSize()
    {
        setSize (juce::jmax (460, editor->getWidth()), editor->getHeight() + barHeight);
    }

    std::shared_ptr<juce::AudioPluginInstance> plugin; // declared first: outlives the editor
    juce::String scope;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::TextButton preview { "Preview" }, apply { "Apply" }, cancel { "Cancel" };
};
} // namespace pointwave
