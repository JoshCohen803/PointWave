#pragma once

#include "ui/IconButton.h"
#include "ui/Theme.h"

namespace pointwave
{
// The small volume bar that floats over a selection in the waveform (like ocenaudio's): drag
// to turn the selection up or down and hear it at once, then the check applies it (one undo
// step, as Effects > Gain) and the X puts it back. Double-click the slider for 0 dB.
class SelectionGainBar final : public juce::Component
{
public:
    static constexpr float minDb = -30.0f, maxDb = 12.0f;
    static constexpr int preferredWidth = 380, preferredHeight = 36;

    SelectionGainBar()
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange (minDb, maxDb, 0.1);
        slider.setValue (0.0, juce::dontSendNotification);
        slider.setDoubleClickReturnValue (true, 0.0);
        slider.setWantsKeyboardFocus (false);
        slider.setTooltip ("Selection volume: drag to hear it, then click the check to apply");
        slider.onValueChange = [this]
        {
            repaint();
            if (onChange)
                onChange ((float) slider.getValue());
        };
        addAndMakeVisible (slider);

        apply.setIconScale (0.6f);
        apply.onClick = [this] { if (onApply) onApply(); };
        addAndMakeVisible (apply);
        cancel.setIconScale (0.5f);
        cancel.onClick = [this] { if (onCancel) onCancel(); };
        addAndMakeVisible (cancel);
        setWantsKeyboardFocus (false);
    }

    std::function<void (float db)> onChange;   // while dragging
    std::function<void()> onApply, onCancel;

    // Shows this value without calling onChange (unless the slider is being dragged).
    void showGain (float db)
    {
        if (! slider.isMouseButtonDown() && std::abs ((float) slider.getValue() - db) > 0.001f)
        {
            slider.setValue (db, juce::dontSendNotification);
            repaint();
        }
    }
    bool isAdjusting() const { return slider.isMouseButtonDown(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (theme::panelBg.withAlpha (0.94f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (theme::border);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

        drawIcon (g, Icon::volume, iconArea.toFloat(), theme::accent.brighter (theme::isDark() ? 0.4f : 0.0f));

        const auto db = (float) slider.getValue();
        g.setColour (std::abs (db) < 0.05f ? theme::textDim : theme::text);
        g.setFont (theme::semiboldFont (13.0f));
        g.drawText ((db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB", valueArea, juce::Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 4);
        iconArea = r.removeFromLeft (22).withSizeKeepingCentre (20, 20);
        r.removeFromLeft (4);
        cancel.setBounds (r.removeFromRight (28).withSizeKeepingCentre (26, 26));
        apply.setBounds (r.removeFromRight (30).withSizeKeepingCentre (26, 26));
        r.removeFromRight (4);
        valueArea = r.removeFromRight (64);
        slider.setBounds (r);
    }

private:
    juce::Slider slider;
    IconButton apply { "Apply this volume to the selection", Icon::check };
    IconButton cancel { "Put the volume back", Icon::close };
    juce::Rectangle<int> iconArea, valueArea;
};
} // namespace pointwave
