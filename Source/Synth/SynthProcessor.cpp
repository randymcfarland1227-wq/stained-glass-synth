#include "SynthProcessor.h"
#include "SynthEditor.h"

namespace sg
{
namespace
{
const juce::StringArray kWaves     { "Saw", "Square", "Triangle", "Sine", "Thin pulse", "Organ" };
const juce::StringArray kFilters   { "Low pass", "Band pass", "High pass", "Notch", "Talking (vowel)", "Low pass 24 (acid)" };
const juce::StringArray kLfoRates  { "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/4 triplet", "1/8 triplet", "1/16 triplet", "1/8 dotted" };
const double            kLfoBeats[] { 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 0.75 };
const juce::StringArray kLfoShapes { "Smooth (sine)", "Triangle", "Ramp down", "Square", "Ramp up", "Random steps" };
const juce::StringArray kDelayTimes { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" };
const double            kDelayBeats[] { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
const juce::StringArray kDriveTypes { "Warm", "Hard clip", "Fold (growl)", "Crush (lo-fi)", "Guitar amp", "Fuzz pedal" };
const juce::StringArray kArpModes  { "Off", "Up", "Down", "Up and down", "Random", "As played" };
const juce::StringArray kArpRates  { "1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32" };
const double            kArpBeats[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };

// Names of the v1.0 sounds in their old order, so projects saved with v1 still show the right name.
const char* const kV1Names[] { "Stained Glass Chords", "Wobble Chords", "Angel Pad", "Icy Pluck", "Glass Bell",
                               "Velvet Sub Bass", "Marble Growl Bass", "Nocturne Lead", "Chrome Supersaw",
                               "Dusty Keys", "Init (blank)" };

struct Preset
{
    const char* name;
    const char* category;
    const char* description;
    std::vector<std::pair<const char*, float>> values;
};

// Factory sounds, grouped by type. Values are in real units (seconds, Hz, dB, semitones, choice index).
const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list {
        // ---------------------------------------------------------------- Bass
        { "Velvet Sub Bass", "Bass", "Pure, round sub bass with a touch of warmth so it shows on small speakers. Notes flow into each other.", {
            { "mono", 1 }, { "glide", 0.05f }, { "vel_sens", 0.08f },
            { "oscA_wave", 3 }, { "oscA_voices", 1 }, { "oscA_level", 0.9f },
            { "oscB_wave", 2 }, { "oscB_voices", 1 }, { "oscB_level", 0.25f },
            { "flt_cutoff", 1200 }, { "flt_reso", 0.0f }, { "flt_key", 0.0f },
            { "amp_attack", 0.003f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.12f },
            { "fx_chorus", 0.0f }, { "fx_space_mix", 0.0f }, { "fx_drive", 0.25f }, { "master_vol", -0.2f }, { "low_mono", 150 }, { "fx_glue", 0.55f }, { "fx_delay_mix", 0.0f }, { "fx_pump", 0.0f }, { "connect", 0.12f } } },
        { "Titan Growl", "Bass", "Heavy talking growl in the style of Excision's Don't Look Down drops, with a clean sub held underneath. Wobble speed sets the rhythm.", {
            { "mono", 1 }, { "glide", 0.03f }, { "vel_sens", 0.12f },
            { "oscA_wave", 0 }, { "oscA_voices", 3 }, { "oscA_detune", 0.15f },
            { "oscB_wave", 3 }, { "oscB_voices", 1 }, { "oscB_oct", 0 }, { "oscB_level", 0.0f },
            { "fm_amount", 0.3f }, { "lfo_fm", 0.35f },
            { "sub_level", 0.55f }, { "width", 0.35f },
            { "flt_type", 4 }, { "flt_cutoff", 700 }, { "flt_reso", 0.55f }, { "flt_key", 0.2f },
            { "amp_attack", 0.002f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.08f },
            { "lfo_rate", 4 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.6f },
            { "fx_drive_type", 2 }, { "fx_drive", 0.55f }, { "fx_chorus", 0.0f },
            { "fx_space_mix", 0.0f }, { "master_vol", -0.1f }, { "low_mono", 150 }, { "fx_glue", 0.55f }, { "fx_delay_mix", 0.0f }, { "fx_pump", 0.0f }, { "connect", 0.08f } } },
        { "Riddim Wobble", "Bass", "Tight, choppy wub bass. Hard and square, made for half-time drops.", {
            { "mono", 1 }, { "glide", 0.02f }, { "vel_sens", 0.12f },
            { "oscA_wave", 1 }, { "oscA_voices", 1 },
            { "oscB_wave", 0 }, { "oscB_voices", 2 }, { "oscB_detune", 0.1f }, { "oscB_oct", 0 }, { "oscB_level", 0.5f },
            { "fm_amount", 0.12f },
            { "sub_level", 0.6f }, { "width", 0.2f },
            { "flt_cutoff", 350 }, { "flt_reso", 0.6f }, { "flt_key", 0.3f },
            { "amp_attack", 0.002f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.06f },
            { "lfo_rate", 8 }, { "lfo_shape", 4 }, { "lfo_cutoff", 0.75f },
            { "fx_drive_type", 1 }, { "fx_drive", 0.5f }, { "fx_chorus", 0.0f },
            { "fx_space_mix", 0.0f }, { "master_vol", -5.6f }, { "low_mono", 150 }, { "fx_glue", 0.55f }, { "fx_delay_mix", 0.0f }, { "fx_pump", 0.0f }, { "connect", 0.06f } } },
        { "Hold On Reese", "Bass", "Wide, rolling melodic-dubstep bass with a slow two-bar sweep.", {
            { "mono", 1 }, { "glide", 0.05f },
            { "oscA_wave", 0 }, { "oscA_voices", 3 }, { "oscA_detune", 0.35f },
            { "oscB_wave", 0 }, { "oscB_voices", 3 }, { "oscB_detune", 0.3f }, { "oscB_oct", 0 }, { "oscB_semi", 0 }, { "oscB_level", 0.6f },
            { "sub_level", 0.5f }, { "width", 0.6f },
            { "flt_cutoff", 1400 }, { "flt_reso", 0.2f }, { "flt_key", 0.2f },
            { "amp_attack", 0.004f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.15f },
            { "lfo_rate", 0 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.3f },
            { "fx_drive", 0.35f }, { "fx_chorus", 0.0f }, { "fx_space_mix", 0.0f }, { "master_vol", -3.2f }, { "vel_sens", 0.12f }, { "low_mono", 150 }, { "fx_glue", 0.55f }, { "fx_delay_mix", 0.0f }, { "fx_pump", 0.0f }, { "connect", 0.1f } } },
        { "Sojourn Buzz Bass", "Bass", "Buzzy, slightly broken bass with a tape wobble, after the opening synth in Joji's Sojourn.", {
            { "mono", 1 }, { "glide", 0.06f }, { "vel_sens", 0.12f },
            { "oscA_wave", 1 }, { "oscA_voices", 1 },
            { "oscB_wave", 0 }, { "oscB_voices", 2 }, { "oscB_detune", 0.1f }, { "oscB_level", 0.55f },
            { "sub_level", 0.45f }, { "width", 0.3f },
            { "flt_cutoff", 1600 }, { "flt_reso", 0.25f }, { "flt_env", 0.3f }, { "flt_key", 0.2f },
            { "fenv_attack", 0.002f }, { "fenv_decay", 0.4f }, { "fenv_sustain", 0.3f },
            { "amp_attack", 0.003f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.12f },
            { "lofi_wobble", 0.25f },
            { "fx_drive_type", 1 }, { "fx_drive", 0.6f }, { "fx_tilt", -0.1f }, { "fx_chorus", 0.0f },
            { "fx_space_size", 0.4f }, { "fx_space_mix", 0.0f }, { "master_vol", -8.8f }, { "low_mono", 150 }, { "fx_glue", 0.55f }, { "fx_delay_mix", 0.0f }, { "fx_pump", 0.0f }, { "connect", 0.1f } } },
        { "Marble Growl Bass", "Bass", "Warm, chewy mid-bass with a gentle tone wobble.", {
            { "mono", 1 }, { "glide", 0.04f },
            { "oscA_wave", 0 }, { "oscA_voices", 3 }, { "oscA_detune", 0.2f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_oct", -1 }, { "oscB_level", 0.5f },
            { "sub_level", 0.5f }, { "width", 0.5f },
            { "flt_cutoff", 700 }, { "flt_reso", 0.45f }, { "flt_env", 0.35f },
            { "fenv_attack", 0.002f }, { "fenv_decay", 0.3f }, { "fenv_sustain", 0.2f },
            { "amp_attack", 0.002f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.15f },
            { "lfo_rate", 4 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.45f },
            { "fx_drive", 0.55f }, { "fx_tilt", -0.2f }, { "fx_chorus", 0.0f },
            { "fx_space_size", 0.4f }, { "fx_space_mix", 0.0f }, { "master_vol", -4.2f }, { "vel_sens", 0.12f }, { "low_mono", 150 }, { "fx_glue", 0.55f }, { "fx_delay_mix", 0.0f }, { "fx_pump", 0.0f }, { "connect", 0.1f } } },

        // ---------------------------------------------------------------- Lead
        { "Sojourn Lead", "Lead", "Gritty, buzzing mono lead with a wobbly tape feel, after Joji's Sojourn.", {
            { "mono", 1 }, { "glide", 0.09f },
            { "oscA_wave", 0 }, { "oscA_voices", 3 }, { "oscA_detune", 0.12f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_level", 0.45f },
            { "flt_cutoff", 2600 }, { "flt_reso", 0.3f }, { "flt_env", 0.25f }, { "flt_key", 0.4f },
            { "fenv_attack", 0.003f }, { "fenv_decay", 0.35f }, { "fenv_sustain", 0.4f },
            { "amp_attack", 0.006f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.85f }, { "amp_release", 0.25f },
            { "lfo_rate", 4 }, { "lfo_shape", 0 }, { "lfo_pitch", 0.06f },
            { "lofi_wobble", 0.35f },
            { "fx_drive_type", 1 }, { "fx_drive", 0.5f }, { "fx_chorus", 0.15f },
            { "fx_delay_time", 2 }, { "fx_delay_fb", 0.3f }, { "fx_delay_mix", 0.15f },
            { "fx_space_size", 0.6f }, { "fx_space_mix", 0.2f }, { "master_vol", -13.3f }, { "low_cut", 160 }, { "fx_glue", 0.3f } } },
        { "Flume Vox Lead", "Lead", "Vocal-like lead that says \"ow\" on every note, with a small pitch scoop. Flume-style.", {
            { "mono", 1 }, { "glide", 0.05f },
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.2f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_level", 0.3f },
            { "pitch_env", -2.0f }, { "pitch_env_time", 0.07f },
            { "flt_type", 4 }, { "flt_cutoff", 400 }, { "flt_reso", 0.5f }, { "flt_env", 0.45f }, { "flt_key", 0.3f },
            { "fenv_attack", 0.02f }, { "fenv_decay", 0.35f }, { "fenv_sustain", 0.5f }, { "fenv_release", 0.3f },
            { "amp_attack", 0.005f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.9f }, { "amp_release", 0.2f },
            { "fx_drive_type", 3 }, { "fx_drive", 0.2f }, { "fx_chorus", 0.2f },
            { "fx_delay_time", 2 }, { "fx_delay_fb", 0.35f }, { "fx_delay_mix", 0.2f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.25f }, { "master_vol", 1.2f }, { "low_cut", 160 }, { "fx_glue", 0.3f } } },
        { "Nocturne Lead", "Lead", "Smooth supersaw lead with gentle vibrato and echoes.", {
            { "mono", 1 }, { "glide", 0.08f },
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.2f },
            { "oscB_wave", 1 }, { "oscB_voices", 3 }, { "oscB_detune", 0.15f }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "flt_cutoff", 5000 }, { "flt_reso", 0.2f },
            { "amp_attack", 0.01f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.8f }, { "amp_release", 0.3f },
            { "lfo_rate", 5 }, { "lfo_shape", 0 }, { "lfo_pitch", 0.15f },
            { "fx_delay_time", 2 }, { "fx_delay_fb", 0.45f }, { "fx_delay_mix", 0.25f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.25f }, { "master_vol", 1.3f }, { "low_cut", 160 }, { "fx_glue", 0.3f } } },
        { "Glide Saw Lead", "Lead", "Big, wide melodic-dubstep lead that slides between notes.", {
            { "mono", 1 }, { "glide", 0.12f },
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.3f },
            { "oscB_wave", 0 }, { "oscB_voices", 5 }, { "oscB_detune", 0.25f }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "width", 0.9f },
            { "flt_cutoff", 6500 }, { "flt_reso", 0.15f },
            { "amp_attack", 0.008f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.9f }, { "amp_release", 0.3f },
            { "fx_chorus", 0.2f }, { "fx_delay_time", 2 }, { "fx_delay_fb", 0.35f }, { "fx_delay_mix", 0.18f },
            { "fx_space_size", 0.75f }, { "fx_space_mix", 0.25f }, { "fx_tilt", 0.2f }, { "master_vol", 2.3f }, { "low_cut", 160 }, { "fx_glue", 0.3f } } },

        // ---------------------------------------------------------------- Pluck
        { "Icy Pluck", "Pluck", "Short, glassy pluck with dotted echoes.", {
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.25f },
            { "oscB_wave", 1 }, { "oscB_voices", 3 }, { "oscB_detune", 0.15f }, { "oscB_oct", 1 }, { "oscB_level", 0.4f },
            { "flt_cutoff", 600 }, { "flt_reso", 0.3f }, { "flt_env", 0.6f }, { "flt_key", 0.6f },
            { "fenv_attack", 0.001f }, { "fenv_decay", 0.22f }, { "fenv_sustain", 0.0f }, { "fenv_release", 0.2f },
            { "amp_attack", 0.001f }, { "amp_decay", 0.35f }, { "amp_sustain", 0.0f }, { "amp_release", 0.3f },
            { "fx_chorus", 0.2f }, { "fx_delay_time", 2 }, { "fx_delay_fb", 0.4f }, { "fx_delay_mix", 0.25f },
            { "fx_space_size", 0.6f }, { "fx_space_mix", 0.25f }, { "fx_pump", 0.4f }, { "fx_tilt", 0.6f }, { "master_vol", 6.0f }, { "low_cut", 180 }, { "fx_glue", 0.3f } } },
        { "Flume Pitch Pluck", "Pluck", "Zappy pluck that drops into each note, Flume-style. Great for fast melodies.", {
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.25f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "pitch_env", 12.0f }, { "pitch_env_time", 0.035f },
            { "flt_cutoff", 900 }, { "flt_reso", 0.25f }, { "flt_env", 0.55f }, { "flt_key", 0.5f },
            { "fenv_attack", 0.001f }, { "fenv_decay", 0.25f }, { "fenv_sustain", 0.0f }, { "fenv_release", 0.2f },
            { "amp_attack", 0.001f }, { "amp_decay", 0.4f }, { "amp_sustain", 0.0f }, { "amp_release", 0.3f },
            { "fx_drive_type", 3 }, { "fx_drive", 0.15f }, { "fx_chorus", 0.2f },
            { "fx_delay_time", 2 }, { "fx_delay_fb", 0.35f }, { "fx_delay_mix", 0.25f },
            { "fx_space_size", 0.65f }, { "fx_space_mix", 0.3f }, { "fx_pump", 0.35f }, { "master_vol", 6.0f }, { "low_cut", 180 }, { "fx_glue", 0.3f } } },
        { "Kawaii Pluck", "Pluck", "Bright, bouncy future-bass pluck with a tiny pitch blip and pump.", {
            { "oscA_wave", 1 }, { "oscA_voices", 3 }, { "oscA_detune", 0.15f },
            { "oscB_wave", 0 }, { "oscB_voices", 3 }, { "oscB_detune", 0.2f }, { "oscB_oct", 1 }, { "oscB_level", 0.35f },
            { "pitch_env", 5.0f }, { "pitch_env_time", 0.02f },
            { "flt_cutoff", 1200 }, { "flt_reso", 0.2f }, { "flt_env", 0.5f }, { "flt_key", 0.5f },
            { "fenv_attack", 0.001f }, { "fenv_decay", 0.18f }, { "fenv_sustain", 0.0f }, { "fenv_release", 0.15f },
            { "amp_attack", 0.001f }, { "amp_decay", 0.25f }, { "amp_sustain", 0.0f }, { "amp_release", 0.2f },
            { "fx_chorus", 0.25f }, { "fx_delay_time", 0 }, { "fx_delay_fb", 0.3f }, { "fx_delay_mix", 0.2f },
            { "fx_space_size", 0.55f }, { "fx_space_mix", 0.2f }, { "fx_pump", 0.3f }, { "fx_tilt", 0.4f }, { "master_vol", 6.0f }, { "low_cut", 180 }, { "fx_glue", 0.3f } } },

