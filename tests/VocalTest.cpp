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

// How a sound is shaped: tone balance in four bands (each relative to the whole), how much the
// level moves from moment to moment while singing, and how wide it is.
struct Profile { float bands[4] {}; float movement = 0, width = -100; };
Profile profile (const juce::AudioBuffer<float>& b, const std::vector<uint8_t>& mask, int start, int offset, double sr)
{
    Profile pr;
    const double edges[5] = { 60, 250, 2000, 6000, 16000 };
    double e[4] {}, tot = 0, side = 0, mid = 0;
    vc::EQ f[4][4];
    for (int k = 0; k < 4; ++k)
    {
        f[k][0].design (vc::EQ::HighPass, edges[k], 0.54, 0, sr); f[k][1].design (vc::EQ::HighPass, edges[k], 1.31, 0, sr);
        f[k][2].design (vc::EQ::LowPass, edges[k + 1], 0.54, 0, sr); f[k][3].design (vc::EQ::LowPass, edges[k + 1], 1.31, 0, sr);
    }
    const int win = (int) (0.05 * sr);
    double acc = 0; int accN = 0;
    std::vector<float> wins;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float l = b.getSample (0, i), r = b.getSample (b.getNumChannels() > 1 ? 1 : 0, i);
        const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
        float bb[4];
        for (int k = 0; k < 4; ++k) bb[k] = f[k][3].process (f[k][2].process (f[k][1].process (f[k][0].process (m))));
        const int src = i - offset;
        if (i >= start && src >= 0 && src < (int) mask.size() && mask[(size_t) src])
        {
            for (int k = 0; k < 4; ++k) e[k] += bb[k] * bb[k];
            tot += m * m; mid += m * m; side += sd * sd;
            acc += m * m; if (++accN == win) { wins.push_back (10.0f * std::log10 ((float) (acc / win) + 1.0e-12f)); acc = 0; accN = 0; }
        }
    }
    double sumE = e[0] + e[1] + e[2] + e[3];
    for (int k = 0; k < 4; ++k) pr.bands[k] = 10.0f * (float) std::log10 (e[k] / std::max (sumE, 1.0e-20) + 1.0e-12);
    if (! wins.empty())
    {
        double mu = 0; for (auto w : wins) mu += w; mu /= (double) wins.size();
        double v = 0; for (auto w : wins) v += (w - mu) * (w - mu);
        pr.movement = (float) std::sqrt (v / (double) wins.size());
    }
    pr.width = 10.0f * (float) std::log10 (side / std::max (mid, 1.0e-20) + 1.0e-12);
    return pr;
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
// ---- sound quality: a steady multi-tone "voice" whose tones sit exactly on FFT bins. A clean
// (linear, steady) chain keeps all output on those bins; distortion, aliasing, warble and gain
// ripple land between them. Reports that off-tone energy relative to the signal, overall and on top.
struct Artifacts { float all, top; };
Artifacts measureArtifacts (VocalChainProcessor& p, double sr, float levelDb, std::function<void()> tweak = {})
{
    const int N = 16384; const double bin = sr / N;
    const int total = (int) (8.0 * sr) + 4 * N;
    juce::AudioBuffer<float> in (2, total); in.clear();
    std::vector<int> bins; std::vector<float> amps;
    juce::Random rnd (3);
    for (int k = 0; k < 44; ++k)
    {
        const double f = 140.0 * std::pow (12000.0 / 140.0, k / 43.0);
        int b = (int) std::round (f / bin) | 1;
        while (! bins.empty() && b <= bins.back() + 2) b += 2;
        bins.push_back (b);
        const double fr = b * bin;
        double a = fr < 900 ? 1.0 : std::pow (900.0 / fr, 1.1);           // vocal-like tilt
        a *= 1.0 + 1.5 * std::exp (-std::pow (std::log (fr / 2800.0), 2) / 0.08);   // presence formant
        amps.push_back ((float) a);
    }
    std::vector<double> ph (bins.size()); for (auto& x : ph) x = rnd.nextDouble() * 2 * vc::kPi;
    double ms = 0;
    for (int i = 0; i < total; ++i)
    {
        double v = 0; for (size_t k = 0; k < bins.size(); ++k) v += amps[k] * std::sin (2 * vc::kPi * bins[k] * bin * i / sr + ph[k]);
        in.setSample (0, i, (float) v); ms += v * v;
    }
    const float g = (float) (std::pow (10.0, levelDb / 20.0) / std::sqrt (ms / total));
    in.applyGain (0, 0, total, g); in.copyFrom (1, 0, in, 0, 0, total);
    if (tweak) tweak();
    auto out = run (p, in, sr, 512);
    juce::dsp::FFT fft (14);
    std::vector<float> buf (2 * N);
    std::vector<double> pw (N / 2 + 1, 0.0);
    for (int frame = 0; frame < 4; ++frame)
        for (int c = 0; c < 2; ++c)
        {
            const int st = total - (4 - frame) * N;
            for (int i = 0; i < N; ++i) buf[(size_t) i] = out.getSample (c, st + i);
            std::fill (buf.begin() + N, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k <= N / 2; ++k) pw[(size_t) k] += (double) buf[(size_t) k] * buf[(size_t) k];
        }
    std::vector<uint8_t> isTone (pw.size(), 0); for (int b : bins) isTone[(size_t) b] = 1;
    double sigAll = 0, offAll = 0, sigTop = 0, offTop = 0;
    for (int k = (int) (60 / bin); k < (int) (20000 / bin); ++k)
    {
        const bool top = k * bin >= 4000;
        (isTone[(size_t) k] ? sigAll : offAll) += pw[(size_t) k];
        if (top) (isTone[(size_t) k] ? sigTop : offTop) += pw[(size_t) k];
    }
    return { (float) (10 * std::log10 (offAll / sigAll + 1e-20)), (float) (10 * std::log10 (offTop / sigTop + 1e-20)) };
}

