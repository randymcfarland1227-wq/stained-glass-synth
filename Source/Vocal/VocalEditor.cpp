#include "Vocal/VocalEditor.h"

using namespace sg::ui;

namespace
{
const juce::String kDefaultHelp = "Point at any control to see what it does. Double-click a knob to reset it.";

void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float fill01, juce::Colour c, const juce::String& label, const juce::String& value)
{
    auto labelArea = r.removeFromBottom (30);
    g.setColour (juce::Colour (0x26ffffff));
    g.fillRoundedRectangle (r, 4.0f);
    const float h = r.getHeight() * juce::jlimit (0.0f, 1.0f, fill01);
    g.setColour (c);
    g.fillRoundedRectangle (r.withTop (r.getBottom() - h), 4.0f);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText (label, labelArea.removeFromTop (15), juce::Justification::centred);
    g.setColour (colours::dim);
    g.drawText (value, labelArea, juce::Justification::centred);
}
}

void VocalMeters::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0x22ffffff));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (colours::violet.withAlpha (0.55f));
    g.drawRoundedRectangle (b, 10.0f, 1.2f);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    g.drawText ("Levels", b.removeFromTop (28).withTrimmedLeft (14), juce::Justification::centredLeft);

    auto area = b.reduced (12, 6);
    auto matchArea = area.removeFromBottom (22);
    const float w = area.getWidth() / 6.0f;
    auto bar = [&] (int i) { return juce::Rectangle<float> (area.getX() + w * i + 5, area.getY(), w - 10, area.getHeight()); };
    auto lvl = [] (float db) { return (db + 60.0f) / 60.0f; };
    auto dbText = [] (float db) { return db < -59 ? juce::String ("-inf") : juce::String (juce::roundToInt (db)); };
    drawBar (g, bar (0), lvl (inDb),  colours::teal, "In", dbText (inDb));
    drawBar (g, bar (1), lvl (outDb), outDb > -1.5f ? colours::rose : colours::teal, "Out", dbText (outDb));
    auto red = [] (float db) { return db / 15.0f; };
    auto redText = [] (float db) { return db < 0.1f ? juce::String ("0") : "-" + juce::String (db, 1); };
    drawBar (g, bar (2), red (noise), colours::ice, "Noise", redText (noise));
    drawBar (g, bar (3), red (comp),  colours::magenta, "Comp", redText (comp));
    drawBar (g, bar (4), red (deess), colours::amber, "Ess", redText (deess));
    drawBar (g, bar (5), red (limit), colours::rose, "Peak", redText (limit));

    g.setColour (colours::dim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("Level match " + juce::String (match >= 0 ? "+" : "") + juce::String (match, 1) + " dB",
                matchArea, juce::Justification::centred);
}

VocalChainEditor::VocalChainEditor (VocalChainProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    auto hover = [this] (const juce::String& n, const juce::String& h) { showHelp (n, h); };
    for (auto* s : { &cleanUp, &shape, &space, &output }) { s->hover = hover; addAndMakeVisible (*s); }
    auto& st = proc.state;

    cleanUp.add (st, "low_cut", "Low cut", "Removes rumble, handling noise and boom below this pitch. Higher thins the voice (good for harmonies).");
    cleanUp.add (st, "mud", "Mud cut", "Takes out the boxy, muddy tone around 300 Hz.");
    cleanUp.add (st, "noise", "Noise", "Turns down room noise and headphone bleed in the gaps between lines. Leaves the singing alone.");
    cleanUp.add (st, "deess", "De-ess", "Softens harsh S, T and SH sounds, only while they happen.");
    cleanUp.add (st, "deess_freq", "S pitch", "Where the harsh S sound sits. Lower for deep voices, higher for bright voices.");

    shape.add (st, "compress", "Compress", "Evens out loud and quiet words so the vocal sits steady. Works the same on quiet and loud recordings.");
    shape.add (st, "body", "Body", "Adds or removes chest and warmth in the low end of the voice.");
    shape.add (st, "presence", "Presence", "Brings the words forward (up) or pushes them back and softer (down).");
    shape.add (st, "air", "Air", "Adds shine and breath on top. De-ess keeps the S sounds in check.");
    shape.add (st, "warmth", "Warmth", "Gentle tape-style saturation for a thicker, richer tone.");

    space.add (st, "double", "Double", "Adds a second take feel, left and right. Great on harmonies.");
    space.add (st, "echo", "Echo", "Echo level. Echoes duck while you sing and come up in the gaps.");
    space.add (st, "echo_time", "Echo time", "Echo timing, locked to your Ableton tempo.");
    space.add (st, "echo_fb", "Repeats", "How many times the echo repeats.");
    space.add (st, "reverb", "Reverb", "Reverb level. Ducks a little while you sing so the words stay clear.");
    space.add (st, "room", "Room size", "Small room (left) to big hall (right).");

    output.add (st, "keep_level", "Keep level", "On: the output stays as loud as the vocal you put in, whatever preset or settings you pick.");
    output.add (st, "output", "Output", "Final volume, on top of Keep level.");

    // presets, grouped by type
    juce::String lastCat;
    const auto& list = VocalChainProcessor::presets();
    for (size_t i = 0; i < list.size(); ++i)
    {
        if (lastCat != list[i].category) { presetBox.addSectionHeading (list[i].category); lastCat = list[i].category; }
        presetBox.addItem (list[i].name, (int) i + 1);
    }
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0) proc.setCurrentProgram (idx);
        refreshPreset();
    };
    addAndMakeVisible (presetBox);
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    addAndMakeVisible (prevButton); addAndMakeVisible (nextButton);

    beforeButton.setClickingTogglesState (true);
    beforeButton.setColour (juce::TextButton::buttonOnColourId, colours::amber.withAlpha (0.8f));
    beforeButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    beforeButton.setTooltip ("Hold this on to hear the vocal with no processing, at the same timing, then switch back.");
    beforeButton.setToggleState (proc.compare.load(), juce::dontSendNotification);
    beforeButton.onClick = [this] { proc.compare.store (beforeButton.getToggleState()); };
    addAndMakeVisible (beforeButton);

    description.setColour (juce::Label::textColourId, colours::dim);
    description.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::italic)));
    addAndMakeVisible (description);
    helpLine.setColour (juce::Label::textColourId, colours::text);
    helpLine.setFont (juce::Font (juce::FontOptions (13.0f)));
    helpLine.setText (kDefaultHelp, juce::dontSendNotification);
    addAndMakeVisible (helpLine);
    addAndMakeVisible (meters);

    refreshPreset();
    setSize (1000, 600);
    startTimerHz (30);
}

