#pragma once
// Vocal Align: put it on a double, harmony or ad-lib track, send the lead vocal to its sidechain,
// press Capture and play the part. When playback stops, the part is lined up with the lead and
// from then on plays back aligned in place, right on the track. Drag the result out as audio
// whenever you like.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <memory>
#include "Align/AlignDSP.h"

class AlignProcessor : public juce::AudioProcessor,
                       private juce::AudioProcessorValueTreeState::Listener
{
public:
    AlignProcessor();
    ~AlignProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Vocal Align"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState state;

    // ---- what the plugin is doing
    enum Phase { Idle, Armed, Recording, Aligning, Ready };
    Phase getPhase() const { return (Phase) phase.load(); }
    float alignProgress() const { return progress.load(); }
    juce::String getMessage() const;          // one plain line about the current state

    // ---- buttons (message thread)
    void pressCapture();                       // Idle/Ready: wait for play. Armed: cancel. Recording: stop and align.
    void clearTake();
    juce::File exportForDrag();                // aligned audio from the very start of the song (bar 1), as a WAV
    juce::File takeFolder() const;             // where this take's files are kept

    // ---- for the screen (message thread reads)
    struct Overview
    {
        int version = 0;
        double sr = 48000;
        juce::int64 start = 0, length = 0;     // timeline position and length of the take, in samples
        std::vector<float> guideMin, guideMax, dubMin, dubMax, alignedMin, alignedMax, shiftMs;   // one value per column
        int wordsMoved = 0;
        double avgBeforeMs = 0, avgAfterMs = 0;
        bool hasAligned = false;
    };
    Overview getOverview() const;
    int overviewVersion() const { return ovVersion.load(); }
    static constexpr int kColumns = 2400;

    std::atomic<juce::int64> playheadSample { -1 };
    std::atomic<bool> transportPlaying { false };
    std::atomic<float> guideLevel { 0 }, dubLevel { 0 };   // peak since last read (the screen resets them)
    std::atomic<bool> guideConnected { false };            // a sidechain bus is on
    std::atomic<double> recordedSeconds { 0 };

    // for tests: wait until the background work is done
    bool waitUntilIdle (int timeoutMs);

private:
    void parameterChanged (const juce::String& id, float) override;

    struct Take
    {
        juce::String id;
        double sr = 48000;
        juce::int64 start = 0;
        std::vector<float> guide;                      // mono
        std::vector<std::vector<float>> dub;           // 1 or 2 channels
        va::Result result;
    };
    struct Playback
    {
        double sr = 48000;
        juce::int64 start = 0, length = 0;
        std::vector<std::vector<float>> audio;
    };

    class Worker : public juce::Thread
    {
    public:
        explicit Worker (AlignProcessor& p) : Thread ("Vocal Align"), owner (p) {}
        void run() override;
        AlignProcessor& owner;
    };

    void drain();                                // FIFO -> capture buffers (worker thread)
    void finishCapture();                        // capture buffers -> take, then align (worker thread)
    void runAlign (bool saveFiles);              // worker thread
    void publish (const Take& t);                // make a take playable and visible
    void saveTake (const Take& t);
    bool loadTake (const juce::String& id, juce::int64 start);
    void setMessage (const juce::String& m);
    va::Settings currentSettings() const;
    static juce::File takesRoot();

    // audio thread -> worker
    static constexpr int kFifoFrames = 1 << 20;
    juce::AbstractFifo fifo { kFifoFrames };
    juce::AudioBuffer<float> fifoBuf;             // 3 channels: dub L, dub R, guide
    struct Header { juce::int64 pos; int n; };
    static constexpr int kHeaders = 1 << 14;
    juce::AbstractFifo headerFifo { kHeaders };
    std::vector<Header> headers;
    std::atomic<bool> overflow { false };
    int pendingFrames = 0;                        // frames of the current header not yet read (worker)
    juce::int64 pendingPos = 0;

    // capture (worker thread only)
    std::vector<float> capGuide, capL, capR;
    juce::int64 capStart = -1;
    int capChannels = 2;

    std::atomic<int> phase { Idle };
    std::atomic<float> progress { 0 };
    std::atomic<bool> resetCapture { false }, finishRequested { false }, realignRequested { false }, cancelAlign { false }, loadRequested { false };
    std::atomic<juce::uint32> realignAt { 0 };
    juce::String loadId; juce::int64 loadStart = 0;   // guarded by takeLock

    std::unique_ptr<Take> take;                   // worker thread owns; guarded by takeLock for reads
    juce::CriticalSection takeLock;

    std::unique_ptr<Playback> live;               // what plays back; swapped under liveLock
    juce::SpinLock liveLock;

    Overview overview;
    mutable juce::SpinLock overviewLock;
    std::atomic<int> ovVersion { 0 };

    juce::String message;
    mutable juce::SpinLock messageLock;

    std::atomic<float>* p_hear {};
    double sr = 48000.0;
    int dubChannelsSeen = 2;
    Worker worker { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlignProcessor)
};
