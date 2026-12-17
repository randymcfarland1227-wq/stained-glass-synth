#pragma once
#include "Harmonies/HarmoniesProcessor.h"
#include "Common/UI.h"

// Shows the note being sung and the note each harmony voice is singing right now.
class NowSinging : public juce::Component
{
public:
    int sung = -1; float pitch = 0;
    int voice[HarmoniesProcessor::kVoices] { -1, -1, -1, -1 };
    juce::String voiceInterval[HarmoniesProcessor::kVoices];
    float leadDb = -100, harmDb = -100;
    void paint (juce::Graphics& g) override;
};

class HarmoniesEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HarmoniesEditor (HarmoniesProcessor&);
    ~HarmoniesEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showHelp (const juce::String& name, const juce::String& help);
    void refreshPreset();
    void stepPreset (int delta);

    HarmoniesProcessor& proc;
    sg::ui::GlassLookAndFeel lnf;
    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, findKeyButton { "Find key" };
    juce::Label description, helpLine, keyStatus;
    sg::ui::Section keySection { "Key", sg::ui::colours::amber, 2 };
    std::unique_ptr<sg::ui::Section> voiceSections[HarmoniesProcessor::kVoices];
    sg::ui::Section feel  { "Feel", sg::ui::colours::violet, 4 },
                    sound { "Sound", sg::ui::colours::teal, 5 },
                    mix   { "Mix", sg::ui::colours::ice, 3 };
    NowSinging display;
    int seenPresetChanges = -1;
    float smLead = -100, smHarm = -100;
    bool wasFinding = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmoniesEditor)
};
