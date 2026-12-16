#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Common/DSP.h"
#include "DrumModels.h"
#include <array>
#include <atomic>

namespace sg
{
// Pads. The first nine are the version 1 pads; new pads are appended so saved projects keep working.
enum DrumId { Kick = 0, Rim, Snare, Clap, Snap, ClosedHat, Perc, OpenHat, Crash, LowTom, HighTom, Perc2, Ride, kNumDrums };

struct DrumInfo { const char* id; const char* name; int note; const char* noteName; const char* toneLabel; int family; const char* defaultModel; };
const DrumInfo& drumInfo (int index);

struct DrumSettings { float level = 0.8f, tune = 0.0f, decay = 1.0f, tone = 0.5f; int model = 0; };

// Index into drumModels() of a pad's n-th sound choice, or of a sound found by name (-1 if none).
int modelForChoice (int drum, int choice);
int choiceForModelName (int drum, const juce::String& name);

class DrumVoice
{
public:
    void trigger (int slot, float velocity, const DrumSettings& s, double sampleRate, Noise& rng, float norm, const Recipe* forced = nullptr);
    void choke() { if (active) chokeGain = std::min (chokeGain, 0.999f); }
    float next();
    bool active = false;
    float lastOut = 0.0f, declick = 0.0f, declickCoef = 0.99f;
    float send = 0.0f; // reverb send weight

private:
    float nextClassic();
    float nextRecipe();

    int type = 0;
    const Recipe* rec = nullptr;
    double sr = 48000.0;
    float t = 0.0f, dtSec = 0.0f, vel = 1.0f, level = 1.0f, tone = 0.5f, freqScale = 1.0f, decayScale = 1.0f;
    float phase1 = 0, phase2 = 0, phaseMod = 0;
    float ampTau = 0.3f;
    float chokeGain = 1.0f;
    std::array<float, 6> metalPhase {};
    Biquad f1, f2, fb, fc;
    Noise noise;

    // recipe engine state
    std::array<float, 8> mPhase {}, mEnv {}, mCoef {};
    float p1 = 0, p2 = 0, pc1 = 0, pc2 = 0, bodyDrive = 1, bodyNorm = 1;
    float noiseTauEff = 0.1f, clickEnv = 0, clickCoef = 0, toneGain = 1;
    std::array<float, 8> burstStart {};
    float holdCount = 0, holdLen = 0, held = 0, endTime = 0.03f;
    bool quiet = false;
};

class MarbleDrumsProcessor : public juce::AudioProcessor
{
public:
    MarbleDrumsProcessor();
    ~MarbleDrumsProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Drums"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String getKitCategory (int index);
    static juce::String getKitDescription (int index);
    juce::String getPadSoundName (int drum) const; // the sound a pad plays now

    // Called from the UI "play" pads; picked up on the next audio block.
    void auditionFromUI (int drum) { pendingPads.fetch_or (1u << drum); }
    // The editor's "Play groove" button: loops a short beat that suits the kit, so kits can be compared.
    std::atomic<bool> grooveRequested { false };
    std::atomic<bool> hostIsPlaying { false };
    // Bitmask of drums hit recently, for UI flashes.
    std::atomic<uint32_t> recentHits { 0 };

    juce::AudioProcessorValueTreeState apvts;

private:
    void trigger (int drum, float velocity);
    DrumSettings settingsFor (int drum) const;

    std::array<DrumVoice, kNumDrums> voices;
    std::atomic<uint32_t> pendingPads { 0 };
    Noise rng;
    double sr = 48000.0;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> sendBuf;
    int currentProgram = 0;
    bool grooveOn = false;
    int grooveStep = 0, grooveCountdown = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MarbleDrumsProcessor)
};
} // namespace sg
