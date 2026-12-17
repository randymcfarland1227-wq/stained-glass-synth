#include "Align/AlignProcessor.h"
#include "Align/AlignEditor.h"

namespace
{
juce::String pct (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String ms (float v, int)  { return juce::String (juce::roundToInt (v)) + " ms"; }

constexpr double kMaxCaptureSeconds = 15.0 * 60.0;

bool writeWav (const juce::File& f, const std::vector<std::vector<float>>& ch, double sr, int bits, juce::int64 leadingSilence = 0)
{
    if (ch.empty()) return false;
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    if (! static_cast<juce::FileOutputStream*> (os.get())->openedOk()) return false;
    juce::WavAudioFormat wav;
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels ((int) ch.size()).withBitsPerSample (bits)
                  .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                : juce::AudioFormatWriterOptions::SampleFormat::integral);
    auto w = wav.createWriterFor (os, opts);
    if (w == nullptr) return false;
    const int chunk = 1 << 15;
    std::vector<float> zeros ((size_t) chunk, 0.0f);
    std::vector<const float*> ptrs (ch.size());
    for (juce::int64 done = 0; done < leadingSilence; done += chunk)
    {
        for (auto& p : ptrs) p = zeros.data();
        if (! w->writeFromFloatArrays (ptrs.data(), (int) ptrs.size(), (int) std::min<juce::int64> (chunk, leadingSilence - done))) return false;
    }
    const int len = (int) ch[0].size();
    for (int done = 0; done < len; done += chunk)
    {
        for (size_t c = 0; c < ch.size(); ++c) ptrs[c] = ch[c].data() + done;
        if (! w->writeFromFloatArrays (ptrs.data(), (int) ptrs.size(), std::min (chunk, len - done))) return false;
    }
    return true;
}

bool readWav (const juce::File& f, std::vector<std::vector<float>>& out, double& sr)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    if (r == nullptr || r->lengthInSamples <= 0 || r->lengthInSamples > (juce::int64) (kMaxCaptureSeconds * 200000)) return false;
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    if (! r->read (&b, 0, b.getNumSamples(), 0, true, true)) return false;
    sr = r->sampleRate;
    out.assign ((size_t) b.getNumChannels(), {});
    for (int c = 0; c < b.getNumChannels(); ++c) out[(size_t) c].assign (b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    return true;
}

juce::String fmtMs (double v) { return juce::String (v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v))); }
}

juce::AudioProcessorValueTreeState::ParameterLayout AlignProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tightness", 1 }, "Tightness", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "max_shift", 1 }, "Max Move", NormalisableRange<float> (50.0f, 400.0f, 10.0f), 200.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "smoothness", 1 }, "Smoothness", NormalisableRange<float> (0.0f, 1.0f), 0.6f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "match_ends", 1 }, "Match Word Ends", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "hear", 1 }, "Hear", StringArray { "Aligned", "Original" }, 0));
    return layout;
}

AlignProcessor::AlignProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        .withInput ("Lead (sidechain)", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "VocalAlign", createLayout())
{
    p_hear = state.getRawParameterValue ("hear");
    for (auto id : { "tightness", "max_shift", "smoothness", "match_ends" }) state.addParameterListener (id, this);
    fifoBuf.setSize (3, kFifoFrames);
    headers.resize ((size_t) kHeaders);
    setMessage ("Send the lead vocal to the sidechain, press Capture, then play the part.");
    worker.startThread (juce::Thread::Priority::low);
}

AlignProcessor::~AlignProcessor()
{
    cancelAlign = true;
    worker.signalThreadShouldExit();
    worker.notify();
    worker.stopThread (8000);
    for (auto id : { "tightness", "max_shift", "smoothness", "match_ends" }) state.removeParameterListener (id, this);
}

bool AlignProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void AlignProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    dubChannelsSeen = std::max (1, getMainBusNumInputChannels());
    const juce::SpinLock::ScopedLockType lk (liveLock);
    if (live != nullptr && std::abs (live->sr - sr) > 0.5)
        setMessage ("This take was captured at " + juce::String (live->sr / 1000.0, 1) + " kHz and the song now runs at "
                    + juce::String (sr / 1000.0, 1) + " kHz. Press Capture to record it again.");
}

void AlignProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    auto main = getBusBuffer (buffer, true, 0);
    const int nCh = main.getNumChannels();
    if (nCh == 0 || n == 0) return;

    const float* guide[2] = { nullptr, nullptr };
    int guideCh = 0;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
        {
            auto side = getBusBuffer (buffer, true, 1);
            guideCh = std::min (2, side.getNumChannels());
            for (int c = 0; c < guideCh; ++c) guide[c] = side.getReadPointer (c);
        }
    guideConnected = guideCh > 0;

    juce::int64 t = -1;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto s = pos->getTimeInSamples()) t = *s;
        }
    playheadSample = t;
    transportPlaying = playing;

    // meters
    {
        float g = 0, d = 0;
        for (int i = 0; i < n; ++i)
        {
            float gv = 0;
            for (int c = 0; c < guideCh; ++c) gv += guide[c][i];
            g = std::max (g, std::abs (gv / (float) std::max (1, guideCh)));
        }
        for (int c = 0; c < nCh; ++c) d = std::max (d, main.getMagnitude (c, 0, n));
        if (g > guideLevel.load()) guideLevel = g;
        if (d > dubLevel.load()) dubLevel = d;
    }

    int ph = phase.load();
    if (ph == Armed && playing && t >= 0) { phase = Recording; ph = Recording; }
    if (ph == Recording)
    {
        if (playing && t >= 0)
        {
            if (fifo.getFreeSpace() >= n && headerFifo.getFreeSpace() >= 1)
            {
                int s1, n1, s2, n2;
                fifo.prepareToWrite (n, s1, n1, s2, n2);
                auto put = [&] (int start, int count, int offset)
                {
                    for (int i = 0; i < count; ++i)
                    {
                        const int k = offset + i;
                        float gv = 0;
                        for (int c = 0; c < guideCh; ++c) gv += guide[c][k];
                        fifoBuf.setSample (0, start + i, main.getSample (0, k));
                        fifoBuf.setSample (1, start + i, main.getSample (std::min (1, nCh - 1), k));
                        fifoBuf.setSample (2, start + i, guideCh > 0 ? gv / (float) guideCh : 0.0f);
                    }
                };
                put (s1, n1, 0);
                put (s2, n2, n1);
                fifo.finishedWrite (n1 + n2);
                int h1, hn1, h2, hn2;
                headerFifo.prepareToWrite (1, h1, hn1, h2, hn2);
                headers[(size_t) (hn1 > 0 ? h1 : h2)] = { t, n };
                headerFifo.finishedWrite (1);
                recordedSeconds = recordedSeconds.load() + n / sr;
            }
            else overflow = true;
        }
        else if (! playing && ! finishRequested.load())
        {
            finishRequested = true;
            worker.notify();
        }
        return;   // while recording you hear the part as it is
    }

    if (playing && t >= 0 && p_hear->load() < 0.5f)
    {
        const juce::SpinLock::ScopedTryLockType lk (liveLock);
        if (lk.isLocked() && live != nullptr && std::abs (live->sr - sr) < 0.5 && ! live->audio.empty())
        {
            const juce::int64 a = std::max (t, live->start), b = std::min (t + n, live->start + live->length);
            const double fade = std::max (1.0, 0.01 * sr);
            for (juce::int64 p = a; p < b; ++p)
            {
                const juce::int64 k = p - live->start;
                const double edge = (double) std::min (k, live->length - 1 - k);
                const float w = (float) std::min (1.0, (edge + 1.0) / fade);
                const int i = (int) (p - t);
                for (int c = 0; c < nCh; ++c)
                {
                    const auto& src = live->audio[(size_t) std::min (c, (int) live->audio.size() - 1)];
                    const float in = main.getSample (c, i);
                    main.setSample (c, i, in + w * (src[(size_t) k] - in));
                }
            }
        }
    }
}

