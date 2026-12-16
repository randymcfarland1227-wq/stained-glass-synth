#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Common/DSP.h"
#include <array>
#include <vector>
#include <atomic>

namespace sg
{
constexpr int kMaxUnison = 9;
constexpr int kMaxVoices = 16;

// Per-block snapshot of every parameter the voices need.
struct SynthParams
{
    Wave  waveA = Wave::Saw, waveB = Wave::Saw;
    int   voicesA = 7, voicesB = 7;
    float detuneA = 0.4f, detuneB = 0.4f;
    float transA = 0.0f, transB = 12.0f;      // semitones (octave*12 + semi + fine)
    float levelA = 0.8f, levelB = 0.5f;
    float subLevel = 0.0f, noiseLevel = 0.0f, width = 0.8f;
    float glideSec = 0.0f, velSens = 0.5f;
    bool  mono = false;
    int   filterMode = 0;
    float cutoff = 8000.0f, reso = 0.2f, envAmt = 0.0f, keyTrack = 0.3f, accent = 0.0f;
    float aA = 0.005f, aD = 0.3f, aS = 0.8f, aR = 0.3f;
    float fA = 0.005f, fD = 0.3f, fS = 0.0f, fR = 0.3f;
    float lfoToCutoff = 0.0f, lfoToVolume = 0.0f, lfoToPitch = 0.0f;
    // v2 character controls
    float pitchEnvAmt = 0.0f, pitchEnvTime = 0.08f;   // semitones, seconds
    float fmAmount = 0.0f, lfoToFm = 0.0f;
    // v4 plucked string layer (real guitar, harp and koto tones)
    float stringLevel = 0.0f, stringBright = 0.6f, stringSustain = 3.0f, stringPick = 0.18f;
};

// v5 mix stage: compressor that evens out note-to-note level and keeps peaks under control.
struct Glue
{
    float env = 0.0f, gainDb = 0.0f;
    void reset() { env = 0.0f; gainDb = 0.0f; }
    void process (float* L, float* R, int n, float amount, float sr);
};

// Factory sound list with the type each one belongs to.
struct PresetInfo
{
    juce::String name, category, description;
};
const juce::StringArray& presetCategories();

class SynthVoice
{
public:
    void prepare (double sr);
    void start (int note, float velocity, bool legato, const SynthParams& p, Noise& rng, int delaySamples = 0);
    void release();
    void kill();
    bool isActive() const { return amp.isActive(); }
    bool isGateOn() const { return gate; }
    float getLevel() const { return amp.level; }

    // lfo holds per-sample LFO values in [-1, 1]
    void render (float* L, float* R, int numSamples, const SynthParams& p,
                 const float* lfo, float bendSemis, float modWheel);
    void setVowel (float fc, float reso, float sr);

    int note = -1;
    uint64_t age = 0;
    bool sustained = false;
    int startDelay = 0;        // strum: samples of silence before this note begins
    bool begun = false;        // false until the note has actually started sounding

private:
    void updateUnison (const SynthParams& p, float pitchNote);

    double sampleRate = 48000.0;
    bool gate = false;
    float velocity = 1.0f;
    float currentNote = 60.0f, targetNote = 60.0f;
    std::array<Osc, kMaxUnison> oscA, oscB;
    Osc sub;
    SVF filterL, filterR, formL, formR;   // formL/R: second formant for the talking filter
    Envelope amp, fenv;
    float pitchEnv = 0.0f;
    Noise noise;
    // per-sub-block cached unison data
    std::array<float, kMaxUnison> dtA {}, dtB {}, gLA {}, gRA {}, gLB {}, gRB {};
    float dtSub = 0.0f;
    PluckString str;
    float artic = 1.0f;        // same-note legato: a short, smooth dip so repeated notes still speak
    int articPos = -1;
    bool pluckPending = false, pluckFresh = false;
    uint32_t pluckSeed = 1;
};

class StainedGlassProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    StainedGlassProcessor();
    ~StainedGlassProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Synths"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    static const std::vector<PresetInfo>& presetInfo();

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    std::atomic<bool> hostIsPlaying { false };   // Ableton's transport is running
    std::atomic<int> hostNoteCount { 0 };        // note-ons that came from the track (not the on-screen keyboard)
    std::function<void()> onProgramChanged; // UI hook (message thread)

private:
    void handleAsyncUpdate() override;
    void readParams();
    void handleMidi (const juce::MidiMessage& m);
    void noteOn (int note, float vel, bool allowStrum = true);
    void noteOff (int note);
    void keyDown (int note, float vel);   // MIDI and on-screen keys: go to the arpeggiator when it is on
    void keyUp (int note);
    int  nextArpEvent (int from, int to) const;
    void fireArp (int pos);
    int  pickArpNote (float& vel);
    void runShimmer (float* L, float* R, int n);
    void allNotesOff (bool hard);
    void renderVoices (float* L, float* R, int start, int num);
    void updateClock (int numSamples);
    void fillLfo (int numSamples);
    void processEffects (juce::AudioBuffer<float>& buffer, int numSamples);