        // ---------------------------------------------------------------- Pad
        { "Angel Pad", "Pad", "Slow, soft, heavenly pad that swells in.", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.3f },
            { "oscB_wave", 2 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.5f },
            { "width", 1.0f }, { "flt_cutoff", 3000 }, { "flt_reso", 0.1f }, { "flt_key", 0.5f }, { "flt_env", 0.3f },
            { "fenv_attack", 1.5f }, { "fenv_decay", 2.0f }, { "fenv_sustain", 0.5f }, { "fenv_release", 2.5f },
            { "amp_attack", 1.2f }, { "amp_decay", 1.0f }, { "amp_sustain", 0.9f }, { "amp_release", 2.5f },
            { "lfo_rate", 0 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.25f },
            { "fx_chorus", 0.5f }, { "fx_delay_time", 3 }, { "fx_delay_fb", 0.4f }, { "fx_delay_mix", 0.15f },
            { "fx_space_size", 0.9f }, { "fx_space_mix", 0.45f }, { "fx_tilt", 0.35f }, { "master_vol", -7.0f }, { "low_cut", 120 }, { "fx_glue", 0.25f } } },
        { "Flume Shimmer Pad", "Pad", "Wide, sparkling pad with a high glittery layer and a huge room.", {
            { "oscA_wave", 0 }, { "oscA_voices", 9 }, { "oscA_detune", 0.5f },
            { "oscB_wave", 2 }, { "oscB_voices", 3 }, { "oscB_detune", 0.2f }, { "oscB_oct", 2 }, { "oscB_level", 0.35f },
            { "width", 1.0f }, { "flt_cutoff", 7000 }, { "flt_reso", 0.1f }, { "flt_key", 0.3f },
            { "amp_attack", 0.6f }, { "amp_decay", 1.0f }, { "amp_sustain", 0.9f }, { "amp_release", 3.0f },
            { "lfo_rate", 0 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.15f },
            { "lofi_wobble", 0.12f },
            { "fx_chorus", 0.5f }, { "fx_delay_time", 4 }, { "fx_delay_fb", 0.45f }, { "fx_delay_mix", 0.15f },
            { "fx_space_size", 0.95f }, { "fx_space_mix", 0.55f }, { "fx_tilt", 0.5f }, { "master_vol", -8.5f }, { "low_cut", 120 }, { "fx_glue", 0.25f } } },
        { "Tape Haze Pad", "Pad", "Dusty, warbly lo-fi pad, like an old cassette. Joji bedroom feel.", {
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.2f },
            { "oscB_wave", 2 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.4f },
            { "noise_level", 0.06f }, { "width", 0.8f },
            { "flt_cutoff", 1400 }, { "flt_reso", 0.1f }, { "flt_key", 0.4f },
            { "amp_attack", 0.4f }, { "amp_decay", 1.0f }, { "amp_sustain", 0.85f }, { "amp_release", 2.0f },
            { "lofi_wobble", 0.5f },
            { "fx_drive_type", 3 }, { "fx_drive", 0.25f }, { "fx_tilt", -0.4f }, { "fx_chorus", 0.3f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.35f }, { "master_vol", -7.5f }, { "low_cut", 120 }, { "fx_glue", 0.25f } } },

        // ---------------------------------------------------------------- Chords
        { "Stained Glass Chords", "Chords", "Lush, bright future-bass chords that breathe with the beat.", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.45f },
            { "oscB_wave", 0 }, { "oscB_voices", 5 }, { "oscB_detune", 0.3f }, { "oscB_oct", 1 }, { "oscB_level", 0.35f },
            { "width", 0.9f },
            { "flt_cutoff", 7000 }, { "flt_reso", 0.15f }, { "flt_env", 0.25f },
            { "fenv_attack", 0.002f }, { "fenv_decay", 0.6f }, { "fenv_sustain", 0.3f }, { "fenv_release", 0.5f },
            { "amp_attack", 0.004f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.85f }, { "amp_release", 0.45f },
            { "fx_chorus", 0.3f }, { "fx_delay_time", 2 }, { "fx_delay_fb", 0.3f }, { "fx_delay_mix", 0.12f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.28f }, { "fx_pump", 0.75f }, { "fx_tilt", 0.25f }, { "master_vol", -5.1f }, { "low_cut", 140 }, { "fx_glue", 0.35f } } },
        { "Wobble Chords", "Chords", "Chopped, wobbling chords for the classic future-bass drop.", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.45f },
            { "oscB_wave", 1 }, { "oscB_voices", 5 }, { "oscB_detune", 0.3f }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "width", 0.9f },
            { "flt_cutoff", 4500 }, { "flt_reso", 0.25f }, { "flt_env", 0.2f },
            { "amp_attack", 0.004f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.9f }, { "amp_release", 0.35f },
            { "lfo_rate", 4 }, { "lfo_shape", 2 }, { "lfo_volume", 0.85f }, { "lfo_cutoff", 0.5f },
            { "fx_chorus", 0.25f }, { "fx_space_size", 0.65f }, { "fx_space_mix", 0.22f }, { "fx_pump", 0.5f },
            { "fx_tilt", 0.1f }, { "master_vol", -1.6f }, { "low_cut", 140 }, { "fx_glue", 0.35f } } },
        { "Wonky Chords", "Chords", "Warbly, pitch-bending Flume-style chords that pump and wobble.", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.4f },
            { "oscB_wave", 1 }, { "oscB_voices", 3 }, { "oscB_detune", 0.2f }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "width", 0.9f },
            { "pitch_env", -3.0f }, { "pitch_env_time", 0.12f },
            { "flt_cutoff", 3500 }, { "flt_reso", 0.2f }, { "flt_env", 0.3f },
            { "fenv_attack", 0.002f }, { "fenv_decay", 0.5f }, { "fenv_sustain", 0.3f },
            { "amp_attack", 0.004f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.85f }, { "amp_release", 0.4f },
            { "lfo_rate", 3 }, { "lfo_shape", 0 }, { "lfo_pitch", 0.2f },
            { "lofi_wobble", 0.3f },
            { "fx_drive_type", 3 }, { "fx_drive", 0.2f }, { "fx_chorus", 0.2f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.25f }, { "fx_pump", 0.7f }, { "fx_tilt", 0.2f }, { "master_vol", -5.9f }, { "low_cut", 140 }, { "fx_glue", 0.35f } } },
        { "Chrome Supersaw", "Chords", "Huge, bright supersaw wall for big drops and anthem chords.", {
            { "oscA_wave", 0 }, { "oscA_voices", 9 }, { "oscA_detune", 0.6f },
            { "oscB_wave", 0 }, { "oscB_voices", 9 }, { "oscB_detune", 0.5f }, { "oscB_oct", 1 }, { "oscB_level", 0.5f },
            { "width", 1.0f }, { "flt_cutoff", 12000 },
            { "amp_attack", 0.01f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.9f }, { "amp_release", 0.6f },
            { "fx_chorus", 0.2f }, { "fx_space_size", 0.75f }, { "fx_space_mix", 0.3f },
            { "fx_tilt", 0.3f }, { "fx_pump", 0.6f }, { "master_vol", -7.0f }, { "low_cut", 140 }, { "fx_glue", 0.35f } } },

        // ---------------------------------------------------------------- Keys
        { "Dusty Keys", "Keys", "Soft, warm electric-piano style keys with a little grit.", {
            { "oscA_wave", 2 }, { "oscA_voices", 3 }, { "oscA_detune", 0.12f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.2f },
            { "noise_level", 0.05f },
            { "flt_cutoff", 2200 }, { "flt_env", 0.3f }, { "fenv_decay", 0.6f }, { "fenv_sustain", 0.2f },
            { "amp_attack", 0.003f }, { "amp_decay", 0.9f }, { "amp_sustain", 0.4f }, { "amp_release", 0.5f },
            { "fx_drive", 0.2f }, { "fx_tilt", -0.5f }, { "fx_chorus", 0.35f },
            { "fx_space_size", 0.5f }, { "fx_space_mix", 0.2f }, { "master_vol", -5.1f }, { "low_cut", 90 }, { "fx_glue", 0.25f } } },
        { "Tape Keys", "Keys", "Gentle bell-tone keys on a warbly tape. Lo-fi and intimate.", {
            { "oscA_wave", 2 }, { "oscA_voices", 1 },
            { "oscB_wave", 3 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.25f },
            { "fm_amount", 0.08f },
            { "flt_cutoff", 3000 }, { "flt_reso", 0.05f }, { "flt_key", 0.4f },
            { "amp_attack", 0.002f }, { "amp_decay", 1.2f }, { "amp_sustain", 0.3f }, { "amp_release", 0.6f },
            { "lofi_wobble", 0.45f },
            { "fx_drive_type", 3 }, { "fx_drive", 0.2f }, { "fx_tilt", -0.4f }, { "fx_chorus", 0.25f },
            { "fx_space_size", 0.55f }, { "fx_space_mix", 0.25f }, { "master_vol", 2.8f }, { "low_cut", 90 }, { "fx_glue", 0.25f } } },
        { "Glass Bell", "Keys", "Clear, ringing bell with a fifth on top.", {
            { "oscA_wave", 3 }, { "oscA_voices", 1 }, { "oscA_oct", 1 }, { "oscA_level", 0.8f },
            { "oscB_wave", 2 }, { "oscB_voices", 3 }, { "oscB_detune", 0.1f }, { "oscB_oct", 2 }, { "oscB_fine", 7 }, { "oscB_level", 0.35f },
            { "flt_cutoff", 9000 }, { "flt_reso", 0.05f },
            { "amp_attack", 0.001f }, { "amp_decay", 1.2f }, { "amp_sustain", 0.0f }, { "amp_release", 1.2f },
            { "fx_chorus", 0.2f }, { "fx_delay_time", 4 }, { "fx_delay_fb", 0.35f }, { "fx_delay_mix", 0.2f },
            { "fx_space_size", 0.8f }, { "fx_space_mix", 0.35f }, { "fx_tilt", 0.5f }, { "master_vol", -1.3f }, { "low_cut", 90 }, { "fx_glue", 0.25f } } },

        // ---------------------------------------------------------------- Shimmer & FX
        { "Glitter Shimmer", "Shimmer & FX", "High, sparkly zaps that echo into a big room. Sprinkle on top of a drop.", {
            { "oscA_wave", 2 }, { "oscA_voices", 3 }, { "oscA_detune", 0.15f }, { "oscA_oct", 2 },
            { "oscB_wave", 3 }, { "oscB_voices", 1 }, { "oscB_oct", 2 }, { "oscB_semi", 7 }, { "oscB_level", 0.4f },
            { "pitch_env", 12.0f }, { "pitch_env_time", 0.015f },
            { "flt_cutoff", 12000 }, { "flt_reso", 0.05f },
            { "amp_attack", 0.001f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.0f }, { "amp_release", 0.3f },
            { "fx_chorus", 0.4f }, { "fx_delay_time", 0 }, { "fx_delay_fb", 0.55f }, { "fx_delay_mix", 0.35f },
            { "fx_space_size", 0.9f }, { "fx_space_mix", 0.5f }, { "fx_tilt", 0.5f }, { "master_vol", 6.0f }, { "low_cut", 220 }, { "fx_glue", 0.25f } } },
        { "Vowel Chops", "Shimmer & FX", "Robotic vocal-chop texture that jumps between vowels on the beat. Flume-style.", {
            { "oscA_wave", 0 }, { "oscA_voices", 3 }, { "oscA_detune", 0.15f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_level", 0.4f },
            { "flt_type", 4 }, { "flt_cutoff", 900 }, { "flt_reso", 0.6f },
            { "amp_attack", 0.003f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.9f }, { "amp_release", 0.2f },
            { "lfo_rate", 5 }, { "lfo_shape", 5 }, { "lfo_cutoff", 0.7f }, { "lfo_volume", 0.4f },
            { "fx_drive_type", 3 }, { "fx_drive", 0.2f }, { "fx_chorus", 0.25f },
            { "fx_delay_time", 2 }, { "fx_delay_fb", 0.3f }, { "fx_delay_mix", 0.2f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.3f }, { "master_vol", -5.2f }, { "low_cut", 220 }, { "fx_glue", 0.25f } } },
        { "Riser Sweep", "Shimmer & FX", "Hold a note to build tension: noise and saws that rise over four seconds.", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.5f },
            { "oscB_wave", 0 }, { "oscB_voices", 1 }, { "oscB_level", 0.0f },
            { "noise_level", 0.6f }, { "width", 1.0f },
            { "pitch_env", -12.0f }, { "pitch_env_time", 1.5f },
            { "flt_type", 1 }, { "flt_cutoff", 200 }, { "flt_reso", 0.4f }, { "flt_env", 1.0f }, { "flt_key", 0.0f },
            { "fenv_attack", 4.0f }, { "fenv_decay", 1.0f }, { "fenv_sustain", 1.0f }, { "fenv_release", 1.0f },
            { "amp_attack", 2.5f }, { "amp_decay", 1.0f }, { "amp_sustain", 1.0f }, { "amp_release", 1.0f },
            { "fx_chorus", 0.3f }, { "fx_delay_time", 3 }, { "fx_delay_fb", 0.4f }, { "fx_delay_mix", 0.2f },
            { "fx_space_size", 0.9f }, { "fx_space_mix", 0.45f }, { "master_vol", -0.2f }, { "low_cut", 220 }, { "fx_glue", 0.25f } } },

