#include "SynthEditor.h"
#include <climits>

namespace sg
{
namespace
{
const juce::String kDefaultHelp = "Point at any control to see what it does. Double-click a knob to reset it.";

juce::Colour categoryColour (const juce::String& c)
{
    if (c == "Bass")   return ui::colours::magenta;
    if (c == "Lead")   return ui::colours::amber;
    if (c == "Pluck")  return ui::colours::teal;
    if (c == "Pad")    return ui::colours::violet;
    if (c == "Chords") return ui::colours::ice;
    if (c == "Keys")   return ui::colours::rose;
    if (c == "Guitar") return ui::colours::amber.interpolatedWith (ui::colours::rose, 0.5f);
    if (c == "Arp")    return ui::colours::teal.interpolatedWith (ui::colours::ice, 0.5f);
    if (c == "Shimmer & FX") return ui::colours::violet.interpolatedWith (ui::colours::ice, 0.6f);
    return ui::colours::dim;
}
} // namespace

//==============================================================================
SoundBrowser::SoundBrowser (StainedGlassProcessor& p) : proc (p)
{
    juce::StringArray cats { "All" };
    cats.addArray (presetCategories());
    for (auto& c : cats)
    {
        auto* b = catButtons.add (new juce::TextButton (c));
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, categoryColour (c).withAlpha (0.55f));
        b->onClick = [this, c] { setCategory (c); };
        addAndMakeVisible (b);
    }

    soundBox.setTextWhenNothingSelected ("Choose a sound");
    soundBox.onChange = [this]
    {
        const int idx = soundBox.getSelectedId() - 1;
        if (idx >= 0 && idx != proc.getCurrentProgram()) choose (idx);
    };
    addAndMakeVisible (soundBox);

    prev.onClick = [this] { step (-1); };
    next.onClick = [this] { step (+1); };
    hear.onClick = [this] { if (onHear) onHear(); };
    prev.setTooltip ("Previous sound in this type");
    next.setTooltip ("Next sound in this type");
    hear.setTooltip ("Plays a short phrase with the current sound.");
    playOnSelect.setToggleState (true, juce::dontSendNotification);
    playOnSelect.setTooltip ("Plays a short phrase each time you pick a sound. It stays quiet while Ableton is playing, "
                             "so you hear the new sound on your own track instead.");
    for (auto* b : { &prev, &next, &hear }) addAndMakeVisible (b);
    addAndMakeVisible (playOnSelect);

    setCategory ("All");
}

void SoundBrowser::setCategory (const juce::String& cat)
{
    category = cat;
    for (auto* b : catButtons)
        b->setToggleState (b->getButtonText() == cat, juce::dontSendNotification);
    shown.clear();
    const auto& info = StainedGlassProcessor::presetInfo();
    for (int i = 0; i < (int) info.size(); ++i)
        if (cat == "All" || info[(size_t) i].category == cat)
            shown.push_back (i);
    rebuildMenu();
    syncToProcessor();
}

void SoundBrowser::rebuildMenu()
{
    soundBox.clear (juce::dontSendNotification);
    const auto& info = StainedGlassProcessor::presetInfo();
    juce::String lastCat;
    for (int i : shown)
    {
        const auto& pi = info[(size_t) i];
        if (category == "All" && pi.category != lastCat) { soundBox.addSectionHeading (pi.category); lastCat = pi.category; }
        soundBox.addItem (pi.name, i + 1);
    }
}

void SoundBrowser::syncToProcessor()
{
    const int cur = proc.getCurrentProgram();
    if (std::find (shown.begin(), shown.end(), cur) != shown.end())
        soundBox.setSelectedId (cur + 1, juce::dontSendNotification);
    else
        soundBox.setSelectedId (0, juce::dontSendNotification);
}

void SoundBrowser::choose (int programIndex)
{
    proc.setCurrentProgram (programIndex);
    syncToProcessor();
    if (onSoundChosen) onSoundChosen();
}