int qualityReport()
{
    const double sr = 48000;
    const auto& presets = VocalChainProcessor::presets();
    std::cout << "Off-tone energy (dB below the voice; lower is cleaner): full preset | dry chain only | top end (4k+) dry\n";
    for (float level : { -18.0f, -10.0f })
    {
        std::cout << "Input " << level << " dB RMS\n";
        for (int pi = 0; pi < (int) presets.size(); ++pi)
        {
            VocalChainProcessor a; a.setCurrentProgram (pi);
            const auto full = measureArtifacts (a, sr, level);
            VocalChainProcessor b; b.setCurrentProgram (pi);
            const auto dry = measureArtifacts (b, sr, level, [&] { for (auto id : { "double", "echo", "reverb", "robot", "pump" }) setParam (b, id, 0.0f); });
            std::printf ("  %-26s full %6.1f (top %6.1f) | dry %6.1f (top %6.1f)\n", presets[(size_t) pi].name, full.all, full.top, dry.all, dry.top);
        }
    }
    std::cout << "Space effects alone (Just Clean + one effect at 0.5):\n";
    for (auto id : { "double", "echo", "reverb" })
        for (int t = 0; t < 4; ++t)
        {
            if (juce::String (id) == "double" && t > 0) break;
            if (juce::String (id) == "echo" && t > 2) break;
            VocalChainProcessor b; b.setCurrentProgram (3);
            const auto r = measureArtifacts (b, sr, -18.0f, [&] {
                setParam (b, id, 0.5f);
                if (juce::String (id) == "echo") setParam (b, "echo_style", (float) t);
                if (juce::String (id) == "reverb") setParam (b, "reverb_type", (float) t); });
            std::printf ("  %-7s type %d  %6.1f (top %6.1f)\n", id, t, r.all, r.top);
        }
    return 0;
}

