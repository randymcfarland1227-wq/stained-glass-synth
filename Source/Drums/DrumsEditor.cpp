#include "DrumsEditor.h"

namespace sg
{
DrumPad::DrumPad (MarbleDrumsProcessor& p, int drumIndex, juce::Colour accent)
    : ui::Section ((drumIndex == ClosedHat ? juce::String ("Hat") : juce::String (drumInfo (drumIndex).name)) + "  ·  " + drumInfo (drumIndex).noteName, accent, 2),
      proc (p), drum (drumIndex), colour (accent)
{
    const juce::String id = drumInfo (drum).id;
    topReserve = 30;

    auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id + "_model"));
    if (choice != nullptr) sound.addItemList (choice->choices, 1);
    sound.setTooltip ("Pick the sound this pad plays. Every kit chooses these for you, and you can swap any pad.");
    soundAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, id + "_model", sound);
    addAndMakeVisible (sound);

    add (p.apvts, id + "_level", "Level", "How loud this drum is.");
    add (p.apvts, id + "_tune", "Tune", "Pitch up or down in semitones.");
    add (p.apvts, id + "_decay", "Length", "How long the hit rings out.");
    add (p.apvts, id + "_tone", drumInfo (drum).toneLabel, "Darker to brighter, softer to punchier.");
    play.setTooltip ("Hear this drum. In Ableton, play note " + juce::String (drumInfo (drum).noteName) + ".");
    play.onClick = [this] { proc.auditionFromUI (drum); };
    addAndMakeVisible (play);
}

void DrumPad::resized()
{
    ui::Section::resized();
    play.setBounds (getWidth() - 50, 5, 42, 18);
    sound.setBounds (8, 28, getWidth() - 16, 24);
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
    const juce::Colour accents[kNumDrums] = { ui::colours::magenta, ui::colours::rose, ui::colours::amber, ui::colours::rose,
                                              ui::colours::amber, ui::colours::teal, ui::colours::violet, ui::colours::ice, ui::colours::ice,
                                              ui::colours::teal, ui::colours::teal, ui::colours::violet, ui::colours::ice };
    for (int d = 0; d < kNumDrums; ++d)
    {
        pads.push_back (std::make_unique<DrumPad> (proc, d, accents[d]));
        addAndMakeVisible (*pads.back());
        padOrder.push_back (d);
    }
    std::sort (padOrder.begin(), padOrder.end(), [] (int a, int b) { return drumInfo (a).note < drumInfo (b).note; });

    master.add (proc.apvts, "room", "Room", "How much of the kit goes into the reverb room.");
    master.add (proc.apvts, "room_size", "Room Size", "Small studio to big hall.");
    master.add (proc.apvts, "glue", "Glue", "Gentle saturation that pulls the kit together.");
    master.add (proc.apvts, "crunch", "Crunch", "Hard-clips the whole kit for that dense, in-your-face sound of UK garage, jungle and electroclash drums.");
    master.add (proc.apvts, "master_vol", "Volume", "Overall kit volume.");
    addAndMakeVisible (master);

    // Kit list, grouped by type.
    juce::String lastCategory;
    for (int i = 0; i < proc.getNumPrograms(); ++i)
    {
        const auto cat = MarbleDrumsProcessor::getKitCategory (i);
        if (cat != lastCategory) { kitBox.addSectionHeading (cat); lastCategory = cat; }
        kitBox.addItem (proc.getProgramName (i), i + 1);
    }
    kitBox.onChange = [this]
    {
        const int idx = kitBox.getSelectedId() - 1;
        if (idx >= 0 && idx != proc.getCurrentProgram()) proc.setCurrentProgram (idx);
        showKit (idx);
    };
    addAndMakeVisible (kitBox);

    prevKit.setTooltip ("Previous kit");
    nextKit.setTooltip ("Next kit");
    prevKit.onClick = [this] { stepKit (-1); };
    nextKit.onClick = [this] { stepKit (1); };
    addAndMakeVisible (prevKit);
    addAndMakeVisible (nextKit);

    groove.setClickingTogglesState (true);
    groove.setTooltip ("Loops a short beat in this kit's style so you can hear it. Keep it on while you switch kits. "
                       "It stops by itself when Ableton starts playing, so it never plays over your song.");
    groove.setToggleState (proc.grooveRequested.load(), juce::dontSendNotification);
    groove.setColour (juce::TextButton::buttonOnColourId, ui::colours::magenta.withAlpha (0.6f));
    groove.onClick = [this]
    {
        proc.grooveRequested = groove.getToggleState();
        groove.setButtonText (groove.getToggleState() ? "Stop groove" : "Play groove");
    };
    addAndMakeVisible (groove);

    kitInfo.setColour (juce::Label::textColourId, ui::colours::dim);
    kitInfo.setFont (juce::Font (juce::FontOptions (13.0f)));
    kitInfo.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (kitInfo);

    showKit (proc.getCurrentProgram());
    setSize (1280, 620);
    startTimerHz (30);
}