void SoundBrowser::step (int delta)
{
    if (shown.empty()) return;
    const int cur = proc.getCurrentProgram();
    const auto it = std::find (shown.begin(), shown.end(), cur);
    int row = it == shown.end() ? (delta > 0 ? -1 : 0) : (int) (it - shown.begin());
    row = (row + delta + (int) shown.size()) % (int) shown.size();
    choose (shown[(size_t) row]);
}

void SoundBrowser::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0x22ffffff));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (ui::colours::teal.withAlpha (0.5f));
    g.drawRoundedRectangle (b, 10.0f, 1.2f);
    g.setColour (ui::colours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    g.drawText ("Sounds", 12, 0, 70, 36, juce::Justification::centredLeft);
}

void SoundBrowser::resized()
{
    // Row 1: the sound menu with arrows. Row 2: the types.
    auto area = getLocalBounds().reduced (8, 5);
    auto top = area.removeFromTop (30);
    top.removeFromLeft (72);
    playOnSelect.setBounds (top.removeFromRight (160).reduced (6, 2));
    hear.setBounds (top.removeFromRight (90).reduced (2));
    prev.setBounds (top.removeFromLeft (40).reduced (2));
    next.setBounds (top.removeFromRight (40).reduced (2));
    soundBox.setBounds (top.reduced (2));
    area.removeFromTop (4);
    const int nb = catButtons.size();
    const int bw = area.getWidth() / juce::jmax (1, nb);
    for (auto* b : catButtons) b->setBounds (area.removeFromLeft (bw).reduced (2, 1));
}

