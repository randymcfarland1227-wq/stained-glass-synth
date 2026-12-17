#include "Harmonies/HarmoniesEditor.h"

using namespace sg::ui;

namespace
{
const juce::String kDefaultHelp = "Pick an interval for each voice. Point at any control to see what it does. Double-click a knob to reset it.";
const juce::Colour kVoiceColours[HarmoniesProcessor::kVoices] = { colours::teal, colours::magenta, colours::violet, colours::rose };
}

void NowSinging::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0x22ffffff));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (colours::teal.withAlpha (0.55f));
    g.drawRoundedRectangle (b, 10.0f, 1.2f);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    g.drawText ("Now singing", b.removeFromTop (28).withTrimmedLeft (14), juce::Justification::centredLeft);

    auto area = b.reduced (12, 6);
    auto levels = area.removeFromBottom (20);

    // the sung note, big, with how far off the exact note it is (cents)
    auto lead = area.removeFromLeft (area.getWidth() * 0.34f);
    g.setColour (sung >= 0 ? colours::text : colours::dim);
    g.setFont (juce::Font (juce::FontOptions (38.0f, juce::Font::bold)));
    g.drawText (sung >= 0 ? HarmoniesProcessor::noteName (sung) : juce::String ("-"), lead.removeFromTop (lead.getHeight() * 0.62f),
                juce::Justification::centred);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.setColour (colours::dim);
    if (sung >= 0)
    {
        const int cents = juce::roundToInt ((pitch - (float) juce::roundToInt (pitch)) * 100.0f);
        g.drawText ("your note (" + juce::String (cents >= 0 ? "+" : "") + juce::String (cents) + " cents)", lead, juce::Justification::centredTop);
    }
    else
        g.drawText ("waiting for singing", lead, juce::Justification::centredTop);

    // each voice's note
    const float rowH = area.getHeight() / (float) HarmoniesProcessor::kVoices;
    for (int v = 0; v < HarmoniesProcessor::kVoices; ++v)
    {
        auto row = juce::Rectangle<float> (area.getX(), area.getY() + rowH * v, area.getWidth(), rowH).reduced (2.0f, 2.0f);
        const bool on = voiceInterval[v].isNotEmpty() && voiceInterval[v] != "Off";
        g.setColour (kVoiceColours[v].withAlpha (on ? (voice[v] >= 0 ? 0.35f : 0.15f) : 0.06f));
        g.fillRoundedRectangle (row, 5.0f);
        g.setColour (on ? colours::text : colours::dim);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText ("Voice " + juce::String (v + 1) + ": " + (on ? voiceInterval[v] : juce::String ("off")),
                    row.withTrimmedLeft (8), juce::Justification::centredLeft);
        g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
        g.drawText (on && voice[v] >= 0 ? HarmoniesProcessor::noteName (voice[v]) : juce::String (""),
                    row.withTrimmedRight (10), juce::Justification::centredRight);
    }

    auto dbText = [] (float db) { return db < -59 ? juce::String ("-inf") : juce::String (juce::roundToInt (db)); };
    g.setColour (colours::dim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("Lead peak " + dbText (leadDb) + " dB    Harmonies peak " + dbText (harmDb) + " dB", levels, juce::Justification::centred);
}

