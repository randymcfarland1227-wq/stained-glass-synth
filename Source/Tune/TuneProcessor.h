#pragma once
// Vocal Tune: pitch correction for vocals. Set the key (or let it find the key), choose how natural
// or robotic, sing. Keeps the voice's character (formants) when it moves the pitch.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include "Tune/TuneDSP.h"

struct TunePreset
{
    const char* name;
    const char* category;
    const char* description;
    float speed, humanize, flex, vibrato, formant, shift, robot;
};

class VocalTuneProcessor : public juce::AudioProcessor
{
public:
    VocalTuneProcessor();
    ~VocalTuneProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Vocal Tune"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const std::vector<TunePreset>& presets();
    static const juce::StringArray& keyNames();
    static const juce::StringArray& scaleNames();
    static float speedToMs (float speed);
    static int latencyFor (int voice, double sr);

    // Notes the tuner lands on right now (bit 0 = C).
    uint16_t allowedNotes() const;
    // Set key and scale from the editor or "Find key".
    void setKeyAndScale (int key, int scale);
    // Turn one note on or off (switches the scale to Custom, keeping the other notes).
    void toggleNote (int pitchClass);

    juce::AudioProcessorValueTreeState state;

    // ---- shared with the editor (audio thread writes, message thread reads)
    static constexpr int kHistory = 2048;
    std::array<std::atomic<float>, kHistory> histIn {}, histOut {}, histTarget {};
    std::atomic<int> histWrite { 0 };
    std::atomic<float> nowIn { 0 }, nowOut { 0 }, nowTarget { 0 };
    std::atomic<bool> nowVoiced { false };
    std::atomic<bool> hearOriginal { false };
    std::atomic<int> presetChanges { 0 };

    // Find key: the editor sets listen=true, the audio thread gathers notes, the editor reads the guess.
    std::atomic<bool> keyListen { false };
    std::atomic<bool> keyReset { false };
    std::atomic<float> keyVocalSeconds { 0 }, keyBeatSeconds { 0 };
    std::array<std::atomic<float>, 12> keyWeights {};
    vt::KeyGuess currentKeyGuess() const;

private:
    void control (const vt::PitchDetector::Result& r);
    // Ignore background: decides whether a pitch reading is the singer, or the track and echo leaking in
    vt::PitchDetector::Result screen (const vt::PitchDetector::Result& r);
    void sideChainSample (float x);

    double sr = 48000.0;
    int currentProgram = 0;
    int hop = 128;
    double hopSec = 128.0 / 48000.0;
    int hopCount = 0;
    int currentVoice = -1, currentLatency = 0;

    vt::PitchDetector detector;
    vt::Shifter shifter;
    vt::Vocoder vocoder;
    juce::AudioBuffer<float> dryLine;   // per-channel input, delayed by the latency (for Mix and Hear original)
    int dryW = 0;

    // control state
    bool voiced = false; int unvoicedHops = 0;
    double period = 400, inMidi = 60, lastRaw[3] {}, center1 = 60, center2 = 60;
    int target = -1; double heldTime = 0;
    double corr = 0, corrPrev = 0, corrTarget = 0; int sinceHop = 0;
    double outMidi = 60, outPrev = 60, noteTime = 0, vibDepth2 = 0, phraseTime = 0; int jumpHops = 0;
    // the note the singer is holding: an average over one vibrato cycle, moved forward by its drift
    double noteCenter = 60, prevIn = 60;
    std::array<float, 192> boxIn {}, boxW {}, boxHist {}; int boxPos = 0, boxN = 0, boxHistPos = 0; double boxDrift = 0;
    // flatten: how much of the singer's own movement is replaced by the steady note (0 = all kept)
    double flat = 0, flatPrev = 0, centerPrev = 60, corrOut = 0, corrOutPrev = 0;
    std::array<double, 16> recentIn {}; int recentW = 0, recentN = 0;
    // background screening state
    struct EchoSlot { float midi = 0, db = -200; };
    std::vector<EchoSlot> echoHist; int echoPos = 0;
    bool segActive = false, echoLock = false, tailLock = false;
    float segMidi = 0, notePeakDb = -200, tailMinDb = 0, echoDb = -200, singDb = -200; int segHops = 0;
    double rangeMidi = 0, rangeSecs = 0;   // the singer's usual pitch, learned as they sing
    std::array<float, 30> levelHist {}; int levelPos = 0; float levelSlope = 0;   // how fast the level is changing
    // the correction is delayed so it lines up with the moment of the voice being shifted
    struct CorrStep { float corr = 0, center = 60, flat = 0; };
    std::vector<CorrStep> corrRing; int corrW = 0, corrDelay = 0;
    void updateCorrDelay();
    float wetMix = 0, origMix = 0, robotNow = 0;
    float c_voiced = 0, c_orig = 0, c_param = 0;
    float sMix = 1, sRobot = 0, sFormant = 0;

    // key finding (audio thread)
    std::array<double, 12> vocalHist {}, beatHist {};
    double vocalSecs = 0, beatSecs = 0;
    juce::dsp::FFT fft { 12 };
    std::vector<float> scRing, fftBuf, window;
    int scW = 0, scDec = 1, scPhase = 0, scSinceFft = 0;
    vt::Biquad scLp1, scLp2;

    std::atomic<float>* p_key {}; std::atomic<float>* p_scale {}; std::atomic<float>* p_speed {};
    std::atomic<float>* p_humanize {}; std::atomic<float>* p_flex {}; std::atomic<float>* p_vibrato {};
    std::atomic<float>* p_formant {}; std::atomic<float>* p_shift {}; std::atomic<float>* p_robot {};
    std::atomic<float>* p_mix {}; std::atomic<float>* p_voice {}; std::atomic<float>* p_focus {};
    std::array<std::atomic<float>*, 12> p_notes {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalTuneProcessor)
};
