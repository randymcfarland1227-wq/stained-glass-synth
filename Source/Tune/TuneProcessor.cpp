#include "Tune/TuneProcessor.h"
#include "Tune/TuneEditor.h"

namespace
{
juce::String pct (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; }

// Voice range: lowest and highest note the detector looks for, and the lowest typical note
// (sets the latency: two periods of that note).
struct VoiceRange { double minHz, maxHz, refHz; };
const VoiceRange kVoices[] = {
    { 110.0, 1400.0, 190.0 },   // High (soprano, alto, high tenor)
    {  70.0, 1000.0, 135.0 },   // Mid (tenor, baritone)
    {  48.0,  700.0,  95.0 },   // Low (bass, low baritone)
};
}

const juce::StringArray& VocalTuneProcessor::keyNames()
{
    static const juce::StringArray k { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return k;
}

const juce::StringArray& VocalTuneProcessor::scaleNames()
{
    static const juce::StringArray s { "Chromatic (every note)", "Major", "Minor", "Harmonic minor", "Major pentatonic",
                                       "Minor pentatonic", "Blues", "Dorian", "Mixolydian", "Custom (your notes)" };
    return s;
}

float VocalTuneProcessor::speedToMs (float speed)
{
    const float x = 1.0f - juce::jlimit (0.0f, 100.0f, speed) / 100.0f;
    return 400.0f * std::pow (x, 2.5f);
}

int VocalTuneProcessor::latencyFor (int voice, double rate)
{
    return (int) std::ceil (2.0 * rate / kVoices[juce::jlimit (0, 2, voice)].refHz) + 8;
}

const std::vector<TunePreset>& VocalTuneProcessor::presets()
{
    // speed, humanize, keep slides, vibrato, character (semitones), shift (semitones), robot
    static const std::vector<TunePreset> list {
        { "Natural Polish", "Natural", "Gentle, see-through tuning. Your slides, scoops and vibrato stay; the notes just land in tune.",
            52, 50, 35, 100, 0, 0, 0 },
        { "Live Tracking", "Natural", "Light tuning to sing through while you record, so you still hear and steer your own pitch.",
            45, 60, 50, 100, 0, 0, 0 },
        { "Ari Pop Polish", "Pop", "Inspired by Ariana Grande records: tight, glossy pop tuning that still sounds human. Fast runs stay clean, long notes breathe.",
            68, 40, 15, 80, 0, 0, 0 },
        { "Tight Stacks", "Pop", "For doubles and harmony stacks: every layer lands on the same pitch, so stacks sound thick instead of wobbly.",
            80, 20, 0, 40, 0, 0, 0 },
        { "Hard Tune", "Hard tune", "The classic robotic pop effect: every note snaps instantly. Set your key first for this one.",
            100, 0, 0, 0, 0, 0, 0 },
        { "The Dare Deadpan", "Hard tune", "Inspired by The Dare: flat, dry and snapped, a touch darker. Pair it with a short slap delay.",
            93, 10, 0, 0, -0.8f, 0, 0 },
        { "Instant Crush Robot", "Artist inspired", "Inspired by Daft Punk's Instant Crush: hard-snapped notes blended with a synth vocoder voice.",
            100, 0, 0, 0, -0.5f, 0, 65 },
        { "Flume Glitch Tune", "Artist inspired", "Inspired by Flume: hard-tuned with a deeper, warped voice for chops and hooks.",
            96, 0, 0, 0, -3.0f, 0, 0 },
        { "Odesza Glow", "Artist inspired", "Inspired by Odesza: smooth, airy and a little brighter, made to float over big pads and chops.",
            74, 30, 10, 50, 1.5f, 0, 0 },
        { "PinkPantheress Sped-Up", "Artist inspired", "Inspired by PinkPantheress: a lighter, younger, sped-up tone without changing your notes or timing.",
            70, 30, 10, 70, 3.5f, 0, 0 },
        { "Full Robot", "Creative", "All synth: your words played by a buzzing synth at the tuned pitch.",
            100, 0, 0, 0, 0, 0, 100 },
        { "Octave Up Chop", "Creative", "Your vocal an octave up without the chipmunk sound. For chops, drops and toplines.",
            85, 10, 0, 50, 0, 12, 0 },
        { "Octave Down Layer", "Creative", "An octave lower with a natural tone, for a deep layer under the lead.",
            85, 10, 0, 50, -1.0f, -12, 0 },
    };
    return list;
}

juce::AudioProcessorValueTreeState::ParameterLayout VocalTuneProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto addF = [&] (const char* id, const char* name, NormalisableRange<float> r, float def,
                     std::function<String (float, int)> toStr)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                        AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toStr))));
    };
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keyNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scaleNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "voice", 1 }, "Voice",
                    StringArray { "High voice", "Mid voice", "Low voice" }, 1));

    addF ("speed", "Speed", { 0.0f, 100.0f }, 52.0f, [] (float v, int)
    {
        const float ms = speedToMs (v);
        if (v >= 99.5f) return String ("Robotic, instant");
        const String num = ms < 10 ? String (ms, 1) : String (roundToInt (ms));
        const char* word = ms < 6 ? "Robotic" : ms < 30 ? "Tight" : ms < 110 ? "Natural" : "Loose";
        return String (word) + ", " + num + " ms";
    });
    addF ("humanize", "Humanize", { 0.0f, 100.0f }, 50.0f, pct);
    addF ("focus", "Ignore background", { 0.0f, 100.0f }, 50.0f, pct);
    addF ("flex", "Keep Slides", { 0.0f, 100.0f }, 35.0f, pct);
    addF ("vibrato", "Vibrato", { 0.0f, 100.0f }, 100.0f, [] (float v, int)
    {
        if (v < 0.5f) return String ("Flat");
        if (v > 99.5f) return String ("All yours");
        return String (roundToInt (v)) + "% kept";
    });
    addF ("formant", "Character", { -6.0f, 6.0f, 0.1f }, 0.0f, [] (float v, int)
    {
        if (std::abs (v) < 0.05f) return String ("Your voice");
        return (v < 0 ? "Deeper " : "Brighter ") + String (std::abs (v), 1);
    });
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "shift", 1 }, "Shift", -12, 12, 0,
                    AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
                    {
                        if (v == 0) return String ("Off");
                        if (v == 12) return String ("Octave up");
                        if (v == -12) return String ("Octave down");
                        return (v > 0 ? "+" : "") + String (v) + " semitones";
                    })));
    addF ("robot", "Robot", { 0.0f, 100.0f }, 0.0f, pct);
    addF ("mix", "Mix", { 0.0f, 100.0f }, 100.0f, pct);
    for (int i = 0; i < 12; ++i)
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "note_" + String (i), 1 },
                        "Note " + keyNames()[i], true));
    return layout;
}

