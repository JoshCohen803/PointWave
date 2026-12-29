#pragma once

#include "audio/AudioDocument.h"
#include "ui/IconButton.h"
#include "ui/Theme.h"

namespace pointwave
{
// "Files" sidebar card: one row per open file with a little picture of its waveform.
// Click to switch files, drag a row onto the multitrack view to add it there. Ctrl+click and
// Shift+click select several (like ocenaudio); right-click for Close Selected Files and more.
class FileList final : public juce::Component,
                       private juce::ListBoxModel
{
public:
    FileList (const std::vector<std::shared_ptr<AudioDocument>>& documents);

    std::function<void (int)> onSelect;
    std::function<void()> onAdd;
    std::function<void (int)> onClose;   // the X on a row (shown while the mouse is over it)
    std::function<void (std::vector<int>)> onCloseMany;   // Close Selected Files / Close Other Files

    // The selected rows (always includes the active file's when it is selected), in order.
    std::vector<int> getSelectedRows() const;
    void selectAll();

    void setActiveIndex (int index);
    void setPlayingIndex (int index);   // the file being heard (-1: none), marked with a play badge
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void showMenu (int row);
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;

    const std::vector<std::shared_ptr<AudioDocument>>& docs;
    juce::ListBox list;
    IconButton add { "Open files (Ctrl+O)", Icon::plus };
    IconButton closeRow { "Close this file", Icon::close };
    int hoverRow = -1;
    int playingRow = -1;
    int activeRow = -1;   // the file on screen (one of the selected rows, or alone)
    int pressRow = -1;    // the row the mouse went down on (the one a drag carries)
    size_t knownCount = 0;   // files at the last refresh: when it changes the selected row numbers are stale
    void setHoverRow (int row);
    bool updating = false;
};
} // namespace pointwave
