#pragma once
#include "DrumsProcessor.h"
#include "Common/UI.h"

namespace sg
{
class DrumPad : public ui::Section
{
public:
    DrumPad (MarbleDrumsProcessor& p, int drumIndex, juce::Colour accent);
    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;
    void flash() { flashLevel = 1.0f; repaint(); }
    void decayFlash() { if (flashLevel > 0.0f) { flashLevel = std::max (0.0f, flashLevel - 0.15f); repaint(); } }

private:
    MarbleDrumsProcessor& proc;
    int drum;
    juce::TextButton play { "Play" };
    juce::ComboBox sound;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> soundAttach;
    float flashLevel = 0.0f;
    juce::Colour colour;
};

class MarbleDrumsEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MarbleDrumsEditor (MarbleDrumsProcessor&);
    ~MarbleDrumsEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void stepKit (int delta);
    void showKit (int index);

    MarbleDrumsProcessor& proc;
    ui::GlassLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    juce::ComboBox kitBox;
    juce::TextButton prevKit { "<" }, nextKit { ">" }, groove { "Play groove" };
    juce::Label kitInfo;
    std::vector<std::unique_ptr<DrumPad>> pads;
    std::vector<int> padOrder; // pads sorted by note, for layout
    ui::Section master { "Kit Master", ui::colours::violet, 3 };
    int shownProgram = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MarbleDrumsEditor)
};
} // namespace sg
