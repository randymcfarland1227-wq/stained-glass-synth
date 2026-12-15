#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Common/DSP.h"
#include <array>
#include <atomic>

namespace sg
{
enum DrumId { Kick = 0, Rim, Snare, Clap, Snap, ClosedHat, Perc, OpenHat, Crash, kNumDrums };

struct DrumInfo { const char* id; const char* name; int note; const char* noteName; const char* toneLabel; };
const DrumInfo& drumInfo (int index);

struct DrumSettings { float level = 0.8f, tune = 0.0f, decay = 1.0f, tone = 0.5f; };

class DrumVoice
{
public:
    void trigger (int type, float velocity, const DrumSettings& s, double sampleRate, Noise& rng);
    void choke() { if (active) chokeGain = std::min (chokeGain, 0.999f); }
    float next();
    bool active = false;
    float lastOut = 0.0f, declick = 0.0f, declickCoef = 0.99f;
    float send = 0.0f; // reverb send weight

private:
    int type = 0;
    double sr = 48000.0;
    float t = 0.0f, dtSec = 0.0f, vel = 1.0f, level = 1.0f, tone = 0.5f, freqScale = 1.0f, decayScale = 1.0f;
    float phase1 = 0, phase2 = 0, phaseMod = 0;
    float ampTau = 0.3f;
    float chokeGain = 1.0f;
    std::array<float, 6> metalPhase {};
    Biquad f1, f2;
    Noise noise;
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
    const juce::String getName() const override { return "Marble Drums"; }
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

    // Called from the UI "play" pads; picked up on the next audio block.
    void auditionFromUI (int drum) { pendingPads.fetch_or (1u << drum); }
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MarbleDrumsProcessor)
};
} // namespace sg