#include "PresetsV4.inc"
#include "PresetsV5.inc"
#include "PresetsV6.inc"
        { "Init (blank)", "Blank", "A plain saw to build your own sound from scratch.", {} },
    };
    // Keep sounds of the same type together (in the order of presetCategories); Blank stays last.
    static const std::vector<Preset> sorted = []
    {
        auto v = list;
        auto rank = [] (const char* c)
        {
            const int i = presetCategories().indexOf (juce::String (c));
            return i < 0 ? 1000 : i;
        };
        std::stable_sort (v.begin(), v.end(), [&] (const Preset& a, const Preset& b) { return rank (a.category) < rank (b.category); });
        return v;
    }();
    return sorted;
}

std::unique_ptr<juce::AudioParameterFloat> floatParam (const juce::String& id, const juce::String& name,
                                                       float lo, float hi, float def, float skewCentre,
                                                       const juce::String& unit, int decimals)
{
    juce::NormalisableRange<float> range (lo, hi);
    if (skewCentre > lo && skewCentre < hi)
        range.setSkewForCentre (skewCentre);
    auto attrs = juce::AudioParameterFloatAttributes()
                     .withStringFromValueFunction ([unit, decimals] (float v, int)
                     {
                         if (unit == "s" && v < 1.0f) return juce::String (juce::roundToInt (v * 1000.0f)) + " ms";
                         if (unit == "Hz" && v >= 1000.0f) return juce::String (v / 1000.0f, 1) + " kHz";
                         if (unit == "%") return juce::String (juce::roundToInt (v * 100.0f)) + "%";
                         return juce::String (v, decimals) + (unit.isEmpty() ? "" : " " + unit);
                     });
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def, attrs);
}

