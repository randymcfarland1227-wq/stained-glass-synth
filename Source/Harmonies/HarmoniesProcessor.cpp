#include "Harmonies/HarmoniesProcessor.h"
#include "Harmonies/HarmoniesEditor.h"

namespace
{
juce::String pct (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String db1 (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
juce::String leadDb (float v, int) { return v <= -59.5f ? juce::String ("Off") : db1 (v, 0); }
juce::String hz (float v, int)  { return juce::String (juce::roundToInt (v)) + " Hz"; }
juce::String ms (float v, int)  { return v < 0.5f ? juce::String ("Jump") : juce::String (juce::roundToInt (v)) + " ms"; }
juce::String panText (float v, int)
{
    const int p = juce::roundToInt (v * 100.0f);
    return p == 0 ? juce::String ("Centre") : (p < 0 ? "L " + juce::String (-p) : "R " + juce::String (p));
}
juce::String toneText (float v, int)
{
    if (std::abs (v) < 0.05f) return "Natural";
    return (v > 0 ? "Lighter +" : "Deeper ") + juce::String (v, 1);
}
float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
float gainToDb (float g) { return g > 1e-5f ? 20.0f * std::log10 (g) : -100.0f; }
}

juce::String HarmoniesProcessor::noteName (int midi)
{
    if (midi < 0) return "-";
    return juce::String (hm::music::keyNames()[midi % 12]) + juce::String (midi / 12 - 1);
}

// Intervals by list position: 0 Off, 1 Octave below, 2 6th below, 3 5th below, 4 4th below, 5 3rd below,
// 6 Double, 7 2nd above, 8 3rd above, 9 4th above, 10 5th above, 11 6th above, 12 7th above,
// 13 Octave above, 14 9th above, 15 10th above, 16 11th above, 17 12th above,
// 18 2nd below, 19 7th below, 20 10th below.
// The last four numbers of a preset are Glide (ms), Vibrato, Smooth and Air; presets without them get 60, .8, .7, .5.
// Levels are relative to the lead: every harmony voice is automatically matched to the lead's loudness first.
const std::vector<HarmonyPreset>& HarmoniesProcessor::presets()
{
    static const std::vector<HarmonyPreset> list {
        { "3rd Above", "Simple", "One harmony a 3rd above what you sing, in key. The classic harmony.",
          { { 8, -3, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .70f, .25f, .35f, 120 },
        { "3rd Above and Below", "Simple", "A 3rd above on the left and a 3rd below on the right, around the lead.",
          { { 8, -4, -.35f, 0 }, { 5, -4, .35f, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .70f, .30f, .35f, 120 },
        { "5th Above", "Simple", "One harmony a 5th above. Open and strong, works on almost any line.",
          { { 10, -3, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .70f, .25f, .35f, 120 },
        { "9th Above", "Simple", "The note an octave plus one scale step above you. Bright, dreamy and open.",
          { { 14, -5, 0, .5f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .70f, .25f, .35f, 140 },
        { "3rd and 5th (triad)", "Simple", "A full three-note chord: you, the 3rd and the 5th, spread left and right.",
          { { 8, -4, -.4f, 0 }, { 10, -5, .4f, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .75f, .30f, .30f, 130 },
        { "9th Shimmer", "Simple", "A 3rd plus a quiet 9th on top, for a soft, open chord.",
          { { 8, -5, -.4f, 0 }, { 14, -8, .4f, 1.0f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .70f, .35f, .30f, 140 },

        { "Big Pop Stack", "Styles", "Stacked, polished pop harmonies in the style of Ariana Grande: 3rd, 5th, octave up and a double, spread wide.",
          { { 8, -4, -.5f, .3f }, { 10, -6, .5f, 0 }, { 13, -9, -.2f, 1.0f }, { 6, -6, .3f, 0 } }, .80f, .45f, .25f, 150 },
        { "Tight Robot Chord", "Styles", "Locked, perfectly in-tune chord with no human drift, inspired by Daft Punk's Instant Crush.",
          { { 8, -3, -.3f, 0 }, { 10, -4, .3f, 0 }, { 1, -6, 0, 0 }, { 0, -6, 0, 0 } }, 1.0f, 0.0f, 0.0f, 80, 0.0f, 1.0f, 0.0f, 0.0f },
        { "Choir Wash", "Styles", "A soft, wide choir behind the lead, like Odesza's big vocal washes. Add reverb after it.",
          { { 8, -6, -.6f, 0 }, { 10, -7, .6f, 0 }, { 1, -8, -.2f, -1.0f }, { 13, -10, .2f, 1.0f } }, .60f, .70f, .20f, 180 },
        { "Octaves Up and Down", "Styles", "Octave above and below with shifted tone, for a Flume-style future bass vocal.",
          { { 13, -6, -.4f, 1.5f }, { 1, -6, .4f, -1.5f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .80f, .20f, .30f, 90 },
        { "Airy Octave Double", "Styles", "A light octave above and a close double, for the airy sound of PinkPantheress or The Dare.",
          { { 13, -8, -.25f, 2.0f }, { 6, -5, .25f, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .60f, .50f, .40f, 200 },
        { "Deep Octave Below", "Styles", "One deep octave under the lead for weight, like a pitched-down vocal chop.",
          { { 1, -4, 0, -1.5f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .80f, .15f, .30f, 60 },

        { "Smooth R&B Stack", "Smooth", "Soft 3rd and 5th above that slide between notes like real backing singers, with a little air on top.",
          { { 8, -5, -.45f, .3f }, { 10, -7, .45f, .3f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .65f, .40f, .25f, 140, 110.0f, .6f, .75f, .5f },
        { "Gospel Stack", "Smooth", "A full four-part choir around you: 3rd below, 3rd and 5th above, and a soft octave below for weight.",
          { { 5, -6, -.35f, -.3f }, { 8, -5, .35f, 0 }, { 10, -7, -.6f, .3f }, { 1, -10, .6f, -1.0f } }, .70f, .55f, .20f, 120, 80.0f, .7f, .65f, .45f },
        { "Soft Falsetto Octave", "Smooth", "A light, breathy octave above, like a falsetto double. Sits right behind the lead.",
          { { 13, -9, 0, 1.5f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .60f, .35f, .35f, 220, 70.0f, .5f, .85f, .7f },
        { "Second Singer 3rd", "Smooth", "A 3rd above that behaves like another person singing: looser tuning, its own vibrato, a slight delay.",
          { { 8, -4, .2f, .4f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .45f, .55f, .35f, 120, 120.0f, .35f, .6f, .45f },
        { "Ghost Doubles", "Smooth", "Two quiet doubles of your own note, left and right, for a thicker lead that doesn't sound pitched.",
          { { 6, -9, -.7f, .2f }, { 6, -9, .7f, -.2f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .50f, .70f, .40f, 150, 60.0f, .5f, .7f, .6f },
        { "Low Warm 3rds", "Smooth", "A 3rd below and a 10th below, deeper and warmer, for a moody, low stack.",
          { { 5, -5, -.35f, -.5f }, { 20, -8, .35f, -1.0f }, { 0, -6, 0, 0 }, { 0, -6, 0, 0 } }, .65f, .40f, .25f, 90, 90.0f, .6f, .7f, .4f },
    };
    return list;
}

juce::AudioProcessorValueTreeState::ParameterLayout HarmoniesProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&] (const String& id, const String& name, NormalisableRange<float> r, float def,
                    std::function<String (float, int)> toStr)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                        AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toStr))));
    };

    StringArray keys, scales, intervals;
    for (int k = 0; k < 12; ++k) keys.add (hm::music::keyNames()[k]);
    for (int s = 0; s < hm::music::NumScales; ++s) scales.add (hm::music::scaleName (s));
    for (const auto& iv : hm::music::intervals()) intervals.add (iv.name);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keys, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scales, 0));

    const int defaults[kVoices] = { 8, 0, 0, 0 };
    for (int v = 0; v < kVoices; ++v)
    {
        const String n = "Voice " + String (v + 1) + " ";
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { voiceId (v, "interval"), 1 }, n + "Interval", intervals, defaults[v]));
        add (voiceId (v, "level"), n + "Level", { -30.0f, 6.0f }, -3.0f, db1);
        add (voiceId (v, "pan"), n + "Pan", { -1.0f, 1.0f }, 0.0f, panText);
        add (voiceId (v, "tone"), n + "Tone", { -4.0f, 4.0f }, 0.0f, toneText);
    }

    NormalisableRange<float> lowCut (20.0f, 400.0f); lowCut.setSkewForCentre (120.0f);
    add ("tune",       "Tune",          { 0.0f, 1.0f }, 0.70f, pct);
    add ("humanize",   "Humanize",      { 0.0f, 1.0f }, 0.25f, pct);
    add ("consonants", "Breaths and S", { 0.0f, 1.0f }, 0.35f, pct);
    add ("focus",      "Ignore background", { 0.0f, 1.0f }, 0.50f, pct);
    NormalisableRange<float> glide (0.0f, 300.0f); glide.setSkewForCentre (60.0f);
    add ("glide",      "Glide",         glide, 60.0f, ms);
    add ("vibrato",    "Vibrato",       { 0.0f, 1.0f }, 0.80f, pct);
    add ("smooth",     "Smooth",        { 0.0f, 1.0f }, 0.70f, pct);
    add ("air",        "Air",           { 0.0f, 1.0f }, 0.50f, pct);
    add ("width",      "Width",         { 0.0f, 1.0f }, 1.00f, pct);
    add ("low_cut",    "Harmony Low Cut", lowCut, 120.0f, hz);
    add ("lead",       "Lead Level",    { -60.0f, 6.0f }, 0.0f, leadDb);
    add ("harmonies",  "Harmonies Level", { -24.0f, 12.0f }, 0.0f, db1);
    return layout;
}

HarmoniesProcessor::HarmoniesProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "Harmonies", createLayout())
{
    auto p = [this] (const juce::String& id) { auto* v = state.getRawParameterValue (id); jassert (v != nullptr); return v; };
    p_key = p ("key"); p_scale = p ("scale"); p_tune = p ("tune"); p_humanize = p ("humanize");
    p_consonants = p ("consonants"); p_focus = p ("focus");
    p_glide = p ("glide"); p_vibrato = p ("vibrato"); p_smooth = p ("smooth"); p_air = p ("air"); p_width = p ("width"); p_lead = p ("lead"); p_harm = p ("harmonies"); p_lowCut = p ("low_cut");
    for (int v = 0; v < kVoices; ++v)
    {
        p_int[v] = p (voiceId (v, "interval")); p_level[v] = p (voiceId (v, "level"));
        p_pan[v] = p (voiceId (v, "pan")); p_tone[v] = p (voiceId (v, "tone"));
    }
    engine.prepare (sr);
    setLatencySamples (engine.latency());
    startTimerHz (10);
}

HarmoniesProcessor::~HarmoniesProcessor() { stopTimer(); }

bool HarmoniesProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void HarmoniesProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sr);
    latency = engine.latency();
    setLatencySamples (latency);

    const int block = std::max (32, samplesPerBlock);
    mono.assign ((size_t) block, 0.0f);
    for (auto& b : voiceBuf) b.assign ((size_t) block, 0.0f);
    int ring = 1; while (ring < latency + 2) ring <<= 1;
    dryDelay.setSize (2, ring);
    dryDelay.clear();
    dryW = 0;

    smoothCoef = (float) (1.0 - std::exp (-1.0 / (0.02 * sr)));
    gainsInit = false;
    for (int c = 0; c < 2; ++c) { lowCut1[c].reset(); lowCut2[c].reset(); }
    lastLowCut = -1.0f;
    engineListening = false;
}

void HarmoniesProcessor::readSettings()
{
    hm::EngineSettings s;
    s.key = juce::jlimit (0, 11, (int) p_key->load());
    s.scale = juce::jlimit (0, hm::music::NumScales - 1, (int) p_scale->load());
    s.tune = p_tune->load();
    s.humanize = p_humanize->load();
    s.consonants = p_consonants->load();
    s.focus = p_focus->load();
    s.glideMs = p_glide->load();
    s.vibrato = p_vibrato->load();
    s.smooth = p_smooth->load();
    s.air = p_air->load();
    for (int v = 0; v < kVoices; ++v)
    {
        s.voices[(size_t) v].interval = (int) p_int[v]->load();
        s.voices[(size_t) v].formantSemis = p_tone[v]->load();
    }
    engine.setSettings (s);
}

void HarmoniesProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    if (n == 0 || numOut == 0) return;
    if (mono.empty()) prepareToPlay (getSampleRate() > 0 ? getSampleRate() : 48000.0, n);

    readSettings();

    // find key
    const bool wantListen = findKeyWanted.load();
    if (wantListen != engineListening) { engine.setListening (wantListen); engineListening = wantListen; }

    // harmony low cut (24 dB per octave), on the harmonies only
    const float lc = p_lowCut->load();
    if (std::abs (lc - lastLowCut) > 0.5f)
    {
        lastLowCut = lc;
        for (int c = 0; c < 2; ++c)
        {
            lowCut1[c].design (hm::Biquad::HighPass, lc, 0.5412, sr);
            lowCut2[c].design (hm::Biquad::HighPass, lc, 1.3066, sr);
        }
    }

    // target gains: per-voice level and equal-power pan, times the harmonies master
    float tL[kVoices], tR[kVoices];
    const float master = dbToGain (p_harm->load());
    const float width = juce::jlimit (0.0f, 1.0f, p_width->load());
    for (int v = 0; v < kVoices; ++v)
    {
        const bool on = ! hm::music::intervals()[(size_t) juce::jlimit (0, (int) hm::music::intervals().size() - 1, (int) p_int[v]->load())].off;
        const float g = on ? dbToGain (p_level[v]->load()) * master : 0.0f;
        const float ang = (p_pan[v]->load() * width + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        tL[v] = g * std::cos (ang) * juce::MathConstants<float>::sqrt2;   // centre = unity on each side
        tR[v] = g * std::sin (ang) * juce::MathConstants<float>::sqrt2;
    }
    const float leadDbNow = p_lead->load();
    const float tLead = leadDbNow <= -59.5f ? 0.0f : dbToGain (leadDbNow);
    if (! gainsInit)
    {
        for (int v = 0; v < kVoices; ++v) { gL[v] = tL[v]; gR[v] = tR[v]; }
        leadGain = tLead; gainsInit = true;
    }

    float* L = buffer.getWritePointer (0);
    float* R = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* inR = numIn > 1 ? buffer.getReadPointer (1) : nullptr;
    const int mask = dryDelay.getNumSamples() - 1;
    float* dL = dryDelay.getWritePointer (0);
    float* dR = dryDelay.getWritePointer (1);
    float peakLead = 0.0f, peakHarm = 0.0f;

    const int cap = (int) mono.size();
    for (int pos = 0; pos < n; pos += cap)
    {
        const int len = std::min (cap, n - pos);
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] = inR != nullptr ? 0.5f * (L[pos + i] + inR[pos + i]) : L[pos + i];

        float* outs[kVoices];
        for (int v = 0; v < kVoices; ++v) outs[v] = voiceBuf[(size_t) v].data();
        engine.process (mono.data(), outs, len);

        for (int i = 0; i < len; ++i)
        {
            const int k = pos + i;
            // lead, delayed by the same amount as the harmonies (Ableton compensates for it)
            dL[dryW] = L[k];
            dR[dryW] = inR != nullptr ? inR[k] : L[k];
            const int rd = (dryW - latency) & mask;
            const float leadL = dL[rd], leadR = dR[rd];
            dryW = (dryW + 1) & mask;

            leadGain += (tLead - leadGain) * smoothCoef;
            float hL = 0.0f, hR = 0.0f;
            for (int v = 0; v < kVoices; ++v)
            {
                gL[v] += (tL[v] - gL[v]) * smoothCoef;
                gR[v] += (tR[v] - gR[v]) * smoothCoef;
                const float x = voiceBuf[(size_t) v][(size_t) i];
                hL += x * gL[v]; hR += x * gR[v];
            }
            hL = lowCut2[0].process (lowCut1[0].process (hL));
            hR = lowCut2[1].process (lowCut1[1].process (hR));
            peakLead = std::max (peakLead, std::abs (leadL * leadGain));
            peakHarm = std::max (peakHarm, std::max (std::abs (hL), std::abs (hR)));

            const float outL = leadL * leadGain + hL, outR = leadR * leadGain + hR;
            if (R != nullptr) { L[k] = outL; R[k] = outR; }
            else L[k] = 0.5f * (outL + outR);
        }
    }
    for (int c = 2; c < numOut; ++c) buffer.clear (c, 0, n);

    // display
    const auto f = engine.latestFrame();
    shownNote.store (f.voiced ? f.note : -1);
    shownPitch.store (f.voiced ? f.midi : 0.0f);
    for (int v = 0; v < kVoices; ++v)
    {
        const bool on = ! hm::music::intervals()[(size_t) juce::jlimit (0, (int) hm::music::intervals().size() - 1, (int) p_int[v]->load())].off;
        shownVoice[v].store (f.voiced && on
                                 ? hm::music::harmonyNote (f.note, (int) p_int[v]->load(), (int) p_key->load(), (int) p_scale->load())
                                 : -1);
    }
    meterLead.store (gainToDb (peakLead));
    meterHarm.store (gainToDb (peakHarm));

    if (engineListening)
    {
        keyHeard.store (engine.heardSeconds());
        if (engine.heardSeconds() >= kFindKeySeconds && ! keyReady.load())
        {
            int key = 0; bool minor = false; double conf = 0;
            engine.currentKeyGuess (key, minor, conf);
            keyGuess.store (key); keyGuessMinor.store (minor ? 1 : 0);
            keyReady.store (true);
            findKeyWanted.store (false);
        }
    }
}

void HarmoniesProcessor::startFindKey()
{
    keyReady.store (false);
    keyHeard.store (0.0);
    lastKeyResult = {};
    findKeyWanted.store (true);
}

void HarmoniesProcessor::stopFindKey() { findKeyWanted.store (false); }

void HarmoniesProcessor::timerCallback()
{
    if (! keyReady.exchange (false)) return;
    const int key = keyGuess.load();
    const bool minor = keyGuessMinor.load() != 0;
    if (auto* pk = state.getParameter ("key")) pk->setValueNotifyingHost (pk->convertTo0to1 ((float) key));
    if (auto* ps = state.getParameter ("scale"))
        ps->setValueNotifyingHost (ps->convertTo0to1 ((float) (minor ? hm::music::Minor : hm::music::Major)));
    lastKeyResult = "Found " + juce::String (hm::music::keyNames()[key]) + (minor ? " minor" : " major");
}

int HarmoniesProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String HarmoniesProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, (int) presets().size())) return presets()[(size_t) index].name;
    return {};
}

void HarmoniesProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size())) return;
    currentProgram = index;
    const auto& p = presets()[(size_t) index];
    auto set = [this] (const juce::String& id, float v)
    {
        if (auto* param = state.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (v));
    };
    // Key and scale stay as they are: they belong to the song, not the preset.
    for (int v = 0; v < kVoices; ++v)
    {
        set (voiceId (v, "interval"), (float) p.v[v].interval);
        set (voiceId (v, "level"), p.v[v].level);
        set (voiceId (v, "pan"), p.v[v].pan);
        set (voiceId (v, "tone"), p.v[v].tone);
    }
    set ("tune", p.tune); set ("humanize", p.humanize); set ("consonants", p.consonants); set ("low_cut", p.lowCut);
    set ("glide", p.glide); set ("vibrato", p.vibrato); set ("smooth", p.smooth); set ("air", p.air); set ("width", 1.0f);
    ++presetChanges;
}

void HarmoniesProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto s = state.copyState();
    s.setProperty ("program", currentProgram, nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, destData);
}

void HarmoniesProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto s = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) s.getProperty ("program", 0));
            state.replaceState (s);
            ++presetChanges;
        }
}

juce::AudioProcessorEditor* HarmoniesProcessor::createEditor() { return new HarmoniesEditor (*this); }

#if ! defined (HM_NO_PLUGIN_ENTRY)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HarmoniesProcessor(); }
#endif
