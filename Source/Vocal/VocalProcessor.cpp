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

// Every preset lands at the same loudness as the vocal you put in (Keep level), so switching never jumps.
const std::vector<VocalPreset>& VocalChainProcessor::presets()
{
    static const std::vector<VocalPreset> list {
        //  name, category, description
        //  hp   noise mud  deess  dsHz  comp  body pres  air  warm  dbl   echo time fb   space size
        { "Clean Lead", "General", "Natural polish for a lead vocal: rumble and mud out, smooth highs, a touch of room.",
            90, .20f, .40f, .50f, 6500, .45f,  0.5f, 1.5f, 2.5f, .25f, .00f, .00f, 3, .25f, .12f, .35f },
        { "Pop Lead", "General", "Bright, upfront and steady, with a short plate and a quiet dotted echo.",
           100, .25f, .50f, .60f, 7000, .65f,  0.0f, 2.5f, 4.5f, .30f, .10f, .12f, 2, .30f, .18f, .50f },
        { "Warm and Close", "General", "Soft, intimate and close to the mic. Rounder top, more body, very little space.",
            80, .30f, .30f, .55f, 6000, .55f,  1.5f, -0.5f, 1.0f, .50f, .00f, .06f, 3, .20f, .10f, .30f },
        { "Just Clean (no effects)", "General", "Clean-up, de-ess, compression and tone only. Use it with your own reverb and delay sends.",
            90, .25f, .40f, .50f, 6500, .40f,  0.5f, 1.0f, 2.0f, .15f, .00f, .00f, 3, .25f, .00f, .35f },

        { "Harmony Stack", "Harmonies", "Sits behind the lead: thinner lows, softer presence, extra de-essing and a gentle double.",
           180, .35f, .60f, .75f, 6000, .70f, -2.0f, -1.5f, 2.0f, .20f, .55f, .08f, 2, .25f, .25f, .55f },
        { "Wide Harmonies", "Harmonies", "Spreads the harmonies left and right around the lead, with more space.",
           200, .35f, .60f, .80f, 6000, .70f, -2.5f, -1.0f, 3.0f, .20f, .90f, .10f, 3, .30f, .35f, .70f },
        { "Airy Backing Pad", "Harmonies", "Turns stacked oohs and aahs into a soft, wide pad behind the song.",
           250, .40f, .70f, .85f, 5500, .75f, -3.0f, -2.0f, 4.0f, .15f, .80f, .15f, 5, .45f, .55f, .90f },

        { "Acoustic Natural", "Acoustic", "Light touch for acoustic songs: keeps the body and dynamics, small room.",
            70, .10f, .35f, .45f, 7000, .35f,  1.0f, 1.0f, 2.0f, .20f, .00f, .00f, 3, .20f, .18f, .40f },
        { "Acoustic Warm", "Acoustic", "Singer-songwriter warmth: fuller low mids, soft top, gentle echo.",
            75, .15f, .30f, .50f, 6500, .45f,  2.0f, 0.0f, 1.5f, .45f, .05f, .05f, 3, .20f, .22f, .50f },
        { "Acoustic Live Room", "Acoustic", "Clear and present with a bigger, live-sounding room.",
            80, .10f, .40f, .50f, 7000, .50f,  0.5f, 1.5f, 2.5f, .25f, .00f, .00f, 3, .20f, .30f, .60f },

        { "Future Bass Vocal", "Creative", "Bright, airy and polished, with a big space and dotted echo for drops and builds.",
           120, .30f, .55f, .70f, 7000, .75f, -1.0f, 2.5f, 6.0f, .35f, .30f, .20f, 2, .40f, .35f, .80f },
        { "Ad-libs and Throws", "Creative", "Thinner, wider and echoey, for ad-libs and end-of-line throws.",
           200, .30f, .60f, .70f, 6500, .70f, -2.0f, 2.0f, 3.0f, .50f, .40f, .35f, 4, .50f, .25f, .60f },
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
    NormalisableRange<float> hpRange (20.0f, 400.0f); hpRange.setSkewForCentre (100.0f);
    NormalisableRange<float> dsRange (3000.0f, 10000.0f); dsRange.setSkewForCentre (6000.0f);
    const NormalisableRange<float> unit (0.0f, 1.0f);

    add ("low_cut",   "Low Cut",       hpRange, 90.0f, hz);
    add ("noise",     "Noise Cleanup", unit, 0.20f, pct);
    add ("mud",       "Mud Cut",       unit, 0.40f, pct);
    add ("deess",     "De-ess",        unit, 0.50f, pct);
    add ("deess_freq","Sibilance",     dsRange, 6500.0f, hz);
    add ("compress",  "Compress",      unit, 0.45f, pct);
    add ("body",      "Body",          { -6.0f, 6.0f }, 0.5f, db1);
    add ("presence",  "Presence",      { -6.0f, 6.0f }, 1.5f, db1);
    add ("air",       "Air",           { -4.0f, 8.0f }, 2.5f, db1);
    add ("warmth",    "Warmth",        unit, 0.25f, pct);
    add ("double",    "Double",        unit, 0.0f, pct);
    add ("echo",      "Echo",          unit, 0.0f, pct);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "echo_time", 1 }, "Echo Time", echoTimeNames(), 3));
    add ("echo_fb",   "Echo Repeats",  { 0.0f, 0.85f }, 0.25f, pct);
    add ("reverb",    "Reverb",        unit, 0.12f, pct);
    add ("room",      "Room Size",     unit, 0.35f, pct);
    add ("output",    "Output",        { -12.0f, 12.0f }, 0.0f, db1);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "keep_level", 1 }, "Keep Level", true));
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
    oversampling.reset();
    oversampling.initProcessing ((size_t) kChunk);
    for (int c = 0; c < 2; ++c)
    {
        for (auto* f : { &hp1[c], &hp2[c], &mud[c], &xLo1[c], &xLo2[c], &xHi1[c], &xHi2[c], &body[c], &presence[c], &air[c] }) f->reset();
        dcX[c] = dcY[c] = 0;
    }
    latency = (int) std::round (oversampling.getLatencyInSamples()) + limiter.lookahead + 1;
    setLatencySamples (latency);
    dryDelay.setSize (2, latency + kChunk + 1);
    dryDelay.clear();
    dryW = 0;

    c_noiseAtt = msToCoef (1.0f, sr);  c_noiseRel = msToCoef (60.0f, sr);
    c_gainOpen = msToCoef (2.0f, sr);  c_gainClose = msToCoef (120.0f, sr);
    c_sibAtt = msToCoef (0.5f, sr);    c_sibRel = msToCoef (50.0f, sr);
    c_rms = msToCoef (5.0f, sr);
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
    compareMix = compare.load() ? 1.0f : 0.0f;
    for (auto* s : { &s_hp, &s_mud, &s_deessHz, &s_body, &s_presence, &s_air, &s_warmth, &s_double, &s_echo,
                     &s_echoFb, &s_space, &s_size, &s_output, &s_noise, &s_deess, &s_comp, &s_match })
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
        for (auto& f : mud) f.design (EQ::Peak, 300.0, 1.1, -6.0 * lastMud, r);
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
        for (auto& f : presence) f.design (EQ::Peak, 3500.0, 0.9, lastPres, r);
    }
    if (force || std::abs (s_air.value - lastAir) > 0.01f)
    {
        lastAir = s_air.value;
        for (auto& f : air) f.design (EQ::HighShelf, 11000.0, 0.7, lastAir, r);
    }
}

void VocalChainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    if (n == 0 || numOut == 0) return;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);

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
        processChunk (l, r, len, stereoIn);
        if (R == nullptr)
            for (int i = 0; i < len; ++i) l[i] = 0.5f * (l[i] + r[i]);
    }
    for (int c = 2; c < numOut; ++c) buffer.clear (c, 0, n);

    meterIn.store (gainToDb (peakIn));
    meterOut.store (gainToDb (peakOut));
    meterComp.store (maxComp); meterDeess.store (maxDeess); meterNoise.store (maxNoise); meterLimit.store (maxLimit);
    meterMatch.store (matchDb * s_match.value);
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
    {
        // when any sound setting changes, Keep level catches up quickly instead of over a few seconds
        float sig = 0.0f, w = 1.0f;
        for (auto* s : { &s_hp, &s_mud, &s_deessHz, &s_body, &s_presence, &s_air, &s_warmth, &s_double, &s_echo,
                         &s_echoFb, &s_space, &s_size, &s_noise, &s_deess, &s_comp })
        { sig += s->target * w; w *= 1.37f; }
        sig += p_echoTime->load() * 101.0f;
        if (lastSignature >= 0.0f && std::abs (sig - lastSignature) > 1.0e-4f * std::max (1.0f, std::abs (sig)))
            fastTrack = (int) (1.5 * sr);
        lastSignature = sig;
    }
    for (auto* s : { &s_hp, &s_mud, &s_deessHz, &s_body, &s_presence, &s_air, &s_warmth, &s_double, &s_echo,
                     &s_echoFb, &s_space, &s_size, &s_output, &s_noise, &s_deess, &s_comp, &s_match })
        s->next (c_chunk);
    updateFilters (lastHp < 0);
    reverb.setSize (s_size.value);

    // how loud the singing is: rises within about a second, falls over several seconds, so a loud
    // chorus after a soft verse is not crushed and soft lines don't get pumped up
    const float inLoud = refDb;
    const float noiseAmt = s_noise.value, deessAmt = s_deess.value, compAmt = s_comp.value;
    const float noiseThr = inLoud - lerp (42.0f, 22.0f, noiseAmt), noiseRange = lerp (6.0f, 20.0f, noiseAmt);
    const float sibT = lerp (6.0f, 16.0f, deessAmt), sibMax = lerp (4.0f, 12.0f, deessAmt);
    const float compThr = inLoud + lerp (5.0f, -10.0f, compAmt), compRatio = lerp (1.5f, 5.0f, compAmt);
    const float compSlope = 1.0f - 1.0f / compRatio, knee = 6.0f, compMax = lerp (8.0f, 14.0f, compAmt);
    const float cAtt = msToCoef (lerp (20.0f, 6.0f, compAmt), sr), cRel = msToCoef (lerp (180.0f, 90.0f, compAmt), sr);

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

        // compression, level-aware: the threshold follows how loud the vocal is, so any take behaves the same
        if (compAmt > 0.001f)
        {
            const float a = scLp2.process (scLp1.process (0.5f * (l + r)));
            compMs = c_rms * compMs + (1.0f - c_rms) * a * a;
            const float x = 10.0f * std::log10 (compMs + 1.0e-12f) + 3.0f;   // RMS to roughly peak-ish level
            const float over = x - compThr;
            float gr = 0.0f;
            if (over > knee * 0.5f) gr = over * compSlope;
            else if (over > -knee * 0.5f) { const float t = over + knee * 0.5f; gr = compSlope * t * t / (2.0f * knee); }
            gr = std::min (gr, compMax);
            compGrDb = gr > compGrDb ? gr + (compGrDb - gr) * cAtt : gr + (compGrDb - gr) * cRel;
            const float g = dbToGain (-compGrDb);
            l *= g; r *= g;
            maxComp = std::max (maxComp, compGrDb);
        }
        else compGrDb = 0.0f;

        l = air[0].process (presence[0].process (body[0].process (l)));
        r = air[1].process (presence[1].process (body[1].process (r)));

        // de-esser: splits off the hiss band (phase-matched crossover) and turns it down only while
        // an S or T is louder than it should be
        const float hl = xHi2[0].process (xHi1[0].process (l)), hr = xHi2[1].process (xHi1[1].process (r));
        const float ll = xLo2[0].process (xLo1[0].process (l)), lr = xLo2[1].process (xLo1[1].process (r));
        if (deessAmt > 0.001f)
        {
            const float band = std::max (std::abs (hl), std::abs (hr));
            const float full = std::max (std::abs (l), std::abs (r));
            deessBand = band > deessBand ? band + (deessBand - band) * c_sibAtt : band + (deessBand - band) * c_sibRel;
            deessFull = full > deessFull ? full + (deessFull - full) * c_sibAtt : full + (deessFull - full) * c_sibRel;
            const float bandDb = gainToDb (deessBand), fullDb = gainToDb (deessFull);
            float red = 0.0f;
            if (bandDb > inLoud - 35.0f)
                red = juce::jlimit (0.0f, sibMax, (bandDb - (fullDb - sibT)) * 0.8f);
            const float target = dbToGain (-red);
            deessGain = target < deessGain ? target + (deessGain - target) * c_sibAtt : target + (deessGain - target) * c_sibRel;
            maxDeess = std::max (maxDeess, -gainToDb (deessGain));
        }
        else deessGain = 1.0f;
        l = ll + deessGain * hl;
        r = lr + deessGain * hr;

        L[i] = l; R[i] = r;
    }

    // ---- stage B: warmth (tape-style saturation at 2x sample rate), always run so latency stays fixed
    {
        float* chans[2] = { L, R };
        juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
        auto up = oversampling.processSamplesUp (block);
        const float w = s_warmth.value;
        const float pre = juce::jlimit (0.25f, 16.0f, dbToGain (-18.0f - inLoud));
        const float drive = 1.0f + 2.5f * w, bias = 0.15f * w, mix = std::min (1.0f, w * 1.2f);
        const float k = drive * pre, tb = std::tanh (bias);
        if (w > 0.001f)
            for (size_t c = 0; c < up.getNumChannels(); ++c)
            {
                auto* d = up.getChannelPointer (c);
                for (size_t i = 0; i < up.getNumSamples(); ++i)
                {
                    const float x = d[i];
                    const float y = (std::tanh (k * x + bias) - tb) / k;
                    d[i] = x + mix * (y - x);
                }
            }
        oversampling.processSamplesDown (block);
    }

    // ---- stage C: double, echo, reverb, level match, output, limiter
    const float dblGain = 0.65f * s_double.value;
    const int et = juce::jlimit (0, 5, (int) std::round (p_echoTime->load()));
    const float echoSamples = (float) (kEchoBeats[et] * 60.0 / bpm * sr);
    const float echoGain = 2.0f * s_echo.value, echoFb = s_echoFb.value, revGain = 0.8f * s_space.value;
    const float outGain = dbToGain (s_output.value);
    const float dcR = 1.0f - (float) (2.0 * kPi * 12.0 / sr);
    const bool wantCompare = compare.load();

    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        // DC blocker (warmth adds a tiny offset)
        { const float y = l - dcX[0] + dcR * dcY[0]; dcX[0] = l; dcY[0] = y; l = y; }
        { const float y = r - dcX[1] + dcR * dcY[1]; dcX[1] = r; dcY[1] = y; r = y; }

        const float m = 0.5f * (l + r);
        const float am = std::abs (m);
        duckEnv = am > duckEnv ? am + (duckEnv - am) * c_duckAtt : am + (duckEnv - am) * c_duckRel;
        const float duckDb = std::min (6.0f, std::max (0.0f, gainToDb (duckEnv) - (inLoud - 10.0f)) * 0.8f);

        {
            float dl, dr; doubler.process (m, dl, dr);
            l += dblGain * dl; r += dblGain * dr;
        }
        {
            float el, er; echo.process (m, echoSamples, echoFb, el, er);
            const float g = echoGain * dbToGain (-duckDb);
            l += g * el; r += g * er;
        }
        {
            float vl, vr; reverb.process (m, vl, vr);
            const float g = revGain * dbToGain (-0.5f * duckDb);
            l += g * vl; r += g * vr;
        }

        // level match: compare loudness while singing, before and after the chain
        outMeter.push (0.5f * (l + r), gates[i]);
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
    auto set = [this] (const char* id, float v)
    {
        if (auto* param = state.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (v));
    };
    set ("low_cut", p.hp); set ("noise", p.noise); set ("mud", p.mud); set ("deess", p.deess);
    set ("deess_freq", p.deessHz); set ("compress", p.comp); set ("body", p.body); set ("presence", p.presence);
    set ("air", p.air); set ("warmth", p.warmth); set ("double", p.dbl); set ("echo", p.echo);
    set ("echo_time", (float) p.echoTime); set ("echo_fb", p.echoFb); set ("reverb", p.space); set ("room", p.size);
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
