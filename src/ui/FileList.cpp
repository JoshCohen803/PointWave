#include "ui/FileList.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
constexpr int headerHeight = 24;

void drawFileIcon (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (theme::waveBg);
    g.fillRect (r);
    g.setColour (theme::wave);

    // A tiny stylised waveform.
    const float heights[] = { 0.25f, 0.55f, 0.85f, 0.45f, 0.7f, 0.3f, 0.6f, 0.2f };
    const auto barW = r.getWidth() / 10.0f;
    for (int i = 0; i < 8; ++i)
    {
        const auto h = r.getHeight() * 0.8f * heights[i];
        g.fillRect (r.getX() + barW * (float) (i + 1), r.getCentreY() - h * 0.5f, barW * 0.6f, h);
    }
}
} // namespace

FileList::FileList (const std::vector<std::shared_ptr<AudioDocument>>& documents)
    : docs (documents)
{
    list.setModel (this);
    list.setRowHeight (40);
    list.setRowSelectedOnMouseDown (false); // so a row can be dragged to the multitrack view without switching to it
    list.setOutlineThickness (0);
    list.setWantsKeyboardFocus (false);
    list.setMouseClickGrabsKeyboardFocus (false);
    addAndMakeVisible (list);
}

void FileList::setActiveIndex (int index)
{
    const juce::ScopedValueSetter<bool> guard (updating, true);
    if (index >= 0)
        list.selectRow (index, false, true);
    else
        list.deselectAllRows();
}

void FileList::refresh()
{
    list.updateContent();
    list.repaint();
}

void FileList::paint (juce::Graphics& g)
{
    g.fillAll (theme::panelBg);

    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (theme::windowBg);
    g.fillRect (header);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (12.0f, true));
    g.drawText ("Opened Files", header.reduced (8, 0), juce::Justification::centredLeft);
    g.setColour (theme::border);
    g.drawHorizontalLine (headerHeight - 1, 0.0f, (float) getWidth());
    g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());

    if (docs.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.0f));
        g.drawFittedText ("No files open.\nPress Ctrl+O or drop\nWAV / MP3 files here.",
                          getLocalBounds().withTrimmedTop (headerHeight + 16).reduced (12, 0).removeFromTop (60),
                          juce::Justification::centredTop, 3);
    }
}

void FileList::resized()
{
    list.setBounds (getLocalBounds().withTrimmedTop (headerHeight).withTrimmedRight (1));
}

int FileList::getNumRows()
{
    return (int) docs.size();
}

void FileList::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= (int) docs.size())
        return;

    const auto& doc = *docs[(size_t) row];

    if (selected)
        g.fillAll (theme::rowSelected);

    auto r = juce::Rectangle<int> (0, 0, width, height).reduced (6, 4);
    drawFileIcon (g, r.removeFromLeft (28).withSizeKeepingCentre (28, 24).toFloat());
    r.removeFromLeft (8);

    g.setColour (theme::text);
    g.setFont (theme::uiFont (13.0f));
    g.drawText (doc.file.getFileName() + (doc.isReady() && doc.isModified() ? " *" : ""), r.removeFromTop (r.getHeight() / 2), juce::Justification::bottomLeft, true);

    juce::String detail;
    auto colour = theme::textDim;

    if (doc.error.isNotEmpty())
    {
        detail = doc.error;
        colour = theme::error;
    }
    else if (doc.processing.isNotEmpty())
    {
        detail = doc.processing + "... " + juce::String (juce::roundToInt (doc.processProgress.load() * 100.0f)) + "%";
    }
    else if (doc.saving)
    {
        detail = "Saving... " + juce::String (juce::roundToInt (doc.saveProgress.load() * 100.0f)) + "%";
    }
    else if (doc.loading)
    {
        detail = "Loading... " + juce::String (juce::roundToInt (doc.loadProgress.load() * 100.0f)) + "%";
    }
    else if (doc.data != nullptr)
    {
        detail = doc.formatName.toUpperCase() + juce::String::fromUTF8 ("  \xc2\xb7  ") + formatTimeShort (doc.data->getLengthSeconds(), 1);
    }

    g.setColour (colour);
    g.setFont (theme::uiFont (11.5f));
    g.drawText (detail, r, juce::Justification::topLeft, true);

    g.setColour (theme::border.withAlpha (0.5f));
    g.drawHorizontalLine (height - 1, 0.0f, (float) width);
}

juce::var FileList::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (rows.size() != 1 || ! juce::isPositiveAndBelow (rows[0], (int) docs.size()) || ! docs[(size_t) rows[0]]->isReady())
        return {};
    return "pointwave-doc:" + juce::String (rows[0]);
}

void FileList::selectedRowsChanged (int lastRowSelected)
{
    if (! updating && onSelect != nullptr && lastRowSelected >= 0)
        onSelect (lastRowSelected);
}
} // namespace pointwave
