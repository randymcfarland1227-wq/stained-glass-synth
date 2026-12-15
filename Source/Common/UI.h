#pragma once
// Shared look and controls: a dark "stained glass" panel style with labeled knobs.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>
#include <functional>

namespace sg::ui
{
namespace colours
{
    const juce::Colour bgTop    { 0xff0e1024 };
    const juce::Colour bgBottom { 0xff1d0f2b };
    const juce::Colour text     { 0xffeef1ff };
    const juce::Colour dim      { 0xff9aa3c7 };
    const juce::Colour teal     { 0xff4fe3d0 };
    const juce::Colour magenta  { 0xffff5fa8 };
    const juce::Colour amber    { 0xffffb85c };
    const juce::Colour ice      { 0xff8ec9ff };
    const juce::Colour violet   { 0xffb48cff };
    const juce::Colour rose     { 0xffff8b7a };
}

class GlassLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GlassLookAndFeel()
    {
        setColour (juce::Label::textColourId, colours::text);
        setColour (juce::Slider::textBoxTextColourId, colours::dim);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1a1d3a));
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0x40ffffff));
        setColour (juce::ComboBox::textColourId, colours::text);
        setColour (juce::ComboBox::arrowColourId, colours::dim);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff15172e));
        setColour (juce::PopupMenu::textColourId, colours::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff35306a));
        setColour (juce::ToggleButton::textColourId, colours::text);
        setColour (juce::ToggleButton::tickColourId, colours::teal);
        setColour (juce::ToggleButton::tickDisabledColourId, colours::dim);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff23264a));
        setColour (juce::TextButton::textColourOffId, colours::text);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf0101228));
        setColour (juce::TooltipWindow::textColourId, colours::text);
        setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0x60ffffff));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);

        // track
        juce::Path track;
        track.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, startAngle, endAngle, true);
        g.setColour (juce::Colour (0x30ffffff));
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // value arc (bipolar knobs fill from the top)
        const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, std::min (from, angle), std::max (from, angle), true);
        g.setColour (accent);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // glossy body
        const float r2 = radius - 8.0f;
        juce::ColourGradient grad (juce::Colour (0xff3a3f6e), c.x - r2 * 0.5f, c.y - r2,
                                   juce::Colour (0xff121428), c.x + r2 * 0.5f, c.y + r2, false);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - r2, c.y - r2, r2 * 2, r2 * 2);
        g.setColour (juce::Colour (0x30ffffff));
        g.drawEllipse (c.x - r2, c.y - r2, r2 * 2, r2 * 2, 1.0f);

        // pointer
        juce::Path p;
        p.addRoundedRectangle (-1.5f, -r2 + 3.0f, 3.0f, r2 * 0.55f, 1.5f);
        g.setColour (accent.brighter (0.3f));
        g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
    }

    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }
};

using HoverFn = std::function<void (const juce::String& name, const juce::String& help)>;

// One control: knob, dropdown or switch, chosen from the parameter's type.
class ParamControl : public juce::Component
{
public:
    ParamControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                  const juce::String& labelText, juce::Colour accent, const juce::String& tip,
                  HoverFn hover = {})
        : name (labelText), help (tip), onHover (std::move (hover))
    {
        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (label);

        auto* param = state.getParameter (paramID);
        jassert (param != nullptr);

        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param))
        {
            combo = std::make_unique<juce::ComboBox>();
            combo->addItemList (choice->choices, 1);
            combo->setTooltip (tip);
            addAndMakeVisible (*combo);
            comboAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramID, *combo);
        }
        else if (dynamic_cast<juce::AudioParameterBool*> (param) != nullptr)
        {
            toggle = std::make_unique<juce::ToggleButton> ("");
            toggle->setTooltip (tip);
            addAndMakeVisible (*toggle);
            buttonAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramID, *toggle);
        }
        else
        {
            slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
            slider->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            slider->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            slider->setColour (juce::Slider::textBoxTextColourId, colours::dim);
            slider->setTextBoxStyle (juce::Slider::TextBoxBelow, true, 80, 16);
            slider->setTooltip (tip);
            slider->setPopupDisplayEnabled (false, false, nullptr);
            addAndMakeVisible (*slider);
            sliderAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramID, *slider);
            slider->setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
        }
        addMouseListener (this, true);   // hovering anywhere on the control shows its help
    }

    bool isDropdown() const { return combo != nullptr; }

    void mouseEnter (const juce::MouseEvent&) override
    {
        if (onHover) onHover (name, help);
    }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromTop (18));
        if (slider) slider->setBounds (b);
        if (combo)  combo->setBounds (b.withSizeKeepingCentre (std::min (b.getWidth() - 6, 120), 24));
        if (toggle) toggle->setBounds (b.withSizeKeepingCentre (28, 24));
    }