    SynthParams params;
    std::array<SynthVoice, kMaxVoices> voices;
    std::vector<int> heldNotes; // mono note stack
    Noise rng;
    uint64_t ageCounter = 0;
    bool sustainPedal = false;
    float bendSemis = 0.0f, modWheel = 0.0f;
    int currentProgram = 0;
    std::atomic<int> pendingProgram { -1 };   // MIDI program change, applied on the message thread
    double lofiPhase1 = 0.0, lofiPhase2 = 0.0;
    float lofiWobble = 0.0f, lofiSemis = 0.0f;
    float lastLfoPhase = 0.0f, randomStep = 0.0f;

    double sr = 48000.0;
    Clock clock;
    uint64_t blockStartSample = 0, eventSample = 0;

    // strum: notes that arrive together start one after another, low to high
    float strumSec = 0.0f;
    uint64_t strumGroupTime = 0;
    std::vector<std::pair<int, SynthVoice*>> strumGroup;

    // arpeggiator
    int arpMode = 0, arpOctaves = 1;
    float arpGate = 0.6f;
    double arpStep = 0.25;
    std::vector<std::pair<int, float>> arpHeld;   // held keys in press order, with velocity
    bool arpRunning = false;
    double arpNextPpq = 0.0, arpOffPpq = 0.0;
    int arpPos = 0, arpSounding = -1;
    std::vector<std::pair<int, float>> arpOrder;  // scratch, reserved in prepareToPlay

    // shimmer reverb: reverb whose tail is pitched up an octave and fed back in
    float shimmer = 0.0f;
    juce::Reverb shimVerb;
    OctaveUp shimShift;
    Biquad shimHp;
    std::vector<float> shimL, shimR, shimFb;
    int shimFbLen = 0;
    float shimLp = 0.0f;

    // guitar cabinet filters for the amp and fuzz drive types
    std::array<Biquad, 2> cabHp, cabLp1, cabLp2, cabMid;
    std::vector<float> lfoBuf, pumpBuf;
    int lfoShape = 0;
    float lfoSmooth = 0.0f;
    double lfoBeats = 0.5;
    float pumpDepth = 0.0f;

    // effects
    // v5: join short gaps between bass notes, cut lows from non-bass sounds, mono low end, glue
    int bridgeLeft = 0;            // samples left before a released one-note sound really lets go
    float connectSec = 0.0f;
    float lowCut = 20.0f, lastLowCut = -1.0f, lowMono = 0.0f, lastLowMono = -1.0f, glueAmt = 0.0f;
    std::array<Biquad, 2> lowCutHp, lowCutHp2;
    Biquad sideHp, sideHp2;
    Glue glue;

    float drive = 0.0f, tilt = 0.0f, lastTilt = 999.0f;
    int driveType = 0;
    int crushCount = 0;
    float crushL = 0.0f, crushR = 0.0f, tapeL = 0.0f, tapeR = 0.0f;
    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>> lowShelf, highShelf;
    juce::dsp::Chorus<float> chorus;
    float chorusMix = 0.0f;
    juce::AudioBuffer<float> delayBuf;
    int delayWrite = 0;
    float delayFeedback = 0.3f, delayMix = 0.0f;
    double delayBeats = 0.75;
    juce::dsp::Reverb reverb;
    float reverbMix = 0.0f;
    juce::LinearSmoothedValue<float> outGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StainedGlassProcessor)
};
} // namespace sg
