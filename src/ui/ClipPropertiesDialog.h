#pragma once

#include "multitrack/Session.h"
#include "ui/Theme.h"
#include "util/TimeFormat.h"

namespace pointwave
{
// Clip > Properties (F2, or double-click a clip): exact position, length, trim, fades, volume,
// mute and lock, typed in. onApply gets the edited clip; it returns false if the clip has gone.
class ClipPropertiesDialog final : public juce::Component
{
public:
    ClipPropertiesDialog (Clip c, juce::String trackName, std::function<bool (const Clip&)> applyFn)
        : clip (std::move (c)), track (std::move (trackName)), onApply (std::move (applyFn))
    {
        for (auto* e : { &name, &position, &length, &sourceStart, &fadeIn, &fadeOut })
        {
            e->setFont (theme::uiFont (15.0f));
            e->setJustification (juce::Justification::centredLeft);
            e->setIndents (8, 0);
            e->onReturnKey = [this] { ok(); };
            e->onTextChange = [this, e] { e->setColour (juce::TextEditor::outlineColourId, theme::border); repaint(); };
            addAndMakeVisible (e);
        }
        for (auto* e : { &position, &length, &sourceStart, &fadeIn, &fadeOut })
            e->setTooltip ("Type a time: 83.5, 1:23.5 or 0:01:23.500");

        for (auto* box : { &fadeInShape, &fadeOutShape })
        {
            box->addItemList (fadeShapeNames(), 1);
            addAndMakeVisible (box);
        }

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 26);
        volume.setRange (Clip::minGainDb, Clip::maxGainDb, 0.1);
        volume.setSkewFactorFromMidPoint (0.0);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.textFromValueFunction = [] (double v) { return v <= Clip::minGainDb ? juce::String ("-inf dB") : (v > 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; };
        volume.valueFromTextFunction = [] (const juce::String& t) { return t.containsIgnoreCase ("inf") ? (double) Clip::minGainDb : t.retainCharacters ("-+.0123456789").getDoubleValue(); };
        addAndMakeVisible (volume);

        normalize.setTooltip ("Set the clip volume so its loudest peak reaches 0 dBFS");
        normalize.onClick = [this]
        {
            Clip trial = clip;
            readInto (trial, false);
            const auto peak = clipPeak (trial);
            if (peak > 0.0f)
                volume.setValue (juce::jlimit ((double) Clip::minGainDb, (double) Clip::maxGainDb, -20.0 * std::log10 ((double) peak)));
        };
        addAndMakeVisible (normalize);

        mute.setTooltip ("Silence this clip");
        lock.setTooltip ("Stop the clip from being moved, trimmed or faded by mouse");
        addAndMakeVisible (mute);
        addAndMakeVisible (lock);

        okButton.getProperties().set ("primary", true);
        okButton.onClick = [this] { ok(); };
        cancel.onClick = [this] { close(); };
        apply.onClick = [this] { applyChanges(); };
        for (auto* b : { &okButton, &cancel, &apply })
            addAndMakeVisible (b);

        load();
        setSize (620, 530);
    }

    static void show (Clip clip, const juce::String& trackName, juce::Component* parent, std::function<bool (const Clip&)> onApply)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new ClipPropertiesDialog (std::move (clip), trackName, std::move (onApply)));
        options.dialogTitle = "Clip Properties";
        options.dialogBackgroundColour = theme::windowBg;
        options.componentToCentreAround = parent;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.escapeKeyTriggersCloseButton = true;
        options.launchAsync();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);

        for (const auto& [area, text] : labels)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::semiboldFont (13.0f));
            g.drawText (text, area, juce::Justification::centredLeft, true);
        }
        for (const auto& [area, text] : headings)
        {
            g.setColour (theme::text);
            g.setFont (theme::semiboldFont (15.0f));
            g.drawText (text, area, juce::Justification::centredLeft, true);
            g.setColour (theme::border);
            const int lineX = area.getX() + juce::GlyphArrangement::getStringWidthInt (theme::semiboldFont (15.0f), text) + 12;
            g.fillRect (lineX, area.getCentreY(), area.getRight() - lineX, 1);
        }

        // Where the audio comes from.
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        auto r = sourceArea;
        const auto& d = *clip.data;
        const auto khz = d.sampleRate / 1000.0;
        g.drawText ((clip.file != juce::File() ? clip.file.getFullPathName() : juce::String ("Audio kept with the project")),
                    r.removeFromTop (20), juce::Justification::centredLeft, true);
        g.drawText (juce::String (d.numChannels) + (d.numChannels == 1 ? " channel, " : " channels, ")
                        + juce::String (khz, khz == std::floor (khz) ? 0 : 1) + " kHz, full length " + formatTimeShort (clip.sourceSeconds(), 3)
                        + "    Track: " + track,
                    r.removeFromTop (20), juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        labels.clear();
        headings.clear();
        auto r = getLocalBounds().reduced (24, 18);

        auto heading = [&] (const juce::String& text)
        {
            headings.push_back ({ r.removeFromTop (26), text });
            r.removeFromTop (4);
        };
        auto row = [&r] { auto line = r.removeFromTop (32); r.removeFromTop (8); return line; };
        auto field = [this] (juce::Rectangle<int>& line, const juce::String& label, int labelWidth, int width)
        {
            labels.push_back ({ line.removeFromLeft (labelWidth), label });
            auto f = line.removeFromLeft (width);
            line.removeFromLeft (18);
            return f;
        };

        auto line = row();
        name.setBounds (field (line, "Name", 120, line.getWidth() - 120));

        heading ("Position");
        line = row();
        position.setBounds (field (line, "Position", 120, 130));
        length.setBounds (field (line, "Length", 70, 130));
        line = row();
        sourceStart.setBounds (field (line, "Start in source", 120, 130));

        heading ("Fades");
        line = row();
        fadeIn.setBounds (field (line, "Fade in", 120, 130));
        fadeInShape.setBounds (field (line, "Curve", 70, 160));
        line = row();
        fadeOut.setBounds (field (line, "Fade out", 120, 130));
        fadeOutShape.setBounds (field (line, "Curve", 70, 160));

        heading ("Level");
        line = row();
        normalize.setBounds (line.removeFromRight (110));
        line.removeFromRight (12);
        volume.setBounds (field (line, "Volume", 120, line.getWidth() - 120));
        line = row();
        line.removeFromLeft (120);
        mute.setBounds (line.removeFromLeft (110));
        lock.setBounds (line.removeFromLeft (140));

        heading ("Source");
        sourceArea = r.removeFromTop (42);

        auto buttons = getLocalBounds().reduced (24, 18).removeFromBottom (38);
        okButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (10);
        cancel.setBounds (buttons.removeFromRight (100));
        buttons.removeFromRight (10);
        apply.setBounds (buttons.removeFromRight (100));
    }

