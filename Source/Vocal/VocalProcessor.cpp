#include "Vocal/VocalProcessor.h"
#include "Vocal/VocalEditor.h"

using namespace vc;

namespace
{
constexpr int kChunk = 32;
const double kEchoBeats[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };

juce::String pct (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String db1 (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
juce::String hz (float v, int)  { return v >= 1000 ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
}

const juce::StringArray& VocalChainProcessor::echoTimeNames()
{
    static const juce::StringArray names { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" };
    return names;
}

const juce::StringArray& VocalChainProcessor::characterNames()
{
    static const juce::StringArray names { "Tape", "Tube", "Drive", "Radio", "Lo-fi" };
    return names;
}
const juce::StringArray& VocalChainProcessor::echoStyleNames()
{
    static const juce::StringArray names { "Ping-pong", "Slap", "Tape" };
    return names;
}
const juce::StringArray& VocalChainProcessor::reverbTypeNames()
{
    static const juce::StringArray names { "Room", "Plate", "Hall", "Wash" };
    return names;
}
const juce::StringArray& VocalChainProcessor::robotVoiceNames()
{
    static const juce::StringArray names { "Unison", "Octaves", "Power", "Major", "Minor" };
    return names;
}

// Every preset lands at the same loudness as the vocal you put in (Keep level), so switching never jumps.
// Values not listed go back to their defaults. Echo time index: 0 1/16, 1 1/8, 2 1/8 dotted, 3 1/4, 4 1/4 dotted, 5 1/2.
// character: 0 Tape, 1 Tube, 2 Drive, 3 Radio, 4 Lo-fi. echo_style: 0 Ping-pong, 1 Slap, 2 Tape.
// reverb_type: 0 Room, 1 Plate, 2 Hall, 3 Wash. robot_voice: 0 Unison, 1 Octaves, 2 Power, 3 Major, 4 Minor.
const std::vector<VocalPreset>& VocalChainProcessor::presets()
{
    static const std::vector<VocalPreset> list {
        // ---------------- General
        { "Polished Pop Lead", "General", "Modern pop lead: two-stage compression, bright and upfront, short plate and a quiet quarter echo.",
          { { "low_cut", 100 }, { "mud", .5f }, { "deess", .6f }, { "compress", .65f }, { "thick", .25f }, { "smooth", .45f },
            { "body", 0 }, { "presence", 2.5f }, { "air", 4.5f }, { "sheen", .3f }, { "warmth", .25f },
            { "echo", .12f }, { "echo_time", 3 }, { "reverb", .2f }, { "reverb_type", 1 }, { "room", .35f } } },
        { "Big Chorus Lead", "General", "Bigger and wider for choruses: thicker, brighter, a light double and a hall.",
          { { "low_cut", 110 }, { "mud", .55f }, { "deess", .65f }, { "compress", .75f }, { "thick", .45f }, { "smooth", .5f },
            { "body", 0.5f }, { "presence", 3 }, { "air", 4.5f }, { "sheen", .3f }, { "warmth", .25f }, { "double", .3f },
            { "echo", .15f }, { "echo_time", 2 }, { "echo_fb", .3f }, { "reverb", .28f }, { "reverb_type", 2 }, { "room", .4f } } },
        { "Warm and Close", "General", "Soft and intimate, right on the mic: tube warmth, more chest, rounder top, very little space.",
          { { "low_cut", 80 }, { "mud", .35f }, { "deess", .55f }, { "compress", .6f }, { "thick", .3f }, { "smooth", .55f },
            { "body", 2.5f }, { "presence", 0 }, { "air", 1.5f }, { "sheen", 0 }, { "character", 1 }, { "warmth", .35f },
            { "reverb", .1f }, { "reverb_type", 0 }, { "room", .3f } } },
        { "Just Clean (no effects)", "General", "Clean-up, compression, de-ess and tone only, no echo or reverb. Use it with your own sends.",
          { { "compress", .6f }, { "smooth", .35f }, { "presence", 2 }, { "air", 3.5f }, { "sheen", .15f }, { "warmth", .15f },
            { "reverb", 0 } } },

        // ---------------- In the style of the artists Randy listed
        { "Ari Silk Lead", "Inspired by", "Ariana Grande style lead: silky and airy, heavily but smoothly compressed, breathy top, lush plate and soft tape echo.",
          { { "low_cut", 110 }, { "noise", .3f }, { "mud", .5f }, { "deess", .8f }, { "deess_freq", 7000 }, { "compress", .8f },
            { "thick", .35f }, { "smooth", .6f }, { "body", -0.5f }, { "presence", 1 }, { "air", 5 }, { "sheen", .35f },
            { "warmth", .2f }, { "double", .15f }, { "echo", .16f }, { "echo_style", 2 }, { "echo_time", 3 }, { "echo_fb", .3f },
            { "reverb", .32f }, { "reverb_type", 1 }, { "room", .55f } } },
        { "Ari Cloud Stack", "Inspired by", "Ariana Grande style harmony stack: thin, airy doubles spread wide into a cloud behind the lead.",
          { { "low_cut", 230 }, { "noise", .35f }, { "mud", .65f }, { "deess", .9f }, { "deess_freq", 6500 }, { "compress", .85f },
            { "thick", .2f }, { "smooth", .65f }, { "body", -3 }, { "presence", -1 }, { "air", 5.5f }, { "sheen", .3f },
            { "warmth", .15f }, { "double", .85f }, { "echo", .1f }, { "echo_time", 2 }, { "echo_fb", .3f },
            { "reverb", .5f }, { "reverb_type", 2 }, { "room", .6f } } },
        { "Ari Whisper Ad-libs", "Inspired by", "Ariana Grande style ad-libs and whispers: breathy, wide and echoing off into the space.",
          { { "low_cut", 200 }, { "mud", .6f }, { "deess", .85f }, { "compress", .8f }, { "smooth", .6f }, { "body", -2 },
            { "presence", 1 }, { "air", 6 }, { "sheen", .4f }, { "double", .5f }, { "echo", .4f }, { "echo_time", 4 },
            { "echo_fb", .45f }, { "reverb", .4f }, { "reverb_type", 1 }, { "room", .65f } } },
        { "Instant Crush Robot", "Inspired by", "Daft Punk Instant Crush feel: your voice through a 20-band vocoder that follows your notes, blended with the real voice.",
          { { "low_cut", 120 }, { "compress", .7f }, { "smooth", .4f }, { "presence", 2 }, { "air", 2 }, { "sheen", .2f },
            { "warmth", .3f }, { "robot", .65f }, { "robot_voice", 1 }, { "double", .2f }, { "echo", .12f }, { "echo_style", 2 },
            { "echo_time", 1 }, { "reverb", .18f }, { "reverb_type", 0 }, { "room", .5f } } },
        { "Full Robot", "Inspired by", "Daft Punk talkbox and vocoder sound: all robot, buzzy synth shaped by your words, snapped to the nearest note.",
          { { "low_cut", 100 }, { "compress", .7f }, { "presence", 2 }, { "air", 1 }, { "sheen", 0 }, { "character", 1 }, { "warmth", .35f },
            { "robot", 1 }, { "robot_voice", 0 }, { "reverb", .12f }, { "reverb_type", 0 }, { "room", .4f } } },
        { "Odesza Wash", "Inspired by", "Odesza style: thin, airy vocal melting into a huge blurred wash with dotted echoes and a gentle pulse.",
          { { "low_cut", 210 }, { "mud", .55f }, { "deess", .7f }, { "compress", .7f }, { "smooth", .5f }, { "body", -2 },
            { "presence", 0.5f }, { "air", 5 }, { "sheen", .35f }, { "double", .5f }, { "echo", .32f }, { "echo_time", 4 },
            { "echo_fb", .5f }, { "reverb", .55f }, { "reverb_type", 3 }, { "room", .6f }, { "pump", .2f } } },
        { "Flume Pump", "Inspired by", "Flume style: gritty, bright and squashed, with the echoes and space pumping to the beat.",
          { { "low_cut", 160 }, { "compress", .8f }, { "thick", .45f }, { "smooth", .4f }, { "presence", 2.5f }, { "air", 4.5f },
            { "sheen", .4f }, { "character", 2 }, { "warmth", .3f }, { "double", .3f }, { "echo", .25f }, { "echo_style", 2 },
            { "echo_time", 1 }, { "echo_fb", .35f }, { "reverb", .35f }, { "reverb_type", 2 }, { "room", .5f }, { "pump", .65f } } },
        { "Pink Bedroom", "Inspired by", "PinkPantheress style: soft, close and light, thinned out with a touch of lo-fi crunch and a small room.",
          { { "low_cut", 180 }, { "noise", .3f }, { "mud", .45f }, { "deess", .6f }, { "compress", .55f }, { "smooth", .5f },
            { "body", -2 }, { "presence", 2 }, { "air", 3.5f }, { "sheen", .2f }, { "character", 4 }, { "warmth", .25f },
            { "double", .35f }, { "echo", .1f }, { "echo_time", 1 }, { "echo_fb", .2f }, { "reverb", .14f }, { "reverb_type", 0 }, { "room", .3f } } },
        { "Dare Electroclash", "Inspired by", "The Dare style: dry, deadpan and in your face, squeezed hard through a blown-out radio tone with a slap echo.",
          { { "low_cut", 150 }, { "mud", .3f }, { "deess", .45f }, { "compress", .85f }, { "thick", .5f }, { "smooth", .2f },
            { "body", -1 }, { "presence", 4 }, { "air", 1 }, { "sheen", 0 }, { "character", 3 }, { "warmth", .5f },
            { "echo", .35f }, { "echo_style", 1 }, { "echo_fb", .15f }, { "reverb", .05f }, { "reverb_type", 0 }, { "room", .2f } } },

        // ---------------- Harmonies
        { "Harmony Stack", "Harmonies", "Sits behind the lead: thinner lows, softer presence, extra de-essing and a gentle double.",
          { { "low_cut", 190 }, { "noise", .35f }, { "mud", .6f }, { "deess", .8f }, { "deess_freq", 6000 }, { "compress", .75f },
            { "smooth", .55f }, { "body", -2.5f }, { "presence", -1.5f }, { "air", 3 }, { "sheen", .25f }, { "double", .55f },
            { "echo", .08f }, { "echo_time", 2 }, { "reverb", .28f }, { "reverb_type", 1 }, { "room", .55f } } },
        { "Wide Harmonies", "Harmonies", "Spreads the harmonies left and right around the lead, with more space.",
          { { "low_cut", 210 }, { "noise", .35f }, { "mud", .6f }, { "deess", .85f }, { "deess_freq", 6000 }, { "compress", .75f },
            { "smooth", .55f }, { "body", -3 }, { "presence", -1 }, { "air", 4 }, { "sheen", .3f }, { "double", .95f },
            { "echo", .1f }, { "echo_fb", .3f }, { "reverb", .38f }, { "reverb_type", 2 }, { "room", .6f } } },
        { "Airy Backing Pad", "Harmonies", "Turns stacked oohs and aahs into a soft, wide pad behind the song.",
          { { "low_cut", 260 }, { "noise", .4f }, { "mud", .7f }, { "deess", .9f }, { "deess_freq", 5500 }, { "compress", .8f },
            { "smooth", .6f }, { "body", -3.5f }, { "presence", -2.5f }, { "air", 5 }, { "sheen", .35f }, { "double", .85f },
            { "echo", .15f }, { "echo_time", 5 }, { "echo_fb", .45f }, { "reverb", .6f }, { "reverb_type", 3 }, { "room", .5f } } },

        // ---------------- Acoustic
        { "Acoustic Natural", "Acoustic", "Light touch for acoustic songs: keeps the body and feeling, smooths the peaks, small room.",
          { { "low_cut", 75 }, { "noise", .1f }, { "mud", .4f }, { "deess", .5f }, { "deess_freq", 7000 }, { "compress", .55f },
            { "smooth", .35f }, { "body", 1 }, { "presence", 2 }, { "air", 3 }, { "sheen", .15f }, { "warmth", .2f },
            { "reverb", .18f }, { "reverb_type", 0 }, { "room", .5f } } },
        { "Acoustic Warm", "Acoustic", "Singer-songwriter warmth: tube color, fuller low mids, soft top, gentle tape echo.",
          { { "low_cut", 75 }, { "noise", .15f }, { "mud", .3f }, { "deess", .5f }, { "compress", .55f }, { "thick", .2f },
            { "smooth", .45f }, { "body", 2 }, { "presence", 0.5f }, { "air", 2 }, { "character", 1 }, { "warmth", .35f },
            { "echo", .08f }, { "echo_style", 2 }, { "echo_fb", .2f }, { "reverb", .22f }, { "reverb_type", 1 }, { "room", .45f } } },
        { "Acoustic Live Room", "Acoustic", "Clear and present with a bigger, live-sounding room.",
          { { "low_cut", 80 }, { "noise", .1f }, { "mud", .4f }, { "deess", .5f }, { "deess_freq", 7000 }, { "compress", .55f },
            { "smooth", .4f }, { "body", 0.5f }, { "presence", 2 }, { "air", 3 }, { "sheen", .15f }, { "warmth", .25f },
            { "reverb", .32f }, { "reverb_type", 2 }, { "room", .3f } } },

        // ---------------- Creative
        { "Future Bass Vocal", "Creative", "Bright, airy and polished, with a big space and dotted echo for drops and builds.",
          { { "low_cut", 130 }, { "mud", .55f }, { "deess", .75f }, { "compress", .8f }, { "thick", .3f }, { "smooth", .5f },
            { "body", -1 }, { "presence", 2.5f }, { "air", 5 }, { "sheen", .35f }, { "warmth", .25f }, { "double", .35f },
            { "echo", .22f }, { "echo_time", 2 }, { "echo_fb", .4f }, { "reverb", .4f }, { "reverb_type", 2 }, { "room", .7f }, { "pump", .3f } } },
        { "Ad-libs and Throws", "Creative", "Thinner, wider and echoey, for ad-libs and end-of-line throws.",
          { { "low_cut", 220 }, { "mud", .6f }, { "deess", .7f }, { "compress", .75f }, { "smooth", .5f }, { "body", -2 },
            { "presence", 2 }, { "air", 3.5f }, { "sheen", .25f }, { "warmth", .45f }, { "double", .45f }, { "echo", .4f },
            { "echo_time", 4 }, { "echo_fb", .5f }, { "reverb", .3f }, { "reverb_type", 1 }, { "room", .6f } } },
        { "Phone Call", "Creative", "Small, crunchy telephone voice for intros, breakdowns and spoken bits.",
          { { "low_cut", 300 }, { "compress", .8f }, { "presence", 3 }, { "air", 0 }, { "character", 3 }, { "warmth", 1 },
            { "reverb", .08f }, { "reverb_type", 0 }, { "room", .2f } } },
    };
    return list;
}

juce::AudioProcessorValueTreeState::ParameterLayout VocalChainProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&] (const char* id, const char* name, NormalisableRange<float> r, float def,
                    std::function<String (float, int)> toStr)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                        AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toStr))));
    };
    auto choice = [&] (const char* id, const char* name, const StringArray& names, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, names, def));
    };
    NormalisableRange<float> hpRange (20.0f, 400.0f); hpRange.setSkewForCentre (100.0f);
    NormalisableRange<float> dsRange (3000.0f, 10000.0f); dsRange.setSkewForCentre (6000.0f);
    const NormalisableRange<float> unit (0.0f, 1.0f);

    add ("low_cut",   "Low Cut",       hpRange, 90.0f, hz);
    add ("noise",     "Noise Cleanup", unit, 0.20f, pct);
    add ("mud",       "Mud Cut",       unit, 0.40f, pct);
    add ("deess",     "De-ess",        unit, 0.50f, pct);
    add ("deess_freq","Sibilance",     dsRange, 6500.0f, hz);
    add ("compress",  "Compress",      unit, 0.55f, pct);
    add ("body",      "Body",          { -6.0f, 6.0f }, 0.5f, db1);
    add ("presence",  "Presence",      { -6.0f, 6.0f }, 1.5f, db1);
    add ("air",       "Air",           { -4.0f, 10.0f }, 3.0f, db1);
    add ("warmth",    "Saturation",    unit, 0.20f, pct);
    add ("double",    "Double",        unit, 0.0f, pct);
    add ("echo",      "Echo",          unit, 0.0f, pct);
    choice ("echo_time", "Echo Time", echoTimeNames(), 3);
    add ("echo_fb",   "Echo Repeats",  { 0.0f, 0.85f }, 0.25f, pct);
    add ("reverb",    "Reverb",        unit, 0.15f, pct);
    add ("room",      "Room Size",     unit, 0.35f, pct);
    add ("output",    "Output",        { -12.0f, 12.0f }, 0.0f, db1);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "keep_level", 1 }, "Keep Level", true));
    // version 2
    add ("thick",     "Thick",         unit, 0.0f, pct);
    add ("smooth",    "Smooth",        unit, 0.30f, pct);
    add ("sheen",     "Sheen",         unit, 0.15f, pct);
    choice ("character", "Saturation Type", characterNames(), 0);
    choice ("echo_style", "Echo Style", echoStyleNames(), 0);
    choice ("reverb_type", "Reverb Type", reverbTypeNames(), 1);
    add ("robot",     "Robot",         unit, 0.0f, pct);
    choice ("robot_voice", "Robot Voice", robotVoiceNames(), 0);
    add ("pump",      "Pump",          unit, 0.0f, pct);
    return layout;
}