//==============================================================================
StainedGlassEditor::StainedGlassEditor (StainedGlassProcessor& p)
    : AudioProcessorEditor (p), proc (p), browser (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);
    auto& s = proc.apvts;
    const ui::HoverFn hover = [this] (const juce::String& n, const juce::String& h) { showHelp (n, h); };
    for (auto* sec : { &quickTone, &quickMotion, &oscA, &oscB, &body, &filter, &fenv, &ampEnv, &lfo, &character, &mixSec, &fx, &stringSec, &arpSec, &shimmerSec })
        sec->hover = hover;

    // ---------------- Simple view: the handful of controls that change the most
    quickTone.add (s, "flt_cutoff", "Brightness", "Turn down for a darker, muffled sound. Turn up for a brighter, sharper one.");
    quickTone.add (s, "flt_reso", "Bite", "Adds a whistling peak where the brightness sits. High values sound squelchy and aggressive.");
    quickTone.add (s, "fx_drive", "Grit", "Adds distortion. A little warms it up; a lot makes it buzz and growl.");
    quickTone.add (s, "fx_drive_type", "Grit Style", "Warm is smooth. Hard clip is buzzy. Fold is metallic growl. Crush is lo-fi and crunchy.");
    quickTone.add (s, "fx_tilt", "Warm / Icy", "Left makes it warmer and darker overall. Right makes it icier and airier.");
    quickTone.add (s, "oscA_detune", "Thickness", "Spreads the copies of the main sound apart. Higher is wider and more shimmery, lower is cleaner.");
    quickTone.add (s, "sub_level", "Sub Bass", "Adds a clean, deep tone one octave below each note. Adds weight.");
    quickTone.add (s, "lofi_wobble", "Tape Wobble", "Makes the pitch drift like an old cassette. Lo-fi and dreamy, Joji style.");

    quickMotion.add (s, "amp_attack", "Fade In", "How slowly each note swells in. Low is instant, high is a slow swell.");
    quickMotion.add (s, "amp_release", "Tail", "How long each note rings after you let go of the key.");
    quickMotion.add (s, "lfo_cutoff", "Wub", "Makes the brightness wobble in time with your tempo. The classic wub.");
    quickMotion.add (s, "lfo_rate", "Wub Speed", "How fast the wobble moves, locked to your Ableton tempo. 1/8 and 1/16 are dubstep speeds.");
    quickMotion.add (s, "fx_pump", "Pump", "Ducks the sound on every beat, like sidechain to a kick. The breathing future-bass feel.");
    quickMotion.add (s, "fx_space_mix", "Space", "How much reverb. Higher puts the sound in a bigger room.");
    quickMotion.add (s, "fx_delay_mix", "Echo", "How loud the tempo-synced echoes are.");
    quickMotion.add (s, "master_vol", "Volume", "Overall output level of this instrument.");

    // ---------------- Strings and arp
    stringSec.add (s, "string_level", "String", "Adds a real plucked string under the sound: guitar, harp or piano-like. Turn the oscillators down for a pure string.");
    stringSec.add (s, "string_bright", "Brightness", "How bright the pluck is. Low is soft nylon or a muted piano, high is a twangy steel string.");
    stringSec.add (s, "string_sustain", "Ring", "How long the string keeps ringing while you hold the key.");
    stringSec.add (s, "string_pick", "Pick Spot", "Where the string is picked. Near the end is thin and twangy, near the middle is round and hollow.");
    stringSec.add (s, "strum", "Strum", "Plays the notes of a chord one after another, low to high, like a strum. Turn up for a slower strum.");
    stringSec.add (s, "fx_drive_type", "Amp", "Pick Guitar amp or Fuzz pedal for electric guitar. Grit sets how hard the amp is pushed.");
    stringSec.add (s, "fx_drive", "Grit", "How hard the amp or distortion is pushed.");

    arpSec.add (s, "arp_mode", "Pattern", "Off plays normally. Up, Down and Up and down climb through the notes you hold. Random scatters them. As played follows the order you pressed them.");
    arpSec.add (s, "arp_rate", "Speed", "How fast the pattern moves, locked to your Ableton tempo. 1/16 is the classic trance speed.");
    arpSec.add (s, "arp_octaves", "Octaves", "How many octaves the pattern climbs through.");
    arpSec.add (s, "arp_gate", "Note Length", "How long each arp note lasts. Short is choppy and bouncy, long is smooth and legato.");

    shimmerSec.add (s, "fx_shimmer", "Shimmer", "Adds a big reverb that keeps rising an octave above your sound. Glittery, heavenly and euphoric.");
    shimmerSec.add (s, "fx_space_size", "Room Size", "How big the normal reverb room is.");
    shimmerSec.add (s, "fx_space_mix", "Space", "How much normal reverb.");
    shimmerSec.add (s, "fx_delay_mix", "Echo", "How loud the tempo-synced echoes are.");

    // ---------------- All controls
    for (auto* sec : { &oscA, &oscB })
    {
        const juce::String x = sec == &oscA ? "A" : "B";
        const juce::String which = sec == &oscA ? "the main sound" : "the second layer";
        sec->add (s, "osc" + x + "_wave", "Wave", "The basic tone of " + which + ". Saw is bright and buzzy, square is hollow, triangle and sine are soft and pure.");
        sec->add (s, "osc" + x + "_voices", "Copies", "How many slightly detuned copies of " + which + " play at once. More copies is a thicker supersaw.");
        sec->add (s, "osc" + x + "_detune", "Detune", "How far apart the copies are tuned. Higher is wider and more shimmery.");
        sec->add (s, "osc" + x + "_oct", "Octave", "Moves " + which + " up or down by whole octaves.");
        sec->add (s, "osc" + x + "_semi", "Semitone", "Moves " + which + " by half steps. +7 adds a fifth, +12 is an octave.");
        if (sec == &oscB)
            sec->add (s, "oscB_fine", "Fine Tune", "A tiny pitch offset against the main sound for extra shimmer.");
        sec->add (s, "osc" + x + "_level", "Volume", "How loud " + which + " is in the mix. Set Oscillator 2 to zero to use it only for the growl.");
    }

    body.add (s, "sub_level", "Sub Bass", "A clean, deep tone one octave below each note. Adds weight under chords and bass.");
    body.add (s, "noise_level", "Noise", "Adds breathy noise on top. Good for texture and risers.");
    body.add (s, "width", "Width", "How wide the copies spread across left and right. Keep low for bass.");
    body.add (s, "glide", "Glide", "In One Note mode, slides the pitch from note to note.");
    body.add (s, "mono", "One Note", "Plays one note at a time, like a real bass or lead. Turn off to play chords.");
    body.add (s, "vel_sens", "Touch", "How much harder key presses get louder.");

    filter.add (s, "flt_type", "Type", "Low pass keeps the lows (normal). High pass keeps the highs. Talking makes it sound like a voice saying oo-ah-ee. Low pass 24 (acid) is a steeper, squelchier low pass for acid and analog basses.");
    filter.add (s, "flt_cutoff", "Brightness", "Where the filter sits. Lower is darker and muffled, higher is brighter.");
    filter.add (s, "flt_reso", "Bite", "Adds a whistling peak at the brightness point. Higher is squelchier.");
    filter.add (s, "flt_env", "Envelope", "How much the filter envelope opens the brightness on each note. Negative closes it instead.");
    filter.add (s, "flt_key", "Key Follow", "Higher notes get brighter when this is up, like a real instrument.");
    filter.add (s, "accent", "Accent", "Harder-played notes open the filter more and squelch more, like an acid bass. Play some notes louder to hear it.");

    for (auto* sec : { &fenv, &ampEnv })
    {
        const bool isAmp = sec == &ampEnv;
        const juce::String pre = isAmp ? "amp_" : "fenv_";
        const juce::String what = isAmp ? "the volume" : "the brightness";
        sec->add (s, pre + "attack", "Attack", "How long " + what + " takes to rise after you press a key.");
        sec->add (s, pre + "decay", "Decay", "How long " + what + " takes to fall to the Sustain level. Short decay with zero sustain makes a pluck.");
        sec->add (s, pre + "sustain", "Sustain", "Where " + what + " sits while you hold the key.");
        sec->add (s, pre + "release", "Release", "How long " + what + " takes to fade after you let go.");
    }

    lfo.add (s, "lfo_rate", "Speed", "Wobble speed, locked to your Ableton tempo.");
    lfo.add (s, "lfo_shape", "Shape", "Smooth for wubs, ramp down for future-bass chops, square for hard gates, random steps for glitchy jumps.");
    lfo.add (s, "lfo_cutoff", "Wub", "Wobbles the brightness (wub wub).");
    lfo.add (s, "lfo_volume", "Chop", "Wobbles the volume. Turn up with ramp down shape for chopped chords.");
    lfo.add (s, "lfo_pitch", "Vibrato", "Wobbles the pitch. Small amounts sound like vibrato.");
    lfo.add (s, "lfo_fm", "Growl Wobble", "Wobbles the FM growl in time. The heart of a moving dubstep growl.");

    character.add (s, "pitch_env", "Pitch Drop", "Starts each note higher (or lower, if negative) and slides into it. Up for zappy plucks, down for scoops and risers.");
    character.add (s, "pitch_env_time", "Drop Time", "How long the pitch drop takes. Short is a zap, long is a swoop.");
    character.add (s, "fm_amount", "FM Growl", "Lets Oscillator 2 bend Oscillator 1. A little adds bell tones, a lot makes metallic growls.");
    character.add (s, "lofi_wobble", "Tape Wobble", "Pitch drift and softened highs, like an old cassette.");

    mixSec.add (s, "connect", "Connect", "In One Note mode, joins notes that have a small gap between them, so a bass line slides and flows instead of stopping on every note. Repeated notes still get a soft re-attack.");
    mixSec.add (s, "low_cut", "Low Cut", "Removes the lowest notes' rumble so chords, pads and leads leave room for the bass and kick.");
    mixSec.add (s, "low_mono", "Mono Lows", "Everything below this point sits in the centre, like the low end of a finished mix. Keeps bass solid on any speaker.");
    mixSec.add (s, "fx_glue", "Glue", "Evens out the level from note to note and catches peaks, so the sound stays steady and polished.");

    fx.add (s, "fx_drive", "Grit", "Adds distortion. A little warms it up; a lot makes it buzz and growl.");
    fx.add (s, "fx_drive_type", "Grit Style", "Warm is smooth. Hard clip is buzzy. Fold is metallic growl. Crush is lo-fi and crunchy.");
    fx.add (s, "fx_tilt", "Warm / Icy", "Left is warmer and darker, right is icier and brighter.");
    fx.add (s, "fx_chorus", "Chorus", "Glossy shimmer and width.");
    fx.add (s, "fx_delay_time", "Echo Time", "Echo rhythm, locked to tempo.");
    fx.add (s, "fx_delay_fb", "Echo Repeats", "How many times the echo repeats.");
    fx.add (s, "fx_delay_mix", "Echo", "How loud the echoes are.");
    fx.add (s, "fx_space_size", "Room Size", "How big the reverb room is.");
    fx.add (s, "fx_space_mix", "Space", "How much reverb.");
    fx.add (s, "fx_pump", "Pump", "Ducks on every beat, like sidechain to a kick.");
    fx.add (s, "master_vol", "Volume", "Overall output level.");

    for (auto* sec : { &quickTone, &quickMotion, &oscA, &oscB, &body, &filter, &fenv, &ampEnv, &lfo, &character, &mixSec, &fx, &stringSec, &arpSec, &shimmerSec })
        addChildComponent (*sec);

    for (auto* tab : { &simpleTab, &allTab, &extraTab })
    {
        tab->setColour (juce::TextButton::buttonOnColourId, ui::colours::teal.withAlpha (0.5f));
        addAndMakeVisible (*tab);
    }
    simpleTab.setTooltip ("The main controls only.");
    allTab.setTooltip ("Every control, grouped by what it changes.");
    extraTab.setTooltip ("Guitar and harp strings, strum, arpeggiator and shimmer.");
    simpleTab.onClick = [this] { setPage (0); };
    allTab.onClick = [this] { setPage (1); };
    extraTab.onClick = [this] { setPage (2); };

    helpName.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    helpName.setColour (juce::Label::textColourId, ui::colours::teal);
    helpText.setFont (juce::Font (juce::FontOptions (14.0f)));
    helpText.setColour (juce::Label::textColourId, ui::colours::text);
    helpText.setText (kDefaultHelp, juce::dontSendNotification);
    addAndMakeVisible (helpName);
    addAndMakeVisible (helpText);

    browser.onSoundChosen = [this]
    {
        // While Ableton plays, switch silently so the new sound is heard on the track, not over it.
        if (browser.playOnSelect.getToggleState() && ! proc.hostIsPlaying.load()) preview();
        else stopPreview();
        repaint();
    };
    browser.onHear = [this] { preview(); };
    addAndMakeVisible (browser);

    keyboard.setAvailableRange (24, 96);
    keyboard.setOctaveForMiddleC (3);   // C3 = middle C, same as Ableton
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, ui::colours::teal.withAlpha (0.6f));
    addAndMakeVisible (keyboard);

    setPage (0);
    setSize (1100, 880);
    shownProgram = proc.getCurrentProgram();
    startTimerHz (30);
}

