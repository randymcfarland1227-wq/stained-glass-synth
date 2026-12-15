// Offline test for Vocal Chain. Builds a synthetic sung vocal (vowels, S sounds, breaths, rumble,
// room noise, a quieter phrase), runs every preset at three recording levels and checks that:
// output loudness matches input loudness, peaks stay under the ceiling, no NaNs, S sounds are tamed,
// latency is reported correctly, "Hear before" is the untouched vocal, mono works, state restores.
#include "Vocal/VocalProcessor.h"
#include "Vocal/VocalEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <cmath>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    if (! ok) { ++failures; std::cout << "  FAIL: " << what << "\n"; }
}

struct PH : juce::AudioPlayHead
{
    double bpm = 128;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setIsPlaying (true); return p; }
};

struct Vocal
{
    juce::AudioBuffer<float> audio;
    std::vector<uint8_t> voiced, sibilant;   // per-sample flags
};

// A rough sung "aah" line with S sounds before some notes.
Vocal makeVocal (double sr, double seconds, float levelDb, uint32_t seed = 1)
{
    const int N = (int) (seconds * sr);
    Vocal v; v.audio.setSize (1, N); v.audio.clear(); v.voiced.assign ((size_t) N, 0); v.sibilant.assign ((size_t) N, 0);
    auto* d = v.audio.getWritePointer (0);
    vc::EQ f1, f2, f3, sHp, sLp, sHp2;
    f1.design (vc::EQ::Peak, 800, 4, 14, sr); f2.design (vc::EQ::Peak, 1150, 5, 12, sr); f3.design (vc::EQ::Peak, 2900, 6, 9, sr);
    sHp.design (vc::EQ::HighPass, 4500, 0.7, 0, sr); sHp2.design (vc::EQ::HighPass, 4500, 0.7, 0, sr); sLp.design (vc::EQ::LowPass, 11000, 0.7, 0, sr);
    juce::Random rnd ((juce::int64) seed);
    const int melody[] = { 57, 60, 62, 64, 62, 60, 59, 57, 60, 64, 67, 64 };
    const double noteLen = 0.42, gap = 0.10, sLen = 0.09;
    double t0 = 0.3; int k = 0;
    std::vector<std::pair<int,int>> notes, esses;
    while (t0 + noteLen + sLen < seconds - 0.3)
    {
        const bool withS = (k % 3) == 1;
        if (withS) { esses.push_back ({ (int) (t0 * sr), (int) ((t0 + sLen) * sr) }); t0 += sLen; }
        notes.push_back ({ (int) (t0 * sr), (int) ((t0 + noteLen) * sr) });
        t0 += noteLen + gap; ++k;
    }
    double phase = 0;
    for (size_t ni = 0; ni < notes.size(); ++ni)
    {
        const auto [a, b] = notes[ni];
        const double f0 = 440.0 * std::pow (2.0, (melody[ni % 12] - 69) / 12.0);
        const float phraseGain = (ni / 8) % 2 == 1 ? 0.32f : 1.0f;   // every other phrase about 10 dB quieter
        for (int i = a; i < b; ++i)
        {
            const double t = (i - a) / sr;
            const double vib = std::pow (2.0, 0.3 * std::sin (2 * vc::kPi * 5.2 * t) * std::min (1.0, t * 3) / 12.0);
            phase += f0 * vib / sr; if (phase > 1) phase -= 1;
            double s = 0;
            for (int h = 1; h * f0 < 8000; ++h) s += std::sin (2 * vc::kPi * h * phase) / h;
            const double env = std::min (1.0, t / 0.03) * std::min (1.0, (b - i) / sr / 0.06);
            d[i] = (float) (s * env * phraseGain * 0.25);
            v.voiced[(size_t) i] = 1;
        }
    }
    for (int i = 0; i < N; ++i) d[i] = f3.process (f2.process (f1.process (d[i])));
    // S sounds: bright noise bursts, as loud as a bright mic picks them up
    for (auto [a, b] : esses)
        for (int i = a; i < b; ++i)
        {
            const double t = (i - a) / sr, len = (b - a) / sr;
            const float env = (float) (std::sin (vc::kPi * t / len));
            d[i] += sLp.process (sHp2.process (sHp.process (rnd.nextFloat() * 2 - 1))) * env * 0.9f;
            v.sibilant[(size_t) i] = 1;
        }
    // rumble and room noise
    for (int i = 0; i < N; ++i)
        d[i] += 0.02f * (float) std::sin (2 * vc::kPi * 45 * i / sr) + 0.0015f * (rnd.nextFloat() * 2 - 1);
    // set level: RMS over voiced samples
    double sum = 0; int cnt = 0;
    for (int i = 0; i < N; ++i) if (v.voiced[(size_t) i]) { sum += d[i] * d[i]; ++cnt; }
    const float g = vc::dbToGain (levelDb) / (float) std::sqrt (sum / std::max (1, cnt));
    for (int i = 0; i < N; ++i) d[i] *= g;
    return v;
}

