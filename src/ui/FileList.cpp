#include "ui/FileList.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
constexpr int headerHeight = 48;
constexpr int rowHeight = 62;

// The file's own waveform, in miniature (or a placeholder while it loads).
void drawThumbnail (juce::Graphics& g, juce::Rectangle<float> r, const AudioDocument& doc)
{
    g.setColour (theme::waveBg);
    g.fillRoundedRectangle (r, theme::radiusSmall);
    g.setColour (theme::border);
    g.drawRoundedRectangle (r.reduced (0.5f), theme::radiusSmall, 1.0f);

    auto inner = r.reduced (4.0f, 5.0f);
    const auto cy = inner.getCentreY();
    const auto half = inner.getHeight() * 0.5f;

    if (doc.data == nullptr || doc.data->numSamples <= 0)
    {
        g.setColour (theme::textDim.withAlpha (0.5f));
        g.fillRect (inner.getX(), cy - 0.5f, inner.getWidth(), 1.0f);
        return;
    }

    const auto& data = *doc.data;
    const int columns = (int) inner.getWidth();
    g.setGradientFill (theme::waveGradient (cy, half, false));
    for (int x = 0; x < columns; ++x)
    {
        const auto s0 = (juce::int64) ((double) x / columns * (double) data.numSamples);
        const auto s1 = juce::jmax (s0 + 1, (juce::int64) ((double) (x + 1) / columns * (double) data.numSamples));
        float peak = 0.0f;
        for (int ch = 0; ch < data.numChannels; ++ch)
        {
            const auto mm = data.getMinMax (ch, s0, s1);
            peak = juce::jmax (peak, std::abs (mm.lo), std::abs (mm.hi));
        }
        const auto h = juce::jmax (1.0f, juce::jmin (1.0f, peak) * half);
        g.fillRect (inner.getX() + (float) x, cy - h, 1.0f, h * 2.0f);
    }
}
} // namespace

FileList::FileList (const std::vector<std::shared_ptr<AudioDocument>>& documents)
    : docs (documents)
{
    list.setModel (this);
    list.setRowHeight (rowHeight);
    list.setRowSelectedOnMouseDown (false); // so a row can be dragged to the multitrack view without switching to it
    list.setOutlineThickness (0);
    list.setWantsKeyboardFocus (false);
    list.setMouseClickGrabsKeyboardFocus (false);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);

    add.setIconScale (0.55f);
    add.onClick = [this] { if (onAdd) onAdd(); };
    addAndMakeVisible (add);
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
    repaint();
}

void FileList::paint (juce::Graphics& g)
{
    const auto card = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (theme::panelBg);
    g.fillRoundedRectangle (card, theme::radiusLarge);
    g.setColour (theme::border);
    g.drawRoundedRectangle (card, theme::radiusLarge, 1.0f);

    auto header = getLocalBounds().removeFromTop (headerHeight).reduced (16, 0);
    g.setColour (theme::text);
    g.setFont (theme::semiboldFont (15.0f));
    const juce::String title ("Files");
    g.drawText (title, header, juce::Justification::centredLeft);

    if (! docs.empty())
    {
        // Count badge
        const auto titleWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
        const juce::String count (docs.size());
        g.setFont (theme::semiboldFont (11.5f));
        const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), count) + 12.0f;
        auto badge = juce::Rectangle<float> ((float) header.getX() + titleWidth + 8.0f, (float) header.getCentreY() - 9.0f, w, 18.0f);
        g.setColour (theme::controlBg);
        g.fillRoundedRectangle (badge, 9.0f);
        g.setColour (theme::textDim);
        g.drawText (count, badge, juce::Justification::centred);
    }

    if (docs.empty())
    {
        auto area = getLocalBounds().withTrimmedTop (headerHeight + 30).reduced (20, 0).removeFromTop (110);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (14.0f));
        g.drawFittedText ("No files open yet.\n\nPress Ctrl+O or drop\nWAV, MP3 or FLAC files here.",
                          area, juce::Justification::centredTop, 5);
    }
}