StainedGlassEditor::~StainedGlassEditor()
{
    for (auto& n : previewNotes)
        if (n.on) proc.keyboardState.noteOff (1, n.note, 0.0f);
    setLookAndFeel (nullptr);
}

void StainedGlassEditor::setPage (int newPage)
{
    page = juce::jlimit (0, 2, newPage);
    simpleTab.setToggleState (page == 0, juce::dontSendNotification);
    allTab.setToggleState (page == 1, juce::dontSendNotification);
    extraTab.setToggleState (page == 2, juce::dontSendNotification);
    quickTone.setVisible (page == 0);
    quickMotion.setVisible (page == 0);
    for (auto* sec : { &oscA, &oscB, &body, &filter, &fenv, &ampEnv, &lfo, &character, &mixSec, &fx })
        sec->setVisible (page == 1);
    for (auto* sec : { &stringSec, &arpSec, &shimmerSec })
        sec->setVisible (page == 2);
    resized();
}

void StainedGlassEditor::showHelp (const juce::String& name, const juce::String& help)
{
    helpName.setText (name, juce::dontSendNotification);
    helpText.setText (help, juce::dontSendNotification);
}

void StainedGlassEditor::stopPreview()
{
    for (auto& n : previewNotes)
        if (n.on) proc.keyboardState.noteOff (1, n.note, 0.0f);
    previewNotes.clear();
}