std::unique_ptr<juce::AudioParameterInt> intParam (const juce::String& id, const juce::String& name, int lo, int hi, int def)
{
    return std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def);
}

std::unique_ptr<juce::AudioParameterChoice> choiceParam (const juce::String& id, const juce::String& name,
                                                         const juce::StringArray& choices, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, choices, def);
}
} // namespace

//==============================================================================
void SynthVoice::prepare (double sr)
{
    sampleRate = sr;
    filterL.reset(); filterR.reset(); formL.reset(); formR.reset();
    amp.kill(); fenv.kill();
    str.prepare ((int) (sr / 12.0) + 8);   // lowest string pitch about 12 Hz
    startDelay = 0; pluckPending = false;
}

// Talking filter: the brightness position walks through the vowels oo - oh - ah - eh - ee.
void SynthVoice::setVowel (float fc, float reso, float sr)
{
    static const float f1[] { 300.0f, 570.0f, 730.0f, 530.0f, 270.0f };
    static const float f2[] { 870.0f, 840.0f, 1090.0f, 1840.0f, 2290.0f };
    const float t = clampf ((std::log2 (fc) - std::log2 (100.0f)) / (std::log2 (6000.0f) - std::log2 (100.0f)), 0.0f, 1.0f) * 4.0f;
    const int i = std::min (3, (int) t);
    const float fr = t - (float) i;
    const float a = std::exp2 (std::log2 (f1[i]) + fr * (std::log2 (f1[i + 1]) - std::log2 (f1[i])));
    const float b = std::exp2 (std::log2 (f2[i]) + fr * (std::log2 (f2[i + 1]) - std::log2 (f2[i])));
    const float q = 0.72f + 0.24f * clampf (reso, 0.0f, 1.0f);
    filterL.set (a, q, sr); filterR.set (a, q, sr);
    formL.set (b, q, sr);   formR.set (b, q, sr);
}

void SynthVoice::start (int newNote, float vel, bool legato, const SynthParams& p, Noise& rng, int delaySamples)
{
    const bool wasActive = amp.isActive();
    const bool sameNote = legato && newNote == note;
    startDelay = legato ? 0 : std::max (0, delaySamples);
    if (! legato) begun = false;
    if (! (p.mono && p.glideSec > 0.0005f && note >= 0 && wasActive))
        currentNote = (float) newNote;
    targetNote = (float) newNote;
    note = newNote;
    gate = true;
    sustained = false;

    if (legato)
    {
        // Joined notes keep their volume. The brightness envelope opens again from where it is,
        // so every note still has its bite, and a repeated pitch gets a short, smooth dip.
        if (sameNote)
            articPos = 0;
        if (std::abs (p.envAmt) > 0.001f)
            fenv.noteOn();
        return;
    }

    velocity = vel;
    pitchEnv = 1.0f;
    articPos = -1;
    if (! wasActive)
    {
        // Fresh note: random unison phases for a lively supersaw, clean start for single voices.
        noise.seed (rng.state ^ (uint32_t) (newNote * 2654435761u));
        for (int u = 0; u < kMaxUnison; ++u)
        {
            if (p.mono)
            {
                // One-note sounds (bass, leads) start the same way every time, so no note comes out
                // louder or thinner than the last because of how the copies happened to line up.
                const float g = 0.6180339f * (float) u;
                oscA[(size_t) u].phase = p.voicesA > 1 ? g - std::floor (g) : 0.0f;
                oscB[(size_t) u].phase = p.voicesB > 1 ? (g + 0.31f) - std::floor (g + 0.31f) : 0.0f;
            }
            else
            {
                oscA[(size_t) u].phase = p.voicesA > 1 ? rng.uni() : 0.0f;
                oscB[(size_t) u].phase = p.voicesB > 1 ? rng.uni() : 0.0f;
            }
        }
        sub.phase = 0.0f;
        filterL.reset(); filterR.reset(); formL.reset(); formR.reset();
    }
    // The string is plucked when the note actually begins (after any strum delay).
    pluckPending = p.stringLevel > 0.0001f;
    pluckFresh = ! wasActive;
    pluckSeed = rng.state ^ (uint32_t) (newNote * 40503u + 17u);
    amp.noteOn();
    fenv.noteOn();
}

void SynthVoice::release()
{
    gate = false;
    sustained = false;
    amp.noteOff();
    fenv.noteOff();
}

void SynthVoice::kill()
{
    gate = false; sustained = false; note = -1; startDelay = 0; pluckPending = false; articPos = -1;
    amp.kill(); fenv.kill();
}

void SynthVoice::updateUnison (const SynthParams& p, float pitchNote)
{
    const float sr = (float) sampleRate;
    auto fill = [&] (int n, float detune, float trans, float level,
                     std::array<float, kMaxUnison>& dt, std::array<float, kMaxUnison>& gl, std::array<float, kMaxUnison>& gr)
    {
        const float maxCents = std::pow (clampf (detune, 0.0f, 1.0f), 1.5f) * 70.0f;
        const float norm = level / std::sqrt ((float) n);
        for (int u = 0; u < n; ++u)
        {
            const float pos = n == 1 ? 0.0f : 2.0f * (float) u / (float) (n - 1) - 1.0f;
            const float hz  = midiToHz (pitchNote + trans + pos * maxCents * 0.01f);
            dt[(size_t) u] = clampf (hz / sr, 0.0f, 0.45f);
            const float pan = pos * p.width;
            gl[(size_t) u] = norm * std::sqrt (0.5f * (1.0f - pan));
            gr[(size_t) u] = norm * std::sqrt (0.5f * (1.0f + pan));
        }
    };
    fill (p.voicesA, p.detuneA, p.transA, p.levelA, dtA, gLA, gRA);
    fill (p.voicesB, p.detuneB, p.transB, p.levelB, dtB, gLB, gRB);
    dtSub = clampf (midiToHz (pitchNote - 12.0f) / sr, 0.0f, 0.45f);
}

void SynthVoice::render (float* L, float* R, int numSamples, const SynthParams& p,
                         const float* lfo, float bendSemis, float modWheel)
{
    if (! amp.isActive())
        return;

    int i = 0;
    if (startDelay > 0)
    {
        const int skip = std::min (startDelay, numSamples);
        startDelay -= skip;
        i = skip;
        if (i >= numSamples) return;
    }
    begun = true;

    const float sr = (float) sampleRate;
    amp.setParams (p.aA, p.aD, p.aS, p.aR, sr);
    fenv.setParams (p.fA, p.fD, p.fS, p.fR, sr);
    const float velGain = 1.0f - p.velSens * (1.0f - velocity);
    const Wave wA = p.waveA, wB = p.waveB;
    const int nA = p.voicesA, nB = p.voicesB;
    const float glideCoef = (p.mono && p.glideSec > 0.0005f) ? std::exp (-1.0f / (p.glideSec * 0.35f * sr)) : 0.0f;
    const float logCut = std::log2 (p.cutoff);
    const float pitchEnvCoef = std::exp (-3.0f / (std::max (0.002f, p.pitchEnvTime) * sr));
    const bool vowel = p.filterMode == 4;
    const bool useString = p.stringLevel > 0.0001f;
    const float strGain = p.stringLevel * 1.8f;
    const float strBright = clampf (p.stringBright * (0.75f + 0.25f * velocity), 0.0f, 1.0f);
    // The sub stays clean and solid under talking, band and high pass filters instead of being filtered away.
    const bool ladder = p.filterMode == 5;
    const bool subAround = p.filterMode != 0 && ! ladder;
    // Accent: harder notes open the filter further and make the filter envelope bigger, like a 303.
    const float accentOct = p.accent * (velocity - 0.6f) * 2.5f;
    const float envScale = 1.0f + p.accent * (velocity - 0.5f) * 1.6f;
    const int articDown = (int) (0.006f * sr), articLen = (int) (0.045f * sr);

    while (i < numSamples)
    {
        const int blk = std::min (16, numSamples - i);
        const float l0 = lfo[i];

        currentNote = targetNote + (currentNote - targetNote) * std::pow (glideCoef, (float) blk);
        const float pitchNow = currentNote + bendSemis + l0 * p.lfoToPitch + p.pitchEnvAmt * pitchEnv;
        updateUnison (p, pitchNow);
        if (useString)
        {
            str.tune (midiToHz (pitchNow), strBright, p.stringSustain, sr);
            if (pluckPending)
            {
                str.pluck (strBright, p.stringPick, 1.0f, pluckSeed, pluckFresh);
                pluckPending = false;
            }
        }
        pitchEnv *= std::pow (pitchEnvCoef, (float) blk);
        const float fmIdx = 1.5f * clampf (p.fmAmount + p.lfoToFm * (l0 + 1.0f) * 0.5f, 0.0f, 1.0f);
        const float invB = 1.0f / (float) nB;

        const float oct = logCut + accentOct + p.envAmt * envScale * fenv.level * 6.0f + p.keyTrack * (currentNote - 60.0f) / 12.0f
                        + l0 * p.lfoToCutoff * 3.0f + modWheel * 3.0f;
        const float fc = std::exp2 (clampf (oct, 4.0f, 14.6f));
        if (vowel)
            setVowel (fc, p.reso, sr);
        else if (ladder)
        {
            // two stages: the first carries the resonance, the second rounds it into a 24 dB slope
            filterL.set (fc, p.reso * 0.97f, sr); filterR.set (fc, p.reso * 0.97f, sr);
            formL.set (fc * 1.15f, 0.0f, sr);     formR.set (fc * 1.15f, 0.0f, sr);
        }
        else
        {
            filterL.set (fc, p.reso, sr);
            filterR.set (fc, p.reso, sr);
        }

        for (int j = 0; j < blk; ++j)
        {
            const float a = amp.next();
            fenv.next();
            float l = 0.0f, r = 0.0f, bmod = 0.0f;
            for (int u = 0; u < nB; ++u)
            {
                const float s = oscB[(size_t) u].next (wB, dtB[(size_t) u]);
                bmod += s;
                l += s * gLB[(size_t) u]; r += s * gRB[(size_t) u];
            }
            const float pm = fmIdx * bmod * invB;   // layer 2 bends layer 1 (FM growl)
            for (int u = 0; u < nA; ++u)
            {
                const float s = oscA[(size_t) u].nextPM (wA, dtA[(size_t) u], pm);
                l += s * gLA[(size_t) u]; r += s * gRA[(size_t) u];
            }
            const float subS = sub.next (Wave::Sine, dtSub) * p.subLevel;
            float mid = (subAround ? 0.0f : subS) + noise.next() * p.noiseLevel * 0.5f;
            if (useString)
                mid += str.next() * strGain;
            l += mid; r += mid;
            if (vowel)
            {
                l = 1.6f * (filterL.process (l, 1) + 0.8f * formL.process (l, 1));
                r = 1.6f * (filterR.process (r, 1) + 0.8f * formR.process (r, 1));
            }
            else if (ladder)
            {
                l = formL.process (std::tanh (filterL.process (std::tanh (l * 0.9f), 0) * 1.1f), 0);
                r = formR.process (std::tanh (filterR.process (std::tanh (r * 0.9f), 0) * 1.1f), 0);
            }
            else
            {
                l = filterL.process (l, p.filterMode);
                r = filterR.process (r, p.filterMode);
            }
            if (subAround) { l += subS * 1.4f; r += subS * 1.4f; }
            if (articPos >= 0)
            {
                // down over 6 ms, back up over 39 ms, raised-cosine so it never clicks
                const float t = articPos < articDown ? (float) articPos / (float) articDown
                                                     : 1.0f - (float) (articPos - articDown) / (float) (articLen - articDown);
                artic = 1.0f - 0.5f * (0.5f - 0.5f * std::cos (kPi * clampf (t, 0.0f, 1.0f)));
                if (++articPos >= articLen) { articPos = -1; artic = 1.0f; }
            }
            const float vol = 1.0f - p.lfoToVolume * (1.0f - (lfo[i + j] + 1.0f) * 0.5f);
            const float g = a * velGain * vol * artic * 0.3f;
            L[i + j] += l * g;
            R[i + j] += r * g;
        }
        i += blk;
        if (! amp.isActive()) { note = -1; gate = false; break; }
    }
}

