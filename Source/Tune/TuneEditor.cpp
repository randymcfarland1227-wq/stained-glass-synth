#include "Tune/TuneEditor.h"

using namespace sg::ui;

namespace
{
const juce::String kDefaultHelp = "Set your key (or press Find key), pick a sound, sing. Point at any control to see what it does.";

// Ableton names middle C "C3".
juce::String noteName (int midi)
{
    return VocalTuneProcessor::keyNames()[((midi % 12) + 12) % 12] + juce::String (midi / 12 - 2);
}
}

// ---------------------------------------------------------------- pitch view
void PitchView::update()
{
    // follow the singing: keep the last few seconds of notes in view, with room around them
    float lo = 1000, hi = -1000;
    const int w = proc.histWrite.load (std::memory_order_acquire);
    for (int k = 0; k < 900; ++k)
    {
        const int i = (w - 1 - k + VocalTuneProcessor::kHistory) % VocalTuneProcessor::kHistory;
        const float a = proc.histIn[(size_t) i].load (std::memory_order_relaxed);
        const float b = proc.histOut[(size_t) i].load (std::memory_order_relaxed);
        if (a > 0) { lo = std::min ({ lo, a, b }); hi = std::max ({ hi, a, b }); }
    }
    if (hi > lo)
    {
        float wantLo = lo - 3, wantHi = hi + 3;
        if (wantHi - wantLo < 14) { const float c = 0.5f * (wantLo + wantHi); wantLo = c - 7; wantHi = c + 7; }
        low += 0.08f * (wantLo - low);
        high += 0.08f * (wantHi - high);
    }
    repaint();
}

