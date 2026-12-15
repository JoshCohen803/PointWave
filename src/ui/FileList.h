#pragma once

#include "audio/AudioDocument.h"
#include "ui/Theme.h"

namespace pointwave
{
// "Opened Files" sidebar: one row per open file, click to switch.
class FileList final : public juce::Component,
                       private juce::ListBoxModel
{
public:
    FileList (const std::vector<std::shared_ptr<AudioDocument>>& documents);

    std::function<void (int)> onSelect;

    void setActiveIndex (int index);
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;

    const std::vector<std::shared_ptr<AudioDocument>>& docs;
    juce::ListBox list;
    bool updating = false;
};
} // namespace pointwave
