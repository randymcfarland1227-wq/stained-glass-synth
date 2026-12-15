#include "DrumsProcessor.h"
#include "DrumsEditor.h"

namespace sg
{
namespace
{
// Note numbers follow Ableton's Drum Rack layout (C1 = MIDI 36).
const DrumInfo kDrums[kNumDrums] = {
    { "kick",   "Kick",       36, "C1",  "Punch" },
    { "rim",    "Rim",        37, "C#1", "Click" },
    { "snare",  "Snare",      38, "D1",  "Snap" },
    { "clap",   "Clap",       39, "D#1", "Brightness" },
    { "snap",   "Finger Snap",40, "E1",  "Brightness" },
    { "chat",   "Closed Hat", 42, "F#1", "Brightness" },
    { "perc",   "Glass Perc", 45, "A1",  "Shimmer" },
    { "ohat",   "Open Hat",   46, "A#1", "Brightness" },
    { "crash",  "Crash",      49, "C#2", "Brightness" },
};

const float kSends[kNumDrums] = { 0.04f, 0.3f, 0.55f, 0.6f, 0.5f, 0.12f, 0.5f, 0.2f, 0.3f };
const float kMetalRatios[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };

struct Kit { const char* name; std::vector<std::pair<juce::String, float>> values; };

const std::vector<Kit>& kits()
{
    static const std::vector<Kit> list {
        { "Marble Club", {} },
        { "Glass Garage", {
            { "kick_decay", 0.7f }, { "kick_tone", 0.65f }, { "kick_tune", 2 },
            { "snare_tone", 0.75f }, { "snare_decay", 0.8f }, { "snare_tune", 3 },
            { "chat_tone", 0.8f }, { "chat_decay", 0.8f }, { "chat_level", 0.6f },
            { "ohat_decay", 0.7f }, { "rim_level", 0.6f }, { "room", 0.15f }, { "glue", 0.35f } } },
        { "Velvet Night", {
            { "kick_decay", 1.8f }, { "kick_tune", -3 }, { "kick_tone", 0.3f },
            { "snare_decay", 1.4f }, { "snare_tune", -2 }, { "snare_tone", 0.4f },
            { "clap_decay", 1.5f }, { "chat_tone", 0.3f }, { "ohat_tone", 0.3f },
            { "room", 0.45f }, { "room_size", 0.85f }, { "glue", 0.2f } } },
        { "Future Bounce", {
            { "kick_tone", 0.8f }, { "kick_decay", 1.1f },
            { "snare_level", 0.9f }, { "snare_decay", 1.3f }, { "snare_tone", 0.65f },
            { "clap_level", 0.7f }, { "snap_level", 0.7f },
            { "room", 0.35f }, { "room_size", 0.7f }, { "glue", 0.45f } } },
    };
    return list;
}
} // namespace

const DrumInfo& drumInfo (int index) { return kDrums[juce::jlimit (0, kNumDrums - 1, index)]; }

//==============================================================================
void DrumVoice::trigger (int newType, float velocity, const DrumSettings& s, double sampleRate, Noise& rng)
{
    declick = active ? lastOut : 0.0f; // smooth over the jump when a ringing drum is re-hit
    declickCoef = std::exp (-1.0f / (0.003f * (float) sampleRate));
    type = newType;
    sr = sampleRate;
    dtSec = (float) (1.0 / sr);
    t = 0.0f;
    vel = velocity;
    level = s.level * (0.35f + 0.65f * velocity);
    tone = s.tone;
    freqScale = semisToRatio (s.tune);
    decayScale = s.decay;
    phase1 = phase2 = phaseMod = 0.0f;
    chokeGain = 1.0f;
    noise.seed (rng.state ^ (uint32_t) (newType * 7919 + 13));
    for (auto& p : metalPhase) p = rng.uni();
    f1.reset(); f2.reset();
    send = kSends[type];
    const float fs = (float) sr;

    switch (type)
    {
        case Kick:      ampTau = 0.28f * decayScale; f1.design (2, 1500.0f, 0.7f, fs); break;
        case Rim:       ampTau = 0.012f * decayScale; f1.design (1, 3800.0f * freqScale, 2.5f, fs); break;
        case Snare:     ampTau = 0.15f * decayScale; f1.design (2, 1400.0f, 0.7f, fs); f2.design (0, 9500.0f, 0.7f, fs); break;
        case Clap:      ampTau = 0.13f * decayScale; f1.design (1, (900.0f + tone * 1600.0f) * freqScale, 1.4f, fs); f2.design (2, 500.0f, 0.7f, fs); break;
        case Snap:      ampTau = 0.03f * decayScale; f1.design (1, (1800.0f + tone * 2200.0f) * freqScale, 3.0f, fs); break;
        case ClosedHat: ampTau = 0.045f * decayScale; f1.design (2, (9500.0f - tone * 3500.0f) * freqScale, 0.8f, fs); f2.design (2, 6000.0f, 0.7f, fs); break;
        case OpenHat:   ampTau = 0.35f * decayScale; f1.design (2, (9000.0f - tone * 3500.0f) * freqScale, 0.8f, fs); f2.design (2, 5500.0f, 0.7f, fs); break;
        case Crash:     ampTau = 1.1f * decayScale; f1.design (2, (7000.0f - tone * 3000.0f) * freqScale, 0.7f, fs); f2.design (0, 15000.0f, 0.7f, fs); break;
        case Perc:      ampTau = 0.35f * decayScale; break;
        default: break;
    }
    active = true;
}

float DrumVoice::next()
{
    if (! active) return 0.0f; // (declick tail is dropped once the voice ends)
    const float fs = (float) sr;
    float out = 0.0f;
    const float amp = std::exp (-t / ampTau);

    switch (type)
    {
        case Kick:
        {
            const float f0 = 47.0f * freqScale;
            const float f = f0 * (1.0f + 5.5f * std::exp (-t / 0.032f) + 0.6f * std::exp (-t / 0.004f));
            phase1 += f / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            float body = std::sin (kTwoPi * phase1);
            const float drive = 1.0f + tone * 4.0f;
            body = std::tanh (body * drive) / std::tanh (drive);
            const float attack = std::min (1.0f, t / 0.0008f);
            const float click = f1.process (noise.next()) * std::exp (-t / 0.0035f) * (0.15f + 0.4f * tone);
            out = body * amp * attack + click;
            break;
        }
        case Rim:
        {
            phase1 += 1700.0f * freqScale / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            phase2 += 520.0f * freqScale / fs;  if (phase2 >= 1.0f) phase2 -= 1.0f;
            const float body = (std::sin (kTwoPi * phase1) * 0.6f + std::sin (kTwoPi * phase2) * 0.4f) * amp;
            const float click = f1.process (noise.next()) * std::exp (-t / 0.004f) * (0.3f + tone);
            out = (body + click) * 0.9f;
            break;
        }
        case Snare:
        {
            const float pitchDrop = 1.0f + 0.4f * std::exp (-t / 0.01f);
            phase1 += 185.0f * freqScale * pitchDrop / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            phase2 += 330.0f * freqScale * pitchDrop / fs; if (phase2 >= 1.0f) phase2 -= 1.0f;
            const float bodyEnv = std::exp (-t / (0.06f * decayScale));
            const float body = (std::sin (kTwoPi * phase1) * 0.65f + std::sin (kTwoPi * phase2) * 0.35f) * bodyEnv;
            const float nz = f2.process (f1.process (noise.next())) * amp;
            out = body * (1.0f - tone * 0.55f) + nz * (0.45f + tone * 0.9f);
            out *= std::min (1.0f, t / 0.0005f);
            break;
        }
        case Clap:
        {
            float env = 0.0f;
            const float bursts[3] = { 0.0f, 0.009f, 0.019f };
            for (float b : bursts)
                if (t >= b) env = std::max (env, std::exp (-(t - b) / 0.0045f));
            if (t >= 0.028f) env = std::max (env, std::exp (-(t - 0.028f) / ampTau));
            out = f2.process (f1.process (noise.next())) * env * 2.2f;
            break;
        }
        case Snap:
        {
            phase1 += 1900.0f * freqScale / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            const float tick = std::sin (kTwoPi * phase1) * std::exp (-t / 0.006f) * 0.4f;
            out = (f1.process (noise.next()) * 2.4f + tick) * amp * std::min (1.0f, t / 0.0006f);
            break;
        }
        case ClosedHat:
        case OpenHat:
        case Crash:
        {
            float metal = 0.0f;
            const float spread = (type == Crash ? 1.45f : 1.0f) * freqScale;
            for (size_t k = 0; k < 6; ++k)
            {
                metalPhase[k] += kMetalRatios[k] * spread / fs;
                if (metalPhase[k] >= 1.0f) metalPhase[k] -= 1.0f;
                metal += metalPhase[k] < 0.5f ? 1.0f : -1.0f;
            }
            const float nzMix = type == Crash ? 0.8f : 0.45f;
            float x = metal * (1.0f / 6.0f) * (1.0f - nzMix) + noise.next() * nzMix;
            x = f2.process (f1.process (x));
            const float attack = std::min (1.0f, t / (type == Crash ? 0.002f : 0.0004f));
            out = x * amp * attack * (type == Crash ? 1.6f : 2.0f);
            break;
        }
        case Perc:
        {
            // Two-operator FM "glass" tone.
            const float fc = 880.0f * freqScale;
            phaseMod += fc * 3.51f / fs; if (phaseMod >= 1.0f) phaseMod -= 1.0f;
            const float index = (0.8f + tone * 4.0f) * std::exp (-t / 0.09f);
            phase1 += fc / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            out = std::sin (kTwoPi * phase1 + index * std::sin (kTwoPi * phaseMod)) * amp * 0.7f * std::min (1.0f, t / 0.0005f);
            break;
        }
        default: break;
    }

    if (chokeGain < 1.0f) chokeGain *= std::exp (-1.0f / (0.004f * fs));
    t += dtSec;
    if ((amp < 0.0003f && t > 0.03f) || chokeGain < 0.0005f)
        active = false;
    const float result = out * level * chokeGain + declick;
    declick *= declickCoef;
    lastOut = result;
    return result;
}

//==============================================================================
MarbleDrumsProcessor::MarbleDrumsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MarbleDrums", createLayout())
{
    rng.seed ((uint32_t) juce::Time::getMillisecondCounter() | 1u);
}

juce::AudioProcessorValueTreeState::ParameterLayout MarbleDrumsProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; });
    auto semis = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; });
    auto times = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + "x"; });

    for (int d = 0; d < kNumDrums; ++d)
    {
        const juce::String id = kDrums[d].id, nm = kDrums[d].name;
        const float defLevel = (d == Clap || d == Rim || d == Snap) ? 0.6f : (d == Crash ? 0.45f : (d == ClosedHat || d == OpenHat) ? 0.55f : 0.8f);
        juce::NormalisableRange<float> decayRange (0.2f, 3.0f); decayRange.setSkewForCentre (1.0f);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_level", 1 }, nm + " Level", juce::NormalisableRange<float> (0, 1), defLevel, pct));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_tune", 1 }, nm + " Tune", juce::NormalisableRange<float> (-12, 12, 0.1f), 0.0f, semis));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_decay", 1 }, nm + " Length", decayRange, 1.0f, times));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_tone", 1 }, nm + " " + kDrums[d].toneLabel, juce::NormalisableRange<float> (0, 1), 0.5f, pct));
    }
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "room", 1 }, "Room Amount", juce::NormalisableRange<float> (0, 1), 0.25f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "room_size", 1 }, "Room Size", juce::NormalisableRange<float> (0, 1), 0.55f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "glue", 1 }, "Glue", juce::NormalisableRange<float> (0, 1), 0.3f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master_vol", 1 }, "Volume", juce::NormalisableRange<float> (-36, 6), -6.0f,
               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    return l;
}