VocalChainProcessor::VocalChainProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "VocalChain", createLayout())
{
    auto p = [this] (const char* id) { auto* v = state.getRawParameterValue (id); jassert (v != nullptr); return v; };
    p_hp = p ("low_cut"); p_noise = p ("noise"); p_mud = p ("mud"); p_deess = p ("deess"); p_deessHz = p ("deess_freq");
    p_comp = p ("compress"); p_body = p ("body"); p_presence = p ("presence"); p_air = p ("air"); p_warmth = p ("warmth");
    p_double = p ("double"); p_echo = p ("echo"); p_echoTime = p ("echo_time"); p_echoFb = p ("echo_fb");
    p_space = p ("reverb"); p_size = p ("room"); p_output = p ("output"); p_match = p ("keep_level");
    p_thick = p ("thick"); p_smooth = p ("smooth"); p_sheen = p ("sheen"); p_character = p ("character");
    p_echoStyle = p ("echo_style"); p_revType = p ("reverb_type"); p_robot = p ("robot"); p_robotVoice = p ("robot_voice");
    p_pump = p ("pump");
}

bool VocalChainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void VocalChainProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    inMeter.prepare (sr); outMeter.prepare (sr);
    doubler.prepare (sr); echo.prepare (sr); reverb.prepare (sr); limiter.prepare (sr);
    pitch.prepare (sr); vocoder.prepare (sr);
    oversampling.reset();
    oversampling.initProcessing ((size_t) kChunk);
    for (int c = 0; c < 2; ++c)
    {
        for (auto* f : { &hp1[c], &hp2[c], &mud[c], &xLo1[c], &xLo2[c], &xHi1[c], &xHi2[c], &body[c], &presence[c], &air[c], &harsh[c],
                         &osHp1[c], &osHp2[c], &osLp1[c], &osLp2[c], &exHp1[c], &exHp2[c], &exPost[c] }) f->reset();
        dcX[c] = dcY[c] = 0;
        const double r2 = kOs * sr;
        exHp1[c].design (EQ::HighPass, 3500.0, 0.5412, 0, r2); exHp2[c].design (EQ::HighPass, 3500.0, 1.3066, 0, r2);
        exPost[c].design (EQ::HighPass, 5000.0, 0.7071, 0, r2);
        harsh[c].design (EQ::BandPass, 3000.0, 1.1, 0, sr);
    }
    lastChar = -1; holdL = holdR = 0; holdCount = 0;
    latency = (int) std::round (oversampling.getLatencyInSamples()) + limiter.lookahead + 1;
    setLatencySamples (latency);
    dryDelay.setSize (2, latency + kChunk + 1);
    dryDelay.clear();
    dryW = 0;

    c_noiseAtt = msToCoef (1.0f, sr);  c_noiseRel = msToCoef (60.0f, sr);
    c_gainOpen = msToCoef (2.0f, sr);  c_gainClose = msToCoef (120.0f, sr);
    c_sibAtt = msToCoef (0.5f, sr);    c_sibRel = msToCoef (50.0f, sr);
    // detectors are smoothed (RMS) and gains glide, so no stage moves fast enough to distort the voice
    c_detRms = msToCoef (4.0f, sr);
    c_sibGainAtt = msToCoef (1.5f, sr); c_sibGainRel = msToCoef (60.0f, sr);
    c_compAtt = msToCoef (4.0f, sr);   c_compRel = msToCoef (90.0f, sr);
    pkHoldLen = (int) (0.006 * sr);
    c_rms = msToCoef (5.0f, sr);
    c_pkAtt = msToCoef (0.8f, sr);     c_pkRel = msToCoef (70.0f, sr);      // fast "1176" stage
    c_levRms = msToCoef (12.0f, sr);   c_levAtt = msToCoef (12.0f, sr);     // slow "LA-2A" stage
    c_sus = msToCoef (1200.0f, sr);
    c_thRms = msToCoef (3.0f, sr);     c_thAtt = msToCoef (1.0f, sr); c_thRel = msToCoef (90.0f, sr);
    c_fastTrack = msToCoef (80.0f, sr); lastSignature = -1.0f;
    fastTrack = (int) (1.5 * sr);   // the first second and a half of singing also settles quickly
    c_refUp = msToCoef (1000.0f, sr); c_refDown = msToCoef (8000.0f, sr);
    refDb = -24.0f; refSet = false;
    scLp1.design (EQ::LowPass, 3000.0, 0.5412, 0, sr); scLp2.design (EQ::LowPass, 3000.0, 1.3066, 0, sr);
    scLp1.reset(); scLp2.reset();
    c_duckAtt = msToCoef (10.0f, sr);  c_duckRel = msToCoef (300.0f, sr);
    c_match = msToCoef (400.0f, sr);
    c_compare = msToCoef (8.0f, sr);
    c_chunk = (float) std::exp (-(double) kChunk / (0.04 * sr));   // ~40 ms control smoothing

    noiseEnv = 0; noiseGain = 1; deessBand = deessFull = 0; deessGain = 1;
    compMs = 0; compGrDb = 0; duckEnv = 0; matchDb = 0;
    peakEnvGr = 0; levMs = 0; levGr = 0; levSustain = 0; thickMs = 0; thickGr = 0;
    harshBand = harshFull = 0; harshGain = 1;
    pkHold = 0; pkHoldLeft = 0;
    freeBeat = 0;
    compareMix = compare.load() ? 1.0f : 0.0f;
    for (auto* s : { &s_hp, &s_mud, &s_deessHz, &s_body, &s_presence, &s_air, &s_warmth, &s_double, &s_echo,
                     &s_echoFb, &s_space, &s_size, &s_output, &s_noise, &s_deess, &s_comp, &s_match,
                     &s_thick, &s_smooth, &s_sheen, &s_robot, &s_pump })
        s->init = false;
    lastHp = lastMud = lastDeessHz = -1; lastBody = lastPres = lastAir = -99;
}

