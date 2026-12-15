#include "SynthEditor.h"

namespace sg
{
StainedGlassEditor::StainedGlassEditor (StainedGlassProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);
    auto& s = proc.apvts;

    for (auto* sec : { &oscA, &oscB })
    {
        const juce::String x = sec == &oscA ? "A" : "B";
        sec->add (s, "osc" + x + "_wave", "Shape", "Saw is bright and buzzy, square is hollow, triangle and sine are soft.");
        sec->add (s, "osc" + x + "_voices", "Voices", "How many copies of this layer play at once. More voices = thicker supersaw.");
        sec->add (s, "osc" + x + "_detune", "Spread", "How far apart the voices are tuned. Higher = wider, shimmerier chords.");
        sec->add (s, "osc" + x + "_oct", "Octave", "Moves this layer up or down by octaves.");
        sec->add (s, "osc" + x + "_semi", "Semitone", "Moves this layer by half steps. +7 adds a fifth on top.");
        if (sec == &oscB)
            sec->add (s, "oscB_fine", "Fine Tune", "Tiny tuning offset for extra shimmer against layer A.");
        sec->add (s, "osc" + x + "_level", "Level", "How loud this layer is.");
    }

    body.add (s, "sub_level", "Sub", "A clean sine one octave below. Adds weight under chords and bass.");
    body.add (s, "noise_level", "Air / Noise", "Adds breathy noise for texture.");
    body.add (s, "width", "Width", "How wide the voices spread across left and right.");
    body.add (s, "glide", "Glide", "In Mono mode, slides pitch between notes.");
    body.add (s, "mono", "Mono", "Plays one note at a time. Best for bass and leads.");
    body.add (s, "vel_sens", "Velocity Feel", "How much harder key presses get louder.");

    filter.add (s, "flt_type", "Type", "Low pass keeps the warm lows, high pass keeps the airy highs.");
    filter.add (s, "flt_cutoff", "Brightness", "Opens or closes the tone. Lower = darker, higher = brighter.");
    filter.add (s, "flt_reso", "Resonance", "Adds a ringing peak at the brightness point.");
    filter.add (s, "flt_env", "Movement Amount", "How much the Tone Movement envelope opens the brightness.");
    filter.add (s, "flt_key", "Key Follow", "Higher notes get brighter when this is up.");

    for (auto* sec : { &fenv, &ampEnv })
    {
        const juce::String pre = sec == &ampEnv ? "amp_" : "fenv_";
        sec->add (s, pre + "attack", "Attack", "How fast it rises when you press a key.");
        sec->add (s, pre + "decay", "Decay", "How fast it falls to the sustain level.");
        sec->add (s, pre + "sustain", "Sustain", "The level it holds while the key is down.");
        sec->add (s, pre + "release", "Release", "How long it fades after you let go.");
    }

    lfo.add (s, "lfo_rate", "Rate", "Wobble speed, locked to your Ableton tempo.");
    lfo.add (s, "lfo_shape", "Shape", "Ramp down gives the classic future bass chop.");
    lfo.add (s, "lfo_volume", "To Volume", "Wobbles the volume (chopped chords).");
    lfo.add (s, "lfo_cutoff", "To Brightness", "Wobbles the tone (wub wub).");
    lfo.add (s, "lfo_pitch", "To Pitch", "Wobbles the pitch (vibrato).");

    fx.add (s, "fx_drive", "Drive", "Warm saturation. Push it for grit.");
    fx.add (s, "fx_tilt", "Warm / Icy", "Left = warmer and darker, right = icier and brighter.");
    fx.add (s, "fx_chorus", "Chorus", "Glossy shimmer and width.");
    fx.add (s, "fx_space_size", "Space Size", "How big the reverb room is.");
    fx.add (s, "fx_space_mix", "Space Mix", "How much reverb.");
    fx.add (s, "fx_delay_time", "Echo Time", "Echo rhythm, locked to tempo.");
    fx.add (s, "fx_delay_fb", "Echo Repeats", "How many times the echo repeats.");
    fx.add (s, "fx_delay_mix", "Echo Mix", "How loud the echoes are.");
    fx.add (s, "fx_pump", "Pump", "Built-in sidechain: ducks on every beat for that breathing future bass feel.");
    fx.add (s, "master_vol", "Volume", "Overall output level.");

    for (auto* sec : { &oscA, &oscB, &body, &filter, &fenv, &ampEnv, &lfo, &fx })
        addAndMakeVisible (*sec);

    presetBox.setTextWhenNothingSelected ("Choose a sound");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx >= 0 && idx != proc.getCurrentProgram())
            proc.setCurrentProgram (idx);
        shownProgram = idx;
    };
    prevButton.onClick = [this] { proc.setCurrentProgram ((proc.getCurrentProgram() + proc.getNumPrograms() - 1) % proc.getNumPrograms()); };
    nextButton.onClick = [this] { proc.setCurrentProgram ((proc.getCurrentProgram() + 1) % proc.getNumPrograms()); };
    refreshPresetBox();
    addAndMakeVisible (presetBox);
    addAndMakeVisible (prevButton);
    addAndMakeVisible (nextButton);

    keyboard.setAvailableRange (24, 96);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, ui::colours::teal.withAlpha (0.6f));
    addAndMakeVisible (keyboard);

    setSize (1080, 780);
    startTimerHz (10);
}

StainedGlassEditor::~StainedGlassEditor() { setLookAndFeel (nullptr); }

void StainedGlassEditor::refreshPresetBox()
{
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    shownProgram = proc.getCurrentProgram();
    presetBox.setSelectedItemIndex (shownProgram, juce::dontSendNotification);
}

void StainedGlassEditor::timerCallback()
{
    if (proc.getCurrentProgram() != shownProgram)
    {
        shownProgram = proc.getCurrentProgram();
        presetBox.setSelectedItemIndex (shownProgram, juce::dontSendNotification);
    }
}

void StainedGlassEditor::paint (juce::Graphics& g)
{
    ui::paintBackground (g, getLocalBounds(), "STAINED GLASS", "pretty with a strange edge");
    g.setColour (ui::colours::dim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("Sound", getWidth() - 470, 18, 60, 24, juce::Justification::centredRight);
}

void StainedGlassEditor::resized()
{
    presetBox.setBounds (getWidth() - 400, 18, 300, 26);
    prevButton.setBounds (getWidth() - 94, 18, 36, 26);
    nextButton.setBounds (getWidth() - 54, 18, 36, 26);

    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (52);
    keyboard.setBounds (area.removeFromBottom (70));
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 43.0f);
    area.removeFromBottom (8);

    const int rowH = (area.getHeight() - 16) / 3;
    auto row1 = area.removeFromTop (rowH); area.removeFromTop (8);
    auto row2 = area.removeFromTop (rowH); area.removeFromTop (8);
    auto row3 = area;

    auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int w)
    {
        c.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (8);
    };
    place (row1, oscA, 320); place (row1, oscB, 370); body.setBounds (row1);
    place (row2, filter, 400); place (row2, fenv, 300); ampEnv.setBounds (row2);
    place (row3, lfo, 360); fx.setBounds (row3);
}
} // namespace sg
