#pragma once
// Vocal Chain: one plugin that cleans up and finishes a vocal, with level-matched presets.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include "Vocal/VocalDSP.h"

struct VocalPreset
{
    const char* name;
    const char* category;
    const char* description;
    // low cut Hz, noise, mud, de-ess, de-ess Hz, compress, body dB, presence dB, air dB, warmth,
    // double, echo, echo time index, echo repeats, reverb, room size
    float hp, noise, mud, deess, deessHz, comp, body, presence, air, warmth, dbl, echo;
    int   echoTime;
    float echoFb, space, size;
};

class VocalChainProcessor : public juce::AudioProcessor
{
public:
    VocalChainProcessor();
    ~VocalChainProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Vocal Chain"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const std::vector<VocalPreset>& presets();
    static const juce::StringArray& echoTimeNames();

    juce::AudioProcessorValueTreeState state;

    // Level meters for the editor (dB). Written on the audio thread, read on the message thread.
    std::atomic<float> meterIn { -100 }, meterOut { -100 }, meterComp { 0 }, meterDeess { 0 },
                       meterNoise { 0 }, meterMatch { 0 }, meterLimit { 0 };
    std::atomic<bool> compare { false };   // "Before": hear the untouched vocal, time-aligned
    std::atomic<int> presetChanges { 0 };

private:
    void processChunk (float* L, float* R, int n, bool stereoIn);
    void updateFilters (bool force);

    struct Smoothed { float value = 0, target = 0; bool init = false;
        void set (float t) { target = t; if (! init) { value = t; init = true; } }
        float next (float c) { value = target + (value - target) * c; return value; } };

    std::atomic<float>* p_hp {}; std::atomic<float>* p_noise {}; std::atomic<float>* p_mud {};
    std::atomic<float>* p_deess {}; std::atomic<float>* p_deessHz {}; std::atomic<float>* p_comp {};
    std::atomic<float>* p_body {}; std::atomic<float>* p_presence {}; std::atomic<float>* p_air {};
    std::atomic<float>* p_warmth {}; std::atomic<float>* p_double {}; std::atomic<float>* p_echo {};
    std::atomic<float>* p_echoTime {}; std::atomic<float>* p_echoFb {}; std::atomic<float>* p_space {};
    std::atomic<float>* p_size {}; std::atomic<float>* p_output {}; std::atomic<float>* p_match {};

    double sr = 48000.0;
    int currentProgram = 0;
    double bpm = 120.0;

    // smoothed controls (chunk rate)
    Smoothed s_hp, s_mud, s_deessHz, s_body, s_presence, s_air, s_warmth, s_double, s_echo, s_echoFb,
             s_space, s_size, s_output, s_noise, s_deess, s_comp, s_match;
    float lastHp = -1, lastMud = -1, lastDeessHz = -1, lastBody = -99, lastPres = -99, lastAir = -99;

    // per-channel filters
    vc::EQ scLp1, scLp2;   // compressor sidechain: ignores S sounds
    float lastSignature = -1.0f; int fastTrack = 0; float c_fastTrack = 0;
    float refDb = -24.0f; bool refSet = false; float c_refUp = 0, c_refDown = 0;
    vc::EQ hp1[2], hp2[2], mud[2], xLo1[2], xLo2[2], xHi1[2], xHi2[2], body[2], presence[2], air[2];   // xLo/xHi: Linkwitz-Riley split for the de-esser
    vc::LoudnessMeter inMeter, outMeter;
    vc::Doubler doubler;
    vc::Echo echo;
    vc::Reverb reverb;
    vc::Limiter limiter;
    juce::dsp::Oversampling<float> oversampling { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true };
    juce::AudioBuffer<float> dryDelay;   // input, delayed to line up with the processed sound
    int dryW = 0, latency = 0;
    float dcX[2] {}, dcY[2] {};

    // followers
    float noiseEnv = 0, noiseGain = 1, deessBand = 0, deessFull = 0, deessGain = 1,
          compMs = 0, compGrDb = 0, duckEnv = 0, matchDb = 0, compareMix = 0;
    float c_noiseAtt = 0, c_noiseRel = 0, c_gainOpen = 0, c_gainClose = 0, c_sibAtt = 0, c_sibRel = 0,
          c_rms = 0, c_compAtt = 0, c_compRel = 0, c_duckAtt = 0, c_duckRel = 0, c_match = 0, c_chunk = 0, c_compare = 0;
    float peakIn = 0, peakOut = 0, maxComp = 0, maxDeess = 0, maxNoise = 0, maxLimit = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalChainProcessor)
};