//==============================================================================
StainedGlassProcessor::StainedGlassProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "StainedGlass", createLayout())
{
    rng.seed ((uint32_t) juce::Time::getMillisecondCounter() | 1u);
    setCurrentProgram (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout StainedGlassProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto ab : { juce::String ("A"), juce::String ("B") })
    {
        const auto p = "osc" + ab + "_";
        const bool isB = ab == "B";
        l.add (choiceParam (p + "wave", "Osc " + ab + " Shape", kWaves, 0));
        l.add (intParam (p + "voices", "Osc " + ab + " Voices", 1, kMaxUnison, isB ? 5 : 7));
        l.add (floatParam (p + "detune", "Osc " + ab + " Spread", 0, 1, isB ? 0.25f : 0.35f, -1, "%", 0));
        l.add (intParam (p + "oct", "Osc " + ab + " Octave", -2, 2, 0));
        l.add (intParam (p + "semi", "Osc " + ab + " Semitone", -12, 12, 0));
        if (isB)
            l.add (floatParam (p + "fine", "Osc B Fine Tune", -100, 100, 0, -1, "cents", 0));
        l.add (floatParam (p + "level", "Osc " + ab + " Level", 0, 1, isB ? 0.4f : 0.8f, -1, "%", 0));
    }
    l.add (floatParam ("sub_level", "Sub Level", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("noise_level", "Noise Level", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("width", "Stereo Width", 0, 1, 0.8f, -1, "%", 0));
    l.add (floatParam ("glide", "Glide", 0, 1, 0, 0.15f, "s", 2));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "mono", 1 }, "Mono", false));
    l.add (floatParam ("vel_sens", "Velocity Feel", 0, 1, 0.5f, -1, "%", 0));

    l.add (choiceParam ("flt_type", "Filter Type", kFilters, 0));
    l.add (floatParam ("flt_cutoff", "Brightness", 20, 20000, 9000, 1000, "Hz", 0));
    l.add (floatParam ("flt_reso", "Resonance", 0, 1, 0.15f, -1, "%", 0));
    l.add (floatParam ("flt_env", "Filter Env Amount", -1, 1, 0, -1, "%", 0));
    l.add (floatParam ("flt_key", "Key Follow", 0, 1, 0.3f, -1, "%", 0));

    for (auto pre : { juce::String ("amp_"), juce::String ("fenv_") })
    {
        const auto nm = pre == "amp_" ? juce::String ("Volume ") : juce::String ("Filter ");
        const bool isAmp = pre == "amp_";
        l.add (floatParam (pre + "attack",  nm + "Attack",  0.001f, 5.0f, 0.005f, 0.25f, "s", 2));
        l.add (floatParam (pre + "decay",   nm + "Decay",   0.01f,  5.0f, isAmp ? 0.4f : 0.35f, 0.5f, "s", 2));
        l.add (floatParam (pre + "sustain", nm + "Sustain", 0.0f,   1.0f, isAmp ? 0.85f : 0.0f, -1, "%", 0));
        l.add (floatParam (pre + "release", nm + "Release", 0.01f,  8.0f, 0.35f, 0.6f, "s", 2));
    }

    l.add (choiceParam ("lfo_rate", "Wobble Rate", kLfoRates, 4));
    l.add (choiceParam ("lfo_shape", "Wobble Shape", kLfoShapes, 2));
    l.add (floatParam ("lfo_cutoff", "Wobble to Brightness", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("lfo_volume", "Wobble to Volume", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("lfo_pitch", "Wobble to Pitch", 0, 1, 0, -1, "%", 0));

    l.add (floatParam ("fx_drive", "Drive", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("fx_tilt", "Warm to Icy", -1, 1, 0, -1, "%", 0));
    l.add (floatParam ("fx_chorus", "Chorus", 0, 1, 0.25f, -1, "%", 0));
    l.add (choiceParam ("fx_delay_time", "Echo Time", kDelayTimes, 2));
    l.add (floatParam ("fx_delay_fb", "Echo Repeats", 0, 0.9f, 0.35f, -1, "%", 0));
    l.add (floatParam ("fx_delay_mix", "Echo Mix", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("fx_space_size", "Space Size", 0, 1, 0.6f, -1, "%", 0));
    l.add (floatParam ("fx_space_mix", "Space Mix", 0, 1, 0.2f, -1, "%", 0));
    l.add (floatParam ("fx_pump", "Pump (sidechain)", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("master_vol", "Volume", -36, 6, -6, -1, "dB", 1));

    // v2 additions (new IDs only, so v1 projects still load)
    l.add (floatParam ("pitch_env", "Pitch Drop", -24, 24, 0, -1, "st", 1));
    l.add (floatParam ("pitch_env_time", "Pitch Drop Time", 0.005f, 1.5f, 0.08f, 0.12f, "s", 2));
    l.add (floatParam ("fm_amount", "Growl (FM)", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("lfo_fm", "Wobble to Growl", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("lofi_wobble", "Tape Wobble", 0, 1, 0, -1, "%", 0));
    l.add (choiceParam ("fx_drive_type", "Drive Type", kDriveTypes, 0));

    // v4 additions (new IDs only, appended, so older projects still load)
    l.add (floatParam ("string_level", "Plucked String", 0, 1, 0, -1, "%", 0));
    l.add (floatParam ("string_bright", "String Brightness", 0, 1, 0.6f, -1, "%", 0));
    l.add (floatParam ("string_sustain", "String Ring", 0.1f, 12.0f, 3.0f, 2.0f, "s", 1));
    l.add (floatParam ("string_pick", "Pick Position", 0.02f, 0.5f, 0.18f, -1, "", 2));
    l.add (floatParam ("strum", "Strum", 0, 0.12f, 0, 0.03f, "s", 3));
    l.add (choiceParam ("arp_mode", "Arpeggiator", kArpModes, 0));
    l.add (choiceParam ("arp_rate", "Arp Speed", kArpRates, 3));
    l.add (intParam ("arp_octaves", "Arp Octaves", 1, 4, 1));
    l.add (floatParam ("arp_gate", "Arp Note Length", 0.1f, 1.0f, 0.6f, -1, "%", 0));
    l.add (floatParam ("fx_shimmer", "Shimmer", 0, 1, 0, -1, "%", 0));

    // v5 additions (new IDs only, appended; their defaults leave older projects sounding as before)
    l.add (floatParam ("connect", "Connect Notes", 0, 0.3f, 0, 0.08f, "s", 2));
    l.add (floatParam ("low_cut", "Low Cut", 20, 600, 20, 150, "Hz", 0));
    l.add (floatParam ("low_mono", "Mono Lows", 0, 300, 0, -1, "Hz", 0));
    l.add (floatParam ("fx_glue", "Glue", 0, 1, 0, -1, "%", 0));
    // Added in version 6
    l.add (floatParam ("accent", "Accent", 0, 1, 0, -1, "%", 0));
    return l;
}

const juce::StringArray& presetCategories()
{
    static const juce::StringArray cats { "Bass", "Lead", "Pluck", "Guitar", "Pad", "Chords", "Keys", "Arp", "Shimmer & FX" };
    return cats;
}

const std::vector<PresetInfo>& StainedGlassProcessor::presetInfo()
{
    static const std::vector<PresetInfo> info = []
    {
        std::vector<PresetInfo> v;
        for (auto& p : presets())
            v.push_back ({ juce::String (p.name), juce::String (p.category), juce::String (juce::CharPointer_UTF8 (p.description)) });
        return v;
    }();
    return info;
}

int StainedGlassProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String StainedGlassProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? juce::String (presets()[(size_t) index].name) : juce::String();
}

void StainedGlassProcessor::handleAsyncUpdate()
{
    const int p = pendingProgram.exchange (-1);
    if (p >= 0)
        setCurrentProgram (p % getNumPrograms());
}

void StainedGlassProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;
    currentProgram = index;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

bool StainedGlassProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && layouts.getMainInputChannelSet().isDisabled();
}

void StainedGlassProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto& v : voices) v.prepare (sr);
    lfoBuf.assign ((size_t) samplesPerBlock + 16, 0.0f);
    pumpBuf.assign ((size_t) samplesPerBlock + 16, 1.0f);

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 2 };
    lowShelf.prepare (spec); highShelf.prepare (spec);
    lastTilt = 999.0f;
    chorus.prepare (spec);
    chorus.setRate (0.6f); chorus.setDepth (0.35f); chorus.setCentreDelay (9.0f); chorus.setFeedback (0.1f);
    reverb.prepare (spec);
    reverb.reset();
    delayBuf.setSize (2, (int) (sampleRate * 5.0) + 8);
    delayBuf.clear();
    delayWrite = 0;
    outGain.reset (sampleRate, 0.05);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master_vol")->load()));
    heldNotes.clear();
    heldNotes.reserve (128);
    strumGroup.clear(); strumGroup.reserve (kMaxVoices);
    arpHeld.clear(); arpHeld.reserve (128); arpOrder.reserve (128 * 4);
    arpRunning = false; arpSounding = -1;
    blockStartSample = 0;

    shimVerb.setSampleRate (sampleRate);
    juce::Reverb::Parameters sp;
    sp.roomSize = 0.85f; sp.damping = 0.25f; sp.wetLevel = 1.0f; sp.dryLevel = 0.0f; sp.width = 1.0f;
    shimVerb.setParameters (sp);
    shimVerb.reset();
    shimShift.prepare (sampleRate);
    shimHp.design (2, 300.0f, 0.7f, (float) sampleRate); shimHp.reset();
    shimL.assign ((size_t) samplesPerBlock + 16, 0.0f);
    shimR.assign ((size_t) samplesPerBlock + 16, 0.0f);
    shimFb.assign ((size_t) samplesPerBlock + 16, 0.0f);
    shimFbLen = 0; shimLp = 0.0f;
    lastLowCut = lastLowMono = -1.0f;
    for (auto* f : { &lowCutHp[0], &lowCutHp[1], &lowCutHp2[0], &lowCutHp2[1], &sideHp, &sideHp2 }) f->reset();
    glue.reset();
    bridgeLeft = 0;
    for (int c = 0; c < 2; ++c)
    {
        cabHp[(size_t) c].reset(); cabLp1[(size_t) c].reset(); cabLp2[(size_t) c].reset(); cabMid[(size_t) c].reset();
    }
}

void StainedGlassProcessor::readParams()
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto& p = params;
    p.waveA = (Wave) (int) v ("oscA_wave");
    p.waveB = (Wave) (int) v ("oscB_wave");
    p.voicesA = juce::jlimit (1, kMaxUnison, (int) v ("oscA_voices"));
    p.voicesB = juce::jlimit (1, kMaxUnison, (int) v ("oscB_voices"));
    p.detuneA = v ("oscA_detune"); p.detuneB = v ("oscB_detune");
    p.transA = v ("oscA_oct") * 12.0f + v ("oscA_semi");
    p.transB = v ("oscB_oct") * 12.0f + v ("oscB_semi") + v ("oscB_fine") * 0.01f;
    p.levelA = v ("oscA_level"); p.levelB = v ("oscB_level");
    p.subLevel = v ("sub_level"); p.noiseLevel = v ("noise_level"); p.width = v ("width");
    p.glideSec = v ("glide"); p.velSens = v ("vel_sens");
    const bool newMono = v ("mono") > 0.5f;
    if (newMono != p.mono)
    {
        allNotesOff (false);
        heldNotes.clear();
    }
    p.mono = newMono;
    p.filterMode = (int) v ("flt_type");
    p.cutoff = v ("flt_cutoff"); p.reso = v ("flt_reso"); p.envAmt = v ("flt_env"); p.keyTrack = v ("flt_key");
    p.aA = v ("amp_attack"); p.aD = v ("amp_decay"); p.aS = v ("amp_sustain"); p.aR = v ("amp_release");
    p.fA = v ("fenv_attack"); p.fD = v ("fenv_decay"); p.fS = v ("fenv_sustain"); p.fR = v ("fenv_release");
    p.lfoToCutoff = v ("lfo_cutoff"); p.lfoToVolume = v ("lfo_volume"); p.lfoToPitch = v ("lfo_pitch");
    p.pitchEnvAmt = v ("pitch_env"); p.pitchEnvTime = v ("pitch_env_time");
    p.fmAmount = v ("fm_amount"); p.lfoToFm = v ("lfo_fm");
    lofiWobble = v ("lofi_wobble");
    driveType = (int) v ("fx_drive_type");
    p.stringLevel = v ("string_level"); p.stringBright = v ("string_bright");
    p.stringSustain = v ("string_sustain"); p.stringPick = v ("string_pick");
    strumSec = v ("strum");
    const int newArp = juce::jlimit (0, 5, (int) v ("arp_mode"));
    if (newArp != arpMode)
    {
        if (arpSounding >= 0) noteOff (arpSounding);
        arpSounding = -1; arpRunning = false;
        if (newArp == 0) arpHeld.clear();
        arpMode = newArp;
    }
    arpStep = kArpBeats[juce::jlimit (0, 5, (int) v ("arp_rate"))];
    arpOctaves = juce::jlimit (1, 4, (int) v ("arp_octaves"));
    arpGate = v ("arp_gate");
    shimmer = v ("fx_shimmer");
    connectSec = v ("connect");
    p.accent = v ("accent");
    lowCut = v ("low_cut"); lowMono = v ("low_mono"); glueAmt = v ("fx_glue");
    lfoBeats = kLfoBeats[juce::jlimit (0, 9, (int) v ("lfo_rate"))];
    lfoShape = (int) v ("lfo_shape");
    pumpDepth = v ("fx_pump") * 0.9f;
    drive = v ("fx_drive"); tilt = v ("fx_tilt"); chorusMix = v ("fx_chorus");
    delayBeats = kDelayBeats[juce::jlimit (0, 5, (int) v ("fx_delay_time"))];
    delayFeedback = v ("fx_delay_fb"); delayMix = v ("fx_delay_mix");
    reverbMix = v ("fx_space_mix");
    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = 0.5f + 0.48f * v ("fx_space_size");
    rp.damping = 0.35f; rp.wetLevel = reverbMix * 0.6f; rp.dryLevel = 1.0f - reverbMix * 0.35f;
    rp.width = 1.0f; rp.freezeMode = 0.0f;
    reverb.setParameters (rp);
    outGain.setTargetValue (juce::Decibels::decibelsToGain (v ("master_vol"), -36.0f));
}