int MarbleDrumsProcessor::getNumPrograms() { return (int) kits().size(); }
const juce::String MarbleDrumsProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, getNumPrograms()) ? juce::String (kits()[(size_t) i].name) : juce::String();
}

void MarbleDrumsProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, value] : kits()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

bool MarbleDrumsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && layouts.getMainInputChannelSet().isDisabled();
}

void MarbleDrumsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto& v : voices) v.active = false;
    reverb.prepare ({ sampleRate, (juce::uint32) samplesPerBlock, 2 });
    reverb.reset();
    sendBuf.setSize (2, samplesPerBlock);
}

DrumSettings MarbleDrumsProcessor::settingsFor (int d) const
{
    const juce::String id = kDrums[d].id;
    DrumSettings s;
    s.level = apvts.getRawParameterValue (id + "_level")->load();
    s.tune  = apvts.getRawParameterValue (id + "_tune")->load();
    s.decay = apvts.getRawParameterValue (id + "_decay")->load();
    s.tone  = apvts.getRawParameterValue (id + "_tone")->load();
    return s;
}

void MarbleDrumsProcessor::trigger (int d, float velocity)
{
    if (d == ClosedHat) voices[OpenHat].choke();
    voices[(size_t) d].trigger (d, velocity, settingsFor (d), sr, rng);
    recentHits.fetch_or (1u << d);
}

void MarbleDrumsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n == 0) return;
    if (sendBuf.getNumSamples() < n) sendBuf.setSize (2, n, false, false, true);
    sendBuf.clear();

    const uint32_t pads = pendingPads.exchange (0);
    for (int d = 0; d < kNumDrums; ++d)
        if (pads & (1u << d)) trigger (d, 0.85f);

    const float room = apvts.getRawParameterValue ("room")->load();
    const float glue = apvts.getRawParameterValue ("glue")->load();
    const float gain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master_vol")->load(), -36.0f);
    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = 0.3f + 0.65f * apvts.getRawParameterValue ("room_size")->load();
    rp.damping = 0.45f; rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f;
    reverb.setParameters (rp);

    float* L = buffer.getWritePointer (0);
    float* sL = sendBuf.getWritePointer (0);
    auto it = midi.cbegin();
    for (int i = 0; i < n; ++i)
    {
        while (it != midi.cend() && (*it).samplePosition <= i)
        {
            const auto m = (*it).getMessage();
            if (m.isNoteOn())
                for (int d = 0; d < kNumDrums; ++d)
                    if (kDrums[d].note == m.getNoteNumber()
                        || (d == ClosedHat && m.getNoteNumber() == 44)) // pedal hat plays the closed hat
                        trigger (d, m.getFloatVelocity());
            ++it;
        }
        float dry = 0.0f, wet = 0.0f;
        for (auto& v : voices)
            if (v.active)
            {
                const float s = v.next();
                dry += s;
                wet += s * v.send;
            }
        L[i] = dry;
        sL[i] = wet * room;
    }

    // Room: copy mono send to both channels and run the stereo reverb.
    sendBuf.copyFrom (1, 0, sendBuf, 0, 0, n);
    {
        juce::dsp::AudioBlock<float> block (sendBuf.getArrayOfWritePointers(), 2, (size_t) n);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    const float drive = 1.0f + glue * 3.0f, norm = 1.0f / std::tanh (drive);
    const int chans = buffer.getNumChannels();
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* wL = sendBuf.getReadPointer (0);
    const float* wR = sendBuf.getReadPointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float d = L[i];
        float l = d + wL[i] * 0.6f, r = d + wR[i] * 0.6f;
        if (glue > 0.001f) { l = std::tanh (l * drive) * norm; r = std::tanh (r * drive) * norm; }
        l *= gain; r *= gain;
        if (! std::isfinite (l)) l = 0; if (! std::isfinite (r)) r = 0;
        if (R != nullptr) { L[i] = juce::jlimit (-4.0f, 4.0f, l); R[i] = juce::jlimit (-4.0f, 4.0f, r); }
        else L[i] = juce::jlimit (-4.0f, 4.0f, 0.5f * (l + r));
    }
}

juce::AudioProcessorEditor* MarbleDrumsProcessor::createEditor() { return new MarbleDrumsEditor (*this); }

void MarbleDrumsProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MarbleDrumsProcessor::setStateInformation (const void* data, int sizeInBytes)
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
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new sg::MarbleDrumsProcessor(); }
#endif