void VocalChainProcessor::updateFilters (bool force)
{
    const double r = sr;
    if (force || std::abs (s_hp.value - lastHp) > 0.25f)
    {
        lastHp = s_hp.value;
        for (int c = 0; c < 2; ++c)
        {
            hp1[c].design (EQ::HighPass, lastHp, 0.5412, 0, r);   // 4th-order Butterworth, 24 dB per octave
            hp2[c].design (EQ::HighPass, lastHp, 1.3066, 0, r);
        }
    }
    if (force || std::abs (s_mud.value - lastMud) > 0.002f)
    {
        lastMud = s_mud.value;
        for (auto& f : mud) f.design (EQ::Peak, 320.0, 1.0, -7.0 * lastMud, r);
    }
    if (force || std::abs (s_deessHz.value - lastDeessHz) > 5.0f)
    {
        lastDeessHz = s_deessHz.value;
        for (int c = 0; c < 2; ++c)
        {
            xLo1[c].design (EQ::LowPass, 0.7 * lastDeessHz, 0.7071, 0, r);  xLo2[c].design (EQ::LowPass, 0.7 * lastDeessHz, 0.7071, 0, r);
            xHi1[c].design (EQ::HighPass, 0.7 * lastDeessHz, 0.7071, 0, r); xHi2[c].design (EQ::HighPass, 0.7 * lastDeessHz, 0.7071, 0, r);
        }
    }
    if (force || std::abs (s_body.value - lastBody) > 0.01f)
    {
        lastBody = s_body.value;
        for (auto& f : body) f.design (EQ::LowShelf, 180.0, 0.7, lastBody, r);
    }
    if (force || std::abs (s_presence.value - lastPres) > 0.01f)
    {
        lastPres = s_presence.value;
        for (auto& f : presence) f.design (EQ::Peak, 3800.0, 0.8, lastPres, r);
    }
    if (force || std::abs (s_air.value - lastAir) > 0.01f)
    {
        lastAir = s_air.value;
        for (auto& f : air) f.design (EQ::HighShelf, 10000.0, 0.6, lastAir, r);   // broad, Pultec-style air
    }
    const int ch = juce::jlimit (0, 4, (int) std::round (p_character->load()));
    if (force || ch != lastChar)
    {
        lastChar = ch;
        const double r2 = kOs * sr;
        for (int c = 0; c < 2; ++c)
        {
            if (ch == 3)   // Radio: narrow, honky band like a cheap speaker or megaphone
            {
                osHp1[c].design (EQ::HighPass, 550.0, 0.5412, 0, r2); osHp2[c].design (EQ::HighPass, 550.0, 1.3066, 0, r2);
                osLp1[c].design (EQ::LowPass, 3400.0, 0.9, 0, r2);    osLp2[c].design (EQ::LowPass, 3400.0, 1.6, 0, r2);
            }
            else           // Lo-fi: soften what the crunch adds on top
            {
                osHp1[c].design (EQ::HighPass, 120.0, 0.7071, 0, r2); osHp2[c].design (EQ::HighPass, 20.0, 0.7071, 0, r2);
                osLp1[c].design (EQ::LowPass, 7500.0, 0.7071, 0, r2); osLp2[c].design (EQ::LowPass, 9000.0, 0.7071, 0, r2);
            }
            for (auto* f : { &osHp1[c], &osHp2[c], &osLp1[c], &osLp2[c] }) f->reset();
        }
    }
}

void VocalChainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    if (n == 0 || numOut == 0) return;

    playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
            if (auto q = pos->getPpqPosition()) { ppq = *q; playing = pos->getIsPlaying(); }
        }
    if (! playing) ppq = freeBeat;
    freeBeat = ppq + n / sr * bpm / 60.0;

    peakIn = peakOut = maxComp = maxDeess = maxNoise = maxLimit = 0;
    float* L = buffer.getWritePointer (0);
    float* R = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    const bool stereoIn = numIn > 1;

    float tmpR[kChunk];
    for (int pos = 0; pos < n; pos += kChunk)
    {
        const int len = std::min (kChunk, n - pos);
        float* l = L + pos;
        float* r = R != nullptr ? R + pos : tmpR;
        if (! stereoIn) std::copy (l, l + len, r);
        chunkBeat = ppq + pos / sr * bpm / 60.0;
        // a broken sample from earlier in the track (NaN, infinity or absurdly loud) would poison every
        // filter and echo for good, so it is replaced with silence or held to +24 dBFS on the way in
        for (int i = 0; i < len; ++i)
        {
            l[i] = std::isfinite (l[i]) ? juce::jlimit (-16.0f, 16.0f, l[i]) : 0.0f;
            r[i] = std::isfinite (r[i]) ? juce::jlimit (-16.0f, 16.0f, r[i]) : 0.0f;
        }
        processChunk (l, r, len, stereoIn);
        // safety net: if anything inside ever goes wrong, start clean at once instead of going silent
        bool bad = false;
        for (int i = 0; i < len; ++i)
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i]) || std::abs (l[i]) > 8.0f || std::abs (r[i]) > 8.0f) { bad = true; break; }
        if (bad)
        {
            recoverState();
            std::fill (l, l + len, 0.0f); std::fill (r, r + len, 0.0f);
            ++recoveries;
        }
        if (R == nullptr)
            for (int i = 0; i < len; ++i) l[i] = 0.5f * (l[i] + r[i]);
    }
    for (int c = 2; c < numOut; ++c) buffer.clear (c, 0, n);

    meterIn.store (gainToDb (peakIn));
    meterOut.store (gainToDb (peakOut));
    meterComp.store (maxComp); meterDeess.store (maxDeess); meterNoise.store (maxNoise); meterLimit.store (maxLimit);
    meterMatch.store (matchDb * s_match.value);
}