MarbleDrumsEditor::~MarbleDrumsEditor()
{
    proc.grooveRequested = false;
    setLookAndFeel (nullptr);
}

void MarbleDrumsEditor::stepKit (int delta)
{
    const int n = proc.getNumPrograms();
    const int idx = (proc.getCurrentProgram() + delta + n) % n;
    proc.setCurrentProgram (idx);
    showKit (idx);
}

void MarbleDrumsEditor::showKit (int index)
{
    shownProgram = index;
    kitBox.setSelectedId (index + 1, juce::dontSendNotification);
    kitInfo.setText (MarbleDrumsProcessor::getKitCategory (index) + "  ·  " + MarbleDrumsProcessor::getKitDescription (index),
                     juce::dontSendNotification);
}

void MarbleDrumsEditor::timerCallback()
{
    const uint32_t hits = proc.recentHits.exchange (0);
    for (int d = 0; d < kNumDrums; ++d)
    {
        if (hits & (1u << d)) pads[(size_t) d]->flash();
        else pads[(size_t) d]->decayFlash();
    }
    if (proc.getCurrentProgram() != shownProgram)
        showKit (proc.getCurrentProgram());
    if (groove.getToggleState() != proc.grooveRequested.load())   // the groove stopped because Ableton started
    {
        groove.setToggleState (proc.grooveRequested.load(), juce::dontSendNotification);
        groove.setButtonText (groove.getToggleState() ? "Stop groove" : "Play groove");
    }
}

void MarbleDrumsEditor::paint (juce::Graphics& g)
{
    ui::paintBackground (g, getLocalBounds(), "DRUMS", juce::String (proc.getNumPrograms()) + " kits: pop, garage, disco, electroclash and more");
    g.setColour (ui::colours::dim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("Kit", getWidth() - 640, 14, 40, 26, juce::Justification::centredRight);
}

void MarbleDrumsEditor::resized()
{
    // Header: kit picker with previous / next and the groove button
    {
        int x = getWidth() - 592;
        prevKit.setBounds (x, 14, 30, 26); x += 34;
        kitBox.setBounds (x, 14, 300, 26); x += 304;
        nextKit.setBounds (x, 14, 30, 26); x += 40;
        groove.setBounds (x, 14, getWidth() - 20 - x, 26);
        kitInfo.setBounds (360, 44, getWidth() - 380, 18);
    }
    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (58);
    const int rowH = (area.getHeight() - 8) / 2;
    auto row1 = area.removeFromTop (rowH);
    area.removeFromTop (8);
    auto row2 = area;
    const int perRow = 7;
    const int w = (row1.getWidth() - (perRow - 1) * 8) / perRow;
    for (int i = 0; i < kNumDrums; ++i)
    {
        auto& row = i < perRow ? row1 : row2;
        pads[(size_t) padOrder[(size_t) i]]->setBounds (row.removeFromLeft (w));
        row.removeFromLeft (8);
    }
    master.setBounds (row2);
}
} // namespace sg
