#include "SynthProcessor.h"
#include "SynthEditor.h"

namespace sg
{
namespace
{
const juce::StringArray kWaves     { "Saw", "Square", "Triangle", "Sine" };
const juce::StringArray kFilters   { "Low pass", "Band pass", "High pass" };
const juce::StringArray kLfoRates  { "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/4 triplet", "1/8 triplet", "1/16 triplet", "1/8 dotted" };
const double            kLfoBeats[] { 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 0.75 };
const juce::StringArray kLfoShapes { "Smooth (sine)", "Triangle", "Ramp down", "Square" };
const juce::StringArray kDelayTimes { "1/16", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2" };
const double            kDelayBeats[] { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };

struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

// Factory sounds. Values are in real units (seconds, Hz, dB, choice index).
const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list {
        { "Stained Glass Chords", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.45f },
            { "oscB_wave", 0 }, { "oscB_voices", 5 }, { "oscB_detune", 0.3f }, { "oscB_oct", 1 }, { "oscB_level", 0.35f },
            { "sub_level", 0.15f }, { "width", 0.9f },
            { "flt_cutoff", 7000 }, { "flt_reso", 0.15f }, { "flt_env", 0.25f },
            { "fenv_attack", 0.002f }, { "fenv_decay", 0.6f }, { "fenv_sustain", 0.3f }, { "fenv_release", 0.5f },
            { "amp_attack", 0.004f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.85f }, { "amp_release", 0.45f },
            { "fx_chorus", 0.3f }, { "fx_delay_time", 2 }, { "fx_delay_fb", 0.3f }, { "fx_delay_mix", 0.12f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.28f }, { "fx_pump", 0.75f }, { "fx_tilt", 0.25f }, { "master_vol", -8 } } },
        { "Wobble Chords", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.45f },
            { "oscB_wave", 1 }, { "oscB_voices", 5 }, { "oscB_detune", 0.3f }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "sub_level", 0.2f }, { "width", 0.9f },
            { "flt_cutoff", 4500 }, { "flt_reso", 0.25f }, { "flt_env", 0.2f },
            { "amp_attack", 0.004f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.9f }, { "amp_release", 0.35f },
            { "lfo_rate", 4 }, { "lfo_shape", 2 }, { "lfo_volume", 0.85f }, { "lfo_cutoff", 0.5f },
            { "fx_chorus", 0.25f }, { "fx_space_size", 0.65f }, { "fx_space_mix", 0.22f }, { "fx_pump", 0.5f },
            { "fx_tilt", 0.1f }, { "master_vol", -8 } } },
        { "Angel Pad", {
            { "oscA_wave", 0 }, { "oscA_voices", 7 }, { "oscA_detune", 0.3f },
            { "oscB_wave", 2 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.5f },
            { "width", 1.0f }, { "flt_cutoff", 3000 }, { "flt_reso", 0.1f }, { "flt_key", 0.5f }, { "flt_env", 0.3f },
            { "fenv_attack", 1.5f }, { "fenv_decay", 2.0f }, { "fenv_sustain", 0.5f }, { "fenv_release", 2.5f },
            { "amp_attack", 1.2f }, { "amp_decay", 1.0f }, { "amp_sustain", 0.9f }, { "amp_release", 2.5f },
            { "lfo_rate", 0 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.25f },
            { "fx_chorus", 0.5f }, { "fx_delay_time", 3 }, { "fx_delay_fb", 0.4f }, { "fx_delay_mix", 0.15f },
            { "fx_space_size", 0.9f }, { "fx_space_mix", 0.45f }, { "fx_tilt", 0.35f }, { "master_vol", -9 } } },
        { "Icy Pluck", {
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.25f },
            { "oscB_wave", 1 }, { "oscB_voices", 3 }, { "oscB_detune", 0.15f }, { "oscB_oct", 1 }, { "oscB_level", 0.4f },
            { "flt_cutoff", 600 }, { "flt_reso", 0.3f }, { "flt_env", 0.6f }, { "flt_key", 0.6f },
            { "fenv_attack", 0.001f }, { "fenv_decay", 0.22f }, { "fenv_sustain", 0.0f }, { "fenv_release", 0.2f },
            { "amp_attack", 0.001f }, { "amp_decay", 0.35f }, { "amp_sustain", 0.0f }, { "amp_release", 0.3f },
            { "fx_chorus", 0.2f }, { "fx_delay_time", 2 }, { "fx_delay_fb", 0.4f }, { "fx_delay_mix", 0.25f },
            { "fx_space_size", 0.6f }, { "fx_space_mix", 0.25f }, { "fx_pump", 0.4f }, { "fx_tilt", 0.6f }, { "master_vol", -7 } } },
        { "Glass Bell", {
            { "oscA_wave", 3 }, { "oscA_voices", 1 }, { "oscA_oct", 1 }, { "oscA_level", 0.8f },
            { "oscB_wave", 2 }, { "oscB_voices", 3 }, { "oscB_detune", 0.1f }, { "oscB_oct", 2 }, { "oscB_fine", 7 }, { "oscB_level", 0.35f },
            { "flt_cutoff", 9000 }, { "flt_reso", 0.05f },
            { "amp_attack", 0.001f }, { "amp_decay", 1.2f }, { "amp_sustain", 0.0f }, { "amp_release", 1.2f },
            { "fx_chorus", 0.2f }, { "fx_delay_time", 4 }, { "fx_delay_fb", 0.35f }, { "fx_delay_mix", 0.2f },
            { "fx_space_size", 0.8f }, { "fx_space_mix", 0.35f }, { "fx_tilt", 0.5f }, { "master_vol", -6 } } },
        { "Velvet Sub Bass", {
            { "mono", 1 }, { "glide", 0.06f }, { "vel_sens", 0.2f },
            { "oscA_wave", 3 }, { "oscA_voices", 1 }, { "oscA_level", 0.9f },
            { "oscB_wave", 2 }, { "oscB_voices", 1 }, { "oscB_level", 0.25f },
            { "flt_cutoff", 1200 }, { "flt_reso", 0.0f }, { "flt_key", 0.0f },
            { "amp_attack", 0.003f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.12f },
            { "fx_chorus", 0.0f }, { "fx_space_mix", 0.0f }, { "fx_drive", 0.15f }, { "master_vol", 0 } } },
        { "Marble Growl Bass", {
            { "mono", 1 }, { "glide", 0.04f },
            { "oscA_wave", 0 }, { "oscA_voices", 3 }, { "oscA_detune", 0.2f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_oct", -1 }, { "oscB_level", 0.5f },
            { "sub_level", 0.5f }, { "width", 0.5f },
            { "flt_cutoff", 700 }, { "flt_reso", 0.45f }, { "flt_env", 0.35f },
            { "fenv_attack", 0.002f }, { "fenv_decay", 0.3f }, { "fenv_sustain", 0.2f },
            { "amp_attack", 0.002f }, { "amp_decay", 0.3f }, { "amp_sustain", 1.0f }, { "amp_release", 0.15f },
            { "lfo_rate", 4 }, { "lfo_shape", 0 }, { "lfo_cutoff", 0.45f },
            { "fx_drive", 0.55f }, { "fx_tilt", -0.2f }, { "fx_chorus", 0.0f },
            { "fx_space_size", 0.4f }, { "fx_space_mix", 0.08f }, { "master_vol", -14 } } },
        { "Nocturne Lead", {
            { "mono", 1 }, { "glide", 0.08f },
            { "oscA_wave", 0 }, { "oscA_voices", 5 }, { "oscA_detune", 0.2f },
            { "oscB_wave", 1 }, { "oscB_voices", 3 }, { "oscB_detune", 0.15f }, { "oscB_oct", 1 }, { "oscB_level", 0.3f },
            { "flt_cutoff", 5000 }, { "flt_reso", 0.2f },
            { "amp_attack", 0.01f }, { "amp_decay", 0.3f }, { "amp_sustain", 0.8f }, { "amp_release", 0.3f },
            { "lfo_rate", 5 }, { "lfo_shape", 0 }, { "lfo_pitch", 0.15f },
            { "fx_delay_time", 2 }, { "fx_delay_fb", 0.45f }, { "fx_delay_mix", 0.25f },
            { "fx_space_size", 0.7f }, { "fx_space_mix", 0.25f }, { "master_vol", -3 } } },
        { "Chrome Supersaw", {
            { "oscA_wave", 0 }, { "oscA_voices", 9 }, { "oscA_detune", 0.6f },
            { "oscB_wave", 0 }, { "oscB_voices", 9 }, { "oscB_detune", 0.5f }, { "oscB_oct", 1 }, { "oscB_level", 0.5f },
            { "width", 1.0f }, { "flt_cutoff", 12000 },
            { "amp_attack", 0.01f }, { "amp_decay", 0.5f }, { "amp_sustain", 0.9f }, { "amp_release", 0.6f },
            { "fx_chorus", 0.2f }, { "fx_space_size", 0.75f }, { "fx_space_mix", 0.3f },
            { "fx_tilt", 0.3f }, { "fx_pump", 0.6f }, { "master_vol", -10 } } },
        { "Dusty Keys", {
            { "oscA_wave", 2 }, { "oscA_voices", 3 }, { "oscA_detune", 0.12f },
            { "oscB_wave", 1 }, { "oscB_voices", 1 }, { "oscB_oct", 1 }, { "oscB_level", 0.2f },
            { "noise_level", 0.05f },
            { "flt_cutoff", 2200 }, { "flt_env", 0.3f }, { "fenv_decay", 0.6f }, { "fenv_sustain", 0.2f },
            { "amp_attack", 0.003f }, { "amp_decay", 0.9f }, { "amp_sustain", 0.4f }, { "amp_release", 0.5f },
            { "fx_drive", 0.2f }, { "fx_tilt", -0.5f }, { "fx_chorus", 0.35f },
            { "fx_space_size", 0.5f }, { "fx_space_mix", 0.2f }, { "master_vol", -6 } } },
        { "Init (blank)", {} },
    };
    return list;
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
    filterL.reset(); filterR.reset();
    amp.kill(); fenv.kill();
}