// Clears every filter, delay, echo, reverb and meter without allocating, so it can run mid-playback.
void VocalChainProcessor::recoverState()
{
    inMeter.reset(); outMeter.reset();
    doubler.reset(); echo.reset(); reverb.reset(); limiter.reset(); pitch.reset(); vocoder.reset();
    oversampling.reset();
    for (int c = 0; c < 2; ++c)
    {
        for (auto* f : { &hp1[c], &hp2[c], &mud[c], &xLo1[c], &xLo2[c], &xHi1[c], &xHi2[c], &body[c], &presence[c], &air[c], &harsh[c],
                         &osHp1[c], &osHp2[c], &osLp1[c], &osLp2[c], &exHp1[c], &exHp2[c], &exPost[c] }) f->reset();
        dcX[c] = dcY[c] = 0;
    }
    scLp1.reset(); scLp2.reset();
    holdL = holdR = 0; holdCount = 0;
    dryDelay.clear();
    noiseEnv = 0; noiseGain = 1; deessBand = deessFull = 0; deessGain = 1;
    compMs = 0; compGrDb = 0; duckEnv = 0; matchDb = 0;
    peakEnvGr = 0; levMs = 0; levGr = 0; levSustain = 0; thickMs = 0; thickGr = 0;
    harshBand = harshFull = 0; harshGain = 1;
    pkHold = 0; pkHoldLeft = 0;
    refDb = -24.0f; refSet = false;
    fastTrack = (int) (1.5 * sr);
}

