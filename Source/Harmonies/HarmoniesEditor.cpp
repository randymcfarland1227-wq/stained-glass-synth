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

// ---------------------------------------------------------------- preset picker
juce::String PresetPicker::roleBlurb (const juce::String& role)
{
    if (role == "Lead")      return "Makes your lead fuller";
    if (role == "Doubles")   return "Your note, sung again";
    if (role == "Harmonies") return "Backing singers on other notes";
    if (role == "Stacks")    return "A whole backing section";
    if (role == "Effects")   return "Processed on purpose";
    return {};
}

juce::Colour PresetPicker::roleColour (const juce::String& role)
{
    if (role == "Lead")      return colours::amber;
    if (role == "Doubles")   return colours::teal;
    if (role == "Harmonies") return colours::magenta;
    if (role == "Stacks")    return colours::violet;
    return colours::ice;
}

PresetPicker::PresetPicker (int current, std::function<void (int)> onPick)
    : currentProgram (current), pick (std::move (onPick))
{
    const auto& list = HarmoniesProcessor::presets();
    for (const auto& pr : list) roles.addIfNotAlreadyThere (pr.category);
    int most = 0;
    for (const auto& r : roles)
    {
        int n = 0;
        for (const auto& pr : list) if (r == pr.category) ++n;
        most = std::max (most, n);
    }
    for (int i = 0; i < (int) list.size(); ++i)
    {
        auto* t = tiles.add (new Tile());
        const auto& pr = list[(size_t) i];
        const auto col = roleColour (pr.category);
        t->setButtonText (pr.name);
        t->setColour (juce::TextButton::buttonColourId, i == current ? col.withAlpha (0.55f) : juce::Colour (0xff23264a));
        t->setColour (juce::TextButton::textColourOffId, i == current ? juce::Colours::black : colours::text);
        t->onHover = [this, i] (bool in)
        {
            const auto& p2 = HarmoniesProcessor::presets()[(size_t) i];
            info.setText (in ? juce::String (p2.name) + ": " + p2.description : juce::String ("Point at a preset to see what it does. Click to use it."),
                          juce::dontSendNotification);
        };
        t->onClick = [this, i] { if (pick) pick (i); };
        addAndMakeVisible (t);
        tileProgram.push_back (i);
        tileRole.push_back (roles.indexOf (pr.category));
    }
    info.setColour (juce::Label::textColourId, colours::text);
    info.setFont (juce::Font (juce::FontOptions (13.0f)));
    info.setJustificationType (juce::Justification::topLeft);
    info.setText ("Point at a preset to see what it does. Click to use it.", juce::dontSendNotification);
    addAndMakeVisible (info);
    setSize (roles.size() * 182 + 16, 62 + most * 36 + 56);
}

void PresetPicker::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().reduced (8);
    b.removeFromBottom (50);
    const int cw = b.getWidth() / std::max (1, roles.size());
    for (int r = 0; r < roles.size(); ++r)
    {
        auto col = b.withX (b.getX() + r * cw).withWidth (cw).reduced (4, 0).toFloat();
        const auto c = roleColour (roles[r]);
        g.setColour (c.withAlpha (0.10f));
        g.fillRoundedRectangle (col, 9.0f);
        g.setColour (c.withAlpha (0.5f));
        g.drawRoundedRectangle (col, 9.0f, 1.0f);
        g.setColour (c);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (roles[r], col.removeFromTop (28).withTrimmedLeft (10), juce::Justification::bottomLeft);
        g.setColour (colours::dim);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawText (roleBlurb (roles[r]), col.removeFromTop (20).withTrimmedLeft (10), juce::Justification::centredLeft);
    }
}

void PresetPicker::resized()
{
    auto b = getLocalBounds().reduced (8);
    info.setBounds (b.removeFromBottom (46).reduced (6, 4));
    const int cw = b.getWidth() / std::max (1, roles.size());
    std::vector<int> row ((size_t) roles.size(), 0);
    for (int i = 0; i < tiles.size(); ++i)
    {
        const int r = tileRole[(size_t) i];
        const int x = b.getX() + r * cw + 10, y = b.getY() + 54 + row[(size_t) r]++ * 36;
        tiles[i]->setBounds (x, y, cw - 20, 30);
    }
}

