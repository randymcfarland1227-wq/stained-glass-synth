#pragma once
#include "Tune/TuneProcessor.h"
#include "Common/UI.h"

// Scrolling picture of your pitch: grey = what you sang, bright = what comes out, lanes = the notes it lands on.
class PitchView : public juce::Component
{
public:
    explicit PitchView (VocalTuneProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void update();
private:
    VocalTuneProcessor& proc;
    float low = 52, high = 70;   // shown range (MIDI), follows the singing
};

// One octave of keys: lit keys are the notes the tuner lands on. Click a key to turn it on or off.
class NoteKeys : public juce::Component
{
public:
    explicit NoteKeys (VocalTuneProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (const juce::String&, const juce::String&)> onHover;
    void mouseEnter (const juce::MouseEvent&) override
    { if (onHover) onHover ("Notes", "Lit keys are the notes your voice lands on. Click a key to add or remove it (the scale becomes Custom)."); }
    int lit = -1;   // note being sung now
private:
    juce::Rectangle<float> keyRect (int pc) const;
    static bool isBlack (int pc) { return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    VocalTuneProcessor& proc;
};

class VocalTuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VocalTuneEditor (VocalTuneProcessor&);
    ~VocalTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showHelp (const juce::String& name, const juce::String& help);
    void refreshPreset();
    void stepPreset (int delta);
    void startFindKey();
    void finishFindKey (bool apply);

    VocalTuneProcessor& proc;
    sg::ui::GlassLookAndFeel lnf;
    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, originalButton { "Hear original" }, findKeyButton { "Find key" };
    juce::Label description, helpLine, keyStatus, keyTitle;
    std::unique_ptr<sg::ui::ParamControl> keyCtl, scaleCtl, voiceCtl;
    NoteKeys keys;
    PitchView pitchView;
    sg::ui::Section tuning { "Tuning", sg::ui::colours::magenta, 4 },
                    character { "Character", sg::ui::colours::ice, 3 },
                    output { "Output", sg::ui::colours::amber, 1 };
    juce::Rectangle<int> keyPanel;
    bool listening = false;
    int seenPresetChanges = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalTuneEditor)
};