void StainedGlassEditor::preview()
{
    stopPreview();
    tick = 0;
    previewHostNotes = proc.hostNoteCount.load();

    const auto& info = StainedGlassProcessor::presetInfo()[(size_t) proc.getCurrentProgram()];
    const auto& c = info.category;
    const int t = 30; // ticks per second
    if (c == "Bass")
        previewNotes = { { 36, 0, t * 6 / 10 }, { 36, t * 7 / 10, t * 13 / 10 }, { 43, t * 14 / 10, t * 2 } };
    else if (c == "Lead")
        previewNotes = { { 67, 0, t / 2 }, { 70, t / 2, t }, { 72, t, t * 2 } };
    else if (c == "Guitar" && info.name.contains ("Bass"))
        previewNotes = { { 40, 0, t / 2 }, { 40, t * 6 / 10, t }, { 47, t * 11 / 10, t * 2 } };
    else if (c == "Guitar" && info.name.contains ("Lead"))
        previewNotes = { { 64, 0, t / 2 }, { 67, t / 2, t }, { 69, t, t * 2 } };
    else if (c == "Guitar")
    {
        for (int hit = 0; hit < 2; ++hit)   // E minor chord, strummed twice
            for (int n : { 40, 47, 52, 55, 59, 64 })
                previewNotes.push_back ({ n, hit * t * 9 / 10, hit * t * 9 / 10 + t * 8 / 10 });
    }
    else if (c == "Arp" || info.name == "Shimmer Swell" || info.name == "Euphoric Build")
    {
        for (int n : { 57, 60, 64, 67 })   // A minor 7, held so the arp or swell can play
            previewNotes.push_back ({ n, 0, t * 5 / 2 });
    }
    else if (c == "Pluck" || info.name == "Glitter Shimmer")
    {
        const int arp[] { 60, 64, 67, 71, 72, 67 };
        for (int i = 0; i < 6; ++i)
            previewNotes.push_back ({ arp[i], i * t / 6, i * t / 6 + t / 8 });
    }
    else if (info.name == "Riser Sweep")
        previewNotes = { { 60, 0, t * 4 } };
    else
    {
        const int hold = c == "Pad" ? t * 2 : t * 13 / 10;
        for (int n : { 53, 57, 60, 64, 67 })   // F major 9, a classic future-bass voicing
            previewNotes.push_back ({ n, 0, hold });
    }
}