void StainedGlassProcessor::updateClock (int numSamples)
{
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) clock.bpm = juce::jlimit (20.0, 400.0, *bpm);
            clock.hostPlaying = pos->getIsPlaying();
            if (clock.hostPlaying)
                if (auto ppq = pos->getPpqPosition())
                    clock.internalPpq = *ppq;
        }
    }
    clock.blockStartPpq = clock.internalPpq;
    clock.internalPpq += (double) numSamples * clock.bpm / (60.0 * sr);
}

void StainedGlassProcessor::fillLfo (int numSamples)
{
    if ((int) lfoBuf.size() < numSamples) return; // guarded by prepareToPlay sizing
    const float coef = std::exp (-1.0f / (0.003f * (float) sr));
    for (int i = 0; i < numSamples; ++i)
    {
        const double ppq = clock.ppqAt (i, sr);
        const float ph = (float) (ppq / lfoBeats - std::floor (ppq / lfoBeats));
        if (ph < lastLfoPhase) randomStep = rng.next();   // new random value each cycle
        lastLfoPhase = ph;
        float v = 0.0f;
        switch (lfoShape)
        {
            case 0:  v = std::sin (kTwoPi * ph); break;
            case 1:  v = 1.0f - 4.0f * std::abs (ph - 0.5f); v = -v; break;
            case 2:  v = 1.0f - 2.0f * ph; break;
            case 3:  v = ph < 0.5f ? 1.0f : -1.0f; break;
            case 4:  v = 2.0f * ph - 1.0f; break;
            default: v = randomStep; break;
        }
        lfoSmooth = v + (lfoSmooth - v) * coef;
        lfoBuf[(size_t) i] = lfoSmooth;

        // Pump: duck on every beat, recover over roughly half a beat.
        const float bp = (float) (ppq - std::floor (ppq));
        float shape;
        if (bp < 0.015f) shape = 1.0f - bp / 0.015f;
        else { const float r = std::min (1.0f, (bp - 0.015f) / 0.5f); shape = 1.0f - r * r * (3.0f - 2.0f * r); }
        pumpBuf[(size_t) i] = 1.0f - pumpDepth * shape;
    }
}

