#pragma once
#include "Vocal/VocalProcessor.h"
#include "Common/UI.h"

// Level bars: how loud it is going in and out, and how much each stage is turning down.
class VocalMeters : public juce::Component
{
public:
    float inDb = -100, outDb = -100, noise = 0, comp = 0, deess = 0, limit = 0, match = 0;
    void paint (juce::Graphics& g) override;
};

class VocalChainEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VocalChainEditor (VocalChainProcessor&);
    ~VocalChainEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showHelp (const juce::String& name, const juce::String& help);
    void refreshPreset();
    void stepPreset (int delta);

    VocalChainProcessor& proc;
    sg::ui::GlassLookAndFeel lnf;
    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, beforeButton { "Hear before" };
    juce::Label description, helpLine;
    sg::ui::Section cleanUp  { "Clean up", sg::ui::colours::teal, 5 },
                    dynamics { "Dynamics", sg::ui::colours::magenta, 3 },
                    tone     { "Tone", sg::ui::colours::violet, 4 },
                    character{ "Character", sg::ui::colours::amber, 2 },
                    fx       { "Robot and pump", sg::ui::colours::rose, 3 },
                    space    { "Space", sg::ui::colours::ice, 8 },
                    output   { "Output", sg::ui::colours::amber, 2 };
    VocalMeters meters;
    int seenPresetChanges = -1;
    float smIn = -100, smOut = -100;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalChainEditor)
};
