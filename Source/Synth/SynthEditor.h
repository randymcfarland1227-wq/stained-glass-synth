#pragma once
#include "SynthProcessor.h"
#include "Common/UI.h"

namespace sg
{
// Sound browser that sits next to the keyboard: pick a type, click a sound, step with the arrows.
class SoundBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    explicit SoundBrowser (StainedGlassProcessor&);

    void resized() override;
    void paint (juce::Graphics&) override;
    void syncToProcessor();               // keep the list in step with the current sound
    void step (int delta);                // previous / next within the chosen type

    std::function<void()> onSoundChosen;  // the editor plays a preview when this fires
    juce::ToggleButton playOnSelect { "Play when chosen" };

private:
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override {}

    void setCategory (const juce::String& cat);
    void choose (int programIndex);

    StainedGlassProcessor& proc;
    juce::OwnedArray<juce::TextButton> catButtons;
    juce::String category { "All" };
    std::vector<int> shown;               // program indices in the list
    juce::ListBox list { "Sounds", this };
    juce::TextButton prev { "< Previous" }, next { "Next >" };
};

class StainedGlassEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StainedGlassEditor (StainedGlassProcessor&);
    ~StainedGlassEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void setAdvanced (bool adv) { setPage (adv ? 1 : 0); }   // false = Simple view, true = All controls
    void setPage (int page);   // 0 = Simple, 1 = All controls, 2 = Strings and arp

private:
    void timerCallback() override;
    void showHelp (const juce::String& name, const juce::String& help);
    void preview();

    StainedGlassProcessor& proc;
    ui::GlassLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 900 };
    juce::TextButton simpleTab { "Simple" }, allTab { "All controls" }, extraTab { "Strings & arp" };
    int page = 0;

    // Simple view
    ui::Section quickTone { "Tone", ui::colours::magenta, 8 },
                quickMotion { "Motion and space", ui::colours::teal, 8 };

    // All controls
    ui::Section oscA { "Oscillator 1: the main sound", ui::colours::teal },
                oscB { "Oscillator 2: layered on top", ui::colours::ice },
                body { "Low end and feel", ui::colours::violet },
                filter { "Filter: how bright or dark", ui::colours::magenta },
                fenv { "Filter envelope: brightness over each note", ui::colours::rose },
                ampEnv { "Volume envelope: loudness over each note", ui::colours::amber },
                lfo { "Wobble: moves in time with your tempo", ui::colours::teal },
                character { "Character", ui::colours::violet },
                mixSec { "Fit in the mix", ui::colours::amber },
                fx { "Effects", ui::colours::magenta, 11 };

    // Strings and arp
    ui::Section stringSec { "Plucked string: real guitar, harp and piano tones", ui::colours::teal },
                arpSec { "Arpeggiator: hold a chord and it plays the notes as a pattern", ui::colours::amber },
                shimmerSec { "Shimmer: a reverb that rises an octave above your sound", ui::colours::violet };

    juce::Label helpName, helpText;
    SoundBrowser browser;
    juce::MidiKeyboardComponent keyboard;
    int shownProgram = -1;
    struct PreviewNote { int note, onTick, offTick; bool on = false; };
    std::vector<PreviewNote> previewNotes;   // a short phrase played when a sound is chosen
    int tick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StainedGlassEditor)
};
} // namespace sg