juce::AudioBuffer<float> run (VocalChainProcessor& p, const juce::AudioBuffer<float>& in, double sr, int block,
                              bool randomBlocks = false, int outChannels = 2, std::function<void (int)> perBlock = {})
{
    PH ph; p.setPlayHead (&ph);
    const int inCh = in.getNumChannels();
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    const int N = in.getNumSamples();
    juce::AudioBuffer<float> out (outChannels, N);
    juce::Random rnd (7);
    juce::MidiBuffer midi;
    int pos = 0, bi = 0;
    while (pos < N)
    {
        const int n = std::min (N - pos, randomBlocks ? 1 + rnd.nextInt (block) : block);
        juce::AudioBuffer<float> buf (std::max (inCh, outChannels), n);
        buf.clear();
        for (int c = 0; c < inCh; ++c) buf.copyFrom (c, 0, in, c, pos, n);
        for (int c = inCh; c < buf.getNumChannels(); ++c)   // hosts may leave junk in unused channels
            for (int i = 0; i < n; ++i) buf.setSample (c, i, 0.5f);
        if (perBlock) perBlock (bi);
        p.processBlock (buf, midi);
        for (int c = 0; c < outChannels; ++c) out.copyFrom (c, pos, buf, c, 0, n);
        pos += n; ++bi;
    }
    return out;
}

// Loudness while singing (K-weighting approximation), over samples flagged in 'mask', from 'start'.
float loudness (const juce::AudioBuffer<float>& b, const std::vector<uint8_t>& mask, int start, int offset, double sr)
{
    vc::EQ hp, sh; hp.design (vc::EQ::HighPass, 60, 0.5, 0, sr); sh.design (vc::EQ::HighShelf, 1700, 0.7, 4, sr);
    double sum = 0; int cnt = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        float m = 0; for (int c = 0; c < b.getNumChannels(); ++c) m += b.getSample (c, i);
        m /= (float) b.getNumChannels();
        const float k = sh.process (hp.process (m));
        const int src = i - offset;
        if (i >= start && src >= 0 && src < (int) mask.size() && mask[(size_t) src]) { sum += k * k; ++cnt; }
    }
    return 10.0f * std::log10 ((float) (sum / std::max (1, cnt)) + 1.0e-12f);
}

// Energy above 5 kHz, over flagged samples.
float hfEnergy (const juce::AudioBuffer<float>& b, const std::vector<uint8_t>& mask, int start, int offset, double sr)
{
    vc::EQ hp1, hp2; hp1.design (vc::EQ::HighPass, 5000, 0.54, 0, sr); hp2.design (vc::EQ::HighPass, 5000, 1.31, 0, sr);
    double sum = 0; int cnt = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        float m = 0; for (int c = 0; c < b.getNumChannels(); ++c) m += b.getSample (c, i);
        const float h = hp2.process (hp1.process (m / (float) b.getNumChannels()));
        const int src = i - offset;
        if (i >= start && src >= 0 && src < (int) mask.size() && mask[(size_t) src]) { sum += h * h; ++cnt; }
    }
    return 10.0f * std::log10 ((float) (sum / std::max (1, cnt)) + 1.0e-12f);
}

float peakOf (const juce::AudioBuffer<float>& b, bool& finite)
{
    float pk = 0; finite = true;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v)) finite = false;
            pk = std::max (pk, std::abs (v));
        }
    return pk;
}

