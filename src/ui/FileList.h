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
    std::function<void (int)> onClose;   // the X on a row (shown while the mouse is over it)

    void setActiveIndex (int index);
    void setPlayingIndex (int index);   // the file being heard (-1: none), marked with a play badge
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;

    const std::vector<std::shared_ptr<AudioDocument>>& docs;
    juce::ListBox list;
    IconButton add { "Open files (Ctrl+O)", Icon::plus };
    IconButton closeRow { "Close this file", Icon::close };
    int hoverRow = -1;
    int playingRow = -1;
    void setHoverRow (int row);
    bool updating = false;
};
} // namespace pointwave
