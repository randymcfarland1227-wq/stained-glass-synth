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

// The preset picker: opens over the plugin with the presets in groups by the job the voices do
// (Lead, Doubles, Harmonies, Stacks, Effects), one column each, instead of one long list.
class PresetPicker : public juce::Component
{
public:
    PresetPicker (int current, std::function<void (int)> onPick);
    void paint (juce::Graphics&) override;
    void resized() override;
    static juce::String roleBlurb (const juce::String& role);
    static juce::Colour roleColour (const juce::String& role);

private:
    struct Tile : public juce::TextButton
    {
        std::function<void (bool)> onHover;
        void mouseEnter (const juce::MouseEvent& e) override { juce::TextButton::mouseEnter (e); if (onHover) onHover (true); }
        void mouseExit (const juce::MouseEvent& e) override { juce::TextButton::mouseExit (e); if (onHover) onHover (false); }
    };
    juce::StringArray roles;
    juce::OwnedArray<Tile> tiles;
    std::vector<int> tileProgram, tileRole;
    juce::Label info;
    int currentProgram;
    std::function<void (int)> pick;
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
    juce::TextButton presetButton;
    void openPicker();
    juce::Component::SafePointer<juce::CallOutBox> pickerBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, findKeyButton { "Find key" };
    juce::Label description, helpLine, keyStatus;
    sg::ui::Section keySection { "Key", sg::ui::colours::amber, 2 };
    std::unique_ptr<sg::ui::Section> voiceSections[HarmoniesProcessor::kVoices];
    sg::ui::Section feel  { "Feel", sg::ui::colours::violet, 4 },
                    sound { "Sound", sg::ui::colours::teal, 5 },
                    mix   { "Mix", sg::ui::colours::ice, 4 };
    NowSinging display;
    int seenPresetChanges = -1;
    float smLead = -100, smHarm = -100;
    bool wasFinding = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmoniesEditor)
};
