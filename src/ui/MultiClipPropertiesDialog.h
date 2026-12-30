#pragma once

#include "multitrack/Session.h"
#include "ui/Theme.h"
#include "util/TimeFormat.h"

namespace pointwave
{
// Clip > Properties with several clips selected: change their volume together (by so many dB),
// set their fades and curves, mute or lock them. Anything left blank or "Leave as is" stays as
// each clip has it.
class MultiClipPropertiesDialog final : public juce::Component
{
public:
    struct Changes
    {
        double volumeChangeDb = 0.0;
        std::optional<double> fadeIn, fadeOut;
        int fadeInShape = -1, fadeOutShape = -1;   // -1: leave as is
        int mute = -1, lock = -1;                  // -1: leave as is, 0: off, 1: on

        void applyTo (Clip& c) const
        {
            if (volumeChangeDb != 0.0 && c.gainDb > Clip::minGainDb)
                c.gainDb = (float) juce::jlimit ((double) Clip::minGainDb, (double) Clip::maxGainDb, (double) c.gainDb + volumeChangeDb);
            if (fadeIn)
            {
                c.fadeIn = juce::jlimit (0.0, c.length(), *fadeIn);
                c.fadeInAuto = false;
            }
            if (fadeOut)
            {
                c.fadeOut = juce::jlimit (0.0, c.length(), *fadeOut);
                c.fadeOutAuto = false;
            }
            if (fadeInShape >= 0)  c.fadeInShape = (FadeShape) fadeInShape;
            if (fadeOutShape >= 0) c.fadeOutShape = (FadeShape) fadeOutShape;
            if (mute >= 0)         c.mute = mute == 1;
            if (lock >= 0)         c.locked = lock == 1;
        }
    };

    MultiClipPropertiesDialog (int count, std::function<void (const Changes&)> applyFn)
        : numClips (count), onApply (std::move (applyFn))
    {
        for (auto* e : { &fadeIn, &fadeOut })
        {
            e->setFont (theme::uiFont (15.0f));
            e->setJustification (juce::Justification::centredLeft);
            e->setIndents (8, 0);
            e->setTextToShowWhenEmpty ("Leave as is", theme::textDim);
            e->setTooltip ("Type a time (2, 0.5 or 0:01.5), or leave it empty to keep each clip's own fade");
            e->onReturnKey = [this] { ok(); };
            e->onTextChange = [e] { e->setColour (juce::TextEditor::outlineColourId, theme::border); e->repaint(); };
            addAndMakeVisible (e);
        }

        for (auto* box : { &fadeInShape, &fadeOutShape })
        {
            box->addItem ("Leave as is", 1);
            box->addSeparator();
            box->addItemList (fadeShapeNames(), 2);
            box->setSelectedId (1, juce::dontSendNotification);
            addAndMakeVisible (box);
        }
        for (auto* box : { &mute, &lock })
        {
            box->addItem ("Leave as is", 1);
            box->addItem ("On", 2);
            box->addItem ("Off", 3);
            box->setSelectedId (1, juce::dontSendNotification);
            addAndMakeVisible (box);
        }

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 26);
        volume.setRange (-24.0, 24.0, 0.1);
        volume.setValue (0.0, juce::dontSendNotification);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.textFromValueFunction = [] (double v) { return (v > 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; };
        volume.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-+.0123456789").getDoubleValue(); };
        volume.setTooltip ("Added to each clip's own volume, so their balance stays the same");
        volume.updateText();
        addAndMakeVisible (volume);

        okButton.getProperties().set ("primary", true);
        okButton.onClick = [this] { ok(); };
        cancel.onClick = [this] { close(); };
        for (auto* b : { &okButton, &cancel })
            addAndMakeVisible (b);

        setSize (600, 400);
    }

    static void show (int count, juce::Component* parent, std::function<void (const Changes&)> onApply)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new MultiClipPropertiesDialog (count, std::move (onApply)));
        options.dialogTitle = "Properties of " + juce::String (count) + " Clips";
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
        g.setColour (theme::text);
        g.setFont (theme::semiboldFont (16.0f));
        g.drawText (juce::String (numClips) + " clips selected", titleArea, juce::Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.5f));
        g.drawText ("Only what you change here is changed; the rest stays as each clip has it.", noteArea,
                    juce::Justification::centredLeft, true);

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
    }

    void resized() override
    {
        labels.clear();
        headings.clear();
        auto r = getLocalBounds().reduced (24, 18);
        titleArea = r.removeFromTop (24);
        noteArea = r.removeFromTop (22);
        r.removeFromTop (10);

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

        heading ("Level");
        auto line = row();
        volume.setBounds (field (line, "Change volume", 130, line.getWidth() - 130));
        line = row();
        mute.setBounds (field (line, "Mute", 130, 140));
        lock.setBounds (field (line, "Lock", 50, 140));

        heading ("Fades");
        line = row();
        fadeIn.setBounds (field (line, "Fade in", 130, 130));
        fadeInShape.setBounds (field (line, "Curve", 60, 170));
        line = row();
        fadeOut.setBounds (field (line, "Fade out", 130, 130));
        fadeOutShape.setBounds (field (line, "Curve", 60, 170));

        auto buttons = getLocalBounds().reduced (24, 18).removeFromBottom (38);
        okButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (10);
        cancel.setBounds (buttons.removeFromRight (100));
    }

private:
    bool readFade (juce::TextEditor& e, std::optional<double>& out)
    {
        const auto text = e.getText().trim();
        if (text.isEmpty())
            return true;
        const auto t = parseTime (text);
        if (t < 0.0)
        {
            e.setColour (juce::TextEditor::outlineColourId, theme::error);
            e.grabKeyboardFocus();
            e.repaint();
            return false;
        }
        out = t;
        return true;
    }

    void ok()
    {
        Changes changes;
        if (! readFade (fadeIn, changes.fadeIn) || ! readFade (fadeOut, changes.fadeOut))
            return;
        changes.volumeChangeDb = volume.getValue();
        changes.fadeInShape = fadeInShape.getSelectedId() >= 2 ? fadeInShape.getSelectedId() - 2 : -1;
        changes.fadeOutShape = fadeOutShape.getSelectedId() >= 2 ? fadeOutShape.getSelectedId() - 2 : -1;
        changes.mute = mute.getSelectedId() == 2 ? 1 : mute.getSelectedId() == 3 ? 0 : -1;
        changes.lock = lock.getSelectedId() == 2 ? 1 : lock.getSelectedId() == 3 ? 0 : -1;
        if (onApply)
            onApply (changes);
        close();
    }

    void close()
    {
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>())
            w->exitModalState (0);
    }

    int numClips;
    std::function<void (const Changes&)> onApply;

    juce::TextEditor fadeIn, fadeOut;
    juce::ComboBox fadeInShape, fadeOutShape, mute, lock;
    juce::Slider volume;
    juce::TextButton okButton { "OK" }, cancel { "Cancel" };

    juce::Rectangle<int> titleArea, noteArea;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels, headings;
};
} // namespace pointwave