private:
    juce::String name, help;
    HoverFn onHover;
    juce::Label label;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttach;
};

// A titled glass panel that lays its controls out in a grid.
class Section : public juce::Component
{
public:
    Section (juce::String titleText, juce::Colour accentColour, int fixedColumns = 0)
        : title (std::move (titleText)), accent (accentColour), columns (fixedColumns) {}

    void add (juce::AudioProcessorValueTreeState& state, const juce::String& id,
              const juce::String& labelText, const juce::String& tip = {})
    {
        controls.push_back (std::make_unique<ParamControl> (state, id, labelText, accent, tip, hover));
        addAndMakeVisible (*controls.back());
    }

    HoverFn hover;   // set before add() to feed the help line
    int topReserve = 0; // extra space kept free under the title for a subclass's own controls

    juce::Rectangle<int> headerArea() const { return getLocalBounds().removeFromTop (26); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0x22ffffff));
        g.fillRoundedRectangle (b, 10.0f);
        g.setColour (accent.withAlpha (0.55f));
        g.drawRoundedRectangle (b, 10.0f, 1.2f);
        g.setColour (accent.withAlpha (0.85f));
        g.fillRoundedRectangle (b.getX() + 10, b.getY() + 9, 4, 12, 2);
        g.setColour (colours::text);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.drawText (title, (int) b.getX() + 20, (int) b.getY() + 4, (int) b.getWidth() - 30, 22, juce::Justification::centredLeft);
    }

    void resized() override
    {
        if (controls.empty()) return;
        auto area = getLocalBounds().reduced (8, 4);
        area.removeFromTop (24 + topReserve);
        const int n = (int) controls.size();
        int cols = columns;
        if (cols <= 0)
        {
            const int rows = std::max (1, area.getHeight() / 84);
            cols = (n + rows - 1) / rows;
        }
        const int rows = (n + cols - 1) / cols;
        if (rows == 1)
        {
            // one row: dropdowns get extra room so their text is readable
            float total = 0.0f;
            for (auto& c : controls) total += c->isDropdown() ? 1.8f : 1.0f;
            float x = (float) area.getX();
            for (auto& c : controls)
            {
                const float w = (float) area.getWidth() * (c->isDropdown() ? 1.8f : 1.0f) / total;
                c->setBounds ((int) x, area.getY(), (int) w, area.getHeight());
                x += w;
            }
            return;
        }
        const int cw = area.getWidth() / cols;
        const int ch = area.getHeight() / rows;
        for (int i = 0; i < n; ++i)
            controls[(size_t) i]->setBounds (area.getX() + (i % cols) * cw, area.getY() + (i / cols) * ch, cw, ch);
    }

private:
    juce::String title;
    juce::Colour accent;
    int columns;
    std::vector<std::unique_ptr<ParamControl>> controls;
};

inline void paintBackground (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& name, const juce::String& tagline)
{
    g.setGradientFill (juce::ColourGradient (colours::bgTop, 0, 0, colours::bgBottom, 0, (float) bounds.getHeight(), false));
    g.fillAll();
    // soft stained-glass light shapes
    const juce::Colour glows[] = { colours::teal, colours::magenta, colours::ice, colours::amber };
    for (int i = 0; i < 4; ++i)
    {
        const float cx = bounds.getWidth() * (0.15f + 0.25f * (float) i);
        const float cy = (i % 2 == 0) ? bounds.getHeight() * 0.3f : bounds.getHeight() * 0.75f;
        juce::ColourGradient glow (glows[i].withAlpha (0.10f), cx, cy, glows[i].withAlpha (0.0f), cx + 260, cy, true);
        g.setGradientFill (glow);
        g.fillEllipse (cx - 260, cy - 260, 520, 520);
    }
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
    g.drawText (name, 18, 10, 300, 32, juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::italic)));
    g.drawText (tagline, 18, 36, 360, 16, juce::Justification::centredLeft);
}
} // namespace sg::ui
