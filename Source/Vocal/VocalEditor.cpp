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
    for (auto* s : { &cleanUp, &dynamics, &tone, &character, &fx, &space, &output }) { s->hover = hover; addAndMakeVisible (*s); }
    auto& st = proc.state;

    cleanUp.add (st, "low_cut", "Low cut", "Removes rumble, handling noise and boom below this pitch. Higher thins the voice (good for harmonies).");
    cleanUp.add (st, "mud", "Mud cut", "Takes out the boxy, muddy tone around 300 Hz.");
    cleanUp.add (st, "noise", "Noise", "Turns down room noise and headphone bleed in the gaps between lines. Leaves the singing alone.");
    cleanUp.add (st, "deess", "De-ess", "Softens harsh S, T and SH sounds, only while they happen.");
    cleanUp.add (st, "deess_freq", "S pitch", "Where the harsh S sound sits. Lower for deep voices, higher for bright voices.");

    dynamics.add (st, "compress", "Compress", "Two compressors in a row, like a pop mix: a fast one catches loud peaks, a smooth one levels every phrase.");
    dynamics.add (st, "thick", "Thick", "Blends in a hard-squashed copy underneath for a denser, more upfront vocal (parallel compression).");
    dynamics.add (st, "smooth", "Smooth", "Tames the harsh, piercing area around 3 kHz only on the notes where it pokes out.");

    tone.add (st, "body", "Body", "Adds or removes chest and warmth in the low end of the voice.");
    tone.add (st, "presence", "Presence", "Brings the words forward (up) or pushes them back and softer (down).");
    tone.add (st, "air", "Air", "Broad shine and breath on top. De-ess keeps the S sounds in check.");
    tone.add (st, "sheen", "Sheen", "Adds new sparkle on top made from the voice itself, the polished pop shine.");

    character.add (st, "character", "Saturation", "Tape: soft and round. Tube: warm. Drive: gritty. Radio: small, honky megaphone. Lo-fi: crunchy, low-bit.");
    character.add (st, "warmth", "Amount", "How much of the saturation type you picked.");

    fx.add (st, "robot", "Robot", "Vocoder: a synth that follows your notes and speaks with your words, blended with your voice (Daft Punk).");
    fx.add (st, "robot_voice", "Robot notes", "Unison: one note. Octaves: adds an octave below. Power, Major, Minor: robot chords on every note.");
    fx.add (st, "pump", "Pump", "Ducks the vocal's space on every beat like a kick sidechain, locked to your Ableton tempo (Flume, Odesza).");

    space.add (st, "double", "Double", "Adds two more takes, one slightly sharp on the left and one slightly flat on the right. Wide and stacked.");
    space.add (st, "echo", "Echo", "Echo level. Echoes duck while you sing and come up in the gaps.");
    space.add (st, "echo_style", "Echo style", "Ping-pong: bounces left and right. Slap: one short repeat. Tape: warm, wobbly repeats.");
    space.add (st, "echo_time", "Echo time", "Echo timing, locked to your Ableton tempo. Slap uses its own short time.");
    space.add (st, "echo_fb", "Repeats", "How many times the echo repeats.");
    space.add (st, "reverb", "Reverb", "Reverb level. Ducks a little while you sing so the words stay clear.");
    space.add (st, "reverb_type", "Reverb type", "Room: small and natural. Plate: the classic bright vocal reverb. Hall: big. Wash: huge, blurred and dreamy.");
    space.add (st, "room", "Size", "Smaller and shorter (left) to bigger and longer (right), within the reverb type.");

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
    setSize (1200, 690);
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
    paintBackground (g, getLocalBounds(), "Vocal Chain", "Drop it on a vocal: a full pop vocal chain, at the same level you put in");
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

    meters.setBounds (b.removeFromRight (260));
    b.removeFromRight (10);
    const int rowH = (b.getHeight() - 20) / 3;
    auto row1 = b.removeFromTop (rowH); b.removeFromTop (10);
    auto row2 = b.removeFromTop (rowH); b.removeFromTop (10);
    auto row3 = b;
    const int w1 = row1.getWidth();
    cleanUp.setBounds (row1.removeFromLeft ((int) (w1 * 0.6f))); row1.removeFromLeft (10);
    dynamics.setBounds (row1);
    tone.setBounds (row2.removeFromLeft ((int) (w1 * 0.43f))); row2.removeFromLeft (10);
    character.setBounds (row2.removeFromLeft ((int) (w1 * 0.24f))); row2.removeFromLeft (10);
    fx.setBounds (row2);
    output.setBounds (row3.removeFromRight (170)); row3.removeFromRight (10);
    space.setBounds (row3);
}