VocalTuneProcessor::VocalTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Side input (beat for Find key)", juce::AudioChannelSet::stereo(), false)),
      state (*this, nullptr, "VocalTune", createLayout())
{
    p_key = state.getRawParameterValue ("key");
    p_scale = state.getRawParameterValue ("scale");
    p_speed = state.getRawParameterValue ("speed");
    p_humanize = state.getRawParameterValue ("humanize");
    p_flex = state.getRawParameterValue ("flex");
    p_vibrato = state.getRawParameterValue ("vibrato");
    p_formant = state.getRawParameterValue ("formant");
    p_shift = state.getRawParameterValue ("shift");
    p_robot = state.getRawParameterValue ("robot");
    p_mix = state.getRawParameterValue ("mix");
    p_voice = state.getRawParameterValue ("voice");
    p_focus = state.getRawParameterValue ("focus");
    for (int i = 0; i < 12; ++i) p_notes[(size_t) i] = state.getRawParameterValue ("note_" + juce::String (i));
    for (auto& a : histIn) a.store (0.0f);
    for (auto& a : histOut) a.store (0.0f);
    for (auto& a : histTarget) a.store (0.0f);
    for (auto& a : keyWeights) a.store (0.0f);
    currentLatency = latencyFor (1, 48000.0);
    setLatencySamples (currentLatency);
}