// ---- long-run stability: every preset, also with its space effects turned up, for minutes;
// tails must die away, nothing may go NaN, and a broken sample from earlier in the track must not
// silence the plugin
int stabilityReport (int seconds)
{
    const double sr = 48000;
    const auto& presets = VocalChainProcessor::presets();
    auto vocal = makeVocal (sr, 30.0, -14.0f);
    int bad = 0;
    for (int pi = 0; pi < (int) presets.size(); ++pi)
        for (int extreme = 0; extreme < 2; ++extreme)
        {
            VocalChainProcessor p; p.setCurrentProgram (pi);
            if (extreme) for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "reverb", 1.0f }, { "room", 1.0f }, { "echo", 1.0f }, { "echo_fb", 1.0f }, { "double", 1.0f } }) setParam (p, id, v);
            PH ph; p.setPlayHead (&ph);
            p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512);
            juce::MidiBuffer midi; juce::AudioBuffer<float> buf (2, 512);
            const int N = vocal.audio.getNumSamples();
            float maxTail = 0, earlyTail = 0; bool finite = true;
            for (long pos = 0; pos < (long) seconds * (long) sr; pos += 512)
            {
                for (int i = 0; i < 512; ++i)
                {
                    // vocal for 30 s, then 10 s of digital silence, repeating
                    const long t = (pos + i) % (long) (40 * sr);
                    const float v = t < N ? vocal.audio.getSample (0, (int) t) : 0.0f;
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                }
                p.processBlock (buf, midi);
                double ms = 0;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (c, i); if (! std::isfinite (v)) finite = false; ms += v * v; }
                const long t = pos % (long) (40 * sr);
                if (t > (long) (39 * sr)) maxTail = std::max (maxTail, (float) std::sqrt (ms / 1024));
                if (t > (long) (31 * sr) && t < (long) (32 * sr)) earlyTail = std::max (earlyTail, (float) std::sqrt (ms / 1024));
            }
            const bool ok = finite && (maxTail < 0.001f || maxTail < 0.25f * earlyTail) && p.recoveries.load() == 0;
            if (! ok) ++bad;
            std::printf ("  %-26s %s finite %d, tail 1 s into silence %.5f, 9 s in %.5f, restarts %d\n", presets[(size_t) pi].name, extreme ? "(maxed)" : "       ", (int) finite, earlyTail, maxTail, p.recoveries.load());
        }
    for (int kind = 0; kind < 2; ++kind)
    {
        VocalChainProcessor p; p.setCurrentProgram (4);
        PH ph; p.setPlayHead (&ph);
        p.setRateAndBufferSizeDetails (sr, 512); p.prepareToPlay (sr, 512);
        juce::MidiBuffer midi; juce::AudioBuffer<float> buf (2, 512);
        double after = 0; bool finite = true;
        for (int b = 0; b < (int) (20 * sr / 512); ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                float v = vocal.audio.getSample (0, (b * 512 + i) % vocal.audio.getNumSamples());
                if (b == 400 && i < 200) v = kind == 0 ? std::numeric_limits<float>::quiet_NaN() : (i % 2 ? 1.0e30f : std::numeric_limits<float>::infinity());
                buf.setSample (0, i, v); buf.setSample (1, i, v);
            }
            p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (c, i); if (! std::isfinite (v)) finite = false; if (b > 600) after += v * v; }
        }
        const bool ok = finite && after > 1.0;
        if (! ok) ++bad;
        std::printf ("  %s sample from earlier in the track: output finite %d, sound afterwards %s\n", kind == 0 ? "Broken (NaN)" : "Huge", (int) finite, after > 1.0 ? "yes" : "NO");
    }
    std::cout << (bad ? "UNSTABLE\n" : "STABLE\n");
    return bad;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 2 && juce::String (argv[2]) == "--quality") { juce::ScopedJuceInitialiser_GUI g; return qualityReport(); }
    if (argc > 2 && juce::String (argv[2]) == "--stability") { juce::ScopedJuceInitialiser_GUI g; return stabilityReport (argc > 3 ? std::atoi (argv[3]) : 600); }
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
        std::vector<uint8_t> singing (vocal.voiced.size());
        for (size_t i = 0; i < singing.size(); ++i) singing[i] = vocal.voiced[i] | vocal.sibilant[i];
        const float inLoud = loudness (stereoIn, singing, start, 0, sr);
        const Profile inProf = profile (stereoIn, vocal.voiced, start, 0, sr);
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
            const float outLoud = loudness (out, singing, start, p.getLatencySamples(), sr);
            outs.push_back (outLoud);
            if (std::abs (level + 20.0f) < 0.1f)
            {
                // how much the preset audibly changes the vocal (tone, steadiness, width)
                const Profile op = profile (out, vocal.voiced, start, p.getLatencySamples(), sr);
                float tone = 0; juce::String bandText;
                for (int k = 0; k < 4; ++k)
                {
                    const float d = op.bands[k] - inProf.bands[k];
                    tone = std::max (tone, std::abs (d));
                    bandText << (d >= 0 ? "+" : "") << juce::String (d, 1) << " ";
                }
                const float steadier = inProf.movement - op.movement;
                std::cout << "      change: tone (low, mid, presence, air) " << bandText << "dB | level movement "
                          << juce::String (inProf.movement, 1) << " -> " << juce::String (op.movement, 1) << " dB | width "
                          << (op.width < -60 ? juce::String ("mono") : juce::String (op.width, 1) + " dB") << "\n";
                check (tone >= 3.0f || steadier >= 2.0f || op.width > -12.0f, "preset clearly changes the vocal");
            }
            std::cout << "  " << juce::String (level, 0) << " dB in | " << juce::String (presets[(size_t) pi].name).paddedRight (' ', 24)
                      << " diff " << juce::String (outLoud - inLoud, 2) << " dB, peak " << juce::String (vc::gainToDb (pk), 1)
                      << " dBFS, comp avg " << juce::String (avgComp, 1) << " max " << juce::String (maxComp, 1) << ", match " << juce::String (p.meterMatch.load(), 1) << ", de-ess " << juce::String (maxDeess, 1) << "\n";
            check (finite, "finite output");
            check (pk <= ceiling, "peak under ceiling");
            // at -12 dB the vocal already peaks near full scale, so the output limiter shaves a little off
            check (std::abs (outLoud - inLoud) < (level > -15.0f ? 2.0f : 1.5f), "loudness matches input");
            if (std::abs (level + 20.0f) < 0.1f && pi < 3)
                writeWav (out, outDir.getChildFile (juce::String ("preset-") + juce::String (pi) + ".wav"), sr);
        }
        if (std::abs (level + 20.0f) < 0.1f) writeWav (stereoIn, outDir.getChildFile ("input.wav"), sr);
        const auto mm = std::minmax_element (outs.begin(), outs.end());
        std::cout << "  spread across presets: " << juce::String (*mm.second - *mm.first, 2) << " dB\n";
        check (*mm.second - *mm.first < (level > -15.0f ? 3.0f : 2.0f), "presets land at the same level");
    }

    // ---- Robot: the pitch follower finds sung notes, and the vocoder speaks with the voice's shape
    {
        vc::PitchTracker pt; pt.prepare (sr);
        int good = 0, total = 0;
        for (double f : { 98.0, 196.0, 261.6, 440.0, 659.3 })
        {
            double ph = 0;
            for (int i = 0; i < (int) (0.3 * sr); ++i)
            {
                ph += f / sr; if (ph > 1) ph -= 1;
                float x = 0; for (int h = 1; h * f < 6000; ++h) x += (float) (std::sin (2 * vc::kPi * h * ph) / h);
                pt.push (0.1f * x);
            }
            ++total;
            const bool ok = pt.confidence > 0.55f && std::abs (pt.f0 / f - 1.0) < 0.01;
            if (ok) ++good;
            std::cout << "Pitch follower: sung " << juce::String (f, 1) << " Hz, found " << juce::String (pt.f0, 1) << " Hz (sure " << juce::String (pt.confidence, 2) << ")\n";
        }
        check (good == total, "pitch follower finds the sung note");

        auto vocal = makeVocal (sr, 8.0, -20.0f);
        juce::AudioBuffer<float> in (2, vocal.audio.getNumSamples());
        in.copyFrom (0, 0, vocal.audio, 0, 0, in.getNumSamples()); in.copyFrom (1, 0, vocal.audio, 0, 0, in.getNumSamples());
        VocalChainProcessor p;
        for (int i = 0; i < (int) presets.size(); ++i) if (juce::String (presets[(size_t) i].name) == "Full Robot") p.setCurrentProgram (i);
        auto out = run (p, in, sr, 256);
        std::vector<uint8_t> gaps (vocal.voiced.size());
        for (size_t i = 0; i < gaps.size(); ++i) gaps[i] = ! (vocal.voiced[i] || vocal.sibilant[i]);
        const float sung = loudness (out, vocal.voiced, (int) (2 * sr), p.getLatencySamples(), sr);
        const float between = loudness (out, gaps, (int) (2 * sr), p.getLatencySamples(), sr);
        std::cout << "Full Robot: while singing " << juce::String (sung, 1) << " dB, between notes " << juce::String (between, 1) << " dB\n";
        check (sung > -30.0f && sung - between > 10.0f, "robot follows the voice");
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

    // clean sound: on presets without doubles, the chain must not add audible distortion or warble
    for (int pi : { 0, 3, 16 })
    {
        VocalChainProcessor p; p.setCurrentProgram (pi);
        const auto r = measureArtifacts (p, sr, -18.0f);
        std::printf ("Distortion and warble, %s: %.1f dB (top end %.1f dB)\n", VocalChainProcessor::presets()[(size_t) pi].name, r.all, r.top);
        check (r.all < -35.0f && r.top < -30.0f, juce::String ("clean sound on ") + VocalChainProcessor::presets()[(size_t) pi].name);
    }
    // a broken sample from earlier in the track must not silence the plugin
    {
        std::cout << "Broken input:\n";
        if (stabilityReport (0) != 0) check (false, "plugin recovers from a broken sample");
    }
    std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
    return failures == 0 ? 0 : 1;
}