void setParam (VocalChainProcessor& p, const char* id, float v)
{
    auto* prm = p.state.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    if (auto os = f.createOutputStream())
        if (auto* w = wav.createWriterFor (os.get(), sr, (unsigned) b.getNumChannels(), 24, {}, 0))
        {
            os.release();
            std::unique_ptr<juce::AudioFormatWriter> writer (w);
            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile ("vocal-renders").getFullPathName());
    outDir.createDirectory();
    const double sr = 48000;
    const float ceiling = 0.8913f * 1.001f;
    const auto& presets = VocalChainProcessor::presets();

    // ---- every preset, three recording levels
    std::cout << "Presets (output minus input loudness, peak, compression, de-ess):\n";
    for (float level : { -32.0f, -20.0f, -12.0f })
    {
        auto vocal = makeVocal (sr, 16.0, level);
        juce::AudioBuffer<float> stereoIn (2, vocal.audio.getNumSamples());
        stereoIn.copyFrom (0, 0, vocal.audio, 0, 0, vocal.audio.getNumSamples());
        stereoIn.copyFrom (1, 0, vocal.audio, 0, 0, vocal.audio.getNumSamples());
        const int start = (int) (5.0 * sr);
        const float inLoud = loudness (stereoIn, vocal.voiced, start, 0, sr);
        std::vector<float> outs;
        for (int pi = 0; pi < (int) presets.size(); ++pi)
        {
            VocalChainProcessor p;
            p.setCurrentProgram (pi);
            float maxComp = 0, maxDeess = 0; double sumComp = 0; int nComp = 0;
            auto out = run (p, stereoIn, sr, 512, false, 2, [&] (int b)
            {
                if (b == 0) return;
                maxComp = std::max (maxComp, p.meterComp.load()); maxDeess = std::max (maxDeess, p.meterDeess.load());
                if (b * 512 > (int) (5 * sr) && vocal.voiced[(size_t) ((b - 1) * 512)]) { sumComp += p.meterComp.load(); ++nComp; }
            });
            const float avgComp = (float) (sumComp / std::max (1, nComp));
            bool finite; const float pk = peakOf (out, finite);
            const float outLoud = loudness (out, vocal.voiced, start, p.getLatencySamples(), sr);
            outs.push_back (outLoud);
            std::cout << "  " << juce::String (level, 0) << " dB in | " << juce::String (presets[(size_t) pi].name).paddedRight (' ', 24)
                      << " diff " << juce::String (outLoud - inLoud, 2) << " dB, peak " << juce::String (vc::gainToDb (pk), 1)
                      << " dBFS, comp avg " << juce::String (avgComp, 1) << " max " << juce::String (maxComp, 1) << ", match " << juce::String (p.meterMatch.load(), 1) << ", de-ess " << juce::String (maxDeess, 1) << "\n";
            check (finite, "finite output");
            check (pk <= ceiling, "peak under ceiling");
            check (std::abs (outLoud - inLoud) < 1.5f, "loudness matches input");
            if (std::abs (level + 20.0f) < 0.1f && pi < 3)
                writeWav (out, outDir.getChildFile (juce::String ("preset-") + juce::String (pi) + ".wav"), sr);
        }
        if (std::abs (level + 20.0f) < 0.1f) writeWav (stereoIn, outDir.getChildFile ("input.wav"), sr);
        const auto mm = std::minmax_element (outs.begin(), outs.end());
        std::cout << "  spread across presets: " << juce::String (*mm.second - *mm.first, 2) << " dB\n";
        check (*mm.second - *mm.first < 2.0f, "presets land at the same level");
    }

    if (std::getenv ("VC_CAL"))
    {
        auto vocal = makeVocal (sr, 8.0, -20.0f);
        juce::AudioBuffer<float> in (2, vocal.audio.getNumSamples());
        in.copyFrom (0, 0, vocal.audio, 0, 0, in.getNumSamples()); in.copyFrom (1, 0, vocal.audio, 0, 0, in.getNumSamples());
        std::vector<uint8_t> all (vocal.voiced.size(), 1);
        auto meas = [&] (const char* id, float v, float size)
        {
            VocalChainProcessor p;
            for (auto pid : { "noise", "mud", "deess", "compress", "body", "presence", "air", "warmth", "double", "echo", "reverb" }) setParam (p, pid, 0.0f);
            setParam (p, "keep_level", 0.0f); setParam (p, "low_cut", 20.0f); setParam (p, "room", size);
            if (id) setParam (p, id, v);
            auto out = run (p, in, sr, 512);
            return loudness (out, all, (int) sr, 0, sr);
        };
        const float base = meas (nullptr, 0, 0.5f);
        for (float sz : { 0.1f, 0.5f, 0.9f })
            for (float v : { 0.2f, 0.5f, 1.0f })
                std::cout << "reverb " << v << " size " << sz << ": +" << juce::String (meas ("reverb", v, sz) - base, 2) << " dB\n";
        for (float v : { 0.2f, 0.5f, 1.0f }) std::cout << "echo " << v << ": +" << juce::String (meas ("echo", v, 0.5f) - base, 2) << " dB\n";
        for (float v : { 0.5f, 1.0f }) std::cout << "double " << v << ": +" << juce::String (meas ("double", v, 0.5f) - base, 2) << " dB\n";
        return 0;
    }

    // ---- switching presets while playing: the level settles within about a second
    {
        auto vocal = makeVocal (sr, 14.0, -20.0f, 5);
        juce::AudioBuffer<float> in (2, vocal.audio.getNumSamples());
        in.copyFrom (0, 0, vocal.audio, 0, 0, in.getNumSamples()); in.copyFrom (1, 0, vocal.audio, 0, 0, in.getNumSamples());
        for (auto [from, to] : { std::pair<int,int> { 3, 6 }, { 6, 3 }, { 7, 10 } })
        {
            VocalChainProcessor p; p.setCurrentProgram (from);
            const int switchBlock = (int) (8.0 * sr / 512);
            auto out = run (p, in, sr, 512, false, 2, [&] (int b) { if (b == switchBlock) p.setCurrentProgram (to); });
            auto window = [&] (const juce::AudioBuffer<float>& b, double t0, double t1, int off)
            {
                std::vector<uint8_t> m (vocal.voiced.size(), 0);
                for (int i = (int) (t0 * sr); i < (int) (t1 * sr) && i < (int) m.size(); ++i) m[(size_t) i] = vocal.voiced[(size_t) i];
                return loudness (b, m, 0, off, sr);
            };
            const int lat = p.getLatencySamples();
            const float early = window (out, 8.0, 9.0, lat) - window (in, 8.0, 9.0, 0);
            const float later = window (out, 9.0, 12.0, lat) - window (in, 9.0, 12.0, 0);
            std::cout << "Switch " << presets[(size_t) from].name << " -> " << presets[(size_t) to].name
                      << ": first second " << juce::String (early, 1) << " dB, after " << juce::String (later, 1) << " dB\n";
            check (std::abs (early) < 3.0f, "level close right after switching preset");
            check (std::abs (later) < 1.5f, "level settled after switching preset");
        }
    }

    // ---- de-esser: S sounds tamed compared with de-ess off
    {
        auto vocal = makeVocal (sr, 12.0, -20.0f);
        juce::AudioBuffer<float> in (2, vocal.audio.getNumSamples());
        in.copyFrom (0, 0, vocal.audio, 0, 0, in.getNumSamples()); in.copyFrom (1, 0, vocal.audio, 0, 0, in.getNumSamples());
        float sib[2], vow[2];
        for (int k = 0; k < 2; ++k)
        {
            VocalChainProcessor p; p.setCurrentProgram (0);
            setParam (p, "deess", k == 0 ? 0.0f : 0.7f);
            setParam (p, "keep_level", 0.0f); setParam (p, "output", -12.0f);
            if (std::getenv ("VC_DEESS_ONLY"))
                for (auto id : { "noise", "mud", "compress", "body", "presence", "air", "warmth", "double", "echo", "reverb" }) setParam (p, id, 0.0f);
            auto out = run (p, in, sr, 256);
            if (std::getenv ("VC_DEESS_ONLY")) writeWav (out, outDir.getChildFile ("deess" + juce::String (k) + ".wav"), sr);
            sib[k] = hfEnergy (out, vocal.sibilant, (int) (4 * sr), p.getLatencySamples(), sr);
            vow[k] = hfEnergy (out, vocal.voiced, (int) (4 * sr), p.getLatencySamples(), sr);
        }
        std::cout << "Input: S top end " << hfEnergy (in, vocal.sibilant, (int) (4 * sr), 0, sr) << ", vowels' top end " << hfEnergy (in, vocal.voiced, (int) (4 * sr), 0, sr)
                  << " | off: S " << sib[0] << " vowels " << vow[0] << "\n";
        std::cout << "De-ess: S sounds " << juce::String (sib[1] - sib[0], 1) << " dB, vowels' top end "
                  << juce::String (vow[1] - vow[0], 1) << " dB\n";
        check (sib[1] - sib[0] < -3.0f, "de-esser reduces S sounds by 3 dB or more");
        check (vow[1] - vow[0] > -2.0f, "de-esser leaves vowels mostly alone");
    }

    // ---- latency: neutral settings line up with the input; "Hear before" is the untouched input
    {
        auto vocal = makeVocal (sr, 6.0, -20.0f);
        juce::AudioBuffer<float> in (2, vocal.audio.getNumSamples());
        in.copyFrom (0, 0, vocal.audio, 0, 0, in.getNumSamples()); in.copyFrom (1, 0, vocal.audio, 0, 0, in.getNumSamples());
        VocalChainProcessor p;
        for (auto id : { "noise", "mud", "deess", "compress", "body", "presence", "air", "warmth", "double", "echo", "reverb" }) setParam (p, id, 0.0f);
        setParam (p, "low_cut", 20.0f);
        setParam (p, "keep_level", 0.0f);
        auto out = run (p, in, sr, 333);
        const int lat = p.getLatencySamples();
        int best = -1; double bestC = -1e9;
        for (int lag = 0; lag < 400; ++lag)
        {
            double c = 0;
            for (int i = (int) sr; i < (int) (4 * sr); ++i) c += (double) out.getSample (0, i) * in.getSample (0, i - lag);
            if (c > bestC) { bestC = c; best = lag; }
        }
        std::cout << "Latency reported " << lat << ", measured " << best << "\n";
        check (best >= lat && best - lat <= 6, "reported latency matches (plus the de-esser crossover's few samples of phase delay)");

        VocalChainProcessor q; q.setCurrentProgram (5);
        q.compare.store (true);
        auto before = run (q, in, sr, 512, true);
        float err = 0;
        for (int i = (int) sr; i < in.getNumSamples(); ++i) err = std::max (err, std::abs (before.getSample (1, i) - in.getSample (1, i - q.getLatencySamples())));
        std::cout << "Hear before: max difference " << err << "\n";
        check (err < 1.0e-5f, "Hear before is the untouched input");
    }

    // ---- other sample rates, odd block sizes, mono in, mono out, parameter fuzz
    for (double rate : { 44100.0, 96000.0 })
        for (int mode = 0; mode < 4; ++mode)
        {
            auto vocal = makeVocal (rate, 6.0, -18.0f, (uint32_t) mode + 3);
            const int inCh = mode == 0 || mode == 3 ? 2 : 1, outCh = mode == 2 ? 1 : 2;
            juce::AudioBuffer<float> in (inCh, vocal.audio.getNumSamples());
            for (int c = 0; c < inCh; ++c) in.copyFrom (c, 0, vocal.audio, 0, 0, in.getNumSamples());
            VocalChainProcessor p;
            juce::AudioProcessor::BusesLayout lay;
            lay.inputBuses.add (inCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
            lay.outputBuses.add (outCh == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
            check (p.setBusesLayout (lay), "layout accepted");
            p.setCurrentProgram (mode == 1 ? 10 : 4);
            juce::Random rnd (11);
            const bool fuzz = mode >= 2;
            auto out = run (p, in, rate, 480, true, outCh, [&] (int b)
            {
                if (! fuzz || b % 7 != 0) return;
                for (auto* prm : p.getParameters()) prm->setValueNotifyingHost (rnd.nextFloat());
                if (auto* o = p.state.getParameter ("output")) o->setValueNotifyingHost (o->convertTo0to1 (12.0f));
            });
            bool finite; const float pk = peakOf (out, finite);
            std::cout << "Rate " << rate << " in " << inCh << " out " << outCh << (fuzz ? " fuzz" : "") << ": peak " << juce::String (vc::gainToDb (pk), 1) << " dBFS\n";
            check (finite, "finite (rates, layouts, fuzz)");
            check (pk <= ceiling, "under ceiling (rates, layouts, fuzz)");
        }

    // ---- state save and restore
    {
        VocalChainProcessor a; a.setCurrentProgram (7);
        setParam (a, "air", 5.5f);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        VocalChainProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.getCurrentProgram() == 7, "program restored");
        check (std::abs (b.state.getRawParameterValue ("air")->load() - 5.5f) < 0.01f, "parameter restored");
    }

    // ---- editor snapshot
    {
        VocalChainProcessor p; p.setCurrentProgram (4);
        auto vocal = makeVocal (sr, 3.0, -18.0f);
        juce::AudioBuffer<float> in (2, vocal.audio.getNumSamples());
        in.copyFrom (0, 0, vocal.audio, 0, 0, in.getNumSamples()); in.copyFrom (1, 0, vocal.audio, 0, 0, in.getNumSamples());
        run (p, in, sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        for (int i = 0; i < 3; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile ("vocal-chain.png"); f.deleteFile();
        if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
    }

    std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
    return failures == 0 ? 0 : 1;
}
