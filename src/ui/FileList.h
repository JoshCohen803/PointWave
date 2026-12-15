#pragma once

#include "audio/AudioDocument.h"
#include "ui/IconButton.h"
#include "ui/Theme.h"

namespace pointwave
{
// "Files" sidebar card: one row per open file with a little picture of its waveform.
// Click to switch files, drag a row onto the multitrack view to add it there.
class FileList final : public juce::Component,
                       private juce::ListBoxModel
{
public:
    FileList (const std::vector<std::shared_ptr<AudioDocument>>& documents);

    std::function<void (int)> onSelect;
    std::function<void()> onAdd;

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
    IconButton add { "Open files (Ctrl+O)", Icon::plus };
    bool updating = false;
};
} // namespace pointwave