void PitchView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0x22ffffff));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (colours::teal.withAlpha (0.55f));
    g.drawRoundedRectangle (b, 10.0f, 1.2f);
    g.setColour (colours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    g.drawText ("Your pitch", b.removeFromTop (28).withTrimmedLeft (14), juce::Justification::centredLeft);

    auto area = b.reduced (10, 6);
    auto labels = area.removeFromLeft (38);
    const uint16_t mask = proc.allowedNotes();
    auto yOf = [&] (float m) { return area.getBottom() - (m - low) / (high - low) * area.getHeight(); };

    // note lanes
    g.saveState();
    g.reduceClipRegion (area.toNearestInt().withLeft (labels.getX()));
    for (int m = (int) std::floor (low); m <= (int) std::ceil (high); ++m)
    {
        const bool on = (mask >> (((m % 12) + 12) % 12)) & 1u;
        const float y = yOf ((float) m);
        if (on)
        {
            g.setColour (colours::violet.withAlpha (0.10f));
            g.fillRect (area.getX(), y - (area.getHeight() / (high - low)) * 0.5f, area.getWidth(), area.getHeight() / (high - low));
            g.setColour (colours::violet.withAlpha (0.35f));
            g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
            g.setColour (colours::dim);
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            if (y > area.getY() + 7 && y < area.getBottom() - 7)   // no half-cut labels at the edges
                g.drawText (noteName (m), juce::Rectangle<float> (labels.getX(), y - 7, labels.getWidth() - 4, 14), juce::Justification::centredRight);
        }
        else
        {
            g.setColour (juce::Colour (0x10ffffff));
            g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
        }
    }
    g.restoreState();

    // lines: newest on the right
    const int w = proc.histWrite.load (std::memory_order_acquire);
    const int count = std::min (VocalTuneProcessor::kHistory - 1, 1100);
    auto drawLine = [&] (std::array<std::atomic<float>, VocalTuneProcessor::kHistory>& src, juce::Colour c, float thick)
    {
        juce::Path p; bool open = false;
        for (int k = count - 1; k >= 0; --k)
        {
            const int i = (w - 1 - k + VocalTuneProcessor::kHistory) % VocalTuneProcessor::kHistory;
            const float v = src[(size_t) i].load (std::memory_order_relaxed);
            const float x = area.getRight() - (float) k / count * area.getWidth();
            if (v <= 0 || v < low - 1 || v > high + 1) { open = false; continue; }
            const float y = yOf (v);
            if (! open) { p.startNewSubPath (x, y); open = true; } else p.lineTo (x, y);
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    g.saveState();
    g.reduceClipRegion (area.toNearestInt());
    drawLine (proc.histIn, juce::Colour (0x90b8bfdc), 1.6f);
    drawLine (proc.histOut, colours::teal.withAlpha (0.35f), 6.0f);
    drawLine (proc.histOut, colours::teal, 2.2f);
    g.restoreState();

    // readout
    auto ro = getLocalBounds().toFloat().reduced (14).removeFromTop (58).removeFromRight (230);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.setColour (juce::Colour (0x90b8bfdc)); g.drawText ("you sang", ro.getX(), ro.getY() + 2, 110, 14, juce::Justification::centredLeft);
    g.setColour (colours::teal); g.drawText ("what comes out", ro.getX() + 110, ro.getY() + 2, 120, 14, juce::Justification::centredLeft);
    if (proc.nowVoiced.load())
    {
        const int t = (int) proc.nowTarget.load();
        const float cents = (proc.nowIn.load() - (float) t) * 100.0f;
        g.setColour (colours::text);
        g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
        g.drawText (noteName (t), ro.getX(), ro.getY() + 18, 70, 36, juce::Justification::centredLeft);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.setColour (std::abs (cents) < 10 ? colours::teal : colours::amber);
        const juce::String off = std::abs (cents) < 5 ? "you were right on it"
                               : "you were " + juce::String (juce::roundToInt (std::abs (cents))) + (cents > 0 ? " cents sharp" : " cents flat");
        g.drawText (off, ro.getX() + 72, ro.getY() + 26, 160, 20, juce::Justification::centredLeft);
    }
}

// ---------------------------------------------------------------- note keys
juce::Rectangle<float> NoteKeys::keyRect (int pc) const
{
    auto b = getLocalBounds().toFloat();
    const float ww = b.getWidth() / 7.0f;
    static const int whiteIndex[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    if (! isBlack (pc)) return { b.getX() + whiteIndex[pc] * ww + 1, b.getY(), ww - 2, b.getHeight() };
    const float x = b.getX() + (whiteIndex[pc] + 1) * ww - ww * 0.32f;
    return { x, b.getY(), ww * 0.64f, b.getHeight() * 0.6f };
}

void NoteKeys::paint (juce::Graphics& g)
{
    const uint16_t mask = proc.allowedNotes();
    for (int pass = 0; pass < 2; ++pass)
        for (int pc = 0; pc < 12; ++pc)
        {
            if (isBlack (pc) != (pass == 1)) continue;
            auto r = keyRect (pc);
            const bool on = (mask >> pc) & 1u;
            juce::Colour base = isBlack (pc) ? juce::Colour (0xff1a1c33) : juce::Colour (0xff3a3e66);
            if (on) base = isBlack (pc) ? colours::violet.darker (0.6f) : colours::violet.withAlpha (0.85f);
            if (pc == lit) base = colours::teal;
            g.setColour (base);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colour (0x50000000));
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (on || pc == lit ? juce::Colours::white : colours::dim);
            g.setFont (juce::Font (juce::FontOptions (isBlack (pc) ? 9.5f : 11.0f, juce::Font::bold)));
            g.drawText (VocalTuneProcessor::keyNames()[pc], r.removeFromBottom (16), juce::Justification::centred);
        }
}

void NoteKeys::mouseDown (const juce::MouseEvent& e)
{
    for (int pass = 1; pass >= 0; --pass)   // black keys sit on top
        for (int pc = 0; pc < 12; ++pc)
            if (isBlack (pc) == (pass == 1) && keyRect (pc).contains (e.position))
            {
                proc.toggleNote (pc);
                repaint();
                return;
            }
}

// ---------------------------------------------------------------- editor
VocalTuneEditor::VocalTuneEditor (VocalTuneProcessor& p)
    : AudioProcessorEditor (p), proc (p), keys (p), pitchView (p)
{
    setLookAndFeel (&lnf);
    auto hover = [this] (const juce::String& n, const juce::String& h) { showHelp (n, h); };
    auto& st = proc.state;

    keyCtl = std::make_unique<ParamControl> (st, "key", "Key", colours::violet, "The key of your song. Not sure? Press Find key.", hover);
    scaleCtl = std::make_unique<ParamControl> (st, "scale", "Scale", colours::violet,
        "Which notes of the key to use. Major sounds bright, Minor sounds darker. Chromatic uses every note (safe if you don't know the key).", hover);
    voiceCtl = std::make_unique<ParamControl> (st, "voice", "Voice", colours::violet,
        "How high your voice sits. Pick Low for deep voices, High for high voices. It helps the tuner hear you right.", hover);
    addAndMakeVisible (*keyCtl); addAndMakeVisible (*scaleCtl); addAndMakeVisible (*voiceCtl);

    keyTitle.setText ("Key", juce::dontSendNotification);
    keyTitle.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
    addAndMakeVisible (keyTitle);
    findKeyButton.setClickingTogglesState (false);
    findKeyButton.setColour (juce::TextButton::buttonColourId, colours::violet.withAlpha (0.45f));
    findKeyButton.onClick = [this] { if (listening) finishFindKey (true); else startFindKey(); };
    findKeyButton.setTooltip ("Press, then play your song (or sing a few lines). It works out the key and sets it.");
    addAndMakeVisible (findKeyButton);
    keyStatus.setFont (juce::Font (juce::FontOptions (12.5f)));
    keyStatus.setColour (juce::Label::textColourId, colours::dim);
    keyStatus.setJustificationType (juce::Justification::topLeft);
    keyStatus.setText ("Press Find key and play the song, or pick the key yourself.", juce::dontSendNotification);
    addAndMakeVisible (keyStatus);
    keys.onHover = hover;
    addAndMakeVisible (keys);
    addAndMakeVisible (pitchView);

    for (auto* s : { &tuning, &character, &output }) { s->hover = hover; addAndMakeVisible (*s); }
    tuning.add (st, "speed", "Speed", "How fast notes get pulled in tune. Left: slow and natural. Right: instant, the robotic pop effect.");
    tuning.add (st, "humanize", "Humanize", "Lets long held notes relax and move naturally, while quick notes still get tuned. Higher = more human.");
    tuning.add (st, "flex", "Keep slides", "Leaves big slides, scoops and runs alone and only tunes notes you're close to. Higher = more of your expression kept.");
    tuning.add (st, "vibrato", "Vibrato", "How much of your own vibrato stays. Turn it down for the flat, robotic sound.");
    tuning.add (st, "focus", "Ignore background", "For vocals with the track or an echo bleeding in behind them. Higher listens only to your clear singing and leaves the echo, the track and quiet tails untuned (no warble or rumble), so they pass through as recorded. Lower tunes soft and breathy singing more. 50% suits most takes.");
    character.add (st, "formant", "Character", "The size and tone of the voice without changing the notes. Left: deeper and bigger. Right: brighter and younger.");
    character.add (st, "shift", "Shift", "Moves every note up or down (in semitones), still landing in your key. Octave up or down for chops and layers.");
    character.add (st, "robot", "Robot", "Blends in a synth vocoder that plays your tuned notes with your words, like Daft Punk.");
    output.add (st, "mix", "Mix", "How much of the tuned voice you hear. Lower it to blend in some of the original.");

    juce::String lastCat;
    const auto& list = VocalTuneProcessor::presets();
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

    originalButton.setClickingTogglesState (true);
    originalButton.setColour (juce::TextButton::buttonOnColourId, colours::amber.withAlpha (0.8f));
    originalButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    originalButton.setTooltip ("Turn on to hear your untouched vocal at the same timing, then turn off to hear it tuned.");
    originalButton.setToggleState (proc.hearOriginal.load(), juce::dontSendNotification);
    originalButton.onClick = [this] { proc.hearOriginal.store (originalButton.getToggleState()); };
    addAndMakeVisible (originalButton);

    description.setColour (juce::Label::textColourId, colours::dim);
    description.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::italic)));
    addAndMakeVisible (description);
    helpLine.setColour (juce::Label::textColourId, colours::text);
    helpLine.setFont (juce::Font (juce::FontOptions (13.0f)));
    helpLine.setText (kDefaultHelp, juce::dontSendNotification);
    addAndMakeVisible (helpLine);

    refreshPreset();
    setSize (1060, 660);
    startTimerHz (30);
}