void StainedGlassEditor::timerCallback()
{
    // Ableton started playing, or notes arrived from the track: the preview gets out of the way.
    if (! previewNotes.empty() && (proc.hostIsPlaying.load() || proc.hostNoteCount.load() != previewHostNotes))
        stopPreview();

    if (! previewNotes.empty())
    {
        bool anyLeft = false;
        for (auto& n : previewNotes)
        {
            if (! n.on && tick >= n.onTick && tick < n.offTick) { proc.keyboardState.noteOn (1, n.note, 0.8f); n.on = true; }
            if (n.on && tick >= n.offTick) { proc.keyboardState.noteOff (1, n.note, 0.0f); n.on = false; n.offTick = INT_MAX; n.onTick = INT_MAX; }
            if (n.onTick != INT_MAX) anyLeft = true;
        }
        ++tick;
        if (! anyLeft) previewNotes.clear();
    }

    if (proc.getCurrentProgram() != shownProgram)
    {
        shownProgram = proc.getCurrentProgram();
        browser.syncToProcessor();
        repaint();
    }
}

void StainedGlassEditor::paint (juce::Graphics& g)
{
    ui::paintBackground (g, getLocalBounds(), "SYNTHS", "pretty with a strange edge");

    // Current sound: name, type and a one-line description.
    const auto& info = StainedGlassProcessor::presetInfo()[(size_t) juce::jlimit (0, proc.getNumPrograms() - 1, proc.getCurrentProgram())];
    const auto accent = categoryColour (info.category);
    const int x = 240;
    g.setColour (accent.withAlpha (0.35f));
    juce::Font catFont (juce::FontOptions (12.0f, juce::Font::bold));
    const int pillW = (int) juce::GlyphArrangement::getStringWidth (catFont, info.category) + 18;
    g.fillRoundedRectangle ((float) x, 14.0f, (float) pillW, 20.0f, 10.0f);
    g.setColour (ui::colours::text);
    g.setFont (catFont);
    g.drawText (info.category, x, 14, pillW, 20, juce::Justification::centred);
    g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)));
    g.drawText (info.name, x + pillW + 10, 10, 420, 28, juce::Justification::centredLeft);
    g.setColour (ui::colours::dim);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawFittedText (info.description, x, 38, getWidth() - x - 350, 18, juce::Justification::centredLeft, 1);

    // help bar background
    auto hb = helpText.getBounds().getUnion (helpName.getBounds()).toFloat().expanded (6.0f, 2.0f);
    g.setColour (juce::Colour (0x30000000));
    g.fillRoundedRectangle (hb, 8.0f);
}