void VocalChainProcessor::processChunk (float* L, float* R, int n, bool)
{
    // ---- controls, smoothed per chunk
    s_hp.set (p_hp->load()); s_mud.set (p_mud->load()); s_deessHz.set (p_deessHz->load());
    s_body.set (p_body->load()); s_presence.set (p_presence->load()); s_air.set (p_air->load());
    s_warmth.set (p_warmth->load()); s_double.set (p_double->load()); s_echo.set (p_echo->load());
    s_echoFb.set (p_echoFb->load()); s_space.set (p_space->load()); s_size.set (p_size->load());
    s_output.set (p_output->load()); s_noise.set (p_noise->load()); s_deess.set (p_deess->load());
    s_comp.set (p_comp->load()); s_match.set (p_match->load() > 0.5f ? 1.0f : 0.0f);
    s_thick.set (p_thick->load()); s_smooth.set (p_smooth->load()); s_sheen.set (p_sheen->load());
    s_robot.set (p_robot->load()); s_pump.set (p_pump->load());
    {
        // when any sound setting changes, Keep level catches up quickly instead of over a few seconds
        float sig = 0.0f, w = 1.0f;
        for (auto* s : { &s_hp, &s_mud, &s_deessHz, &s_body, &s_presence, &s_air, &s_warmth, &s_double, &s_echo,
                         &s_echoFb, &s_space, &s_size, &s_noise, &s_deess, &s_comp, &s_thick, &s_smooth, &s_sheen,
                         &s_robot, &s_pump })
        { sig += s->target * w; w *= 1.37f; }
        sig += p_echoTime->load() * 101.0f + p_character->load() * 211.0f + p_echoStyle->load() * 307.0f
             + p_revType->load() * 401.0f + p_robotVoice->load() * 503.0f;
        if (lastSignature >= 0.0f && std::abs (sig - lastSignature) > 1.0e-4f * std::max (1.0f, std::abs (sig)))
            fastTrack = (int) (1.5 * sr);
        lastSignature = sig;
    }
    for (auto* s : { &s_hp, &s_mud, &s_deessHz, &s_body, &s_presence, &s_air, &s_warmth, &s_double, &s_echo,
                     &s_echoFb, &s_space, &s_size, &s_output, &s_noise, &s_deess, &s_comp, &s_match,
                     &s_thick, &s_smooth, &s_sheen, &s_robot, &s_pump })
        s->next (c_chunk);
    updateFilters (lastHp < 0);
    reverb.setSize (s_size.value, juce::jlimit (0, 3, (int) std::round (p_revType->load())));
    echo.setStyle (juce::jlimit (0, 2, (int) std::round (p_echoStyle->load())));

    // how loud the singing is: rises within about a second, falls over several seconds, so a loud
    // chorus after a soft verse is not crushed and soft lines don't get pumped up
    const float inLoud = refDb;
    const float noiseAmt = s_noise.value, deessAmt = s_deess.value, compAmt = s_comp.value;
    const float thickAmt = s_thick.value, smoothAmt = s_smooth.value;
    const float noiseThr = inLoud - lerp (42.0f, 22.0f, noiseAmt), noiseRange = lerp (6.0f, 20.0f, noiseAmt);
    const float sibT = lerp (6.0f, 16.0f, deessAmt), sibMax = lerp (4.0f, 12.0f, deessAmt);

    // Two compressors in series, the way most pop vocals are done (an 1176 into an LA-2A):
    // a fast one that only grabs the loudest peaks, then a slow, smooth one that levels the phrases.
    const float pkThr = inLoud + lerp (13.0f, 5.0f, compAmt), pkSlope = 1.0f - 1.0f / lerp (4.0f, 8.0f, compAmt);
    const float pkMax = lerp (5.0f, 8.0f, compAmt);
    const float levThr = inLoud + lerp (4.0f, -10.0f, compAmt), levSlope = 1.0f - 1.0f / lerp (2.0f, 3.5f, compAmt);
    const float levMax = lerp (6.0f, 12.0f, compAmt), levKnee = 10.0f;
    const float thThr = inLoud - 16.0f;
    const float smT = lerp (12.0f, 6.0f, smoothAmt), smMax = lerp (3.0f, 9.0f, smoothAmt);

    bool gates[kChunk];

    // ---- stage A: meters, clean-up, compression, tone, de-ess
    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        peakIn = std::max (peakIn, std::max (std::abs (l), std::abs (r)));

        // dry copy for the "Before" switch, delayed to line up with the processed sound
        { const int w = (dryW + i) % dryDelay.getNumSamples(); dryDelay.setSample (0, w, l); dryDelay.setSample (1, w, r); }

        // input loudness; the gate ignores silence and breaths so levels follow the singing
        const float monoIn = 0.5f * (l + r);
        const float fast = inMeter.fastDb();
        const bool gateOpen = fast > -55.0f && (! inMeter.hasValue || fast > inMeter.slowDb (-24.0f) - 18.0f);
        const float fastNow = inMeter.push (monoIn, gateOpen);
        gates[i] = gateOpen;
        if (gateOpen)
        {
            if (! refSet) { refDb = fastNow; refSet = true; }
            else refDb = fastNow > refDb ? fastNow + (refDb - fastNow) * c_refUp : fastNow + (refDb - fastNow) * c_refDown;
        }
        l = hp2[0].process (hp1[0].process (l));
        r = hp2[1].process (hp1[1].process (r));

        // noise clean-up: gently turns down what sits far below the singing (room noise, headphone bleed)
        if (noiseAmt > 0.001f)
        {
            const float a = std::max (std::abs (l), std::abs (r));
            noiseEnv = a > noiseEnv ? a + (noiseEnv - a) * c_noiseAtt : a + (noiseEnv - a) * c_noiseRel;
            const float envDb = gainToDb (noiseEnv);
            const float red = envDb < noiseThr ? std::min (noiseRange, noiseThr - envDb) * std::min (1.0f, noiseAmt * 4.0f) : 0.0f;
            const float target = dbToGain (-red);
            noiseGain = target > noiseGain ? target + (noiseGain - target) * c_gainOpen : target + (noiseGain - target) * c_gainClose;
            l *= noiseGain; r *= noiseGain;
            maxNoise = std::max (maxNoise, -gainToDb (noiseGain));
        }
        else noiseGain = 1.0f;

        l = mud[0].process (l); r = mud[1].process (r);

        float totalGr = 0.0f;
        if (compAmt > 0.001f)
        {
            // stage 1, fast peak catcher (1176 style): sample peaks, 0.3 ms attack, 70 ms release
            // peak held for about one cycle of a low note, so the gain doesn't follow the waveform itself
            const float a0 = std::max (std::abs (l), std::abs (r));
            if (a0 >= pkHold || --pkHoldLeft <= 0) { pkHold = a0 > pkHold ? a0 : std::max (a0, pkHold * 0.999f); pkHoldLeft = pkHoldLen; }
            const float a = pkHold;
            const float over = gainToDb (a) - pkThr;
            const float want = over > 0.0f ? std::min (pkMax, over * pkSlope) : 0.0f;
            peakEnvGr = want > peakEnvGr ? want + (peakEnvGr - want) * c_pkAtt : want + (peakEnvGr - want) * c_pkRel;
            const float g1 = dbToGain (-peakEnvGr);
            l *= g1; r *= g1;

            // stage 2, smooth leveler (LA-2A style): RMS with S sounds filtered out of the detector,
            // fast to grab, slow to let go once it has been working for a while
            const float sc = scLp2.process (scLp1.process (0.5f * (l + r)));
            levMs = c_levRms * levMs + (1.0f - c_levRms) * sc * sc;
            const float x = 10.0f * std::log10 (levMs + 1.0e-12f) + 3.0f;
            const float o = x - levThr;
            float gr = 0.0f;
            if (o > levKnee * 0.5f) gr = o * levSlope;
            else if (o > -levKnee * 0.5f) { const float t = o + levKnee * 0.5f; gr = levSlope * t * t / (2.0f * levKnee); }
            gr = std::min (gr, levMax);
            levSustain = (gr > 1.0f ? 1.0f : 0.0f) + (levSustain - (gr > 1.0f ? 1.0f : 0.0f)) * c_sus;
            const float rel = msToCoef (lerp (80.0f, 900.0f, levSustain), sr);
            levGr = gr > levGr ? gr + (levGr - gr) * c_levAtt : gr + (levGr - gr) * rel;
            const float g2 = dbToGain (-levGr);
            l *= g2; r *= g2;
            totalGr = peakEnvGr + levGr;
        }
        else { peakEnvGr = levGr = 0.0f; }

        // Thick: a hard-squashed copy blended underneath (parallel / New York compression), for density
        if (thickAmt > 0.001f)
        {
            const float m = 0.5f * (l + r);
            thickMs = c_thRms * thickMs + (1.0f - c_thRms) * m * m;
            const float o = 10.0f * std::log10 (thickMs + 1.0e-12f) + 3.0f - thThr;
            const float want = o > 0.0f ? o * 0.9f : 0.0f;
            thickGr = want > thickGr ? want + (thickGr - want) * c_thAtt : want + (thickGr - want) * c_thRel;
            const float g = dbToGain (12.0f - thickGr) * 0.75f * thickAmt;
            l += g * l; r += g * r;
        }
        maxComp = std::max (maxComp, totalGr);

        l = air[0].process (presence[0].process (body[0].process (l)));
        r = air[1].process (presence[1].process (body[1].process (r)));

        // Smooth: dips the harsh 2-5 kHz area only on the notes where it pokes out (dynamic EQ)
        if (smoothAmt > 0.001f)
        {
            const float bl = harsh[0].process (l), br = harsh[1].process (r);
            harshBand = c_detRms * harshBand + (1.0f - c_detRms) * 0.5f * (bl * bl + br * br);
            harshFull = c_detRms * harshFull + (1.0f - c_detRms) * 0.5f * (l * l + r * r);
            const float red = juce::jlimit (0.0f, smMax, (powToDb (harshBand) - (powToDb (harshFull) - smT)) * 0.7f);
            const float target = dbToGain (-red);
            harshGain = target < harshGain ? target + (harshGain - target) * c_compAtt : target + (harshGain - target) * c_compRel;
            l -= (1.0f - harshGain) * bl; r -= (1.0f - harshGain) * br;
        }
        else harshGain = 1.0f;

        // de-esser: splits off the hiss band (phase-matched crossover) and turns it down only while
        // an S or T is louder than it should be
        const float hl = xHi2[0].process (xHi1[0].process (l)), hr = xHi2[1].process (xHi1[1].process (r));
        const float ll = xLo2[0].process (xLo1[0].process (l)), lr = xLo2[1].process (xLo1[1].process (r));
        if (deessAmt > 0.001f)
        {
            deessBand = c_detRms * deessBand + (1.0f - c_detRms) * 0.5f * (hl * hl + hr * hr);
            deessFull = c_detRms * deessFull + (1.0f - c_detRms) * 0.5f * (l * l + r * r);
            const float bandDb = powToDb (deessBand), fullDb = powToDb (deessFull);
            float red = 0.0f;
            if (bandDb > inLoud - 35.0f)
                red = juce::jlimit (0.0f, sibMax, (bandDb - (fullDb - sibT)) * 0.8f);
            const float target = dbToGain (-red);
            deessGain = target < deessGain ? target + (deessGain - target) * c_sibGainAtt : target + (deessGain - target) * c_sibGainRel;
            maxDeess = std::max (maxDeess, -gainToDb (deessGain));
        }
        else deessGain = 1.0f;
        l = ll + deessGain * hl;
        r = lr + deessGain * hr;

        L[i] = l; R[i] = r;
    }

    // ---- stage B, at 2x sample rate: saturation (Tape, Tube, Drive, Radio, Lo-fi) and Sheen (harmonic exciter).
    // Always run so the latency stays fixed.
    {
        float* chans[2] = { L, R };
        juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
        auto up = oversampling.processSamplesUp (block);
        const float w = s_warmth.value, sh = s_sheen.value;
        const int ch = lastChar;
        const float pre = juce::jlimit (0.25f, 16.0f, dbToGain (-18.0f - inLoud));   // drive the same on any recording level
        const size_t ns = up.getNumSamples();
        if (w > 0.001f || sh > 0.001f)
            for (size_t c = 0; c < std::min<size_t> (2, up.getNumChannels()); ++c)
            {
                auto* d = up.getChannelPointer (c);
                for (size_t i = 0; i < ns; ++i)
                {
                    const float x = d[i];
                    float y = x;
                    if (w > 0.001f)
                    {
                        const float xn = x * pre;   // about -18 dBFS
                        float s;
                        switch (ch)
                        {
                            case 1:   // Tube: warm, mostly even harmonics
                            { const float k = 1.0f + 2.0f * w, b = 0.3f * w; s = (std::tanh (k * xn + b) - std::tanh (b)) / k; break; }
                            case 2:   // Drive: gritty, clipped
                            { const float k = 1.0f + 14.0f * w; s = std::tanh (k * xn) * 0.126f / std::tanh (k * 0.126f); break; }   // same level at -18 dBFS
                            case 3:   // Radio: narrow honky band, overdriven
                            {
                                float bp = osLp2[c].process (osLp1[c].process (osHp2[c].process (osHp1[c].process (xn))));
                                const float k = 2.0f + 8.0f * w;
                                s = std::tanh (k * bp) * 0.09f / std::tanh (k * 0.09f);
                                s = xn + std::min (1.0f, 0.4f + 0.6f * w) * (s - xn);
                                break;
                            }
                            case 4:   // Lo-fi: fewer bits, lower sample rate, a little grit
                            {
                                const int hold = juce::jlimit (1, 24, (int) std::round (lerp (6.0f, 18.0f, w)));
                                if (c == 0) { if (++holdCount >= hold) holdCount = 0; }
                                float& hv = c == 0 ? holdL : holdR;
                                const float q = std::pow (2.0f, -lerp (9.0f, 5.0f, w));
                                if (holdCount == 0) hv = std::round (std::tanh (1.5f * xn) / (1.5f * q)) * q;
                                s = osLp2[c].process (osLp1[c].process (hv));
                                s = xn + std::min (1.0f, w * 1.4f) * (s - xn);
                                break;
                            }
                            default:  // Tape: soft, rounded peaks
                            { const float k = 1.0f + 2.5f * w, b = 0.15f * w; s = (std::tanh (k * xn + b) - std::tanh (b)) / k; break; }
                        }
                        const float mix = (ch == 3 || ch == 4) ? 1.0f : std::min (1.0f, w * 1.2f);
                        y = x + mix * (s / pre - x);
                    }
                    if (sh > 0.001f)
                    {
                        // Sheen: new harmonics made from the top of the voice, the "expensive" pop shine
                        const float hi = exHp2[c].process (exHp1[c].process (y)) * pre;
                        const float e = exPost[c].process (std::tanh (3.0f * hi) / 3.0f) / pre;
                        y += 2.2f * sh * e;
                    }
                    d[i] = y;
                }
            }
        oversampling.processSamplesDown (block);
    }

    // ---- stage C: robot, double, echo, reverb, pump, level match, output, limiter
    const float dblGain = 0.75f * s_double.value;
    const int et = juce::jlimit (0, 5, (int) std::round (p_echoTime->load()));
    const bool slap = echo.style == vc::Echo::Slap;
    const float echoSamples = slap ? (float) (0.105 * sr) : (float) (kEchoBeats[et] * 60.0 / bpm * sr);
    const float echoGain = (slap ? 1.4f : 2.0f) * s_echo.value, echoFb = std::min (s_echoFb.value, 0.85f), revGain = 0.8f * s_space.value;
    const float outGain = dbToGain (s_output.value);
    const float dcR = 1.0f - (float) (2.0 * kPi * 12.0 / sr);
    const bool wantCompare = compare.load();
    const float robot = s_robot.value, pump = s_pump.value;
    static const int kVoicings[5][4] = { { 0, 0, 0, 0 }, { 0, -12, 0, 0 }, { 0, 7, -12, 0 }, { 0, 4, 7, 0 }, { 0, 3, 7, 0 } };
    static const int kVoiceCount[5] = { 1, 2, 3, 3, 3 };
    const int rv = juce::jlimit (0, 4, (int) std::round (p_robotVoice->load()));
    const double beatsPerSample = bpm / 60.0 / sr;

    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        // DC blocker (saturation adds a tiny offset)
        { const float y = l - dcX[0] + dcR * dcY[0]; dcX[0] = l; dcY[0] = y; l = y; }
        { const float y = r - dcX[1] + dcR * dcY[1]; dcX[1] = r; dcY[1] = y; r = y; }

        // Robot: vocoder following the sung note
        if (robot > 0.001f)
        {
            const float m = 0.5f * (l + r);
            pitch.push (m);
            float target = 0.0f;
            const bool voiced = pitch.confidence > 0.55f && pitch.f0 > 65.0f && pitch.f0 < 1100.0f;
            if (voiced)
            {
                const float note = std::round (69.0f + 12.0f * std::log2 (pitch.f0 / 440.0f));
                target = 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f);
            }
            const float v = vocoder.process (m, target, voiced, kVoicings[rv], kVoiceCount[rv]);
            const float dry = 1.0f - 0.85f * robot;
            l = l * dry + v * robot; r = r * dry + v * robot;
        }

        const float m = 0.5f * (l + r);
        const float am = std::abs (m);
        duckEnv = am > duckEnv ? am + (duckEnv - am) * c_duckAtt : am + (duckEnv - am) * c_duckRel;
        const float duckDb = std::min (6.0f, std::max (0.0f, gainToDb (duckEnv) - (inLoud - 10.0f)) * 0.8f);

        // Pump: tempo-locked ducking on each beat, like a sidechain from the kick
        float pumpWet = 1.0f, pumpDry = 1.0f;
        if (pump > 0.001f)
        {
            double beat = chunkBeat + i * beatsPerSample;
            const float ph = (float) (beat - std::floor (beat));
            const float shape = ph < 0.02f ? ph / 0.02f : std::pow (std::max (0.0f, 1.0f - (ph - 0.02f) / 0.6f), 2.0f);
            pumpWet = 1.0f - 0.9f * pump * shape;
            pumpDry = 1.0f - 0.45f * pump * shape;
        }

        float wl = 0.0f, wr = 0.0f;
        {
            float dl, dr; doubler.process (m, dl, dr);
            wl += dblGain * dl; wr += dblGain * dr;
        }
        {
            float el, er; echo.process (m, echoSamples, echoFb, el, er);
            const float g = echoGain * dbToGain (-duckDb);
            wl += g * el; wr += g * er;
        }
        {
            float vl, vr; reverb.process (m, vl, vr);
            const float g = revGain * dbToGain (-0.5f * duckDb);
            wl += g * vl; wr += g * vr;
        }
        // level match: compare loudness while singing, before and after the chain (measured before
        // Pump, so the beat-by-beat ducking doesn't throw the level off)
        outMeter.push (0.5f * (l + r + wl + wr), gates[i]);
        l = l * pumpDry + wl * pumpWet;
        r = r * pumpDry + wr * pumpWet;

        if (fastTrack > 0)
        {
            // just after a change: compare short windows of in and out, and carry that ratio into the
            // long-term meter so the level stays put once the quick phase ends
            if (gates[i]) --fastTrack;   // counts singing time, so a change made in a gap still settles quickly
            if (gates[i] && inMeter.hasMid && outMeter.hasMid && inMeter.hasValue && outMeter.hasValue)
                outMeter.slowMs = inMeter.slowMs * (outMeter.midMs + 1.0e-12f) / (inMeter.midMs + 1.0e-12f);
        }
        const float target = (inMeter.hasValue && outMeter.hasValue)
                               ? juce::jlimit (-18.0f, 18.0f, inMeter.slowDb (-24.0f) - outMeter.slowDb (-24.0f)) : 0.0f;
        matchDb = target + (matchDb - target) * (fastTrack > 0 ? c_fastTrack : c_match);
        const float g = dbToGain (matchDb * s_match.value) * outGain;
        l *= g; r *= g;

        limiter.process (l, r);
        maxLimit = std::max (maxLimit, -limiter.lastReductionDb);

        // "Before": the untouched vocal, time-aligned, crossfaded to avoid clicks
        const int S = dryDelay.getNumSamples();
        const int rd = ((dryW + i - latency) % S + S) % S;
        const float drl = dryDelay.getSample (0, rd), drr = dryDelay.getSample (1, rd);
        compareMix = (wantCompare ? 1.0f : 0.0f) + (compareMix - (wantCompare ? 1.0f : 0.0f)) * c_compare;
        if (compareMix > 1.0e-4f) { l += compareMix * (drl - l); r += compareMix * (drr - r); }

        L[i] = l; R[i] = r;
        peakOut = std::max (peakOut, std::max (std::abs (l), std::abs (r)));
    }
    dryW = (dryW + n) % dryDelay.getNumSamples();
}

int VocalChainProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String VocalChainProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, (int) presets().size())) return presets()[(size_t) index].name;
    return {};
}

void VocalChainProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size())) return;
    currentProgram = index;
    const auto& p = presets()[(size_t) index];
    // everything back to default first, then the preset's own settings; Output and Keep level are left alone
    for (auto* param : getParameters())
        if (auto* wp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            const auto id = wp->getParameterID();
            if (id == "output" || id == "keep_level") continue;
            wp->setValueNotifyingHost (wp->getDefaultValue());
        }
    for (const auto& [id, v] : p.values)
        if (auto* param = state.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (v));
    ++presetChanges;
}

void VocalChainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto s = state.copyState();
    s.setProperty ("program", currentProgram, nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, destData);
}

void VocalChainProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* VocalChainProcessor::createEditor() { return new VocalChainEditor (*this); }

#if ! defined (VC_NO_PLUGIN_ENTRY)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalChainProcessor(); }
#endif