// ------------------------------------------------------------------ buttons and state

void AlignProcessor::pressCapture()
{
    switch (getPhase())
    {
        case Idle:
        case Ready:
            resetCapture = true;
            recordedSeconds = 0;
            overflow = false;
            phase = Armed;
            setMessage ("Ready to capture. Start playback in Ableton and let the whole part play, then press Stop.");
            worker.notify();
            break;
        case Armed:
        {
            const juce::ScopedLock lk (takeLock);
            phase = take != nullptr && take->result.ok ? Ready : Idle;
            setMessage (take != nullptr ? "Capture cancelled. The last aligned take is still playing."
                                        : "Capture cancelled. Press Capture when you're ready.");
            break;
        }
        case Recording:
            finishRequested = true;
            worker.notify();
            break;
        case Aligning:
            break;
    }
}

void AlignProcessor::clearTake()
{
    if (getPhase() == Aligning || getPhase() == Recording) return;
    {
        const juce::ScopedLock lk (takeLock);
        take.reset();
    }
    std::unique_ptr<Playback> old;
    {
        const juce::SpinLock::ScopedLockType lk (liveLock);
        std::swap (old, live);
    }
    {
        const juce::SpinLock::ScopedLockType lk (overviewLock);
        overview = Overview();
        overview.version = ++ovVersion;
    }
    phase = Idle;
    setMessage ("Cleared. Press Capture, then play the part.");
}

juce::File AlignProcessor::takesRoot()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Vocal Align").getChildFile ("Takes");
}

juce::File AlignProcessor::takeFolder() const
{
    const juce::ScopedLock lk (takeLock);
    return take != nullptr ? takesRoot().getChildFile (take->id) : juce::File();
}

juce::File AlignProcessor::exportForDrag()
{
    std::vector<std::vector<float>> audio;
    juce::int64 start = 0;
    double rate = sr;
    juce::String id;
    {
        const juce::ScopedLock lk (takeLock);
        if (take == nullptr || ! take->result.ok) return {};
        audio = take->result.audio; start = take->start; rate = take->sr; id = take->id;
    }
    auto f = takesRoot().getChildFile (id).getChildFile ("Aligned vocal (starts at bar 1).wav");
    if (f.existsAsFile()) return f;
    return writeWav (f, audio, rate, 24, std::max<juce::int64> (0, start)) ? f : juce::File();
}

juce::String AlignProcessor::getMessage() const
{
    const juce::SpinLock::ScopedLockType lk (messageLock);
    return message;
}

void AlignProcessor::setMessage (const juce::String& m)
{
    const juce::SpinLock::ScopedLockType lk (messageLock);
    message = m;
}

AlignProcessor::Overview AlignProcessor::getOverview() const
{
    const juce::SpinLock::ScopedLockType lk (overviewLock);
    return overview;
}

va::Settings AlignProcessor::currentSettings() const
{
    va::Settings s;
    s.tightness = state.getRawParameterValue ("tightness")->load();
    s.maxShiftMs = state.getRawParameterValue ("max_shift")->load();
    s.smoothness = state.getRawParameterValue ("smoothness")->load();
    s.matchEnds = state.getRawParameterValue ("match_ends")->load() > 0.5f;
    return s;
}

void AlignProcessor::parameterChanged (const juce::String&, float)
{
    realignAt = juce::Time::getMillisecondCounter() + 400;
    realignRequested = true;
    worker.notify();
}

bool AlignProcessor::waitUntilIdle (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < end)
    {
        const int p = phase.load();
        if (p != Aligning && ! finishRequested.load() && ! loadRequested.load() && ! realignRequested.load()) return true;
        juce::Thread::sleep (10);
    }
    return false;
}

void AlignProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto s = state.copyState();
    {
        const juce::ScopedLock lk (takeLock);
        if (take != nullptr && take->result.ok)
        {
            s.setProperty ("take", take->id, nullptr);
            s.setProperty ("take_start", (juce::int64) take->start, nullptr);
        }
        else if (loadRequested.load())
        {
            s.setProperty ("take", loadId, nullptr);
            s.setProperty ("take_start", (juce::int64) loadStart, nullptr);
        }
    }
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, destData);
}

void AlignProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto s = juce::ValueTree::fromXml (*xml);
            const juce::String id = s.getProperty ("take", {}).toString();
            const juce::int64 start = (juce::int64) s.getProperty ("take_start", 0);
            state.replaceState (s);
            realignRequested = false;   // loading aligns with these settings anyway
            if (id.isNotEmpty() && id.containsOnly ("0123456789abcdefABCDEF-_"))
            {
                {
                    const juce::ScopedLock lk (takeLock);
                    loadId = id; loadStart = start;
                }
                loadRequested = true;
                worker.notify();
            }
        }
}

juce::AudioProcessorEditor* AlignProcessor::createEditor() { return new AlignEditor (*this); }

// ------------------------------------------------------------------ background work

void AlignProcessor::Worker::run()
{
    auto& p = owner;
    while (! threadShouldExit())
    {
        wait (15);
        if (threadShouldExit()) break;
        if (p.resetCapture.exchange (false))
        {
            p.capGuide.clear(); p.capL.clear(); p.capR.clear();
            p.capStart = -1;
        }
        p.drain();
        if (p.finishRequested.load())
        {
            p.drain();
            p.finishCapture();
            p.finishRequested = false;
        }
        if (p.loadRequested.load())
        {
            juce::String id; juce::int64 start;
            {
                const juce::ScopedLock lk (p.takeLock);
                id = p.loadId; start = p.loadStart;
            }
            p.loadTake (id, start);
            p.loadRequested = false;
        }
        if (p.realignRequested.load() && juce::Time::getMillisecondCounter() >= p.realignAt.load())
        {
            bool have;
            {
                const juce::ScopedLock lk (p.takeLock);
                have = p.take != nullptr;
            }
            if (have && p.getPhase() == Ready) p.runAlign (false);
            p.realignRequested = false;
        }
    }
}

void AlignProcessor::drain()
{
    const juce::int64 maxLen = (juce::int64) (kMaxCaptureSeconds * sr);
    while (pendingFrames > 0 || headerFifo.getNumReady() > 0)
    {
        if (pendingFrames == 0)
        {
            int h1, hn1, h2, hn2;
            headerFifo.prepareToRead (1, h1, hn1, h2, hn2);
            const Header h = headers[(size_t) (hn1 > 0 ? h1 : h2)];
            headerFifo.finishedRead (1);
            pendingFrames = h.n; pendingPos = h.pos;
        }
        const int avail = std::min (pendingFrames, fifo.getNumReady());
        if (avail <= 0) break;
        if (capStart < 0) capStart = pendingPos;
        if (pendingPos < capStart)   // played from earlier than where capture began: make room at the front
        {
            const auto extra = (size_t) (capStart - pendingPos);
            if ((juce::int64) (capL.size() + extra) <= maxLen)
            {
                capL.insert (capL.begin(), extra, 0.0f); capR.insert (capR.begin(), extra, 0.0f); capGuide.insert (capGuide.begin(), extra, 0.0f);
                capStart = pendingPos;
            }
        }
        const juce::int64 idx = pendingPos - capStart;
        int s1, n1, s2, n2;
        fifo.prepareToRead (avail, s1, n1, s2, n2);
        if (idx >= 0 && idx + avail <= maxLen)
        {
            const auto need = (size_t) (idx + avail);
            if (capL.size() < need) { capL.resize (need, 0.0f); capR.resize (need, 0.0f); capGuide.resize (need, 0.0f); }
            auto copy = [&] (int start, int count, juce::int64 at)
            {
                for (int i = 0; i < count; ++i)
                {
                    capL[(size_t) (at + i)] = fifoBuf.getSample (0, start + i);
                    capR[(size_t) (at + i)] = fifoBuf.getSample (1, start + i);
                    capGuide[(size_t) (at + i)] = fifoBuf.getSample (2, start + i);
                }
            };
            copy (s1, n1, idx);
            copy (s2, n2, idx + n1);
        }
        fifo.finishedRead (n1 + n2);
        pendingFrames -= avail; pendingPos += avail;
    }
}