void StainedGlassEditor::resized()
{
    simpleTab.setBounds (getWidth() - 340, 16, 84, 28);
    allTab.setBounds (getWidth() - 252, 16, 104, 28);
    extraTab.setBounds (getWidth() - 144, 16, 128, 28);

    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (54);

    // bottom: the sound picker in a strip, then the keyboard at full width
    auto bottom = area.removeFromBottom (258);
    browser.setBounds (bottom.removeFromTop (70));
    bottom.removeFromTop (8);
    keyboard.setBounds (bottom);
    keyboard.setKeyWidth ((float) bottom.getWidth() / 43.0f);   // C0 to C6 visible
    keyboard.setLowestVisibleKey (24);
    area.removeFromBottom (8);

    auto help = area.removeFromBottom (30).reduced (6, 2);
    helpName.setBounds (help.removeFromLeft (120));
    helpText.setBounds (help);
    area.removeFromBottom (8);

    if (page == 2)
    {
        const int h = (area.getHeight() - 10) / 2;
        stringSec.setBounds (area.removeFromTop (h));
        area.removeFromTop (10);
        arpSec.setBounds (area.removeFromLeft (area.getWidth() / 2 - 5));
        area.removeFromLeft (10);
        shimmerSec.setBounds (area);
        return;
    }
    if (page == 0)
    {
        const int h = (area.getHeight() - 10) / 2;
        quickTone.setBounds (area.removeFromTop (h));
        area.removeFromTop (10);
        quickMotion.setBounds (area);
        return;
    }

    const int gap = 8;
    const int rowH = (area.getHeight() - 3 * gap) / 4;
    auto row1 = area.removeFromTop (rowH); area.removeFromTop (gap);
    auto row2 = area.removeFromTop (rowH); area.removeFromTop (gap);
    auto row3 = area.removeFromTop (rowH); area.removeFromTop (gap);
    auto row4 = area;

    auto place = [gap] (juce::Rectangle<int>& row, juce::Component& c, int w)
    {
        c.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (gap);
    };
    place (row1, oscA, 350); place (row1, oscB, 385); body.setBounds (row1);
    place (row2, filter, 400); place (row2, fenv, 330); ampEnv.setBounds (row2);
    place (row3, lfo, 440); place (row3, character, 300); mixSec.setBounds (row3);
    fx.setBounds (row4);
}
} // namespace sg