VocalChainEditor::~VocalChainEditor() { setLookAndFeel (nullptr); }

void VocalChainEditor::showHelp (const juce::String& name, const juce::String& help)
{
    helpLine.setText (name + ": " + help, juce::dontSendNotification);
}

void VocalChainEditor::refreshPreset()
{
    const int idx = proc.getCurrentProgram();
    presetBox.setSelectedId (idx + 1, juce::dontSendNotification);
    const auto& list = VocalChainProcessor::presets();
    if (juce::isPositiveAndBelow (idx, (int) list.size()))
        description.setText (list[(size_t) idx].description, juce::dontSendNotification);
    seenPresetChanges = proc.presetChanges.load();
}

void VocalChainEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    refreshPreset();
}

void VocalChainEditor::timerCallback()
{
    if (proc.presetChanges.load() != seenPresetChanges) refreshPreset();
    auto fall = [] (float shown, float now) { return now > shown ? now : std::max (now, shown - 1.5f); };
    smIn = fall (smIn, proc.meterIn.load());
    smOut = fall (smOut, proc.meterOut.load());
    meters.inDb = smIn; meters.outDb = smOut;
    meters.noise = proc.meterNoise.load(); meters.comp = proc.meterComp.load();
    meters.deess = proc.meterDeess.load(); meters.limit = proc.meterLimit.load();
    meters.match = proc.meterMatch.load();
    meters.repaint();
}

void VocalChainEditor::paint (juce::Graphics& g)
{
    paintBackground (g, getLocalBounds(), "Vocal Chain", "Drop it on a vocal: clean, smooth and finished, at the same level");
}

void VocalChainEditor::resized()
{
    auto b = getLocalBounds().reduced (14);
    b.removeFromTop (48);

    auto presetRow = b.removeFromTop (30);
    prevButton.setBounds (presetRow.removeFromLeft (30));
    presetRow.removeFromLeft (6);
    presetBox.setBounds (presetRow.removeFromLeft (300));
    presetRow.removeFromLeft (6);
    nextButton.setBounds (presetRow.removeFromLeft (30));
    beforeButton.setBounds (presetRow.removeFromRight (130));
    b.removeFromTop (4);
    description.setBounds (b.removeFromTop (22));
    b.removeFromTop (8);

    helpLine.setBounds (b.removeFromBottom (24));
    b.removeFromBottom (6);

    meters.setBounds (b.removeFromRight (290));
    b.removeFromRight (10);
    const int rowH = (b.getHeight() - 20) / 3;
    cleanUp.setBounds (b.removeFromTop (rowH)); b.removeFromTop (10);
    shape.setBounds (b.removeFromTop (rowH));   b.removeFromTop (10);
    auto last = b;
    output.setBounds (last.removeFromRight (190)); last.removeFromRight (10);
    space.setBounds (last);
}
