#pragma once

#include "effects/Effect.h"
#include "ui/Theme.h"

namespace pointwave
{
// Parameter editor for one effect: a slider or drop-down per parameter, plus
// Preview / Reset / Apply / Cancel. The owner decides what those buttons do.
class EffectDialog final : public juce::Component
{
public:
    EffectDialog (const Effect& fx, ParamValues initial, juce::String scopeText)
        : effect (fx), values (std::move (initial)), scope (std::move (scopeText))
    {
        for (const auto& p : effect.getParams())
        {
            auto row = std::make_unique<Row>();
            row->param = p;
            row->label.setText (p.name, juce::dontSendNotification);
            row->label.setFont (theme::uiFont (13.0f));
            addAndMakeVisible (row->label);

            const float current = values.count (p.id) ? values[p.id] : p.defaultValue;

            if (! p.choices.isEmpty())
            {
                row->combo = std::make_unique<juce::ComboBox>();
                row->combo->addItemList (p.choices, 1);
                row->combo->setSelectedItemIndex (juce::roundToInt (current), juce::dontSendNotification);
                row->combo->onChange = [this, id = p.id, combo = row->combo.get()]
                {
                    values[id] = (float) combo->getSelectedItemIndex();
                    changed();
                };
                addAndMakeVisible (*row->combo);
            }
            else
            {
                row->slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                row->slider->setRange (p.min, p.max, p.step);
                if (p.logarithmic && p.min > 0.0f)
                    row->slider->setSkewFactorFromMidPoint (std::sqrt (p.min * p.max));
                row->slider->setTextValueSuffix (p.unit.isEmpty() ? juce::String() : (p.unit.startsWithChar (':') ? p.unit : " " + p.unit));
                row->slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 96, 22);
                row->slider->setValue (current, juce::dontSendNotification);
                row->slider->setDoubleClickReturnValue (true, p.defaultValue);
                row->slider->onValueChange = [this, id = p.id, slider = row->slider.get()]
                {
                    values[id] = (float) slider->getValue();
                    changed();
                };
                addAndMakeVisible (*row->slider);
            }

            values[p.id] = current;
            rows.push_back (std::move (row));
        }

        preview.setClickingTogglesState (true);
        preview.onClick = [this] { if (onPreview) onPreview (values, preview.getToggleState()); };
        reset.onClick = [this] { resetToDefaults(); };
        apply.onClick = [this] { if (onApply) onApply (values); };
        cancel.onClick = [this] { if (onCancel) onCancel(); };

        for (auto* b : { &preview, &reset, &apply, &cancel })
            addAndMakeVisible (b);
        reset.setVisible (! rows.empty());

        setSize (480, 96 + 34 * (int) rows.size() + (effect.getDescription().isNotEmpty() ? 34 : 0));
    }

    std::function<void (const ParamValues&, bool on)> onPreview;
    std::function<void (const ParamValues&)> onParamsChanged;
    std::function<void (const ParamValues&)> onApply;
    std::function<void()> onCancel;

    const ParamValues& getValues() const noexcept { return values; }
    void setPreviewing (bool on) { preview.setToggleState (on, juce::dontSendNotification); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        auto r = getLocalBounds().reduced (16, 12);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.5f));
        g.drawText ("Applies to " + scope, r.removeFromTop (20), juce::Justification::centredLeft, true);

        if (effect.getDescription().isNotEmpty())
        {
            g.setColour (theme::text);
            g.setFont (theme::uiFont (13.0f));
            g.drawFittedText (effect.getDescription(), r.removeFromTop (34), juce::Justification::centredLeft, 2);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        r.removeFromTop (20);
        if (effect.getDescription().isNotEmpty())
            r.removeFromTop (34);
        r.removeFromTop (6);

        for (auto& row : rows)
        {
            auto line = r.removeFromTop (28);
            r.removeFromTop (6);
            row->label.setBounds (line.removeFromLeft (150));
            if (row->slider != nullptr)
                row->slider->setBounds (line);
            if (row->combo != nullptr)
                row->combo->setBounds (line.removeFromLeft (200));
        }

        auto buttons = getLocalBounds().reduced (16, 12).removeFromBottom (28);
        cancel.setBounds (buttons.removeFromRight (90));
        buttons.removeFromRight (8);
        apply.setBounds (buttons.removeFromRight (90));
        preview.setBounds (buttons.removeFromLeft (90));
        buttons.removeFromLeft (8);
        reset.setBounds (buttons.removeFromLeft (90));
    }

private:
    struct Row
    {
        EffectParam param;
        juce::Label label;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
    };

    void changed()
    {
        if (onParamsChanged)
            onParamsChanged (values);
    }

    void resetToDefaults()
    {
        for (auto& row : rows)
        {
            const auto def = row->param.defaultValue;
            values[row->param.id] = def;
            if (row->slider != nullptr)
                row->slider->setValue (def, juce::dontSendNotification);
            if (row->combo != nullptr)
                row->combo->setSelectedItemIndex (juce::roundToInt (def), juce::dontSendNotification);
        }
        changed();
    }

    const Effect& effect;
    ParamValues values;
    juce::String scope;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton preview { "Preview" }, reset { "Reset" }, apply { "Apply" }, cancel { "Cancel" };
};
} // namespace pointwave