bool VocalTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void VocalTuneProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    hop = juce::jmax (16, (int) std::round (sr / 375.0));
    hopSec = hop / sr;
    detector.prepare (sr, kVoices[2].minHz);
    int bufN = 1 << 15; while (bufN < (int) (sr * 0.6)) bufN <<= 1;
    shifter.prepare (sr, bufN);
    vocoder.prepare (sr);
    currentVoice = -1;
    const int voice = (int) p_voice->load();
    currentLatency = latencyFor (voice, sr);
    setLatencySamples (currentLatency);
    dryLine.setSize (2, bufN);
    corrRing.assign ((size_t) bufN, CorrStep {}); corrW = 0;
    updateCorrDelay();
    dryLine.clear(); dryW = 0;
    voiced = false; unvoicedHops = 0; target = -1; corr = corrPrev = corrTarget = 0; sinceHop = 0; hopCount = 0;
    flat = flatPrev = corrOut = corrOutPrev = 0; boxN = 0; boxDrift = 0;
    echoHist.assign ((size_t) std::ceil (1.3 / hopSec), EchoSlot {}); echoPos = 0;
    segActive = echoLock = tailLock = false; levelHist.fill (-200.0f); levelPos = 0; levelSlope = 0; segMidi = 0; notePeakDb = -200; echoDb = -200; singDb = -200; segHops = 0;
    rangeMidi = 0; rangeSecs = 0; detector.setPreferred (0, 0, 0);
    wetMix = 0; origMix = hearOriginal.load() ? 1.0f : 0.0f;
    c_voiced = (float) (1 - std::exp (-1.0 / (0.006 * sr)));
    c_orig = (float) (1 - std::exp (-1.0 / (0.010 * sr)));
    c_param = (float) (1 - std::exp (-1.0 / (0.030 * sr)));
    sMix = p_mix->load() / 100.0f; sRobot = p_robot->load() / 100.0f; sFormant = p_formant->load();
    // side input: decimate to about 22-24 kHz, 4096-point FFT every 2048 samples
    scDec = juce::jmax (1, (int) std::round (sr / 24000.0));
    scLp1.lowPass (0.4 * sr / scDec, 0.5412, sr); scLp2.lowPass (0.4 * sr / scDec, 1.3066, sr);
    scRing.assign (4096, 0.0f); fftBuf.assign (8192, 0.0f); window.resize (4096);
    for (int i = 0; i < 4096; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / 4096.0f);
    scW = 0; scPhase = 0; scSinceFft = 0;
}

uint16_t VocalTuneProcessor::allowedNotes() const
{
    const int scale = (int) p_scale->load();
    if (scale == vt::Custom)
    {
        uint16_t m = 0;
        for (int i = 0; i < 12; ++i) if (p_notes[(size_t) i]->load() > 0.5f) m |= (uint16_t) (1u << i);
        return m == 0 ? (uint16_t) 0x0fff : m;
    }
    return vt::scaleMask ((int) p_key->load(), scale);
}