void AlignProcessor::finishCapture()
{
    auto fail = [this] (const juce::String& why)
    {
        bool have;
        {
            const juce::ScopedLock lk (takeLock);
            have = take != nullptr && take->result.ok;
        }
        phase = have ? Ready : Idle;
        setMessage (why + (have ? " The last aligned take is still playing." : ""));
    };
    if (phase.load() != Recording && phase.load() != Armed) return;
    if (capL.empty() || capStart < 0) { fail ("Nothing was recorded. Press Capture, then start playback in Ableton."); return; }

    float gPeak = 0, dPeak = 0;
    for (auto v : capGuide) gPeak = std::max (gPeak, std::abs (v));
    for (size_t i = 0; i < capL.size(); ++i) dPeak = std::max ({ dPeak, std::abs (capL[i]), std::abs (capR[i]) });
    if (gPeak < 1e-4f)
    {
        fail ("No lead vocal came in on the sidechain. Turn on Sidechain in the plugin and pick the lead track under Audio From.");
        return;
    }
    if (dPeak < 1e-4f) { fail ("This track was silent while capturing. Put the part to align on this track."); return; }
    if (capL.size() < (size_t) (0.5 * sr)) { fail ("That was too short to line up. Capture at least a few seconds."); return; }

    auto t = std::make_unique<Take>();
    t->id = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0xffff));
    t->sr = sr;
    t->start = capStart;
    t->guide = std::move (capGuide);
    const bool stereo = dubChannelsSeen > 1;
    t->dub.push_back (std::move (capL));
    if (stereo) t->dub.push_back (std::move (capR));
    capGuide.clear(); capL.clear(); capR.clear(); capStart = -1;
    {
        const juce::ScopedLock lk (takeLock);
        take = std::move (t);
    }
    if (overflow.load()) setMessage ("The computer was too busy to keep every bit of the capture, so some gaps may be silent.");
    runAlign (true);
}

void AlignProcessor::runAlign (bool saveFiles)
{
    phase = Aligning;
    progress = 0;
    cancelAlign = false;
    setMessage ("Lining it up with the lead...");
    const auto st = currentSettings();
    std::unique_ptr<Take> t;
    {
        const juce::ScopedLock lk (takeLock);
        if (take == nullptr) { phase = Idle; return; }
        t = std::make_unique<Take> (*take);
    }
    auto r = va::align (t->guide, t->dub, t->sr, st, [this] (float f) { progress = f; return ! cancelAlign.load() && ! worker.threadShouldExit(); });
    if (! r.ok)
    {
        phase = Idle;
        setMessage ("Alignment was stopped. Press Capture to try again.");
        return;
    }
    t->result = std::move (r);
    // a re-align makes a new drag-out file
    takesRoot().getChildFile (t->id).getChildFile ("Aligned vocal (starts at bar 1).wav").deleteFile();
    publish (*t);
    if (saveFiles) saveTake (*t);
    const int words = t->result.wordsMoved;
    const double before = t->result.avgBeforeMs, after = t->result.avgAfterMs, takeRate = t->sr;
    {
        const juce::ScopedLock lk (takeLock);
        take = std::move (t);
    }
    phase = Ready;
    progress = 1;
    if (std::abs (sr - takeRate) > 0.5)
        setMessage ("Aligned, but this take was captured at " + juce::String (takeRate / 1000.0, 1) + " kHz and the song runs at "
                    + juce::String (sr / 1000.0, 1) + " kHz. Press Capture to record it again.");
    else
        setMessage ("Aligned. " + juce::String (words) + (words == 1 ? " word" : " words") + " moved; timing was off by "
                    + fmtMs (before) + " ms on average, now " + fmtMs (after) + " ms. Press play to hear it.");
}