void FileList::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (headerHeight);
    add.setBounds (header.removeFromRight (headerHeight).withSizeKeepingCentre (32, 32).translated (-6, 0));
    list.setBounds (r.reduced (8, 0).withTrimmedBottom (8));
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
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.0f, 2.0f);

    if (selected)
    {
        g.setColour (theme::rowSelected);
        g.fillRoundedRectangle (bounds, theme::radius);
        g.setColour (theme::accent);
        g.fillRoundedRectangle (bounds.withWidth (3.0f).reduced (0.0f, 12.0f), 1.5f);
    }

    auto r = bounds.toNearestInt().reduced (10, 6);
    drawThumbnail (g, r.removeFromLeft (52).toFloat(), doc);
    r.removeFromLeft (12);

    // Name (with * when edited)
    auto nameRow = r.removeFromTop (r.getHeight() / 2);
    g.setColour (theme::text);
    g.setFont (theme::semiboldFont (14.0f));
    g.drawText (doc.file.getFileName() + (doc.isReady() && doc.isModified() ? "  *" : ""), nameRow,
                juce::Justification::bottomLeft, true);

    juce::String detail;
    auto colour = theme::textDim;

    if (doc.error.isNotEmpty())
    {
        detail = doc.error;
        colour = theme::error;
    }
    else if (doc.processing.isNotEmpty())
        detail = doc.processing + "... " + juce::String (juce::roundToInt (doc.processProgress.load() * 100.0f)) + "%";
    else if (doc.saving)
        detail = "Saving... " + juce::String (juce::roundToInt (doc.saveProgress.load() * 100.0f)) + "%";
    else if (doc.loading)
        detail = "Loading... " + juce::String (juce::roundToInt (doc.loadProgress.load() * 100.0f)) + "%";

    auto detailRow = r.withTrimmedTop (3);
    g.setFont (theme::uiFont (12.5f));

    if (detail.isEmpty() && doc.data != nullptr)
    {
        // Format badge, then length and rate.
        const auto format = doc.formatName.toUpperCase();
        g.setFont (theme::semiboldFont (10.5f));
        const auto bw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), format) + 10.0f;
        auto badge = detailRow.removeFromLeft ((int) bw).withHeight (16).toFloat();
        g.setColour (theme::accent.withAlpha (theme::isDark() ? 0.22f : 0.14f));
        g.fillRoundedRectangle (badge, 4.0f);
        g.setColour (theme::isDark() ? theme::accent.brighter (0.6f) : theme::accent);
        g.drawText (format, badge, juce::Justification::centred);
        detailRow.removeFromLeft (8);

        const auto khz = doc.data->sampleRate / 1000.0;
        detail = formatTimeShort (doc.data->getLengthSeconds(), 1) + juce::String::fromUTF8 ("  \xc2\xb7  ")
               + juce::String (khz, khz == std::floor (khz) ? 0 : 1) + " kHz";
        g.setFont (theme::uiFont (12.5f));
        g.setColour (theme::textDim);
        g.drawText (detail, detailRow.withHeight (16), juce::Justification::centredLeft, true);

        // Loading/processing bars are drawn below; nothing more to do here.
        return;
    }

    g.setColour (colour);
    g.drawText (detail, detailRow.withHeight (16), juce::Justification::centredLeft, true);

    // Progress bar for loading / saving / processing.
    float progress = -1.0f;
    if (doc.processing.isNotEmpty()) progress = doc.processProgress.load();
    else if (doc.saving)             progress = doc.saveProgress.load();
    else if (doc.loading)            progress = doc.loadProgress.load();
    if (progress >= 0.0f)
    {
        auto bar = r.withTrimmedTop (22).withHeight (3).toFloat();
        g.setColour (theme::controlBg);
        g.fillRoundedRectangle (bar, 1.5f);
        g.setColour (theme::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress)), 1.5f);
    }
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