HarmoniesEditor::HarmoniesEditor (HarmoniesProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    auto hover = [this] (const juce::String& n, const juce::String& h) { showHelp (n, h); };
    auto& st = proc.state;

    keySection.hover = hover;
    keySection.add (st, "key", "Key", "The key of your song. Harmonies use the notes of this key, so a 3rd is major or minor as the song needs. Or press Find key.");
    keySection.add (st, "scale", "Scale", "Major or minor (and a few others). \"No key (fixed)\" ignores the key and always uses the same distance, like a major 3rd.");
    addAndMakeVisible (keySection);

    for (int v = 0; v < HarmoniesProcessor::kVoices; ++v)
    {
        voiceSections[v] = std::make_unique<Section> ("Voice " + juce::String (v + 1), kVoiceColours[v], 4);
        auto& s = *voiceSections[v];
        s.hover = hover;
        s.add (st, HarmoniesProcessor::voiceId (v, "interval"), "Interval",
               "Which harmony this voice sings: 3rd, 5th, 9th and so on, above or below the note you sing. Off mutes the voice. Double sings your own note, as a second take.");
        s.add (st, HarmoniesProcessor::voiceId (v, "level"), "Level",
               "How loud this voice is next to the lead. 0 dB is as loud as your lead (each voice is matched to it automatically).");
        s.add (st, HarmoniesProcessor::voiceId (v, "pan"), "Pan", "Where this voice sits, left to right.");
        s.add (st, HarmoniesProcessor::voiceId (v, "tone"), "Tone",
               "Voice character without changing the note. Up sounds lighter and younger, down sounds deeper and bigger.");
        addAndMakeVisible (s);
    }

    feel.hover = hover;
    feel.add (st, "tune", "Tune", "How exactly the harmony lands on its note. 100% is perfectly in tune (tight, polished). Lower follows your own pitch more (looser, more human). Your vibrato stays either way.");
    feel.add (st, "humanize", "Humanize", "Makes the voices sound like separate takes: each one a little late and drifting slightly. 0% is machine-tight.");
    feel.add (st, "consonants", "Breaths and S", "How much of your breaths and S, T, K sounds go into the harmonies. Lower keeps the stack smooth.");
    feel.add (st, "focus", "Ignore background", "For vocals with the track or an echo bleeding in behind them. Higher listens only to your clear singing, so the harmonies stop following the background (less rumble and warble), and goes quiet between phrases. Lower follows soft and breathy singing more. 50% suits most takes.");
    addAndMakeVisible (feel);

    sound.hover = hover;
    sound.add (st, "smooth", "Smooth", "Softens the buzzy, obviously pitched edge of the harmonies and eases each phrase in. Higher is smoother and more human, 0% is the raw shifted sound.");
    sound.add (st, "air", "Air", "Lays your own breathy top over the harmonies, unshifted, so they sound like people breathing and singing, not a pitched copy. Higher is airier.");
    sound.add (st, "glide", "Glide", "How the harmonies move to their next note. Longer slides there like a real singer; Jump changes note instantly for a hard, robotic sound.");
    sound.add (st, "vibrato", "Vibrato", "How much of your vibrato and pitch wobble the harmonies copy. Lower lets them sit steadier, like separate singers, instead of moving exactly with you.");
    sound.add (st, "low_cut", "Low cut", "Thins the low end of the harmonies only, so they sit behind the lead.");
    addAndMakeVisible (sound);

    mix.hover = hover;
    mix.add (st, "lead", "Lead", "Your original vocal. Turn it all the way down (Off) to hear only the harmonies, for example on a separate track.");
    mix.add (st, "harmonies", "Harmonies", "All the harmony voices together.");
    mix.add (st, "width", "Width", "How far the voices spread left and right. 0% puts every voice in the middle, 100% uses each voice's own Pan.");
    addAndMakeVisible (mix);

    // presets, grouped by type
    juce::String lastCat;
    const auto& list = HarmoniesProcessor::presets();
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

    findKeyButton.setClickingTogglesState (true);
    findKeyButton.setColour (juce::TextButton::buttonOnColourId, colours::amber.withAlpha (0.8f));
    findKeyButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    findKeyButton.setTooltip ("Press, then play or sing about 10 seconds of the vocal. Key and Scale are set for you.");
    findKeyButton.onClick = [this]
    {
        if (findKeyButton.getToggleState()) proc.startFindKey(); else proc.stopFindKey();
    };
    addAndMakeVisible (findKeyButton);

    description.setColour (juce::Label::textColourId, colours::dim);
    description.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::italic)));
    addAndMakeVisible (description);
    keyStatus.setColour (juce::Label::textColourId, colours::amber);
    keyStatus.setFont (juce::Font (juce::FontOptions (13.0f)));
    keyStatus.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (keyStatus);
    helpLine.setColour (juce::Label::textColourId, colours::text);
    helpLine.setFont (juce::Font (juce::FontOptions (13.0f)));
    helpLine.setText (kDefaultHelp, juce::dontSendNotification);
    addAndMakeVisible (helpLine);
    addAndMakeVisible (display);

    refreshPreset();
    setSize (1120, 640);
    startTimerHz (30);
}

HarmoniesEditor::~HarmoniesEditor() { setLookAndFeel (nullptr); }