VocalTuneEditor::~VocalTuneEditor()
{
    if (listening) proc.keyListen.store (false);
    setLookAndFeel (nullptr);
}

void VocalTuneEditor::showHelp (const juce::String& name, const juce::String& help)
{
    helpLine.setText (name + ": " + help, juce::dontSendNotification);
}

void VocalTuneEditor::refreshPreset()
{
    const int idx = proc.getCurrentProgram();
    presetBox.setSelectedId (idx + 1, juce::dontSendNotification);
    const auto& list = VocalTuneProcessor::presets();
    if (juce::isPositiveAndBelow (idx, (int) list.size()))
        description.setText (list[(size_t) idx].description, juce::dontSendNotification);
    seenPresetChanges = proc.presetChanges.load();
}

void VocalTuneEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    refreshPreset();
}

void VocalTuneEditor::startFindKey()
{
    proc.keyReset.store (true);
    proc.keyVocalSeconds.store (0); proc.keyBeatSeconds.store (0);
    proc.keyListen.store (true);
    listening = true;
    findKeyButton.setButtonText ("Stop and use it");
    keyStatus.setText ("Listening... play the song or sing a few lines.", juce::dontSendNotification);
}

void VocalTuneEditor::finishFindKey (bool apply)
{
    proc.keyListen.store (false);
    listening = false;
    findKeyButton.setButtonText ("Find key");
    const float secs = proc.keyVocalSeconds.load() + proc.keyBeatSeconds.load();
    if (! apply || secs < 2.0f)
    {
        keyStatus.setText ("Didn't hear enough to tell. Press Find key and let the song play a bit longer.", juce::dontSendNotification);
        return;
    }
    const auto guess = proc.currentKeyGuess();
    proc.setKeyAndScale (guess.key, guess.minor ? vt::Minor : vt::Major);
    const auto& k = VocalTuneProcessor::keyNames();
    const juce::String name = k[guess.key] + (guess.minor ? " minor" : " major");
    const juce::String rel = guess.minor ? k[(guess.key + 3) % 12] + " major" : k[(guess.key + 9) % 12] + " minor";
    juce::String text = "Found " + name + " (same notes as " + rel + "), and set it.";
    if (guess.confidence < 0.35f) text += " Not a sure match: if it sounds off, try again with more of the song.";
    keyStatus.setText (text, juce::dontSendNotification);
}

