#pragma once
#include "SynthProcessor.h"
#include "Common/UI.h"

namespace sg
{
class StainedGlassEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StainedGlassEditor (StainedGlassProcessor&);
    ~StainedGlassEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshPresetBox();

    StainedGlassProcessor& proc;
    ui::GlassLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" };
    ui::Section oscA { "Glass Layer A", ui::colours::teal },
                oscB { "Glass Layer B", ui::colours::ice },
                body { "Body", ui::colours::violet },
                filter { "Tone (filter)", ui::colours::magenta },
                fenv { "Tone Movement", ui::colours::rose },
                ampEnv { "Volume Shape", ui::colours::amber },
                lfo { "Wobble", ui::colours::teal },
                fx { "Effects", ui::colours::magenta, 5 };
    juce::MidiKeyboardComponent keyboard;
    int shownProgram = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StainedGlassEditor)
};
} // namespace sg