void AlignProcessor::publish (const Take& t)
{
    auto pb = std::make_unique<Playback>();
    pb->sr = t.sr;
    pb->start = t.start;
    pb->length = t.result.audio.empty() ? 0 : (juce::int64) t.result.audio[0].size();
    pb->audio = t.result.audio;
    {
        const juce::SpinLock::ScopedLockType lk (liveLock);
        std::swap (pb, live);
    }
    pb.reset();

    Overview ov;
    ov.sr = t.sr; ov.start = t.start; ov.length = (juce::int64) t.guide.size();
    ov.wordsMoved = t.result.wordsMoved; ov.avgBeforeMs = t.result.avgBeforeMs; ov.avgAfterMs = t.result.avgAfterMs;
    ov.hasAligned = t.result.ok;
    const int C = kColumns;
    auto cols = [&] (auto get, size_t len, std::vector<float>& mn, std::vector<float>& mx)
    {
        mn.assign ((size_t) C, 0.0f); mx.assign ((size_t) C, 0.0f);
        for (int c = 0; c < C; ++c)
        {
            const size_t a = (size_t) ((double) c / C * (double) len), b = std::max (a + 1, (size_t) ((double) (c + 1) / C * (double) len));
            float lo = 0, hi = 0;
            for (size_t i = a; i < b && i < len; ++i) { const float v = get (i); lo = std::min (lo, v); hi = std::max (hi, v); }
            mn[(size_t) c] = lo; mx[(size_t) c] = hi;
        }
    };
    const size_t len = t.guide.size();
    cols ([&] (size_t i) { return t.guide[i]; }, len, ov.guideMin, ov.guideMax);
    auto monoOf = [] (const std::vector<std::vector<float>>& ch, size_t i)
    {
        float s = 0; for (auto& c : ch) s += i < c.size() ? c[i] : 0.0f;
        return s / (float) std::max<size_t> (1, ch.size());
    };
    cols ([&] (size_t i) { return monoOf (t.dub, i); }, len, ov.dubMin, ov.dubMax);
    cols ([&] (size_t i) { return monoOf (t.result.audio, i); }, len, ov.alignedMin, ov.alignedMax);
    ov.shiftMs.assign ((size_t) C, 0.0f);
    if (! t.result.shiftMs.empty())
        for (int c = 0; c < C; ++c)
        {
            const double sec = ((double) c + 0.5) / C * (double) len / t.sr;
            const int f = juce::jlimit (0, (int) t.result.shiftMs.size() - 1, (int) (sec / t.result.hopSeconds));
            ov.shiftMs[(size_t) c] = t.result.shiftMs[(size_t) f];
        }
    const juce::SpinLock::ScopedLockType lk (overviewLock);
    ov.version = ++ovVersion;
    overview = std::move (ov);
}

void AlignProcessor::saveTake (const Take& t)
{
    const auto dir = takesRoot().getChildFile (t.id);
    if (! dir.createDirectory()) return;
    writeWav (dir.getChildFile ("lead.wav"), { t.guide }, t.sr, 32);
    writeWav (dir.getChildFile ("part.wav"), t.dub, t.sr, 32);
}

bool AlignProcessor::loadTake (const juce::String& id, juce::int64 start)
{
    const auto dir = takesRoot().getChildFile (id);
    std::vector<std::vector<float>> g, d;
    double r1 = 0, r2 = 0;
    if (! readWav (dir.getChildFile ("lead.wav"), g, r1) || ! readWav (dir.getChildFile ("part.wav"), d, r2) || std::abs (r1 - r2) > 0.5)
    {
        phase = Idle;
        setMessage ("The aligned take for this track couldn't be found on this computer. Press Capture to make it again.");
        return false;
    }
    auto t = std::make_unique<Take>();
    t->id = id; t->sr = r1; t->start = start;
    t->guide = std::move (g[0]);
    t->dub = std::move (d);
    for (auto& c : t->dub) c.resize (t->guide.size(), 0.0f);
    {
        const juce::ScopedLock lk (takeLock);
        take = std::move (t);
    }
    setMessage ("Opening the saved take...");
    runAlign (false);
    return getPhase() == Ready;
}

#if ! defined (VA_NO_PLUGIN_ENTRY)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AlignProcessor(); }
#endif