void SynthVoice::start (int newNote, float vel, bool legato, const SynthParams& p, Noise& rng)
{
    const bool wasActive = amp.isActive();
    if (! (p.mono && p.glideSec > 0.0005f && note >= 0 && wasActive))
        currentNote = (float) newNote;
    targetNote = (float) newNote;
    note = newNote;
    gate = true;
    sustained = false;

    if (legato)
        return;

    velocity = vel;
    if (! wasActive)
    {
        // Fresh note: random unison phases for a lively supersaw, clean start for single voices.
        noise.seed (rng.state ^ (uint32_t) (newNote * 2654435761u));
        for (int u = 0; u < kMaxUnison; ++u)
        {
            oscA[(size_t) u].phase = p.voicesA > 1 ? rng.uni() : 0.0f;
            oscB[(size_t) u].phase = p.voicesB > 1 ? rng.uni() : 0.0f;
        }
        sub.phase = 0.0f;
        filterL.reset(); filterR.reset();
    }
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
    gate = false; sustained = false; note = -1;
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

    const float sr = (float) sampleRate;
    amp.setParams (p.aA, p.aD, p.aS, p.aR, sr);
    fenv.setParams (p.fA, p.fD, p.fS, p.fR, sr);
    const float velGain = 1.0f - p.velSens * (1.0f - velocity);
    const Wave wA = p.waveA, wB = p.waveB;
    const int nA = p.voicesA, nB = p.voicesB;
    const float glideCoef = (p.mono && p.glideSec > 0.0005f) ? std::exp (-1.0f / (p.glideSec * 0.35f * sr)) : 0.0f;
    const float logCut = std::log2 (p.cutoff);

    int i = 0;
    while (i < numSamples)
    {
        const int blk = std::min (16, numSamples - i);
        const float l0 = lfo[i];

        currentNote = targetNote + (currentNote - targetNote) * std::pow (glideCoef, (float) blk);
        updateUnison (p, currentNote + bendSemis + l0 * p.lfoToPitch);

        const float oct = logCut + p.envAmt * fenv.level * 6.0f + p.keyTrack * (currentNote - 60.0f) / 12.0f
                        + l0 * p.lfoToCutoff * 3.0f + modWheel * 3.0f;
        const float fc = std::exp2 (clampf (oct, 4.0f, 14.6f));
        filterL.set (fc, p.reso, sr);
        filterR.set (fc, p.reso, sr);

        for (int j = 0; j < blk; ++j)
        {
            const float a = amp.next();
            fenv.next();
            float l = 0.0f, r = 0.0f;
            for (int u = 0; u < nA; ++u)
            {
                const float s = oscA[(size_t) u].next (wA, dtA[(size_t) u]);
                l += s * gLA[(size_t) u]; r += s * gRA[(size_t) u];
            }
            for (int u = 0; u < nB; ++u)
            {
                const float s = oscB[(size_t) u].next (wB, dtB[(size_t) u]);
                l += s * gLB[(size_t) u]; r += s * gRB[(size_t) u];
            }
            const float mid = sub.next (Wave::Sine, dtSub) * p.subLevel + noise.next() * p.noiseLevel * 0.5f;
            l += mid; r += mid;
            l = filterL.process (l, p.filterMode);
            r = filterR.process (r, p.filterMode);
            const float vol = 1.0f - p.lfoToVolume * (1.0f - (lfo[i + j] + 1.0f) * 0.5f);
            const float g = a * velGain * vol * 0.3f;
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
    return l;
}

int StainedGlassProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String StainedGlassProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? juce::String (presets()[(size_t) index].name) : juce::String();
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
        float v = 0.0f;
        switch (lfoShape)
        {
            case 0:  v = std::sin (kTwoPi * ph); break;
            case 1:  v = 1.0f - 4.0f * std::abs (ph - 0.5f); v = -v; break;
            case 2:  v = 1.0f - 2.0f * ph; break;
            default: v = ph < 0.5f ? 1.0f : -1.0f; break;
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

void StainedGlassProcessor::noteOn (int note, float vel)
{
    if (params.mono)
    {
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
        heldNotes.push_back (note);
        auto& v = voices[0];
        const bool legato = v.isGateOn() && v.isActive();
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
}

void StainedGlassProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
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
}

void StainedGlassProcessor::renderVoices (float* L, float* R, int start, int num)
{
    if (num <= 0) return;
    for (auto& v : voices)
        v.render (L + start, R + start, num, params, lfoBuf.data() + start, bendSemis, modWheel);
}

void StainedGlassProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n == 0) return;

    if ((int) lfoBuf.size() < n) { lfoBuf.resize ((size_t) n); pumpBuf.resize ((size_t) n, 1.0f); }

    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    readParams();
    updateClock (n);
    fillLfo (n);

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

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, n, meta.samplePosition);
        renderVoices (L, R, pos, t - pos);
        pos = t;
        handleMidi (meta.getMessage());
    }
    renderVoices (L, R, pos, n - pos);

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

void StainedGlassProcessor::processEffects (juce::AudioBuffer<float>& buffer, int n)
{
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // Drive
    if (drive > 0.001f)
    {
        const float g = 1.0f + drive * 10.0f, norm = 1.0f / std::tanh (g), mix = std::min (1.0f, drive * 3.0f);
        for (int i = 0; i < n; ++i)
        {
            L[i] += mix * (std::tanh (g * L[i]) * norm * 0.8f - L[i]);
            R[i] += mix * (std::tanh (g * R[i]) * norm * 0.8f - R[i]);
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

    if (reverbMix > 0.001f)
        reverb.process (ctx);

    for (int i = 0; i < n; ++i)
    {
        const float g = pumpBuf[(size_t) i] * outGain.getNextValue();
        L[i] *= g; R[i] *= g;
    }
}

juce::AudioProcessorEditor* StainedGlassProcessor::createEditor() { return new StainedGlassEditor (*this); }

void StainedGlassProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StainedGlassProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
            apvts.replaceState (tree);
        }
}
} // namespace sg

#ifndef SG_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new sg::StainedGlassProcessor(); }
#endif