void VocalTuneProcessor::setKeyAndScale (int key, int scale)
{
    auto set = [this] (const char* id, float v)
    { if (auto* p = state.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("key", (float) key);
    set ("scale", (float) scale);
}

void VocalTuneProcessor::toggleNote (int pc)
{
    const uint16_t now = allowedNotes();
    const uint16_t next = (uint16_t) (now ^ (1u << pc));
    if ((next & 0x0fff) == 0) return;   // keep at least one note
    for (int i = 0; i < 12; ++i)
        if (auto* p = state.getParameter ("note_" + juce::String (i)))
            p->setValueNotifyingHost ((next >> i) & 1u ? 1.0f : 0.0f);
    if (auto* p = state.getParameter ("scale")) p->setValueNotifyingHost (p->convertTo0to1 ((float) vt::Custom));
}

vt::KeyGuess VocalTuneProcessor::currentKeyGuess() const
{
    std::array<double, 12> w {};
    for (int i = 0; i < 12; ++i) w[(size_t) i] = keyWeights[(size_t) i].load();
    return vt::findKey (w);
}

void VocalTuneProcessor::updateCorrDelay()
{
    // A pitch reading describes the middle of the detector's window, about half a window plus a hop ago.
    // The grain being played comes from about L minus half a grain ago.
    const double detLag = 0.5 * detector.windowSamples() + 1.5 * hop;
    int d = (int) std::lround (currentLatency - detLag - 0.5 * sr / kVoices[juce::jlimit (0, 2, currentVoice)].refHz);
    corrDelay = juce::jlimit (0, (int) corrRing.size() - 1, d);
}


// Ignore background. A vocal mic also picks up the track and the room. Three things here are not the
// singer and are left untuned (the voice passes through as recorded):
//  - anything well under the singer's usual level (bleed and room noise between phrases),
//  - a note that starts at the pitch of something sung a moment ago and much quieter (an echo),
//  - the tail after a note has died well down from its peak (reverb and echo hanging on).
// The Ignore background control sets how far under the singing each of these has to be.
vt::PitchDetector::Result VocalTuneProcessor::screen (const vt::PitchDetector::Result& r)
{
    // how fast the level is changing (dB per second, over the last ~80 ms)
    {
        const int L = (int) levelHist.size();
        const float old = levelHist[(size_t) levelPos];
        levelHist[(size_t) levelPos] = r.rmsDb; levelPos = (levelPos + 1) % L;
        levelSlope = old > -150.0f && r.rmsDb > -150.0f ? (r.rmsDb - old) / (float) (L * hopSec) : 0.0f;
    }
    const float f = juce::jlimit (0.0f, 1.0f, p_focus->load() / 100.0f);
    const int n = (int) echoHist.size();
    EchoSlot slot;
    vt::PitchDetector::Result out = r;
    if (! r.voiced)
    {
        segActive = false; echoLock = false; tailLock = false; segHops = 0;
    }
    else
    {
        const float m = (float) vt::midiFromHz (sr / r.period);
        const bool newNote = ! segActive || std::abs (m - segMidi) > 0.6f;
        const bool wasActive = segActive, wasTail = tailLock;
        // level gate against the singer's usual level (a new note has to start closer to it)
        // (a note that is already being sung may fade a long way before it's let go, as long as it fades
        // slowly like a voice does, not fast like an echo dying away)
        const float gateDb = singDb > -150 ? singDb - (30.0f - 12.0f * f) - (segActive ? (levelSlope > -70.0f ? 22.0f : 10.0f) : 0.0f) : -200.0f;
        bool sung = r.rmsDb > gateDb;
        if (newNote)
        {
            segMidi = m; segHops = 0; notePeakDb = r.rmsDb; tailLock = false; echoLock = false;
            // echo: the same note sung 0.15 to 1.2 s ago, clearly louder than this
            const float quieter = 4.0f + 8.0f * f;
            const int from = (int) std::round (0.15 / hopSec), to = std::min (n - 1, (int) std::round (1.2 / hopSec));
            // Only where the voice starts again (after a gap, or out of a note's dying tail): a note sung on
            // without a break that drifts or slips isn't an echo, even when it has grown quieter than its start.
            const bool fresh = ! wasActive || wasTail;
            for (int k = from; k <= to && sung && fresh; ++k)
            {
                const auto& h = echoHist[(size_t) ((echoPos - k + 2 * n) % n)];
                if (h.db > -150 && std::abs (h.midi - m) < 0.3f && h.db > r.rmsDb + quieter) { echoLock = true; echoDb = h.db; break; }
            }
        }
        else segMidi += 0.3f * (m - segMidi);
        segActive = true; ++segHops;
        if (echoLock && r.rmsDb > echoDb - 3.0f) echoLock = false;   // got as loud as the original: it's sung
        // tail: died well down from the note's peak (echo and reverb hanging on after the singer stopped)
        notePeakDb = std::max (notePeakDb, r.rmsDb);
        // A singer's own fade (a soft ending, a note sung quieter after its attack) is slow and stays tuned:
        // switching the tuning off in the middle of a sung note made the pitch jump back and forth. The room and
        // echo die away fast once the singer stops (tens of dB within a breath), and those are left alone.
        // Very far down from the note's peak it's left alone whatever the speed.
        const bool fastFall = levelSlope < -70.0f;
        if (! tailLock && r.rmsDb < notePeakDb - (16.0f - 8.0f * f) && (fastFall || r.rmsDb < notePeakDb - 34.0f))
        { tailLock = true; tailMinDb = r.rmsDb; }
        if (tailLock)
        {
            tailMinDb = std::min (tailMinDb, r.rmsDb);
            if (r.rmsDb > tailMinDb + 8.0f) { tailLock = false; notePeakDb = r.rmsDb; }   // swelled back up: singing again
        }
        // A note dying away: keep it tuned the way it was (switching the tuning off in the middle of a sung note
        // made the pitch jump back and forth), unless it has faded right down to the level of the room.
        if (echoLock || tailLock) sung = false;
        if (sung)
        {
            if (segHops * hopSec > 0.06) { slot.midi = m; slot.db = r.rmsDb; }
        }
        else out.voiced = false;
    }
    // The singer's level (follows the loud parts) and where their voice sits. Only the loudest
    // moments teach it, so the quieter track bleeding in can't pull it down to the bass.
    // Something much louder than anything so far (the singer coming in over the track) starts the learning again.
    if (singDb > -150 && r.rmsDb > singDb + 6.0f) { rangeSecs = 0; detector.setPreferred (0, 0, 0); }
    singDb = singDb < -150 ? r.rmsDb : singDb + (float) (1.0 - std::exp (-hopSec / (r.rmsDb > singDb ? 0.05 : 4.0))) * (r.rmsDb - singDb);
    if (r.freePeriod > 0 && r.rmsDb > singDb - 6.0f && ! echoLock && ! tailLock)
    {
        const double fm = vt::midiFromHz (sr / r.freePeriod);
        rangeSecs += hopSec;
        if (rangeSecs < 1.0) rangeMidi += (fm - rangeMidi) * hopSec / rangeSecs;   // plain average at first
        else rangeMidi += (1.0 - std::exp (-hopSec / 1.5)) * std::clamp (fm - rangeMidi, -3.0, 3.0);
        if (rangeSecs > 1.0)
        {
            const double span = 15.0 - 6.0 * f;
            detector.setPreferred (vt::hzFromMidi (rangeMidi - span), vt::hzFromMidi (rangeMidi + span), 0.45f - 0.15f * f);
        }
    }
    if (n > 0) { echoPos = (echoPos + 1) % n; echoHist[(size_t) echoPos] = slot; }
    return out;
}

// One control step (every ~2.7 ms): pick the note, work out how far to move the pitch.
void VocalTuneProcessor::control (const vt::PitchDetector::Result& rIn)
{
    const vt::PitchDetector::Result r = screen (rIn);
    const double shift = (double) p_shift->load();
    corrPrev = corr;
    if (r.voiced)
    {
        const double m = vt::midiFromHz (sr / r.period);
        if (! voiced)
        {
            lastRaw[0] = lastRaw[1] = lastRaw[2] = m;
            center1 = center2 = m;
            target = -1; heldTime = 0;
            corr = corrPrev = shift;   // a new phrase starts uncorrected, then glides in at the speed
            noteTime = 0; vibDepth2 = 0; phraseTime = 0; recentN = 0;
            boxN = 0; boxDrift = 0; noteCenter = prevIn = m; flat = 0;
        }
        lastRaw[0] = lastRaw[1]; lastRaw[1] = lastRaw[2]; lastRaw[2] = m;
        // median of three removes single-frame octave slips
        const double a = lastRaw[0], b = lastRaw[1], c = lastRaw[2];
        inMidi = std::max (std::min (a, b), std::min (std::max (a, b), c));
        period = r.period;
        voiced = true; unvoicedHops = 0;

        // slow line through the vibrato (the note the singer is aiming at). It follows quickly at the
        // start of a note (scoops) and settles to a slow line once the note is held.
        noteTime += hopSec; phraseTime += hopSec;
        // a clear jump to a new note (bigger than any vibrato) restarts the line, so runs don't smear.
        // The old note's correction doesn't carry over onto the new note: it starts from none and
        // glides in at the speed, like the start of a phrase.
        // Two ways to spot one: the pitch sits well away from the line for a moment, or it moved
        // faster over the last 32 ms than any vibrato can (a step in a fast run).
        const double vibRms = std::sqrt (vibDepth2);
        // Each false restart made the pitch dip and come back, so a held note's own movement must not count.
        const double jump = std::max (0.7, 2.4 * vibRms);
        const double away = inMidi - center2;
        const double moved = recentN >= 12 ? inMidi - recentIn[(size_t) ((recentW + 16 - 12) & 15)] : 0.0;
        // A smaller quick move also has to land nearer another note of the key than the one being held: a real
        // voice's own drift and wobble (a third of a semitone or more) must not count.
        const bool otherNote = target < 0 || vt::nearestAllowed (inMidi + shift, allowedNotes()) != target;
        const bool step = std::abs (moved) > std::max (0.35, 2.2 * vibRms) && std::abs (away) > std::max (0.3, 1.6 * vibRms)
                          && moved * away > 0 && (otherNote || std::abs (moved) > 0.6);
        recentIn[(size_t) recentW] = inMidi; recentW = (recentW + 1) & 15; recentN = std::min (recentN + 1, 16);
        if (step || std::abs (away) > jump)
        {
            if (step || ++jumpHops >= 2)
            {
                center1 = center2 = inMidi; noteTime = 0; jumpHops = 0; corr = shift;
                boxN = 0; boxDrift = 0; noteCenter = inMidi;
            }
        }
        else jumpHops = 0;
        const double fc = 3.5 + 40.0 * std::exp (-noteTime / 0.035);
        const double k = 1.0 - std::exp (-2.0 * vt::kPi * fc * hopSec);
        center1 += k * (inMidi - center1);
        center2 += k * (center1 - center2);
        const double dev = inMidi - center2;
        if (noteTime > 0.08)   // measure vibrato depth only once a note has settled (not across jumps)
            vibDepth2 += (1.0 - std::exp (-hopSec / 0.15)) * (std::min (dev * dev, 0.36) - vibDepth2);

        const double vk = p_vibrato->load() / 100.0;
        const double sel = vk * center2 + (1.0 - vk) * inMidi + shift;   // what the note choice listens to
        const uint16_t mask = allowedNotes();
        const int cand = vt::nearestAllowed (sel, mask);
        // wide vibrato near the edge between two notes shouldn't flip between them
        const double hyst = std::min (0.45, 0.12 + 0.12 * vk + 1.5 * (1.0 - vk) * std::sqrt (vibDepth2));
        const double flex = p_flex->load() / 100.0;
        const double grace = 0.15 * flex;   // Keep slides lets the scoop into each note through first
        if (phraseTime < grace)
        {
            // still scooping in: follow the nearest note freely, nothing is pulled yet
            target = cand; heldTime = 0;
        }
        else if (target < 0 || std::abs (sel - target) > 1.2
            || (cand != target && std::abs (sel - cand) + hyst < std::abs (sel - target))
            || ! (mask & (1u << (((target % 12) + 12) % 12))))
        {
            if (cand != target) { heldTime = 0; if (target >= 0) noteTime = 0; }
            target = cand;
        }
        else heldTime += hopSec;

        // Keep slides: only pull notes that are close to the target; bigger moves pass through
        double w = 1.0;
        if (flex > 0.001)
        {
            const double dist = std::abs (center2 + shift - target);
            const double outer = 1.3 - 0.95 * flex, inner = outer * 0.45;
            const double t = std::clamp ((dist - inner) / (outer - inner), 0.0, 1.0);
            w = 1.0 - t * t * (3 - 2 * t);
        }
        if (grace > 0.001)
        {
            const double t = std::clamp (phraseTime / grace, 0.0, 1.0);
            w *= t * t * (3 - 2 * t);
        }

        // The note being held, measured so the correction is a steady offset: the singer's vibrato, scoops and
        // small wobbles then ride on top exactly as sung, instead of being chased a moment late (which swings the
        // pitch back and forth). An average over one vibrato cycle (about 0.18 s) cancels the vibrato and still
        // follows a note that drifts; moments where the pitch is moving fast (a scoop, a slide) count less.
        // Humanize: once a note has been held a while, its slow drift is left alone too (higher = more).
        const double hum = p_humanize->load() / 100.0;
        const double slope = std::abs (inMidi - prevIn) / hopSec;   // semitones per second
        prevIn = inMidi;
        const double sw = 1.0 / (1.0 + (slope / 3.0) * (slope / 3.0));
        {
            const int K = (int) boxIn.size();
            const int len = std::max (1, std::min (K, (int) std::lround (0.182 / hopSec)));
            boxIn[(size_t) boxPos] = (float) inMidi; boxW[(size_t) boxPos] = (float) sw;
            boxPos = (boxPos + 1) % K; boxN = std::min (boxN + 1, len);
            double sx = 0, sww = 0;
            for (int k = 1; k <= boxN; ++k)
            {
                const int i = (boxPos - k + K) % K;
                sx += (double) boxW[(size_t) i] * boxIn[(size_t) i]; sww += boxW[(size_t) i];
            }
            const double box = sww > 1e-6 ? sx / sww : inMidi;
            // The average describes the middle of its window, so a note that is drifting would be corrected late
            // (it would sit off the note by the drift). Two averages one window apart give the drift itself,
            // with the vibrato still cancelled, and the estimate is moved forward to now.
            boxHist[(size_t) boxHistPos] = (float) box; boxHistPos = (boxHistPos + 1) % K;
            double est = box;
            if (boxN >= len && noteTime > 2.0 * len * hopSec)
            {
                const double before = boxHist[(size_t) ((boxHistPos - 1 - len + 2 * K) % K)];
                const double drift = std::clamp ((box - before) / (len * hopSec), -2.0, 2.0);   // semitones per second
                boxDrift += (1.0 - std::exp (-hopSec / 0.1)) * (drift - boxDrift);
                est = box + boxDrift * 0.5 * len * hopSec;
            }
            const double tauH = 0.3 * hum * std::clamp ((noteTime - 0.25) / 0.4, 0.0, 1.0);
            noteCenter = tauH < 1e-3 ? est : noteCenter + (1.0 - std::exp (-hopSec / tauH)) * (est - noteCenter);
        }

        // How far the note gets moved, and how much of the singer's own movement is swapped for the steady note
        // (the Vibrato control; none of it while Keep slides lets a slide through).
        corrTarget = shift + w * (target - (noteCenter + shift));
        const double flatTarget = w * (1.0 - vk);

        const double tauMs = speedToMs (p_speed->load());
        const double g = tauMs < 0.3 ? 1.0 : 1.0 - std::exp (-hopSec * 1000.0 / tauMs);
        corr += g * (corrTarget - corr);
        flat += g * (flatTarget - flat);
        corr = std::clamp (corr, -14.0, 14.0);
    }
    else if (voiced && ++unvoicedHops > 3)
    {
        voiced = false;
    }
    // what comes out: the singer's own pitch (or the steady note, by 'flat'), moved by the correction
    outPrev = outMidi; flatPrev = flat; centerPrev = noteCenter; corrOutPrev = corrOut;
    corrOut = corr;
    outMidi = (1.0 - flat) * inMidi + flat * noteCenter + corr;
    if (! voiced) { outPrev = outMidi; flatPrev = flat; centerPrev = noteCenter; corrOutPrev = corrOut; }

    // editor history
    const int w = histWrite.load (std::memory_order_relaxed);
    const bool show = voiced && unvoicedHops == 0;
    histIn[(size_t) w].store (show ? (float) inMidi : 0.0f, std::memory_order_relaxed);
    histOut[(size_t) w].store (show ? (float) outMidi : 0.0f, std::memory_order_relaxed);
    histTarget[(size_t) w].store (show ? (float) target : 0.0f, std::memory_order_relaxed);
    histWrite.store ((w + 1) % kHistory, std::memory_order_release);
    nowVoiced.store (show);
    if (show) { nowIn.store ((float) inMidi); nowOut.store ((float) outMidi); nowTarget.store ((float) target); }

    // Find key: count the notes that were held steadily
    if (keyListen.load() && show)
    {
        const double frac = std::abs (inMidi - std::round (inMidi));
        const double wt = hopSec * std::max (0.0, 1.0 - 2.5 * frac) * std::clamp (r.clarity * 1.2, 0.0, 1.0);
        const int pc = ((int) std::lround (inMidi) % 12 + 12) % 12;
        vocalHist[(size_t) pc] += wt;
        vocalSecs += hopSec;
    }
}

void VocalTuneProcessor::sideChainSample (float x)
{
    {
        const float v = scLp2.process (scLp1.process (x));
        if (++scPhase < scDec) return;
        scPhase = 0;
        scRing[(size_t) scW] = v; scW = (scW + 1) & 4095;
        if (++scSinceFft < 2048) return;
        scSinceFft = 0;
        double energy = 0;
        for (int k = 0; k < 4096; ++k)
        {
            const float s = scRing[(size_t) ((scW + k) & 4095)];
            energy += (double) s * s;
            fftBuf[(size_t) k] = s * window[(size_t) k];
        }
        std::fill (fftBuf.begin() + 4096, fftBuf.end(), 0.0f);
        if (energy / 4096.0 < 1e-6) return;   // beat silent (below -60 dB)
        fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
        const double binHz = (sr / scDec) / 4096.0;
        std::array<double, 12> frame {};
        double tot = 0;
        for (int b = (int) (100.0 / binHz); b <= (int) (2200.0 / binHz) && b < 2048; ++b)
        {
            const double f = b * binHz, mm = vt::midiFromHz (f);
            const double frac = std::abs (mm - std::round (mm));
            const double mag = fftBuf[(size_t) b];
            const double wgt = std::log1p (mag * 4.0) * std::max (0.0, 1.0 - 2.0 * frac);
            frame[(size_t) (((int) std::lround (mm) % 12 + 12) % 12)] += wgt;
            tot += wgt;
        }
        if (tot <= 0) return;
        for (int p = 0; p < 12; ++p) beatHist[(size_t) p] += frame[(size_t) p] / tot;
        beatSecs += 2048.0 * scDec / sr;
    }
}

void VocalTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto mainIn = getBusBuffer (buffer, true, 0);
    auto mainOut = getBusBuffer (buffer, false, 0);
    const int n = buffer.getNumSamples();
    const int inCh = mainIn.getNumChannels(), outCh = mainOut.getNumChannels();
    if (n == 0 || inCh == 0 || outCh == 0) return;

    const int voice = (int) p_voice->load();
    if (voice != currentVoice)
    {
        currentVoice = voice;
        detector.setRange (kVoices[voice].minHz, kVoices[voice].maxHz);
        shifter.setLatency (latencyFor (voice, sr));
        const int lat = latencyFor (voice, sr);
        if (lat != currentLatency) { currentLatency = lat; setLatencySamples (lat); }
        updateCorrDelay();
    }

    if (keyReset.exchange (false))
    {
        vocalHist.fill (0); beatHist.fill (0); vocalSecs = beatSecs = 0;
    }
    const float* scPtr[2] = { nullptr, nullptr }; int scCh = 0;
    if (keyListen.load() && getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        scCh = juce::jmin (2, sc.getNumChannels());
        for (int c = 0; c < scCh; ++c) scPtr[c] = sc.getReadPointer (c);
    }

    const float mixT = p_mix->load() / 100.0f, robotT = p_robot->load() / 100.0f, formantT = p_formant->load();
    const float origT = hearOriginal.load() ? 1.0f : 0.0f;
    const int L = currentLatency;
    const int dN = dryLine.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        float mono = 0;
        for (int c = 0; c < inCh; ++c) mono += mainIn.getReadPointer (c)[i];
        mono /= (float) inCh;
        float dryC[2];
        for (int c = 0; c < 2; ++c)
        {
            const float x = mainIn.getReadPointer (juce::jmin (c, inCh - 1))[i];
            dryLine.setSample (c, dryW, x);
            dryC[c] = dryLine.getSample (c, (dryW - L + dN) % dN);
        }
        dryW = (dryW + 1) % dN;

        if (scCh > 0)
            sideChainSample (scCh == 2 ? 0.5f * (scPtr[0][i] + scPtr[1][i]) : scPtr[0][i]);

        detector.push (mono);
        if (++hopCount >= hop)
        {
            hopCount = 0;
            control (detector.analyse());
            sinceHop = 0;
        }
        const double frac = (double) sinceHop / hop; ++sinceHop;
        {
            const double fr = std::min (1.0, frac);
            auto& cs = corrRing[(size_t) corrW];
            cs.corr = (float) (corrOutPrev + (corrOut - corrOutPrev) * fr);
            cs.center = (float) (centerPrev + (noteCenter - centerPrev) * fr);
            cs.flat = (float) (flatPrev + (flat - flatPrev) * fr);
        }
        const int cN = (int) corrRing.size();
        const CorrStep cs = corrRing[(size_t) ((corrW - corrDelay + cN) % cN)];
        corrW = (corrW + 1) % cN;
        // pitch for the robot voice (the detector's reading; the shifter itself follows the voice's real cycles)
        const double outM = (1.0 - cs.flat) * inMidi + cs.flat * cs.center + cs.corr;

        sMix += c_param * (mixT - sMix);
        sRobot += c_param * (robotT - sRobot);
        sFormant += c_param * (formantT - sFormant);

        const double outHz = vt::hzFromMidi (outM);
        const double fmt = std::pow (2.0, (double) sFormant / 12.0);
        const float shifted = shifter.process (mono, voiced, period, sr / vt::hzFromMidi (cs.center), cs.flat, cs.corr, fmt);
        const float dryMono = shifter.dry();

        // between notes (breaths, S and T sounds) the dry voice passes straight through
        const float wantWet = (voiced && shifter.lastCoverage() > 0.05f) ? 1.0f : 0.0f;
        wetMix += c_voiced * (wantWet - wetMix);
        float wet = wetMix * shifted + (1.0f - wetMix) * dryMono;
        if (sRobot > 0.001f)
        {
            const float rob = vocoder.process (wet, outHz, voiced && wetMix > 0.5f);
            wet = (1.0f - sRobot) * wet + sRobot * rob;
        }
        origMix += c_orig * (origT - origMix);
        for (int ch = 0; ch < outCh; ++ch)
        {
            const float d = dryC[juce::jmin (ch, 1)];
            const float processed = sMix * wet + (1.0f - sMix) * d;
            float y = origMix * d + (1.0f - origMix) * processed;
            if (! std::isfinite (y)) y = 0;
            mainOut.getWritePointer (ch)[i] = y;
        }
    }

    // publish Find key progress
    if (keyListen.load())
    {
        const double vs = vocalSecs, bs = beatSecs;
        keyVocalSeconds.store ((float) vs);
        keyBeatSeconds.store ((float) bs);
        double vt = 0, bt = 0;
        for (int p = 0; p < 12; ++p) { vt += vocalHist[(size_t) p]; bt += beatHist[(size_t) p]; }
        for (int p = 0; p < 12; ++p)
        {
            double w = 0;
            if (vt > 0) w += vocalHist[(size_t) p] / vt;
            if (bt > 0) w += 1.5 * beatHist[(size_t) p] / bt;   // the beat's chords say more about the key
            keyWeights[(size_t) p].store ((float) w);
        }
    }
}

int VocalTuneProcessor::getNumPrograms() { return (int) presets().size(); }

const juce::String VocalTuneProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? juce::String (presets()[(size_t) index].name) : juce::String();
}

void VocalTuneProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size())) return;
    currentProgram = index;
    const auto& p = presets()[(size_t) index];
    auto set = [this] (const char* id, float v)
    { if (auto* param = state.getParameter (id)) param->setValueNotifyingHost (param->convertTo0to1 (v)); };
    set ("speed", p.speed); set ("humanize", p.humanize); set ("flex", p.flex); set ("vibrato", p.vibrato);
    set ("formant", p.formant); set ("shift", p.shift); set ("robot", p.robot); set ("mix", 100.0f);
    ++presetChanges;
}

void VocalTuneProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto s = state.copyState();
    s.setProperty ("program", currentProgram, nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, destData);
}

void VocalTuneProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* VocalTuneProcessor::createEditor() { return new VocalTuneEditor (*this); }

#if ! defined (VT_NO_PLUGIN_ENTRY)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalTuneProcessor(); }
#endif