void StainedGlassProcessor::noteOn (int note, float vel, bool allowStrum)
{
    if (params.mono)
    {
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
        heldNotes.push_back (note);
        auto& v = voices[0];
        const bool legato = v.isGateOn() && v.isActive();   // includes a key let go inside the Connect window
        bridgeLeft = 0;
        v.start (note, vel, legato, params, rng);
        v.age = ++ageCounter;
        return;
    }

    SynthVoice* chosen = nullptr;
    for (auto& v : voices)
        if (v.isActive() && v.note == note) { chosen = &v; break; }
    if (chosen == nullptr)
        for (auto& v : voices)
            if (! v.isActive()) { chosen = &v; break; }
    if (chosen == nullptr)
    {
        float lowest = 10.0f;
        for (auto& v : voices)
            if (! v.isGateOn() && v.getLevel() < lowest) { lowest = v.getLevel(); chosen = &v; }
    }
    if (chosen == nullptr)
    {
        uint64_t oldest = UINT64_MAX;
        for (auto& v : voices)
            if (v.age < oldest) { oldest = v.age; chosen = &v; }
    }
    chosen->start (note, vel, false, params, rng);
    chosen->age = ++ageCounter;

    // Strum: notes that land within a few milliseconds of each other become one chord,
    // and each voice waits a little longer than the one below it.
    if (allowStrum && strumSec > 0.0005f)
    {
        if (strumGroup.empty() || eventSample - strumGroupTime > (uint64_t) (0.035 * sr))
        {
            strumGroup.clear();
            strumGroupTime = eventSample;
        }
        if ((int) strumGroup.size() < kMaxVoices)
            strumGroup.push_back ({ note, chosen });
        std::sort (strumGroup.begin(), strumGroup.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        const int elapsed = (int) (eventSample - strumGroupTime);
        const float stepSamples = strumSec * (float) sr;
        for (size_t k = 0; k < strumGroup.size(); ++k)
        {
            auto* v = strumGroup[k].second;
            if (v->note == strumGroup[k].first && ! v->begun)
                v->startDelay = std::max (0, (int) ((float) k * stepSamples) - elapsed);
        }
    }
}

void StainedGlassProcessor::keyDown (int note, float vel)
{
    if (arpMode == 0) { noteOn (note, vel); return; }
    arpHeld.erase (std::remove_if (arpHeld.begin(), arpHeld.end(), [note] (auto& h) { return h.first == note; }), arpHeld.end());
    if (arpHeld.size() < 128) arpHeld.push_back ({ note, vel });
    if (! arpRunning)
    {
        arpRunning = true;
        arpPos = 0;
        arpNextPpq = clock.ppqAt ((int) (eventSample - blockStartSample), sr);   // first note plays straight away
    }
}

void StainedGlassProcessor::keyUp (int note)
{
    if (arpMode == 0) { noteOff (note); return; }
    arpHeld.erase (std::remove_if (arpHeld.begin(), arpHeld.end(), [note] (auto& h) { return h.first == note; }), arpHeld.end());
    if (note != arpSounding)
        noteOff (note);   // a note that was already playing before the arp was switched on
}

int StainedGlassProcessor::pickArpNote (float& vel)
{
    arpOrder.clear();
    if (arpMode == 5)
        arpOrder = arpHeld;
    else
    {
        arpOrder = arpHeld;
        std::sort (arpOrder.begin(), arpOrder.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    }
    const size_t base = arpOrder.size();
    for (int o = 1; o < arpOctaves; ++o)
        for (size_t k = 0; k < base; ++k)
            if (arpOrder[k].first + 12 * o <= 127)
                arpOrder.push_back ({ arpOrder[k].first + 12 * o, arpOrder[k].second });
    const int n = (int) arpOrder.size();
    if (n == 0) return -1;
    int idx = 0;
    switch (arpMode)
    {
        case 2:  idx = n - 1 - (arpPos % n); break;
        case 3:
        {
            const int cycle = n > 1 ? 2 * n - 2 : 1;
            const int k = arpPos % cycle;
            idx = k < n ? k : cycle - k;
            break;
        }
        case 4:  idx = (int) (rng.uni() * (float) n) % n; break;
        default: idx = arpPos % n; break;
    }
    ++arpPos;
    vel = arpOrder[(size_t) idx].second;
    return arpOrder[(size_t) idx].first;
}

int StainedGlassProcessor::nextArpEvent (int from, int to) const
{
    const double samplesPerBeat = sr * 60.0 / clock.bpm;
    auto toSample = [&] (double ppq) { return (int) std::ceil ((ppq - clock.blockStartPpq) * samplesPerBeat - 1.0e-6); };
    int best = -1;
    auto consider = [&] (double ppq)
    {
        const int s = std::max (from, toSample (ppq));
        if (s < to && (best < 0 || s < best)) best = s;
    };
    if (arpSounding >= 0) consider (arpOffPpq);
    if (arpRunning) consider (arpNextPpq);
    return best;
}

void StainedGlassProcessor::fireArp (int pos)
{
    const double now = clock.ppqAt (pos, sr) + 1.0e-6;
    if (arpSounding >= 0 && now >= arpOffPpq)
    {
        noteOff (arpSounding);
        arpSounding = -1;
    }
    if (arpRunning && now >= arpNextPpq)
    {
        if (arpHeld.empty())
        {
            arpRunning = false;
            return;
        }
        if (arpSounding >= 0) { noteOff (arpSounding); arpSounding = -1; }
        float vel = 0.8f;
        const int note = pickArpNote (vel);
        if (note >= 0)
        {
            noteOn (note, vel, false);
            arpSounding = note;
            arpOffPpq = now + arpGate * arpStep * 0.98;
        }
        arpNextPpq = std::floor (now / arpStep + 1.0e-6) * arpStep + arpStep;   // stay on the tempo grid
    }
}

void StainedGlassProcessor::noteOff (int note)
{
    if (params.mono)
    {
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
        auto& v = voices[0];
        if (v.note != note || ! v.isGateOn()) return;
        if (! heldNotes.empty())
            v.start (heldNotes.back(), 1.0f, true, params, rng);
        else if (connectSec > 0.0005f && arpMode == 0)
            bridgeLeft = std::max (1, (int) (connectSec * sr));   // wait: if the next note comes soon, slide into it
        else if (sustainPedal)
            v.sustained = true;
        else
            v.release();
        return;
    }
    for (auto& v : voices)
        if (v.note == note && v.isGateOn())
        {
            if (sustainPedal) v.sustained = true;
            else v.release();
        }
}

void StainedGlassProcessor::allNotesOff (bool hard)
{
    for (auto& v : voices)
        if (hard) v.kill(); else if (v.isGateOn()) v.release();
    heldNotes.clear();
    bridgeLeft = 0;
    arpHeld.clear(); arpRunning = false; arpSounding = -1;
    strumGroup.clear();
}

void StainedGlassProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        keyDown (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        keyUp (m.getNoteNumber());
    else if (m.isPitchWheel())
        bendSemis = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
    else if (m.isSustainPedalOn())
        sustainPedal = true;
    else if (m.isSustainPedalOff())
    {
        sustainPedal = false;
        for (auto& v : voices)
            if (v.sustained) v.release();
    }
    else if (m.isControllerOfType (1))
        modWheel = (float) m.getControllerValue() / 127.0f;
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        allNotesOff (m.isAllSoundOff());
    else if (m.isProgramChange())
    {
        pendingProgram.store (m.getProgramChangeNumber());
        triggerAsyncUpdate();
    }
}

void StainedGlassProcessor::renderVoices (float* L, float* R, int start, int num)
{
    if (num <= 0) return;
    if (bridgeLeft > 0)
    {
        // A one-note sound whose key was let go: keep it sounding through the Connect window, then let go.
        const int k = std::min (bridgeLeft, num);
        for (auto& v : voices)
            v.render (L + start, R + start, k, params, lfoBuf.data() + start, bendSemis + lofiSemis, modWheel);
        bridgeLeft -= k; start += k; num -= k;
        if (bridgeLeft == 0)
        {
            auto& v = voices[0];
            if (v.isGateOn() && heldNotes.empty())
            {
                if (sustainPedal) v.sustained = true;
                else v.release();
            }
        }
        if (num <= 0) return;
    }
    for (auto& v : voices)
        v.render (L + start, R + start, num, params, lfoBuf.data() + start, bendSemis + lofiSemis, modWheel);
}

void StainedGlassProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n == 0) return;

    if ((int) lfoBuf.size() < n) { lfoBuf.resize ((size_t) n); pumpBuf.resize ((size_t) n, 1.0f); }

    {
        int hostNotes = 0;
        for (const auto m : midi) if (m.getMessage().isNoteOn()) ++hostNotes;
        if (hostNotes > 0) hostNoteCount.fetch_add (hostNotes);
    }
    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    readParams();
    updateClock (n);
    hostIsPlaying.store (clock.hostPlaying);
    fillLfo (n);

    // Tape wobble: two slow, unrelated sines bend the pitch like a worn cassette.
    lofiPhase1 = std::fmod (lofiPhase1 + 0.73 * n / sr, 1.0);
    lofiPhase2 = std::fmod (lofiPhase2 + 1.91 * n / sr, 1.0);
    lofiSemis = lofiWobble * (0.28f * std::sin (kTwoPi * (float) lofiPhase1) + 0.12f * std::sin (kTwoPi * (float) lofiPhase2));

    // Render into channels 0/1 of the output (mono output uses a stereo scratch fold-down).
    const int chans = buffer.getNumChannels();
    juce::AudioBuffer<float> scratch;
    float* L = buffer.getWritePointer (0);
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr)
    {
        scratch.setSize (1, n, false, false, true);
        scratch.clear();
        R = scratch.getWritePointer (0);
    }

    // Host loop or jump: put the arpeggiator back on the grid.
    if (arpRunning && (arpNextPpq < clock.blockStartPpq - 2.0 * arpStep || arpNextPpq > clock.blockStartPpq + 4.0 * arpStep + 4.0))
        arpNextPpq = clock.blockStartPpq;
    if (arpSounding >= 0 && (arpOffPpq < clock.blockStartPpq - 4.0 || arpOffPpq > clock.blockStartPpq + 8.0))
        arpOffPpq = clock.blockStartPpq;

    int pos = 0;
    auto runTo = [&] (int t)
    {
        int guard = 0;
        while (pos < t && guard++ < 4096)
        {
            const int e = (arpRunning || arpSounding >= 0) ? nextArpEvent (pos, t) : -1;
            const int stop = e >= 0 ? e : t;
            renderVoices (L, R, pos, stop - pos);
            pos = stop;
            if (e >= 0) { eventSample = blockStartSample + (uint64_t) pos; fireArp (pos); }
        }
        if (pos < t) { renderVoices (L, R, pos, t - pos); pos = t; }
    };
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, n, meta.samplePosition);
        runTo (t);
        eventSample = blockStartSample + (uint64_t) t;
        handleMidi (meta.getMessage());
    }
    runTo (n);
    blockStartSample += (uint64_t) n;

    if (chans > 1)
    {
        processEffects (buffer, n);
    }
    else
    {
        for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]) * pumpBuf[(size_t) i] * outGain.getNextValue();
    }

    // Safety: never pass NaN/inf or runaway levels to the host.
    for (int c = 0; c < chans; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i)
            d[i] = std::isfinite (d[i]) ? juce::jlimit (-4.0f, 4.0f, d[i]) : 0.0f;
    }
}

void Glue::process (float* L, float* R, int n, float amount, float sr)
{
    // Gentle bus compressor: an RMS detector so a bass wave doesn't make the gain flutter, a soft knee,
    // smoothed gain, a little make-up, then a soft ceiling that rounds off anything near full scale.
    const float thr = -9.0f - 13.0f * amount;           // dBFS
    const float slope = 1.0f - 1.0f / (1.5f + 3.0f * amount);
    const float knee = 8.0f, makeup = 3.5f * amount;
    const float det = std::exp (-1.0f / (0.02f * sr));
    const float att = std::exp (-1.0f / (0.008f * sr)), rel = std::exp (-1.0f / (0.16f * sr));
    for (int i = 0; i < n; ++i)
    {
        const float x2 = 0.5f * (L[i] * L[i] + R[i] * R[i]);
        env = x2 + (env - x2) * det;
        const float lvl = 10.0f * std::log10 (env + 1.0e-10f) + 3.0f;   // RMS to roughly peak scale
        const float over = lvl - thr;
        float gr = 0.0f;
        if (over >= 0.5f * knee)      gr = over * slope;
        else if (over > -0.5f * knee) gr = slope * (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee);
        gainDb = gr + (gainDb - gr) * (gr > gainDb ? att : rel);
        const float g = std::exp2 ((makeup - gainDb) * 0.16609640f);   // dB to gain
        auto soft = [] (float v)
        {
            const float a = std::abs (v);
            if (a <= 0.75f) return v;
            return (v < 0.0f ? -1.0f : 1.0f) * (0.75f + 0.2f * std::tanh ((a - 0.75f) / 0.2f));
        };
        L[i] = soft (L[i] * g);
        R[i] = soft (R[i] * g);
    }
}