private:
    static juce::String timeText (double seconds) { return formatTimeShort (seconds, 3); }

    void load()
    {
        name.setText (clip.name, false);
        position.setText (timeText (clip.start), false);
        length.setText (timeText (clip.length()), false);
        sourceStart.setText (timeText (clip.sourceOffset()), false);
        fadeIn.setText (timeText (clip.fadeIn), false);
        fadeOut.setText (timeText (clip.fadeOut), false);
        fadeInShape.setSelectedItemIndex ((int) clip.fadeInShape, juce::dontSendNotification);
        fadeOutShape.setSelectedItemIndex ((int) clip.fadeOutShape, juce::dontSendNotification);
        volume.setValue (clip.gainDb, juce::dontSendNotification);
        volume.updateText();
        mute.setToggleState (clip.mute, juce::dontSendNotification);
        lock.setToggleState (clip.locked, juce::dontSendNotification);
        shown = clip;
    }

    // A time field: unchanged text keeps the exact value (no rounding to milliseconds).
    bool readTime (juce::TextEditor& e, double original, double& out, bool flagErrors)
    {
        if (e.getText().trim() == timeText (original))
        {
            out = original;
            return true;
        }
        const auto t = parseTime (e.getText());
        if (t < 0.0)
        {
            if (flagErrors)
            {
                e.setColour (juce::TextEditor::outlineColourId, theme::error);
                e.grabKeyboardFocus();
                e.repaint();
            }
            return false;
        }
        out = t;
        return true;
    }

    bool readInto (Clip& c, bool flagErrors)
    {
        double pos = 0, len = 0, src = 0, fi = 0, fo = 0;
        if (! readTime (position, shown.start, pos, flagErrors) || ! readTime (length, shown.length(), len, flagErrors)
            || ! readTime (sourceStart, shown.sourceOffset(), src, flagErrors) || ! readTime (fadeIn, shown.fadeIn, fi, flagErrors)
            || ! readTime (fadeOut, shown.fadeOut, fo, flagErrors))
            return false;

        const auto rate = c.rate();
        const auto total = c.data->numSamples;
        const auto minSamples = juce::jmin (total, (juce::int64) std::ceil (Clip::minLength * rate));

        if (name.getText().trim().isNotEmpty())
            c.name = name.getText().trim();
        c.start = pos;
        if (src != shown.sourceOffset())
            c.sourceStart = juce::jlimit<juce::int64> (0, total - minSamples, (juce::int64) std::llround (src * rate));
        const auto lengthSamples = len != shown.length() ? (juce::int64) std::llround (len * rate) : shown.playSamples();
        c.sourceLength = juce::jlimit<juce::int64> (minSamples, total - c.sourceStart, lengthSamples);

        if (fi != shown.fadeIn)   { c.fadeIn = fi;  c.fadeInAuto = false; }
        if (fo != shown.fadeOut)  { c.fadeOut = fo; c.fadeOutAuto = false; }
        c.fadeIn = juce::jlimit (0.0, c.length(), c.fadeIn);
        c.fadeOut = juce::jlimit (0.0, c.length(), c.fadeOut);
        c.fadeInShape = (FadeShape) juce::jmax (0, fadeInShape.getSelectedItemIndex());
        c.fadeOutShape = (FadeShape) juce::jmax (0, fadeOutShape.getSelectedItemIndex());
        c.gainDb = (float) volume.getValue();
        c.mute = mute.getToggleState();
        c.locked = lock.getToggleState();
        return true;
    }

    bool applyChanges()
    {
        Clip edited = clip;
        if (! readInto (edited, true))
            return false;
        if (onApply && ! onApply (edited))
        {
            close();
            return false;
        }
        clip = edited;
        load();
        return true;
    }

    void ok()
    {
        if (applyChanges())
            close();
    }

    void close()
    {
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>())
            w->exitModalState (0);
    }

    Clip clip, shown;
    juce::String track;
    std::function<bool (const Clip&)> onApply;

    juce::TextEditor name, position, length, sourceStart, fadeIn, fadeOut;
    juce::ComboBox fadeInShape, fadeOutShape;
    juce::Slider volume;
    juce::TextButton normalize { "Normalize" };
    juce::ToggleButton mute { "Mute" }, lock { "Lock position" };
    juce::TextButton okButton { "OK" }, cancel { "Cancel" }, apply { "Apply" };

    std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels, headings;
    juce::Rectangle<int> sourceArea;
};
} // namespace pointwave