// ---------------------------------------------------------------- editor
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
    feel.add (st, "humanize", "Humanize", "Makes each voice its own singer: it comes in a little late (by a different amount each phrase), drifts in time and tuning, scoops into notes, and has its own vibrato and tone. 0% is machine-tight.");
    feel.add (st, "consonants", "Breaths and S", "How much of your breaths and S, T, K sounds go into the harmonies. Lower keeps the stack smooth.");
    feel.add (st, "focus", "Ignore background", "For vocals with the track or an echo bleeding in behind them. Higher listens only to your clear singing, so the harmonies stop following the background (less rumble and warble), and goes quiet between phrases. Lower follows soft and breathy singing more. 50% suits most takes.");
    addAndMakeVisible (feel);

    sound.hover = hover;
    sound.add (st, "smooth", "Smooth", "Softens the buzzy, obviously pitched edge of the harmonies and eases each phrase in. Higher is smoother and more human, 0% is the raw shifted sound.");
    sound.add (st, "air", "Air", "Lays your own breathy top over the harmonies, unshifted, so they sound like people breathing and singing, not a pitched copy. Higher is airier.");
    sound.add (st, "glide", "Glide", "How the harmonies move to their next note. Longer slides there like a real singer; Jump changes note instantly for a hard, robotic sound.");
    sound.add (st, "vibrato", "Vibrato", "How much of your vibrato and pitch wobble the harmonies copy. With Humanize up, each voice sings its own vibrato for the rest, so the stack doesn't wobble in lockstep with you. 100% copies yours exactly.");
    sound.add (st, "low_cut", "Low cut", "Thins the low end of the harmonies only, so they sit behind the lead.");
    addAndMakeVisible (sound);

    mix.hover = hover;
    mix.add (st, "lead", "Lead", "Your original vocal. Turn it all the way down (Off) to hear only the harmonies, for example on a separate track.");
    mix.add (st, "harmonies", "Harmonies", "All the harmony voices together.");
    mix.add (st, "width", "Width", "How far the voices spread left and right. 0% puts every voice in the middle, 100% uses each voice's own Pan.");
    mix.add (st, "blend", "Blend", "Helps the harmonies sit behind your lead instead of fighting it: softens the range where your words are, evens out their level and puts them in a small room. 0% leaves them as they are.");
    addAndMakeVisible (mix);

    // presets: a button that opens the picker, grouped by the job the voices do
    presetButton.setTooltip ("Pick a preset. They are grouped by job: Lead, Doubles, Harmonies, Stacks and Effects.");
    presetButton.onClick = [this] { openPicker(); };
    addAndMakeVisible (presetButton);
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

HarmoniesEditor::~HarmoniesEditor()
{
    if (pickerBox != nullptr) pickerBox->dismiss();
    setLookAndFeel (nullptr);
}

void HarmoniesEditor::showHelp (const juce::String& name, const juce::String& help)
{
    helpLine.setText (name + ": " + help, juce::dontSendNotification);
}

void HarmoniesEditor::openPicker()
{
    if (pickerBox != nullptr) { pickerBox->dismiss(); return; }
    juce::Component::SafePointer<HarmoniesEditor> self (this);
    auto picker = std::make_unique<PresetPicker> (proc.getCurrentProgram(), [self] (int idx)
    {
        if (self == nullptr) return;
        self->proc.setCurrentProgram (idx);
        self->refreshPreset();
        if (self->pickerBox != nullptr) self->pickerBox->dismiss();
    });
    auto& box = juce::CallOutBox::launchAsynchronously (std::move (picker), presetButton.getScreenBounds(), nullptr);
    pickerBox = &box;
}

void HarmoniesEditor::refreshPreset()
{
    const int idx = proc.getCurrentProgram();
    const auto& list = HarmoniesProcessor::presets();
    if (juce::isPositiveAndBelow (idx, (int) list.size()))
    {
        presetButton.setButtonText (juce::String (list[(size_t) idx].category) + ":  " + list[(size_t) idx].name + "   (click for all presets)");
        presetButton.setColour (juce::TextButton::buttonColourId, PresetPicker::roleColour (list[(size_t) idx].category).withAlpha (0.30f));
        description.setText (list[(size_t) idx].description, juce::dontSendNotification);
    }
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
    presetButton.setBounds (presetRow.removeFromLeft (420));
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

    // Feel (4 knobs) | Sound (5) | Mix (4), each knob the same width
    auto bottom = b.removeFromBottom (110);
    b.removeFromBottom (10);
    const int slot = (bottom.getWidth() - 20) / 13;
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