void HarmoniesEditor::showHelp (const juce::String& name, const juce::String& help)
{
    helpLine.setText (name + ": " + help, juce::dontSendNotification);
}

void HarmoniesEditor::refreshPreset()
{
    const int idx = proc.getCurrentProgram();
    presetBox.setSelectedId (idx + 1, juce::dontSendNotification);
    const auto& list = HarmoniesProcessor::presets();
    if (juce::isPositiveAndBelow (idx, (int) list.size()))
        description.setText (list[(size_t) idx].description, juce::dontSendNotification);
    seenPresetChanges = proc.presetChanges.load();
}

void HarmoniesEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    refreshPreset();
}

void HarmoniesEditor::timerCallback()
{
    if (proc.presetChanges.load() != seenPresetChanges) refreshPreset();

    // find key status
    const bool finding = proc.isFindingKey();
    if (finding)
    {
        const int secs = juce::roundToInt (proc.findKeyHeard());
        keyStatus.setText ("Listening... play or sing the vocal (" + juce::String (std::min (secs, 10)) + " of 10 s heard)",
                           juce::dontSendNotification);
    }
    else if (wasFinding || proc.lastKeyResult.isNotEmpty())
    {
        keyStatus.setText (proc.lastKeyResult, juce::dontSendNotification);
    }
    if (findKeyButton.getToggleState() != finding) findKeyButton.setToggleState (finding, juce::dontSendNotification);
    wasFinding = finding;

    display.sung = proc.shownNote.load();
    display.pitch = proc.shownPitch.load();
    for (int v = 0; v < HarmoniesProcessor::kVoices; ++v)
    {
        display.voice[v] = proc.shownVoice[v].load();
        if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (proc.state.getParameter (HarmoniesProcessor::voiceId (v, "interval"))))
            display.voiceInterval[v] = param->getCurrentChoiceName();
    }
    auto fall = [] (float shown, float now) { return now > shown ? now : std::max (now, shown - 1.5f); };
    smLead = fall (smLead, proc.meterLead.load());
    smHarm = fall (smHarm, proc.meterHarm.load());
    display.leadDb = smLead; display.harmDb = smHarm;
    display.repaint();
}

void HarmoniesEditor::paint (juce::Graphics& g)
{
    paintBackground (g, getLocalBounds(), "Harmonies", "Pick a 3rd, 5th, 9th and more, always in key");
}

void HarmoniesEditor::resized()
{
    auto b = getLocalBounds().reduced (14);
    b.removeFromTop (48);

    auto presetRow = b.removeFromTop (30);
    prevButton.setBounds (presetRow.removeFromLeft (30));
    presetRow.removeFromLeft (6);
    presetBox.setBounds (presetRow.removeFromLeft (300));
    presetRow.removeFromLeft (6);
    nextButton.setBounds (presetRow.removeFromLeft (30));
    findKeyButton.setBounds (presetRow.removeFromRight (120));
    b.removeFromTop (4);
    auto descRow = b.removeFromTop (22);
    keyStatus.setBounds (descRow.removeFromRight (420));
    description.setBounds (descRow);
    b.removeFromTop (8);

    helpLine.setBounds (b.removeFromBottom (24));
    b.removeFromBottom (6);

    auto top = b.removeFromTop (160);
    keySection.setBounds (top.removeFromLeft (300));
    top.removeFromLeft (10);
    display.setBounds (top);
    b.removeFromTop (10);

    // Feel (4 knobs) | Sound (5) | Mix (3), each knob the same width
    auto bottom = b.removeFromBottom (110);
    b.removeFromBottom (10);
    const int slot = (bottom.getWidth() - 20) / 12;
    feel.setBounds (bottom.removeFromLeft (slot * 4));
    bottom.removeFromLeft (10);
    sound.setBounds (bottom.removeFromLeft (slot * 5));
    bottom.removeFromLeft (10);
    mix.setBounds (bottom);

    const int gap = 10;
    const int w = (b.getWidth() - gap * (HarmoniesProcessor::kVoices - 1)) / HarmoniesProcessor::kVoices;
    for (int v = 0; v < HarmoniesProcessor::kVoices; ++v)
    {
        voiceSections[v]->setBounds (b.removeFromLeft (w));
        b.removeFromLeft (gap);
    }
}
