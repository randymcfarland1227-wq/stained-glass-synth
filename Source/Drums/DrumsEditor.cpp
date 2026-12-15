#include "DrumsEditor.h"

namespace sg
{
DrumPad::DrumPad (MarbleDrumsProcessor& p, int drumIndex, juce::Colour accent)
    : ui::Section (juce::String (drumInfo (drumIndex).name) + "  ·  " + drumInfo (drumIndex).noteName, accent, 2),
      proc (p), drum (drumIndex), colour (accent)
{
    const juce::String id = drumInfo (drum).id;
    add (p.apvts, id + "_level", "Level", "How loud this drum is.");
    add (p.apvts, id + "_tune", "Tune", "Pitch up or down in semitones.");
    add (p.apvts, id + "_decay", "Length", "How long the hit rings out.");
    add (p.apvts, id + "_tone", drumInfo (drum).toneLabel, "Changes the character of this drum.");
    play.setTooltip ("Hear this drum. In Ableton, play note " + juce::String (drumInfo (drum).noteName) + ".");
    play.onClick = [this] { proc.auditionFromUI (drum); };
    addAndMakeVisible (play);
}

void DrumPad::resized()
{
    ui::Section::resized();
    play.setBounds (getWidth() - 52, 5, 44, 18);
}

void DrumPad::paintOverChildren (juce::Graphics& g)
{
    if (flashLevel > 0.0f)
    {
        g.setColour (colour.withAlpha (0.35f * flashLevel));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 10.0f, 3.0f);
    }
}

MarbleDrumsEditor::MarbleDrumsEditor (MarbleDrumsProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    const juce::Colour accents[] = { ui::colours::magenta, ui::colours::rose, ui::colours::amber, ui::colours::rose,
                                     ui::colours::amber, ui::colours::teal, ui::colours::violet, ui::colours::ice, ui::colours::ice };
    for (int d = 0; d < kNumDrums; ++d)
    {
        pads.push_back (std::make_unique<DrumPad> (proc, d, accents[d]));
        addAndMakeVisible (*pads.back());
    }
    master.add (proc.apvts, "room", "Room", "How much of the kit goes into the reverb room.");
    master.add (proc.apvts, "room_size", "Room Size", "Small studio to big hall.");
    master.add (proc.apvts, "glue", "Glue", "Gentle saturation that pulls the kit together.");
    master.add (proc.apvts, "master_vol", "Volume", "Overall kit volume.");
    addAndMakeVisible (master);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        kitBox.addItem (proc.getProgramName (i), i + 1);
    kitBox.onChange = [this]
    {
        const int idx = kitBox.getSelectedItemIndex();
        if (idx >= 0 && idx != proc.getCurrentProgram()) proc.setCurrentProgram (idx);
        shownProgram = idx;
    };
    shownProgram = proc.getCurrentProgram();
    kitBox.setSelectedItemIndex (shownProgram, juce::dontSendNotification);
    addAndMakeVisible (kitBox);

    setSize (1080, 560);
    startTimerHz (30);
}

MarbleDrumsEditor::~MarbleDrumsEditor() { setLookAndFeel (nullptr); }

void MarbleDrumsEditor::timerCallback()
{
    const uint32_t hits = proc.recentHits.exchange (0);
    for (int d = 0; d < kNumDrums; ++d)
    {
        if (hits & (1u << d)) pads[(size_t) d]->flash();
        else pads[(size_t) d]->decayFlash();
    }
    if (proc.getCurrentProgram() != shownProgram)
    {
        shownProgram = proc.getCurrentProgram();
        kitBox.setSelectedItemIndex (shownProgram, juce::dontSendNotification);
    }
}

void MarbleDrumsEditor::paint (juce::Graphics& g)
{
    ui::paintBackground (g, getLocalBounds(), "DRUMS", "warm and cold, made for future bass");
    g.setColour (ui::colours::dim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("Kit", getWidth() - 380, 18, 50, 24, juce::Justification::centredRight);
}

void MarbleDrumsEditor::resized()
{
    kitBox.setBounds (getWidth() - 320, 18, 300, 26);
    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (52);
    const int rowH = (area.getHeight() - 8) / 2;
    auto row1 = area.removeFromTop (rowH);
    area.removeFromTop (8);
    auto row2 = area;
    const int w = (row1.getWidth() - 4 * 8) / 5;
    for (int i = 0; i < 5; ++i) { pads[(size_t) i]->setBounds (row1.removeFromLeft (w)); row1.removeFromLeft (8); }
    for (int i = 5; i < kNumDrums; ++i) { pads[(size_t) i]->setBounds (row2.removeFromLeft (w)); row2.removeFromLeft (8); }
    master.setBounds (row2);
}
} // namespace sg