void VocalTuneEditor::timerCallback()
{
    if (proc.presetChanges.load() != seenPresetChanges) refreshPreset();
    if (listening)
    {
        const float v = proc.keyVocalSeconds.load(), bt = proc.keyBeatSeconds.load();
        const bool usingBeat = bt > 0.5f;
        const float progress = usingBeat ? bt / 12.0f : v / 10.0f;
        keyStatus.setText (juce::String ("Listening to ") + (usingBeat ? "the beat" : "your voice") + "... "
                               + juce::String (juce::jlimit (0, 100, juce::roundToInt (progress * 100))) + "%",
                           juce::dontSendNotification);
        if (progress >= 1.0f) finishFindKey (true);
    }
    keys.lit = proc.nowVoiced.load() ? (((int) proc.nowTarget.load() % 12) + 12) % 12 : -1;
    keys.repaint();
    pitchView.update();
}

void VocalTuneEditor::paint (juce::Graphics& g)
{
    paintBackground (g, getLocalBounds(), "Vocal Tune", "Set the key, choose natural or robotic, sing");
    auto r = keyPanel.toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0x22ffffff));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (colours::violet.withAlpha (0.55f));
    g.drawRoundedRectangle (r, 10.0f, 1.2f);
    g.setColour (colours::violet.withAlpha (0.85f));
    g.fillRoundedRectangle (r.getX() + 10, r.getY() + 9, 4, 12, 2);
}

void VocalTuneEditor::resized()
{
    auto b = getLocalBounds().reduced (14);
    b.removeFromTop (48);

    auto presetRow = b.removeFromTop (30);
    prevButton.setBounds (presetRow.removeFromLeft (30));
    presetRow.removeFromLeft (6);
    presetBox.setBounds (presetRow.removeFromLeft (300));
    presetRow.removeFromLeft (6);
    nextButton.setBounds (presetRow.removeFromLeft (30));
    originalButton.setBounds (presetRow.removeFromRight (140));
    b.removeFromTop (4);
    description.setBounds (b.removeFromTop (22));
    b.removeFromTop (8);

    helpLine.setBounds (b.removeFromBottom (24));
    b.removeFromBottom (6);

    auto bottom = b.removeFromBottom (150);
    b.removeFromBottom (10);
    output.setBounds (bottom.removeFromRight (130)); bottom.removeFromRight (10);
    character.setBounds (bottom.removeFromRight (320)); bottom.removeFromRight (10);
    tuning.setBounds (bottom);

    keyPanel = b.removeFromLeft (330);
    b.removeFromLeft (10);
    pitchView.setBounds (b);

    auto k = keyPanel.reduced (12, 6);
    keyTitle.setBounds (k.removeFromTop (22).withTrimmedLeft (10));
    auto row = k.removeFromTop (54);
    const int cw = row.getWidth() / 3;
    keyCtl->setBounds (row.removeFromLeft (cw - 20));
    scaleCtl->setBounds (row.removeFromLeft (cw + 40));
    voiceCtl->setBounds (row);
    k.removeFromTop (8);
    keys.setBounds (k.removeFromTop (86));
    k.removeFromTop (10);
    findKeyButton.setBounds (k.removeFromTop (30).removeFromLeft (150));
    k.removeFromTop (6);
    keyStatus.setBounds (k);
}