void StainedGlassProcessor::processEffects (juce::AudioBuffer<float>& buffer, int n)
{
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    const float fs = (float) sr;

    // Low cut: keeps chords, pads, plucks and leads out of the bass's way.
    if (lowCut > 21.0f)
    {
        if (std::abs (lowCut - lastLowCut) > 0.5f)
        {
            for (int c = 0; c < 2; ++c)
            {
                lowCutHp[(size_t) c].design (2, lowCut, 0.54f, fs);    // two stages: 24 dB per octave,
                lowCutHp2[(size_t) c].design (2, lowCut, 1.31f, fs);   // Butterworth (no bump at the corner)
            }
            lastLowCut = lowCut;
        }
        for (int i = 0; i < n; ++i)
        {
            L[i] = lowCutHp2[0].process (lowCutHp[0].process (L[i]));
            R[i] = lowCutHp2[1].process (lowCutHp[1].process (R[i]));
        }
    }
    else if (lastLowCut > 0.0f)
    {
        for (auto* f : { &lowCutHp[0], &lowCutHp[1], &lowCutHp2[0], &lowCutHp2[1] }) f->reset();
        lastLowCut = -1.0f;
    }

    // Drive
    if (drive > 0.001f)
    {
        const float mix = std::min (1.0f, drive * 3.0f);
        if (driveType == 0)        // warm
        {
            const float g = 1.0f + drive * 10.0f, norm = 1.0f / std::tanh (g);
            for (int i = 0; i < n; ++i)
            {
                L[i] += mix * (std::tanh (g * L[i]) * norm * 0.8f - L[i]);
                R[i] += mix * (std::tanh (g * R[i]) * norm * 0.8f - R[i]);
            }
        }
        else if (driveType == 1)   // hard clip: buzzy and loud
        {
            const float g = 1.0f + drive * 14.0f;
            for (int i = 0; i < n; ++i)
            {
                L[i] += mix * (0.7f * clampf (g * L[i], -1.0f, 1.0f) - L[i]);
                R[i] += mix * (0.7f * clampf (g * R[i], -1.0f, 1.0f) - R[i]);
            }
        }
        else if (driveType == 2)   // wavefold: metallic growl
        {
            const float g = 1.0f + drive * 7.0f;
            for (int i = 0; i < n; ++i)
            {
                L[i] += mix * (0.7f * std::sin (1.5708f * g * L[i]) - L[i]);
                R[i] += mix * (0.7f * std::sin (1.5708f * g * R[i]) - R[i]);
            }
        }
        else if (driveType >= 4)   // guitar amp or fuzz pedal, through a speaker cabinet
        {
            const bool fuzz = driveType == 5;
            for (int c = 0; c < 2; ++c)
            {
                cabHp[(size_t) c].design (2, fuzz ? 110.0f : 85.0f, 0.7f, fs);
                cabLp1[(size_t) c].design (0, fuzz ? 5200.0f : 4300.0f, 0.8f, fs);
                cabLp2[(size_t) c].design (0, fuzz ? 7000.0f : 6000.0f, 0.6f, fs);
                cabMid[(size_t) c].design (1, fuzz ? 1100.0f : 750.0f, 0.9f, fs);
            }
            const float g = fuzz ? 1.0f + drive * 60.0f : 1.0f + drive * 24.0f;
            const float bias = fuzz ? 0.0f : 0.25f * drive;
            const float off = std::tanh (bias);
            float* ch[2] { L, R };
            for (int c = 0; c < 2; ++c)
            {
                auto& hp = cabHp[(size_t) c]; auto& l1 = cabLp1[(size_t) c]; auto& l2 = cabLp2[(size_t) c]; auto& md = cabMid[(size_t) c];
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i];
                    float y;
                    if (fuzz)
                    {
                        const float u = g * x;
                        y = (u >= 0.0f ? 1.0f : -1.0f) * (1.0f - std::exp (-std::abs (u)));
                    }
                    else
                        y = std::tanh (g * x + bias) - off;      // uneven clipping: tube-like
                    y = hp.process (y);
                    y = y + 0.6f * md.process (y);
                    y = l2.process (l1.process (y)) * 0.55f;
                    ch[c][i] += mix * (y - x);
                }
            }
        }
        else                       // crush: fewer bits and a lower sample rate
        {
            const float steps = std::exp2 (14.0f - drive * 10.0f);
            const int hold = 1 + (int) (drive * drive * 8.0f);
            const float m2 = std::min (1.0f, drive * 2.0f);
            for (int i = 0; i < n; ++i)
            {
                if (++crushCount >= hold)
                {
                    crushCount = 0;
                    crushL = std::round (L[i] * steps) / steps;
                    crushR = std::round (R[i] * steps) / steps;
                }
                L[i] += m2 * (crushL - L[i]);
                R[i] += m2 * (crushR - R[i]);
            }
        }
    }

    // Tape wobble also softens the top end a little.
    if (lofiWobble > 0.001f)
    {
        const float fc = 18000.0f - 11000.0f * lofiWobble;
        const float a = 1.0f - std::exp (-kTwoPi * fc / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            tapeL += a * (L[i] - tapeL); L[i] = tapeL;
            tapeR += a * (R[i] - tapeR); R[i] = tapeR;
        }
    }

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), 2, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // Warm <-> Icy tilt
    if (std::abs (tilt - lastTilt) > 0.001f)
    {
        *lowShelf.state  = *juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sr, 250.0, 0.7f, juce::Decibels::decibelsToGain (-tilt * 6.0f));
        *highShelf.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, 3500.0, 0.7f, juce::Decibels::decibelsToGain (tilt * 7.0f));
        lastTilt = tilt;
    }
    if (std::abs (tilt) > 0.001f)
    {
        lowShelf.process (ctx);
        highShelf.process (ctx);
    }

    if (chorusMix > 0.001f)
    {
        chorus.setMix (chorusMix * 0.5f);
        chorus.process (ctx);
    }

    // Ping-pong echo, synced to tempo
    {
        const int size = delayBuf.getNumSamples();
        auto* dl = delayBuf.getWritePointer (0);
        auto* dr = delayBuf.getWritePointer (1);
        const float delaySamples = (float) juce::jlimit (16.0, (double) size - 4.0, delayBeats * 60.0 / clock.bpm * sr);
        const bool active = delayMix > 0.001f;
        for (int i = 0; i < n; ++i)
        {
            float readPos = (float) delayWrite - delaySamples;
            if (readPos < 0) readPos += (float) size;
            const int i0 = (int) readPos;
            const int i1 = (i0 + 1) % size;
            const float frac = readPos - (float) i0;
            const float rl = dl[i0] + frac * (dl[i1] - dl[i0]);
            const float rr = dr[i0] + frac * (dr[i1] - dr[i0]);
            const float in = active ? 0.5f * (L[i] + R[i]) : 0.0f;
            dl[delayWrite] = in + rr * delayFeedback;
            dr[delayWrite] = rl * delayFeedback;
            if (++delayWrite >= size) delayWrite = 0;
            L[i] += delayMix * rl;
            R[i] += delayMix * rr;
        }
    }

    if (shimmer > 0.001f)
        runShimmer (L, R, n);
    else
        shimFbLen = 0;

    if (reverbMix > 0.001f)
        reverb.process (ctx);

    // Mono lows: everything below this point sits in the middle, like a bass in a finished mix.
    if (lowMono > 1.0f)
    {
        if (std::abs (lowMono - lastLowMono) > 0.5f)
        {
            sideHp.design (2, lowMono, 0.54f, fs);
            sideHp2.design (2, lowMono, 1.31f, fs);
            lastLowMono = lowMono;
        }
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            const float sd = sideHp2.process (sideHp.process (0.5f * (L[i] - R[i])));
            L[i] = m + sd; R[i] = m - sd;
        }
    }
    else if (lastLowMono > 0.0f)
    {
        sideHp.reset(); sideHp2.reset();
        lastLowMono = -1.0f;
    }

    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        L[i] *= g; R[i] *= g;
    }
    if (glueAmt > 0.001f)
        glue.process (L, R, n, glueAmt, fs);
    else
        glue.reset();
    for (int i = 0; i < n; ++i)
    {
        L[i] *= pumpBuf[(size_t) i]; R[i] *= pumpBuf[(size_t) i];
    }
}

void StainedGlassProcessor::runShimmer (float* L, float* R, int n)
{
    if ((int) shimL.size() < n) return;   // sized in prepareToPlay
    // Feed the dry sound plus last block's octave-up tail into a big, bright room.
    for (int i = 0; i < n; ++i)
    {
        const float in = 0.25f * (L[i] + R[i]) + (i < shimFbLen ? shimFb[(size_t) i] : 0.0f);
        shimL[(size_t) i] = in; shimR[(size_t) i] = in;
    }
    shimVerb.processStereo (shimL.data(), shimR.data(), n);
    const float fbGain = 0.38f * (0.5f + 0.5f * shimmer);   // stays well under the point where the tail would keep growing
    const float lpA = 1.0f - std::exp (-kTwoPi * 8000.0f / (float) sr);
    const float mix = 0.9f * shimmer;
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (shimL[(size_t) i] + shimR[(size_t) i]);
        const float up = shimShift.process (shimHp.process (m));
        shimLp += lpA * (up - shimLp);
        shimFb[(size_t) i] = std::tanh (shimLp * fbGain);
        L[i] += mix * shimL[(size_t) i];
        R[i] += mix * shimR[(size_t) i];
    }
    shimFbLen = n;
}

juce::AudioProcessorEditor* StainedGlassProcessor::createEditor() { return new StainedGlassEditor (*this); }

void StainedGlassProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("programName", getProgramName (currentProgram), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StainedGlassProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);

            // Find the sound by name; projects saved with v1.0 only stored the old list position.
            juce::String name = tree.getProperty ("programName", {}).toString();
            if (name.isEmpty())
            {
                const int old = (int) tree.getProperty ("program", 0);
                name = juce::isPositiveAndBelow (old, (int) std::size (kV1Names)) ? kV1Names[old] : "";
            }
            currentProgram = 0;
            for (int i = 0; i < getNumPrograms(); ++i)
                if (getProgramName (i) == name) { currentProgram = i; break; }

            // Controls that did not exist when the project was saved start at their defaults.
            for (auto* prm : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (! tree.getChildWithProperty ("id", rp->paramID).isValid())
                        rp->setValueNotifyingHost (rp->getDefaultValue());

            apvts.replaceState (tree);
        }
}
} // namespace sg

#ifndef SG_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new sg::StainedGlassProcessor(); }
#endif
