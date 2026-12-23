#pragma once
// Harmonies: hears the note being sung and adds up to four harmony voices (3rd, 5th, 9th and more)
// in real time, in key, without warping the sample.
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "Harmonies/HarmonyDSP.h"

struct HarmonyPreset
{
    const char* name;
    const char* category;
    const char* description;
    struct V { int interval; float level, pan, tone; } v[4];
    float tune, humanize, consonants, lowCut;
    // added in 1.1; presets that leave them out get these
    float glide = 60.0f, vibrato = 0.8f, smooth = 0.7f, air = 0.5f;
    // added in 1.2
    float blend = 0.6f;
};

class HarmoniesProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int kVoices = hm::HarmonyEngine::kVoices;

    HarmoniesProcessor();
    ~HarmoniesProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Harmonies"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const std::vector<HarmonyPreset>& presets();
    static juce::String voiceId (int v, const char* what) { return "v" + juce::String (v + 1) + "_" + what; }
    static juce::String noteName (int midi);

    juce::AudioProcessorValueTreeState state;

    // For the display. Written on the audio thread, read on the message thread.
    std::atomic<int> shownNote { -1 };               // sung note, placed in the key (-1: nothing sung)
    std::atomic<float> shownPitch { 0 };             // sung pitch, MIDI with cents
    std::atomic<int> shownVoice[kVoices] { { -1 }, { -1 }, { -1 }, { -1 } };
    std::atomic<float> meterLead { -100 }, meterHarm { -100 };
    std::atomic<int> presetChanges { 0 };

    // Find key: listens to the vocal, then sets Key and Scale by itself.
    void startFindKey();
    void stopFindKey();
    bool isFindingKey() const { return findKeyWanted.load(); }
    double findKeyHeard() const { return keyHeard.load(); }
    static constexpr double kFindKeySeconds = 10.0;
    juce::String lastKeyResult;   // message thread only

private:
    void timerCallback() override;
    void readSettings();

    std::atomic<float>* p_key {}; std::atomic<float>* p_scale {};
    std::atomic<float>* p_tune {}; std::atomic<float>* p_humanize {}; std::atomic<float>* p_consonants {}; std::atomic<float>* p_focus {};
    std::atomic<float>* p_glide {}; std::atomic<float>* p_vibrato {}; std::atomic<float>* p_smooth {}; std::atomic<float>* p_air {}; std::atomic<float>* p_width {}; std::atomic<float>* p_blend {};
    std::atomic<float>* p_lead {}; std::atomic<float>* p_harm {}; std::atomic<float>* p_lowCut {};
    std::atomic<float>* p_int[kVoices] {}; std::atomic<float>* p_level[kVoices] {};
    std::atomic<float>* p_pan[kVoices] {}; std::atomic<float>* p_tone[kVoices] {};

    hm::HarmonyEngine engine;
    double sr = 48000.0;
    int currentProgram = 0;
    int latency = 0;

    // lead (dry) path, delayed to line up with the harmonies
    juce::AudioBuffer<float> dryDelay;
    int dryW = 0;
    std::vector<float> mono;
    std::array<std::vector<float>, kVoices> voiceBuf;

    // smoothed gains
    float gL[kVoices] {}, gR[kVoices] {}, leadGain = 1.0f, smoothCoef = 0.001f;
    bool gainsInit = false;
    hm::Biquad lowCut1[2], lowCut2[2];
    float lastLowCut = -1.0f;
    hm::BlendBus blendBus;

    // find key
    std::atomic<bool> findKeyWanted { false };
    std::atomic<double> keyHeard { 0 };
    std::atomic<int> keyGuess { -1 }, keyGuessMinor { 0 };
    std::atomic<bool> keyReady { false };
    bool engineListening = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmoniesProcessor)
};
