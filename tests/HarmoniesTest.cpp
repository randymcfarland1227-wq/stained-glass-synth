#include <cstdlib>
#include <cstdio>
// Harmonies sound test: sings synthetic vocals (a female and a male voice, with vibrato, scoops,
// different vowels, breaths and S/T sounds) through the plugin and checks that
//  - every interval lands on the right note of the key, for every sung note,
//  - harmonies come out as loud as the lead at 0 dB,
//  - the lead is delayed by exactly the reported latency (so Ableton lines it up),
//  - every preset is clean (no NaN, no runaway level) at 44.1, 48 and 96 kHz, mono and stereo,
//  - Find key finds the key, settings survive a save and reload, CPU use is low.
// Optional argument: a folder to write example renders to.
#include "Harmonies/HarmoniesProcessor.h"
#include "Harmonies/HarmoniesEditor.h"
#include "BleedMix.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <random>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    if (! ok) { ++failures; std::cout << "  FAIL: " << what << "\n"; }
}

struct SungNote { int midi; double start, end; };
struct Vocal { std::vector<float> x; std::vector<SungNote> notes; double sr; };

// ---------------------------------------------------------------- a synthetic singer
struct Resonator
{
    double a1 = 0, a2 = 0, g = 0, y1 = 0, y2 = 0;
    void set (double f, double bw, double sr, double gain)
    {
        const double r = std::exp (-juce::MathConstants<double>::pi * bw / sr), th = 2 * juce::MathConstants<double>::pi * f / sr;
        a1 = 2 * r * std::cos (th); a2 = -r * r; g = (1 - r) * gain;
    }
    double process (double x) { const double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

Vocal sing (bool female, double sr, const std::vector<std::pair<int, double>>& melody, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    std::uniform_real_distribution<double> uni (0.0, 6.28);
    const double femaleF[5][4] = { { 850, 1220, 2810, 3800 }, { 600, 2200, 2900, 3900 }, { 330, 2700, 3200, 4100 },
                                   { 550, 920, 2700, 3700 }, { 400, 1000, 2700, 3700 } };
    const double maleF[5][4]   = { { 730, 1090, 2440, 3400 }, { 530, 1840, 2480, 3500 }, { 270, 2290, 3010, 3500 },
                                   { 570, 840, 2410, 3400 }, { 350, 900, 2300, 3300 } };
    const double bws[4] = { 80, 100, 140, 200 }, gains[4] = { 1.0, 0.6, 0.35, 0.2 };

    Vocal v; v.sr = sr;
    auto silence = [&] (double s) { v.x.insert (v.x.end(), (size_t) (s * sr), 0.0f); };
    auto noiseBurst = [&] (double dur, double amp, double cutoff, bool fadeBoth)
    {
        hm::Biquad hp; hp.design (hm::Biquad::HighPass, cutoff, 0.707, sr);
        const int n = (int) (dur * sr);
        for (int i = 0; i < n; ++i)
        {
            const double e = fadeBoth ? std::sin (juce::MathConstants<double>::pi * i / n) : std::exp (-i / (0.004 * sr));
            v.x.push_back ((float) (hp.process ((float) gauss (rng)) * e * amp));
        }
    };

    silence (0.3);
    for (size_t k = 0; k < melody.size(); ++k)
    {
        const int midi = melody[k].first; const double dur = melody[k].second;
        if (midi < 0) { silence (dur); continue; }
        if (k % 4 == 1) noiseBurst (0.09, 0.08, 4500, true);   // S
        if (k % 5 == 3) noiseBurst (0.02, 0.12, 2500, false);  // T
        Resonator res[4], br[4];
        const auto& F = (female ? femaleF : maleF)[k % 5];
        for (int i = 0; i < 4; ++i) { res[i].set (F[i], bws[i], sr, gains[i]); br[i].set (F[i], bws[i], sr, gains[i]); }
        const int n = (int) (dur * sr);
        const double vibPhase = uni (rng), scoop = (k % 3 == 0) ? 0.6 : 0.0;
        double phase = 0, prevG = 0, wander = 0;
        const size_t start = v.x.size();
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            wander += gauss (rng) * 0.008;
            double cents = -scoop * 100.0 * std::exp (-t / 0.06) + wander;
            cents += juce::jlimit (0.0, 1.0, (t - 0.25) / 0.2) * 28.0 * std::sin (2 * juce::MathConstants<double>::pi * 5.4 * t + vibPhase);
            const double f0 = 440.0 * std::pow (2.0, (midi - 69 + cents / 100.0) / 12.0);
            phase = std::fmod (phase + f0 / sr, 1.0);
            const double oq = 0.6;
            const double g = phase < oq * 0.66 ? 0.5 * (1 - std::cos (juce::MathConstants<double>::pi * phase / (oq * 0.66)))
                           : phase < oq ? std::cos (juce::MathConstants<double>::pi * (phase - oq * 0.66) / (oq * 0.68)) : 0.0;
            const double src = (g - prevG) * (sr / f0) * 0.05 * (1 + 0.06 * std::sin (2 * juce::MathConstants<double>::pi * 3.1 * t));
            prevG = g;
            const double nz = gauss (rng) * 0.006;
            double y = 0;
            for (int r = 0; r < 4; ++r) y += res[r].process (src) + br[r].process (nz);
            const double env = std::min (1.0, t / 0.04) * std::min (1.0, (dur - t) / 0.06);
            v.x.push_back ((float) (y * env));
        }
        v.notes.push_back ({ midi, (double) start / sr, (double) (start + (size_t) n) / sr });
        silence (0.06);
    }
    silence (0.4);
    float peak = 0; for (float s : v.x) peak = std::max (peak, std::abs (s));
    for (float& s : v.x) s *= 0.5f / peak;
    return v;
}

// ---------------------------------------------------------------- measuring
// Pitch of a short piece of output (YIN, 60 Hz to 2.6 kHz, with an octave check), in MIDI. 0 when unclear.
// The search is not limited to the expected note, so a harmony an octave off counts as wrong.
float measurePitch (const float* x, int n, double sr)
{
    const int tLo = (int) std::floor (sr / 2600.0), tHi = (int) std::ceil (sr / 60.0);
    const int W = (int) (sr * 0.025);
    if (n < W + tHi + 2) return 0;
    std::vector<double> dp ((size_t) tHi + 2, 1.0);
    double run = 0;
    for (int tau = 1; tau <= tHi + 1; ++tau)
    {
        double s = 0;
        for (int i = 0; i < W; ++i) { const double e = x[i] - x[i + tau]; s += e * e; }
        run += s; dp[(size_t) tau] = run > 0 ? s * tau / run : 1.0;
    }
    int best = -1;
    for (int tau = tLo; tau < tHi; ++tau)
        if (dp[(size_t) tau] < 0.15) { while (tau + 1 < tHi && dp[(size_t) tau + 1] < dp[(size_t) tau]) ++tau; best = tau; break; }
    if (best < 0) { best = tLo; for (int tau = tLo; tau < tHi; ++tau) if (dp[(size_t) tau] < dp[(size_t) best]) best = tau; }
    const int base = best; double bestD = dp[(size_t) base];
    for (int k = 2; k <= 3; ++k)
    {
        const int c = base * k, r = std::max (2, c / 30);
        if (c + r >= tHi) break;
        int cb = c; for (int t = c - r; t <= c + r; ++t) if (dp[(size_t) t] < dp[(size_t) cb]) cb = t;
        if (dp[(size_t) cb] < 0.5 * dp[(size_t) base] - 0.02 && dp[(size_t) cb] < bestD) { best = cb; bestD = dp[(size_t) cb]; }
    }
    if (dp[(size_t) best] > 0.35 || best <= tLo) return 0;
    const double a = dp[(size_t) best - 1], b = dp[(size_t) best], c = dp[(size_t) best + 1];
    const double den = a - 2 * b + c;
    const double tau = best + (std::abs (den) > 1e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0);
    return (float) (69.0 + 12.0 * std::log2 (sr / tau / 440.0));
}

// Median pitch over the steady middle of a note, in the output (which is delayed by the latency).
float notePitch (const std::vector<float>& y, double sr, const SungNote& nt, int latency)
{
    std::vector<float> got;
    const double a = nt.start + 0.15, b = nt.end - 0.08;
    for (double t = a; t + 0.04 < b; t += 0.02)
    {
        const int i0 = (int) (t * sr) + latency;
        if (i0 + (int) (sr * 0.06) >= (int) y.size()) break;
        const float m = measurePitch (y.data() + i0, (int) (sr * 0.06), sr);
        if (m > 0) got.push_back (m);
    }
    if (got.size() < 3) return 0;
    std::nth_element (got.begin(), got.begin() + (long) got.size() / 2, got.end());
    return got[got.size() / 2];
}

// Pitch of y[i0 .. i0+n) near an expected note (within about a 5th either way), after taking out the
// bass and kick bleed, in MIDI; 0 when there is no clear pitch there. Used on takes with bleed, where a
// chord in the backing can make an unrestricted reading land on the chord's common bass note. A harmony an
// octave off has no clear pitch in this window, so it still counts as wrong.
float measureNear (const std::vector<float>& y, int i0, double sr, double expectHz)
{
    const int pre = (int) (0.03 * sr);
    const int tHiN = (int) std::ceil (sr / (expectHz / 1.5));
    const int n = std::max ((int) (sr * 0.02), (int) (1.5 * sr / expectHz)) + tHiN + 4;
    if (i0 - pre < 0 || i0 + n > (int) y.size()) return 0;
    hm::Biquad h1, h2;
    const double fc = std::max (40.0, 0.55 * expectHz);
    h1.design (hm::Biquad::HighPass, fc, 0.5412, sr); h2.design (hm::Biquad::HighPass, fc, 1.3066, sr);
    std::vector<float> x ((size_t) n);
    for (int i = i0 - pre; i < i0 + n; ++i)
    {
        const float v = h2.process (h1.process (y[(size_t) i]));
        if (i >= i0) x[(size_t) (i - i0)] = v;
    }
    const int tLo = std::max (2, (int) std::floor (sr / (expectHz * 1.5))), tHi = (int) std::ceil (sr / (expectHz / 1.5));
    const int W = std::max ((int) (sr * 0.02), (int) (1.5 * sr / expectHz));
    std::vector<double> dp ((size_t) tHi + 2, 1.0);
    double run = 0;
    for (int tau = 1; tau <= tHi + 1; ++tau)
    {
        double sum = 0;
        for (int i = 0; i < W; ++i) { const double e = x[(size_t) i] - x[(size_t) (i + tau)]; sum += e * e; }
        run += sum; dp[(size_t) tau] = run > 0 ? sum * tau / run : 1.0;
    }
    int best = tLo;
    for (int tau = tLo; tau <= tHi; ++tau) if (dp[(size_t) tau] < dp[(size_t) best]) best = tau;
    if (dp[(size_t) best] > 0.4 || best <= tLo || best >= tHi) return 0;
    const double a = dp[(size_t) best - 1], b = dp[(size_t) best], c = dp[(size_t) best + 1];
    const double den = a - 2 * b + c;
    const double tau = best + (std::abs (den) > 1e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0);
    return (float) (69.0 + 12.0 * std::log2 (sr / tau / 440.0));
}

float notePitchNear (const std::vector<float>& y, double sr, const SungNote& nt, int latency, double expectHz)
{
    std::vector<float> got;
    for (double t = nt.start + 0.15; t + 0.04 < nt.end - 0.08; t += 0.02)
    {
        const float m = measureNear (y, (int) (t * sr) + latency, sr, expectHz);
        if (m > 0) got.push_back (m);
    }
    if (got.size() < 3) return 0;
    std::nth_element (got.begin(), got.begin() + (long) got.size() / 2, got.end());
    return got[got.size() / 2];
}

float rmsDb (const std::vector<float>& y, int a, int b)
{
    double s = 0; int c = 0;
    for (int i = std::max (0, a); i < std::min ((int) y.size(), b); ++i) { s += (double) y[(size_t) i] * y[(size_t) i]; ++c; }
    return 10.0f * std::log10 ((float) (s / std::max (1, c)) + 1.0e-12f);
}

// ---------------------------------------------------------------- driving the plugin
void setParam (HarmoniesProcessor& p, const juce::String& id, float v)
{
    auto* param = p.state.getParameter (id);
    jassert (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

void onlyVoice1 (HarmoniesProcessor& p, int interval, float tune = 1.0f)
{
    for (int v = 0; v < 4; ++v)
    {
        setParam (p, HarmoniesProcessor::voiceId (v, "interval"), v == 0 ? (float) interval : 0.0f);
        setParam (p, HarmoniesProcessor::voiceId (v, "level"), 0.0f);
        setParam (p, HarmoniesProcessor::voiceId (v, "pan"), 0.0f);
        setParam (p, HarmoniesProcessor::voiceId (v, "tone"), 0.0f);
    }
    setParam (p, "tune", tune); setParam (p, "humanize", 0.0f); setParam (p, "consonants", 0.35f);
    setParam (p, "low_cut", 20.0f); setParam (p, "lead", -60.0f); setParam (p, "harmonies", 0.0f);
    // the note and level checks measure the voice itself: no mix shaping, and the 1.1 sound defaults
    setParam (p, "blend", 0.0f); setParam (p, "vibrato", 0.8f); setParam (p, "glide", 60.0f); setParam (p, "smooth", 0.7f); setParam (p, "air", 0.5f);
}

// Runs a mono signal through the plugin (stereo in/out by default) in uneven block sizes. Returns left (or mono) out.
std::vector<float> render (HarmoniesProcessor& p, const std::vector<float>& x, double sr, bool stereo = true,
                           std::vector<float>* rightOut = nullptr, unsigned blockSeed = 1)
{
    const int maxBlock = 512;
    const auto layout = stereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
    juce::AudioProcessor::BusesLayout bl; bl.inputBuses.add (layout); bl.outputBuses.add (layout);
    p.setBusesLayout (bl);
    p.setRateAndBufferSizeDetails (sr, maxBlock);
    p.prepareToPlay (sr, maxBlock);
    std::mt19937 rng (blockSeed);
    std::uniform_int_distribution<int> blk (1, maxBlock);
    std::vector<float> out (x.size(), 0.0f);
    if (rightOut) rightOut->assign (x.size(), 0.0f);
    juce::AudioBuffer<float> buf (stereo ? 2 : 1, maxBlock);
    juce::MidiBuffer midi;
    for (size_t pos = 0; pos < x.size();)
    {
        const int n = (int) std::min ((size_t) blk (rng), x.size() - pos);
        buf.setSize (stereo ? 2 : 1, n, false, false, true);
        for (int c = 0; c < buf.getNumChannels(); ++c) std::copy (x.begin() + (long) pos, x.begin() + (long) pos + n, buf.getWritePointer (c));
        p.processBlock (buf, midi);
        std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, out.begin() + (long) pos);
        if (rightOut && stereo) std::copy (buf.getReadPointer (1), buf.getReadPointer (1) + n, rightOut->begin() + (long) pos);
        pos += (size_t) n;
    }
    p.releaseResources();
    return out;
}

void writeWav (const juce::File& f, const std::vector<float>& l, const std::vector<float>& r, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (os == nullptr) return;
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24);
    if (auto w = wav.createWriterFor (os, opts))
    {
        juce::AudioBuffer<float> b (2, (int) l.size());
        std::copy (l.begin(), l.end(), b.getWritePointer (0));
        std::copy (r.begin(), r.end(), b.getWritePointer (1));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int intervalIndex (const char* name)
{
    const auto& list = hm::music::intervals();
    for (size_t i = 0; i < list.size(); ++i) if (juce::String (list[i].name) == name) return (int) i;
    jassertfalse; return 0;
}


// ---------------------------------------------------------------- recordings with bleed and echo
const std::vector<std::pair<int, double>> bleedLine = { { 60, .6 }, { 64, .5 }, { 67, .7 }, { -1, .6 }, { 65, .5 }, { 69, .5 }, { 72, .8 },
                                                        { -1, .7 }, { 71, .5 }, { 67, .6 }, { 64, .8 }, { -1, .6 }, { 62, .5 }, { 60, .9 } };

std::vector<bool> sungMask (const Vocal& v)
{
    std::vector<bool> m (v.x.size(), false);
    for (const auto& nt : v.notes)
        for (size_t i = (size_t) (nt.start * v.sr); i < std::min (m.size(), (size_t) (nt.end * v.sr)); ++i) m[i] = true;
    return m;
}

struct BleedScore { int right = 0, total = 0; double warble = 0, dropout = 0, gapDb = 0; };

// Harmony on a take with bleed and echo: notes right, share of in-note moments at a wrong pitch
// (warble), and how loud the harmony is in the gaps (where only the echo and the backing are) against the notes.
BleedScore bleedScore (HarmoniesProcessor& p, const Vocal& v, const std::vector<float>& take, int iv, std::vector<float>* outY = nullptr)
{
    onlyVoice1 (p, iv);
    const double sr = v.sr;
    const auto y = render (p, take, sr);
    if (outY) *outY = y;
    const int lat = p.getLatencySamples();
    BleedScore s;
    int frames = 0, bad = 0, gone = 0;
    for (const auto& nt : v.notes)
    {
        const int want = hm::music::harmonyNote (nt.midi, iv, 0, hm::music::Major);
        const double wantHz = 440.0 * std::pow (2.0, (want - 69) / 12.0);
        const float got = notePitchNear (y, sr, nt, lat, wantHz);
        ++s.total; if (got > 0 && std::abs (got - (float) want) < 0.35f) ++s.right;
        for (double t = nt.start + 0.08; t + 0.05 < nt.end - 0.05; t += 0.01)
        {
            const int i0 = (int) (t * sr) + lat;
            const float m = measureNear (y, i0, sr, wantHz);
            ++frames; if (m <= 0) ++gone; else if (std::abs (m - (float) want) > 0.5f) ++bad;
        }
    }
    s.warble = frames > 0 ? 100.0 * bad / frames : 100.0;
    s.dropout = frames > 0 ? 100.0 * gone / frames : 100.0;
    double eIn = 0, eGap = 0; size_t nIn = 0, nGap = 0;
    std::vector<int> where (take.size(), 0);   // 1 = sung, 2 = gap
    for (size_t i = 0; i < where.size(); ++i) where[i] = 2;
    for (const auto& nt : v.notes)
    {
        for (int i = (int) ((nt.start - 0.05) * sr); i < (int) ((nt.end + 0.15) * sr); ++i) if (i >= 0 && i < (int) where.size()) where[(size_t) i] = 0;
        for (int i = (int) ((nt.start + 0.1) * sr); i < (int) ((nt.end - 0.05) * sr); ++i) where[(size_t) i] = 1;
    }
    for (size_t i = (size_t) (0.5 * sr); i + (size_t) lat < y.size(); ++i)
    {
        const double o = y[i + (size_t) lat];
        if (where[i] == 1) { eIn += o * o; ++nIn; } else if (where[i] == 2) { eGap += o * o; ++nGap; }
    }
    s.gapDb = 10.0 * std::log10 ((eGap / std::max<size_t> (1, nGap) + 1e-14) / (eIn / std::max<size_t> (1, nIn) + 1e-14));
    return s;
}

// What the pitch reader itself hears on a take: the share of sung moments read as the note actually
// sung, and the share of moments between phrases read as a note (each would make the harmony sound).
struct Reading { double right = 0, wrong = 0, gapVoiced = 0; };
Reading readTake (const Vocal& v, const std::vector<float>& take, float focus)
{
    hm::HarmonyEngine e; e.prepare (v.sr);
    hm::EngineSettings s; s.focus = focus; e.setSettings (s);
    std::vector<float> o (take.size(), 0.0f);
    std::vector<hm::PitchFrame> fr;
    double lastT = -1;
    for (size_t i = 0; i < take.size(); i += 64)
    {
        const int n = (int) std::min<size_t> (64, take.size() - i);
        float* outs[hm::HarmonyEngine::kVoices] = { o.data() + i };
        for (int k = 1; k < hm::HarmonyEngine::kVoices; ++k) outs[k] = nullptr;
        e.process (&take[i], outs, n);
        const auto f = e.latestFrame();
        if ((double) f.time > lastT) { fr.push_back (f); lastT = (double) f.time; }
    }
    int inN = 0, inOk = 0, inWrong = 0, gN = 0, gV = 0;
    for (const auto& f : fr)
    {
        const double t = (double) f.time / v.sr;
        int state = 2; int midi = 0;   // 2 = between phrases
        for (const auto& nt : v.notes)
        {
            if (t > nt.start - 0.05 && t < nt.end + 0.15) state = 0;
            if (t > nt.start + 0.06 && t < nt.end - 0.04) { state = 1; midi = nt.midi; break; }
        }
        if (t < 0.3) state = 0;
        // An octave slip leaves the harmony on the same note name (the shift is the same), so it counts as right.
        // right = the exact note (an octave off would put the harmony an octave off too)
        const auto sameNote = [&] { return std::abs (f.midi - (float) midi) < 0.6f; };
        if (state == 1) { ++inN; if (f.voiced && sameNote()) ++inOk; else { if (f.voiced) ++inWrong;
            if (std::getenv ("HM_DUMP")) std::printf ("    miss t=%.3f want %d voiced %d midi %.2f clarity %.2f\n", t, midi, (int) f.voiced, f.midi, f.clarity); } }
        else if (state == 2) { ++gN; if (f.voiced) { ++gV; if (std::getenv ("HM_DUMP")) std::printf ("    gap t=%.3f midi %.2f clarity %.2f\n", t, f.midi, f.clarity); } }
    }
    Reading r;
    r.right = inN > 0 ? 100.0 * inOk / inN : 0;
    r.wrong = inN > 0 ? 100.0 * inWrong / inN : 0;
    r.gapVoiced = gN > 0 ? 100.0 * gV / gN : 0;
    return r;
}

void bleedSection (const juce::File& outDir)
{
    std::cout << "Bleed and echo (backing track leaking into the mic, echo trailing each phrase)\n";
    HarmoniesProcessor p;
    setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
    for (int who = 0; who < 2; ++who)
    {
        const double sr = who == 0 ? 48000.0 : 44100.0;
        auto line = bleedLine;
        if (who == 1) for (auto& n : line) if (n.first > 0) n.first -= 12;
        const auto v = sing (who == 0, sr, line, 31u + (unsigned) who);
        const auto mask = sungMask (v);
        {
            const auto rd = readTake (v, v.x, 0.5f);
            std::cout << "  clean take, pitch reader: sung moments read right " << juce::String (rd.right, 1) << "%, between phrases read as a note "
                      << juce::String (rd.gapVoiced, 1) << "%\n";
            check (rd.right >= 98.0 && rd.wrong < 1.0 && rd.gapVoiced < 1.0, "clean take: pitch reader exact");
            const auto sc = bleedScore (p, v, v.x, intervalIndex ("3rd above"));
            std::cout << "  " << (who == 0 ? "female" : "male") << ", clean take, 3rd above: " << sc.right << " of " << sc.total << " notes right, "
                      << juce::String (sc.warble, 1) << "% off-pitch moments, " << juce::String (sc.dropout, 1) << "% unclear, harmony in the gaps " << juce::String (sc.gapDb, 1) << " dB\n";
        }
        for (double db : { -20.0, -12.0, -6.0 })
        {
            const auto take = bleedmix::realWorld (v.x, mask, sr, db);
            double takeUnclear = 0;
            {
                int ok = 0, fr = 0, wob = 0; juce::String bad;
                for (const auto& nt : v.notes)
                {
                    const double f = 440.0 * std::pow (2.0, (nt.midi - 69) / 12.0);
                    const float g = notePitchNear (take, sr, nt, 0, f);
                    if (g > 0 && std::abs (g - (float) nt.midi) < 0.35f) ++ok; else bad << " " << juce::String (g, 1) << "/" << nt.midi;
                    for (double t = nt.start + 0.08; t + 0.05 < nt.end - 0.05; t += 0.01)
                    { const float m = measureNear (take, (int) (t * sr), sr, f); ++fr; if (m <= 0 || std::abs (m - (float) nt.midi) > 0.5f) ++wob; }
                }
                // The reader is scored over several takes (different singing and bleed each time) so one
                // unlucky moment can't decide it; the numbers are the average of the takes.
                std::vector<std::pair<Vocal, std::vector<float>>> takes;
                takes.push_back ({ v, take });
                for (unsigned k = 1; k < 8; ++k)
                {
                    auto vk = sing (who == 0, sr, line, 31u + (unsigned) who + 1000u * k);
                    auto tk = bleedmix::realWorld (vk.x, sungMask (vk), sr, db, -12.0, 5u + k);
                    takes.push_back ({ std::move (vk), std::move (tk) });
                }
                Reading atDefault;
                for (float fc : { 0.0f, 0.5f, 1.0f })
                {
                    Reading rd;

                    for (const auto& t : takes)
                    {
                        const auto r1 = readTake (t.first, t.second, fc);
                        rd.right += r1.right / (double) takes.size(); rd.wrong += r1.wrong / (double) takes.size(); rd.gapVoiced += r1.gapVoiced / (double) takes.size();
                    }
                    std::cout << "  pitch reader, ignore background " << (int) (fc * 100) << "%: sung moments read right "
                              << juce::String (rd.right, 1) << "%, wrong note " << juce::String (rd.wrong, 1) << "%, between phrases read as a note " << juce::String (rd.gapVoiced, 1) << "%\n";
                    const juce::String what = juce::String (who == 0 ? "female" : "male") + ", bleed " + juce::String ((int) db) + " dB, ignore background " + juce::String ((int) (fc * 100)) + "%: ";
                    if (fc > 0.4f && fc < 0.6f)   // the default
                    {
                        // The version before this check read (strict, exact note, same eight takes): right 83/69/44%
                        // and 83/62/42%, wrong 17/23/33% and 7/16/26%, between phrases 47/22/15% and 42/26/18%
                        // (female and male, bleed -20/-12/-6 dB). Now about 90/82/63% and 89/75/56% right,
                        // 6/12/17% and 7/12/11% wrong, 33/17/4% and 29/18/15% between phrases. The limits leave a
                        // few points for the small differences between computers.
                        atDefault = rd;
                        const double minRight = db < -15 ? 84.0 : db < -9 ? 71.0 : 52.0, maxWrong = db < -15 ? 9.0 : db < -9 ? 14.5 : 20.0, maxGap = db < -15 ? 38.0 : db < -9 ? 23.0 : 18.0;
                        check (rd.right >= minRight, what + "sung notes read right");
                        check (rd.wrong <= maxWrong, what + "few wrong notes");
                        check (rd.gapVoiced <= maxGap, what + "little harmony on the echo and backing between phrases");
                    }
                    if (fc > 0.9f) check (rd.gapVoiced <= atDefault.gapVoiced + 3.0 && rd.wrong <= atDefault.wrong + 1.0, what + "strictest setting reads no more in the gaps or wrong notes than the default");
                }
                takeUnclear = 100.0 * wob / std::max (1, fr);
                std::cout << "  (the take itself: reads right on " << ok << " of " << (int) v.notes.size() << " notes" << bad
                          << ", " << juce::String (100.0 * wob / std::max (1, fr), 1) << "% unclear moments)\n";
            }
            for (auto* name : { "3rd above", "9th above", "Octave below" })
            {
                std::vector<float> y;
                const auto sc = bleedScore (p, v, take, intervalIndex (name), &y);
                std::cout << "  " << (who == 0 ? "female" : "male") << ", bleed " << juce::String ((int) db) << " dB, " << name << ": "
                          << sc.right << " of " << sc.total << " notes right, " << juce::String (sc.warble, 1) << "% off-pitch moments, " << juce::String (sc.dropout, 1) << "% unclear, harmony in the gaps "
                          << juce::String (sc.gapDb, 1) << " dB\n";
                // The harmony carries the shifted bleed too, so it can only be as clear as the take itself.
                const bool heavy = db > -8.0;
                const juce::String what = juce::String (who == 0 ? "female" : "male") + ", bleed " + juce::String ((int) db) + " dB, " + name + ": ";
                // Before this check: off-pitch up to 35%, notes right down to 4 of 11, gaps as loud as -5 dB.
                check (sc.right >= sc.total - (heavy ? 4 : 3), what + "notes right");
                check (sc.warble <= 15.0, what + "harmony stays on its note (no warble)");
                check (sc.dropout <= takeUnclear + 25.0, what + "harmony about as clear as the take itself");
                check (sc.gapDb < (heavy ? -8.0 : -10.0), what + "harmony well down between phrases");
                if (outDir != juce::File() && who == 0 && std::string (name) == "3rd above")
                    writeWav (outDir.getChildFile ("bleed " + juce::String ((int) -db) + " dB - 3rd above.wav"), take, y, sr);
            }
        }
    }
}
}

// ---------------------------------------------------------------- a breathier, more lifelike singer
// For the Sound checks and the demos: breath noise that pulses with each vocal cycle (as in a real
// voice, where it is the noisy top that pitch shifting turns into a buzz), a little cycle-to-cycle
// jitter, a brighter top end, and notes that slide into each other (legato). -1 in the melody is a rest.
Vocal singReal (bool female, double sr, const std::vector<std::pair<int, double>>& melody, unsigned seed, double breath = 0.5)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    const double femaleF[5][5] = { { 850, 1220, 2810, 3800, 4950 }, { 600, 2200, 2900, 3900, 4950 }, { 330, 2700, 3200, 4100, 5000 },
                                   { 550, 920, 2700, 3700, 4950 }, { 400, 1000, 2700, 3700, 4950 } };
    const double maleF[5][5]   = { { 730, 1090, 2440, 3400, 4500 }, { 530, 1840, 2480, 3500, 4500 }, { 270, 2290, 3010, 3500, 4500 },
                                   { 570, 840, 2410, 3400, 4500 }, { 350, 900, 2300, 3300, 4500 } };
    const double bws[5] = { 80, 100, 140, 200, 300 }, gains[5] = { 1.0, 0.6, 0.4, 0.3, 0.25 };
    const double pi = juce::MathConstants<double>::pi;
    Vocal v; v.sr = sr;
    Resonator res[5], br[5], air;
    double F[5]; for (int i = 0; i < 5; ++i) F[i] = (female ? femaleF : maleF)[0][i];
    air.set (7500, 5000, sr, 1.0);
    double phase = 0, prevG = 0, wander = 0, curMidi = -1, env = 0, t = 0;
    const int block = 32;
    for (size_t k = 0; k < melody.size(); ++k)
    {
        const int midi = melody[k].first; const double dur = melody[k].second;
        const int n = (int) (dur * sr);
        const bool rest = midi < 0;
        const bool phraseStart = ! rest && (k == 0 || melody[k - 1].first < 0);
        const bool phraseEnd = ! rest && (k + 1 == melody.size() || melody[k + 1].first < 0);
        if (phraseStart) curMidi = midi - (k % 2 == 0 ? 0.5 : 0.0);   // some phrases scoop in
        const auto& Ft = (female ? femaleF : maleF)[k % 5];
        const size_t start = v.x.size();
        for (int i = 0; i < n; ++i, t += 1.0 / sr)
        {
            const double tn = i / sr;
            if (! rest)
            {
                curMidi += (midi - curMidi) * (1.0 - std::exp (-1.0 / (0.025 * sr)));   // slide into the note
                if (i % block == 0)
                    for (int r = 0; r < 5; ++r)
                    {
                        F[r] += (Ft[r] - F[r]) * (1.0 - std::exp (-block / (0.03 * sr)));
                        res[r].set (F[r], bws[r], sr, gains[r]); br[r].set (F[r], bws[r], sr, gains[r]);
                    }
            }
            wander += gauss (rng) * 0.01;
            wander *= 0.9995;
            const double vib = juce::jlimit (0.0, 1.0, (tn - 0.3) / 0.25) * 30.0 * std::sin (2 * pi * 5.3 * t);
            const double f0 = 440.0 * std::pow (2.0, (curMidi - 69 + (wander + vib) / 100.0) / 12.0);
            const double prev = phase;
            phase = std::fmod (phase + f0 / sr * (1.0 + 0.004 * gauss (rng)), 1.0);   // small jitter
            (void) prev;
            const double oq = 0.62;
            const double g = phase < oq * 0.66 ? 0.5 * (1 - std::cos (pi * phase / (oq * 0.66)))
                           : phase < oq ? std::cos (pi * (phase - oq * 0.66) / (oq * 0.68)) : 0.0;
            const double src = (g - prevG) * (sr / f0) * 0.05;
            prevG = g;
            // breath: louder while the vocal folds are open, as in a real voice
            const double nz = gauss (rng) * breath * 0.05 * (0.35 + 0.65 * g);
            double y = 0;
            for (int r = 0; r < 5; ++r) y += res[r].process (src) + br[r].process (nz);
            y += air.process (nz) * 0.8;
            // envelope: phrases swell in and fade out; rests are silent
            double target = rest ? 0.0 : 1.0;
            if (phraseEnd && dur - tn < 0.08) target = 0.0;
            env += (target - env) * (1.0 - std::exp (-1.0 / ((target > env ? 0.035 : 0.03) * sr)));
            v.x.push_back ((float) (y * env));
        }
        if (! rest) v.notes.push_back ({ midi, (double) start / sr, (double) (start + (size_t) n) / sr });
    }
    v.x.insert (v.x.end(), (size_t) (0.5 * sr), 0.0f);
    v.x.insert (v.x.begin(), (size_t) (0.3 * sr), 0.0f);
    for (auto& nt : v.notes) { nt.start += 0.3; nt.end += 0.3; }
    float peak = 0; for (float s : v.x) peak = std::max (peak, std::abs (s));
    for (float& s : v.x) s *= 0.5f / peak;
    return v;
}

// How "buzzy" the top end (5 to 12 kHz) is: how closely it repeats from one cycle to the next at the
// given note, 0 = like noise, 1 = a perfect repeat. Median over the steady middles of the notes.
float topRepeat (const std::vector<float>& y, double sr, const std::vector<SungNote>& notes, int latency, int semis)
{
    std::vector<float> h (y.size());
    hm::Biquad a1, a2, b1, b2;
    a1.design (hm::Biquad::HighPass, 5000, 0.5412, sr); a2.design (hm::Biquad::HighPass, 5000, 1.3066, sr);
    b1.design (hm::Biquad::LowPass, 12000, 0.5412, sr); b2.design (hm::Biquad::LowPass, 12000, 1.3066, sr);
    for (size_t i = 0; i < y.size(); ++i) h[i] = b2.process (b1.process (a2.process (a1.process (y[i]))));
    std::vector<float> got;
    const int W = (int) (0.03 * sr);
    for (const auto& nt : notes)
    {
        const double hzN = 440.0 * std::pow (2.0, (nt.midi + semis - 69) / 12.0);
        for (double t = nt.start + 0.15; t + 0.05 < nt.end - 0.1; t += 0.03)
        {
            const int i0 = (int) (t * sr) + latency;
            const int P = (int) std::lround (sr / hzN);
            double best = 0;
            for (int L = (int) (P * 0.95); L <= (int) (P * 1.05) + 1; ++L)
            {
                if (i0 + W + L >= (int) h.size()) break;
                double xy = 0, xx = 0, yy = 0;
                for (int i = 0; i < W; ++i) { const double p = h[(size_t) (i0 + i)], q = h[(size_t) (i0 + i + L)]; xy += p * q; xx += p * p; yy += q * q; }
                if (xx > 1e-12 && yy > 1e-12) best = std::max (best, xy / std::sqrt (xx * yy));
            }
            got.push_back ((float) best);
        }
    }
    if (got.empty()) return 0;
    std::nth_element (got.begin(), got.begin() + (long) got.size() / 2, got.end());
    return got[got.size() / 2];
}

// Pitch every 5 ms over [a, b) seconds of output (0 where unclear).
std::vector<float> pitchTrack (const std::vector<float>& y, double sr, double a, double b, int latency)
{
    std::vector<float> tr;
    const int n = (int) (0.045 * sr);
    for (double t = a; t < b; t += 0.005)
    {
        const int i0 = (int) (t * sr) + latency;
        tr.push_back (i0 + n < (int) y.size() ? measurePitch (y.data() + i0, n, sr) : 0.0f);
    }
    return tr;
}

// The settings 1.0 sounded like: no Smooth, Air or Glide, and the harmony copies all of the vibrato.
void rawSound (HarmoniesProcessor& p)
{
    setParam (p, "smooth", 0.0f); setParam (p, "air", 0.0f); setParam (p, "glide", 0.0f); setParam (p, "vibrato", 1.0f);
}

const std::vector<std::pair<int, double>> realFemale = { { 72, .45 }, { 74, .35 }, { 76, .55 }, { 77, .35 }, { 76, .4 }, { 74, .9 }, { -1, .35 },
                                                          { 69, .35 }, { 72, .35 }, { 74, .45 }, { 76, .35 }, { 79, .5 }, { 77, .35 }, { 76, 1.1 }, { -1, .3 },
                                                          { 72, .4 }, { 71, .4 }, { 69, .4 }, { 67, .5 }, { 72, 1.3 } };
const std::vector<std::pair<int, double>> realMale = { { 55, .45 }, { 57, .35 }, { 59, .55 }, { 60, .35 }, { 59, .4 }, { 57, .9 }, { -1, .35 },
                                                        { 52, .35 }, { 55, .35 }, { 57, .45 }, { 59, .35 }, { 62, .5 }, { 60, .35 }, { 59, 1.1 }, { -1, .3 },
                                                        { 55, .4 }, { 53, .4 }, { 52, .4 }, { 50, .5 }, { 55, 1.3 } };

// Share of energy above 5 kHz during the notes, in dB.
float topShare (const std::vector<float>& y, double sr, const std::vector<SungNote>& notes, int latency)
{
    hm::Biquad a1, a2; a1.design (hm::Biquad::HighPass, 5000, 0.5412, sr); a2.design (hm::Biquad::HighPass, 5000, 1.3066, sr);
    std::vector<float> h (y.size()); for (size_t i = 0; i < y.size(); ++i) h[i] = a2.process (a1.process (y[i]));
    double eh = 0, et = 0;
    for (const auto& nt : notes)
        for (int i = (int) ((nt.start + 0.1) * sr) + latency; i < (int) ((nt.end - 0.1) * sr) + latency && i < (int) y.size(); ++i)
        { eh += (double) h[(size_t) i] * h[(size_t) i]; et += (double) y[(size_t) i] * y[(size_t) i]; }
    return (float) (10.0 * std::log10 (eh / std::max (1e-12, et)));
}

void soundSection (const juce::File& outDir)
{
    if (std::getenv ("HM_SWEEP"))
    {
        const auto v = singReal (true, 48000.0, realFemale, 71u);
        std::cout << "lead top share " << topShare (v.x, 48000.0, v.notes, 0) << " repeat " << topRepeat (v.x, 48000.0, v.notes, 0, 0) << "\n";
        for (int iv : { intervalIndex ("3rd above"), intervalIndex ("5th above"), intervalIndex ("Octave above"), intervalIndex ("3rd below") })
            for (float sm : { 0.0f, 0.5f, 0.75f })
                for (float ai : { 0.0f, 0.5f, 0.7f })
                {
                    HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
                    onlyVoice1 (p, iv); setParam (p, "smooth", sm); setParam (p, "air", ai);
                    const auto y = render (p, v.x, 48000.0);
                    std::vector<float> got;
                    for (const auto& nt : v.notes)
                        got.push_back (topRepeat (y, 48000.0, { nt }, p.getLatencySamples(), hm::music::harmonyNote (nt.midi, iv, 0, hm::music::Major) - nt.midi));
                    std::nth_element (got.begin(), got.begin() + (long) got.size() / 2, got.end());
                    std::cout << hm::music::intervals()[(size_t) iv].name << " smooth " << sm << " air " << ai << ": repeat " << juce::String (got[got.size() / 2], 2)
                              << " top share " << juce::String (topShare (y, 48000.0, v.notes, p.getLatencySamples()), 1) << "\n";
                }
        return;
    }
    std::cout << "Sound (smoother, more human harmonies)\n";
    const double sr = 48000.0;
    const auto v = singReal (true, sr, realFemale, 71u);
    const int third = intervalIndex ("3rd above");

    // 1. buzz: the shifted top end repeats like a machine; Smooth and Air bring it back toward the voice
    {
        const float lead = topRepeat (v.x, sr, v.notes, 0, 0);
        float raw = 0, nowDefault = 0;
        int rawRight = 0, newRight = 0, measured = 0;
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, third);
            if (mode == 0) rawSound (p);
            const auto y = render (p, v.x, sr);
            const float r = topRepeat (y, sr, v.notes, p.getLatencySamples(), 0);
            // (the harmony's own pitch: measured at the harmony note, so search at the harmony period)
            float rh = 0;
            {
                std::vector<float> got;
                for (const auto& nt : v.notes)
                {
                    const int target = hm::music::harmonyNote (nt.midi, third, 0, hm::music::Major);
                    const float m = notePitch (y, sr, nt, p.getLatencySamples());
                    if (m > 0 && std::abs (m - (float) target) < 0.4f) (mode == 0 ? rawRight : newRight)++;
                    if (m > 0 && mode == 1) ++measured;
                    got.push_back (topRepeat (y, sr, { nt }, p.getLatencySamples(), target - nt.midi));
                }
                std::nth_element (got.begin(), got.begin() + (long) got.size() / 2, got.end());
                rh = got[got.size() / 2];
            }
            (void) r;
            (mode == 0 ? raw : nowDefault) = rh;
        }
        std::cout << "  top-end repeat (buzz), 0 = breathy, 1 = machine: lead " << juce::String (lead, 2)
                  << ", harmony before " << juce::String (raw, 2) << ", now " << juce::String (nowDefault, 2) << "\n";
        std::cout << "  3rd above on a breathy legato line: notes right before " << rawRight << ", now " << newRight << " of " << measured
                  << " long enough to measure\n";
        check (nowDefault < 0.6f * raw && nowDefault < lead + 0.15f, "Smooth and Air take the machine-like buzz out of the harmony's top end");
        check (newRight == measured && newRight >= rawRight && measured >= (int) v.notes.size() - 6, "harmony notes stay right with the new sound");
    }

    // 2. glide: the harmony slides to its next note instead of jumping between two grains
    {
        float jumpRaw = 0, jumpNew = 0, timeRaw = 0, timeNew = 0;
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, third);
            if (mode == 0) rawSound (p); else setParam (p, "vibrato", 1.0f);   // same vibrato, so only the glide differs
            const auto y = render (p, v.x, sr);
            float worst = 0; double tsum = 0; int tc = 0;
            for (size_t k = 1; k < v.notes.size(); ++k)
            {
                if (v.notes[k].start - v.notes[k - 1].end > 0.01) continue;   // legato steps only
                const auto tr = pitchTrack (y, sr, v.notes[k].start - 0.06, v.notes[k].start + 0.25, p.getLatencySamples());
                for (size_t i = 1; i < tr.size(); ++i)
                    if (tr[i] > 0 && tr[i - 1] > 0) worst = std::max (worst, std::abs (tr[i] - tr[i - 1]));
                // how long the harmony takes to get from 10% to 90% of the way to its new note
                const float from = (float) hm::music::harmonyNote (v.notes[k - 1].midi, third, 0, hm::music::Major);
                const float to = (float) hm::music::harmonyNote (v.notes[k].midi, third, 0, hm::music::Major);
                int i10 = -1, i90 = -1;
                for (size_t i = 0; i < tr.size(); ++i)
                {
                    if (tr[i] <= 0) continue;
                    const float f = (tr[i] - from) / (to - from);
                    if (i10 < 0 && f >= 0.1f) i10 = (int) i;
                    if (i90 < 0 && f >= 0.9f) { i90 = (int) i; break; }
                }
                if (i10 >= 0 && i90 > i10) { tsum += (i90 - i10) * 5.0; ++tc; }
            }
            (mode == 0 ? jumpRaw : jumpNew) = worst;
            (mode == 0 ? timeRaw : timeNew) = (float) (tsum / std::max (1, tc));
        }
        std::cout << "  moving to the next note (10 to 90% of the way): before " << juce::String (timeRaw, 0) << " ms, now "
                  << juce::String (timeNew, 0) << " ms; biggest 5 ms step before " << juce::String (jumpRaw, 2) << ", now " << juce::String (jumpNew, 2) << " semitones\n";
        check (timeNew > timeRaw + 8.0f && timeNew < 150.0f, "Glide slides to the next note, and still gets there");
    }

    // 3. vibrato: lower copies less of the singer's vibrato
    {
        float depth[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, third);
            setParam (p, "vibrato", mode == 0 ? 1.0f : 0.3f);
            const auto y = render (p, v.x, sr);
            std::vector<float> dev;
            for (const auto& nt : v.notes)
            {
                if (nt.end - nt.start < 0.85) continue;
                const auto tr = pitchTrack (y, sr, nt.start + 0.45, nt.end - 0.12, p.getLatencySamples());
                double sum = 0; int c = 0; for (float m : tr) if (m > 0) { sum += m; ++c; }
                if (c < 10) continue;
                const double mean = sum / c;
                for (float m : tr) if (m > 0) dev.push_back ((float) std::abs (m - mean));
            }
            double s = 0; for (float d : dev) s += d;
            depth[mode] = dev.empty() ? 0.0f : (float) (s / (double) dev.size());
        }
        std::cout << "  vibrato depth in the harmony: copying all " << juce::String (depth[0] * 100, 0) << " cents, at 30% "
                  << juce::String (depth[1] * 100, 0) << " cents\n";
        check (depth[1] < 0.55f * depth[0], "Vibrato control steadies the harmony");
    }

    // 4. phrases ease in rather than starting at full level
    {
        float jump[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, third);
            if (mode == 0) rawSound (p);
            const auto y = render (p, v.x, sr);
            const int lat = p.getLatencySamples();
            double sum = 0; int c = 0;
            for (size_t k = 0; k < v.notes.size(); ++k)
            {
                if (k > 0 && v.notes[k].start - v.notes[k - 1].end < 0.01) continue;   // phrase starts only
                const int i0 = (int) (v.notes[k].start * sr) + lat;
                sum += rmsDb (y, i0, i0 + (int) (0.03 * sr)) - rmsDb (y, i0 + (int) (0.12 * sr), i0 + (int) (0.2 * sr)); ++c;
            }
            jump[mode] = (float) (sum / std::max (1, c));
        }
        std::cout << "  first 30 ms of each phrase vs the note: before " << juce::String (jump[0], 1) << " dB, now " << juce::String (jump[1], 1) << " dB\n";
        check (jump[1] < jump[0] - 1.0f, "phrases ease in");
    }

    // 5. demos: before (1.0 sound) and 1.1, on a breathier legato line, high and low voice (1.1's preset names;
    // the 1.2 demos are made in humanSection)
    if (outDir != juce::File() && std::getenv ("HM_DEMOS_11") != nullptr)
    {
        const auto m = singReal (false, sr, realMale, 72u);
        writeWav (outDir.getChildFile ("Higher voice - no harmony.wav"), v.x, v.x, sr);
        writeWav (outDir.getChildFile ("Lower voice - no harmony.wav"), m.x, m.x, sr);
        auto demo = [&] (const Vocal& voc, const juce::String& who, const juce::String& preset, bool before)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == preset) p.setCurrentProgram (i);
            if (before) rawSound (p);
            std::vector<float> r; const auto l = render (p, voc.x, sr, true, &r);
            writeWav (outDir.getChildFile (who + " - " + preset + (before ? " - before" : " - now") + ".wav"), l, r, sr);
        };
        for (const char* pr : { "3rd Above", "3rd and 5th (triad)", "Big Pop Stack", "Octaves Up and Down" })
            for (bool before : { true, false }) demo (v, "Higher voice", pr, before);
        for (const char* pr : { "3rd Above and Below", "Deep Octave Below" })
            for (bool before : { true, false }) demo (m, "Lower voice", pr, before);
        for (const char* pr : { "Smooth R&B Stack", "Gospel Stack", "Soft Falsetto Octave", "Second Singer 3rd", "Ghost Doubles" })
            demo (v, "Higher voice", pr, false);
        demo (m, "Lower voice", "Low Warm 3rds", false);
        demo (m, "Lower voice", "Gospel Stack", false);
    }
}

// ---------------------------------------------------------------- 1.2: voices that sound like separate people, and sit in a mix
// The 1.1 defaults, for comparison.
void sound11 (HarmoniesProcessor& p)
{
    setParam (p, "tune", 0.7f); setParam (p, "humanize", 0.25f); setParam (p, "vibrato", 0.8f); setParam (p, "blend", 0.0f);
}

// How closely a harmony's pitch wobble follows the lead's, on the long notes: 1 = in lockstep, 0 = unrelated.
// The best match over 0 to 45 ms of lateness, so a voice that is only late still counts as following.
float lockstep (const std::vector<float>& lead, const std::vector<float>& y, double sr, const std::vector<SungNote>& notes, int latency)
{
    double best = -1;
    for (int lagMs = 0; lagMs <= 45; lagMs += 5)
    {
        double sxy = 0, sxx = 0, syy = 0;
        for (const auto& nt : notes)
        {
            if (nt.end - nt.start < 0.85) continue;
            const auto a = pitchTrack (lead, sr, nt.start + 0.45, nt.end - 0.15, 0);
            const auto b = pitchTrack (y, sr, nt.start + 0.45 + lagMs / 1000.0, nt.end - 0.15 + lagMs / 1000.0, latency);
            double ma = 0, mb = 0; int c = 0;
            for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) if (a[i] > 0 && b[i] > 0) { ma += a[i]; mb += b[i]; ++c; }
            if (c < 20) continue;
            ma /= c; mb /= c;
            for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
                if (a[i] > 0 && b[i] > 0) { const double da = a[i] - ma, db = b[i] - mb; sxy += da * db; sxx += da * da; syy += db * db; }
        }
        if (sxx > 0 && syy > 0) best = std::max (best, sxy / std::sqrt (sxx * syy));
    }
    return (float) best;
}

// When a voice starts each phrase, compared with the lead (ms), one number per phrase.
std::vector<float> phraseLateness (const std::vector<float>& lead, const std::vector<float>& y, double sr, const std::vector<SungNote>& notes, int latency)
{
    auto onset = [&] (const std::vector<float>& x, int from, int to, float thrDb)
    {
        for (int i = std::max (0, from); i + 64 < std::min ((int) x.size(), to); i += 16)
            if (rmsDb (x, i, i + 64) > thrDb) return i;
        return -1;
    };
    std::vector<float> out;
    for (size_t k = 0; k < notes.size(); ++k)
    {
        if (k > 0 && notes[k].start - notes[k - 1].end < 0.01) continue;   // phrase starts only
        const int a = (int) ((notes[k].start - 0.05) * sr), b = (int) ((notes[k].start + 0.3) * sr);
        const float peakLead = rmsDb (lead, (int) ((notes[k].start + 0.15) * sr), (int) ((notes[k].start + 0.3) * sr));
        const float peakY = rmsDb (y, (int) ((notes[k].start + 0.15) * sr) + latency, (int) ((notes[k].start + 0.3) * sr) + latency);
        const int la = onset (lead, a, b, peakLead - 20.0f), ya = onset (y, a + latency, b + latency + (int) (0.06 * sr), peakY - 20.0f);
        if (la >= 0 && ya >= 0) out.push_back ((float) (1000.0 * (ya - latency - la) / sr));
    }
    return out;
}

float correlation (const std::vector<float>& a, const std::vector<float>& b, int from, int to)
{
    double xy = 0, xx = 0, yy = 0;
    for (int i = std::max (0, from); i < std::min ({ to, (int) a.size(), (int) b.size() }); ++i) { xy += (double) a[(size_t) i] * b[(size_t) i]; xx += (double) a[(size_t) i] * a[(size_t) i]; yy += (double) b[(size_t) i] * b[(size_t) i]; }
    return xx > 0 && yy > 0 ? (float) (xy / std::sqrt (xx * yy)) : 0.0f;
}

// Energy from 2 to 5 kHz (where the ear finds the lead's words), in dB.
float presenceDb (const std::vector<float>& y, double sr, const std::vector<SungNote>& notes, int latency)
{
    hm::Biquad h1, h2, l1, l2;
    h1.design (hm::Biquad::HighPass, 2000, 0.5412, sr); h2.design (hm::Biquad::HighPass, 2000, 1.3066, sr);
    l1.design (hm::Biquad::LowPass, 5000, 0.5412, sr); l2.design (hm::Biquad::LowPass, 5000, 1.3066, sr);
    // ...compared with the body of the voice, 300 Hz to 1.2 kHz
    hm::Biquad bh1, bh2, bl1, bl2;
    bh1.design (hm::Biquad::HighPass, 300, 0.5412, sr); bh2.design (hm::Biquad::HighPass, 300, 1.3066, sr);
    bl1.design (hm::Biquad::LowPass, 1200, 0.5412, sr); bl2.design (hm::Biquad::LowPass, 1200, 1.3066, sr);
    std::vector<float> f (y.size()), g (y.size());
    // twice through each filter: the body is about 30 dB louder, and must not leak into the word range
    hm::Biquad h3 = h1, h4 = h2, l3 = l1, l4 = l2;
    for (size_t i = 0; i < y.size(); ++i)
    {
        f[i] = l4.process (l3.process (l2.process (l1.process (h4.process (h3.process (h2.process (h1.process (y[i]))))))));
        g[i] = bl2.process (bl1.process (bh2.process (bh1.process (y[i]))));
    }
    double e = 0, et = 0;
    for (const auto& nt : notes)
        for (int i = (int) ((nt.start + 0.1) * sr) + latency; i < (int) ((nt.end - 0.1) * sr) + latency && i < (int) y.size(); ++i)
        { e += (double) f[(size_t) i] * f[(size_t) i]; et += (double) g[(size_t) i] * g[(size_t) i]; }
    return (float) (10.0 * std::log10 (e / std::max (1e-12, et)));
}

void humanSection (const juce::File& outDir)
{
    std::cout << "Human voices and blend (1.2)\n";
    const double sr = 48000.0;
    const auto v = singReal (true, sr, realFemale, 71u);
    const int third = intervalIndex ("3rd above");
    auto harmonyOnly = [&] (HarmoniesProcessor& p) { setParam (p, "lead", -60.0f); };

    // 1. the voice no longer wobbles in lockstep with the lead
    {
        float ls[2] {};
        int right[2] {}, measured[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, third);
            if (mode == 0) sound11 (p);
            else { setParam (p, "tune", 0.6f); setParam (p, "humanize", 0.55f); setParam (p, "vibrato", 0.25f); setParam (p, "blend", 0.0f); }   // the 1.2 defaults
            harmonyOnly (p);
            const auto y = render (p, v.x, sr);
            ls[mode] = lockstep (v.x, y, sr, v.notes, p.getLatencySamples());
            for (const auto& nt : v.notes)
            {
                const float m = notePitch (y, sr, nt, p.getLatencySamples());
                if (m <= 0) continue;
                ++measured[mode];
                if (std::abs (m - (float) hm::music::harmonyNote (nt.midi, third, 0, hm::music::Major)) < 0.4f) ++right[mode];
            }
        }
        std::cout << "  how closely the harmony's wobble follows yours (1 = lockstep): 1.1 " << juce::String (ls[0], 2) << ", now " << juce::String (ls[1], 2) << "\n";
        std::cout << "  harmony notes right with the human settings: " << right[1] << " of " << measured[1] << "\n";
        check (ls[1] < ls[0] - 0.2f, "each harmony voice wobbles on its own, not in lockstep with the lead");
        check (right[1] == measured[1] && measured[1] >= (int) v.notes.size() - 6, "harmony notes stay right with the human settings");
    }

    // 2. timing: a different lateness each phrase, like a real singer, instead of one fixed delay
    {
        float spread[2] {}, mean[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, intervalIndex ("Double"));
            if (mode == 0) sound11 (p); else setParam (p, "humanize", 0.8f);
            harmonyOnly (p); setParam (p, "smooth", 0.0f);   // no phrase ease-in, so the start is sharp enough to time
            std::vector<float> late;
            for (unsigned take = 0; take < 3; ++take)
            {
                const auto vv = singReal (true, sr, realFemale, 90u + take);
                const auto y = render (p, vv.x, sr);
                const auto l = phraseLateness (vv.x, y, sr, vv.notes, p.getLatencySamples());
                late.insert (late.end(), l.begin(), l.end());
                p.reset();
            }
            double m = 0; for (float x : late) m += x; m /= std::max<size_t> (1, late.size());
            double var = 0; for (float x : late) var += (x - m) * (x - m); var /= std::max<size_t> (1, late.size());
            spread[mode] = (float) std::sqrt (var); mean[mode] = (float) m;
        }
        std::cout << "  double's lateness per phrase: 1.1 " << juce::String (mean[0], 0) << " ms give or take " << juce::String (spread[0], 1)
                  << ", now " << juce::String (mean[1], 0) << " ms give or take " << juce::String (spread[1], 1) << "\n";
        check (spread[1] > spread[0] + 2.0f && mean[1] > 15.0f && mean[1] < 60.0f, "each phrase comes in at its own, natural lateness");
    }

    // 3. two doubles are two different singers, not one copy twice (one copy twice is what sounds phasey).
    // Measured as how alike the two voices are at the best time offset between them.
    {
        float corr[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "Wide Doubles") p.setCurrentProgram (i);
            if (mode == 0) sound11 (p);
            harmonyOnly (p); setParam (p, "blend", 0.0f); setParam (p, "width", 1.0f);
            setParam (p, HarmoniesProcessor::voiceId (0, "pan"), -1.0f); setParam (p, HarmoniesProcessor::voiceId (1, "pan"), 1.0f);
            std::vector<float> r; const auto l = render (p, v.x, sr, true, &r);
            double sum = 0; int c = 0;
            for (const auto& nt : v.notes)
            {
                if (nt.end - nt.start < 0.4) continue;
                const int a = (int) ((nt.start + 0.1) * sr) + p.getLatencySamples(), b = (int) ((nt.end - 0.1) * sr) + p.getLatencySamples();
                float best = 0;
                for (int lag = -(int) (0.04 * sr); lag <= (int) (0.04 * sr); lag += 2)
                {
                    double xy = 0, xx = 0, yy = 0;
                    for (int i = a; i < b; i += 3)
                    {
                        const int j = i + lag; if (j < 0 || j >= (int) r.size() || i >= (int) l.size()) continue;
                        xy += (double) l[(size_t) i] * r[(size_t) j]; xx += (double) l[(size_t) i] * l[(size_t) i]; yy += (double) r[(size_t) j] * r[(size_t) j];
                    }
                    if (xx > 0 && yy > 0) best = std::max (best, (float) (xy / std::sqrt (xx * yy)));
                }
                sum += best; ++c;
            }
            corr[mode] = (float) (sum / std::max (1, c));
        }
        std::cout << "  left and right double alike at their best offset (1 = one copy twice): 1.1 " << juce::String (corr[0], 2) << ", now " << juce::String (corr[1], 2) << "\n";
        check (corr[1] < corr[0] - 0.1f, "doubles sound like separate takes");
    }

    // 4. Blend: less of the range where the lead's words are, and the harmony's loud moments evened out
    {
        float pres[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            onlyVoice1 (p, third); harmonyOnly (p);
            setParam (p, "blend", mode == 0 ? 0.0f : 0.6f);
            std::vector<float> r; const auto y = render (p, v.x, sr, true, &r);
            pres[mode] = presenceDb (y, sr, v.notes, p.getLatencySamples());
        }
        // a steady part with one moment 10 dB louder
        float burst[2] {};
        for (int mode = 0; mode < 2; ++mode)
        {
            hm::BlendBus bb; bb.prepare (sr);
            std::vector<float> y ((size_t) (3 * sr));
            for (size_t i = 0; i < y.size(); ++i)
            {
                const double t = (double) i / sr;
                float x = 0.1f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440.0 * t);
                if (t > 2.0 && t < 2.3) x *= 3.16f;
                float R = x; bb.process (x, R, mode == 0 ? 0.0f : 0.6f); y[i] = x;
            }
            burst[mode] = rmsDb (y, (int) (2.1 * sr), (int) (2.3 * sr)) - rmsDb (y, (int) (1.5 * sr), (int) (1.9 * sr));
        }
        std::cout << "  harmony's word range (2-5 kHz) against its body (300 Hz-1.2 kHz): Blend off " << juce::String (pres[0], 1) << " dB, at 60% "
                  << juce::String (pres[1], 1) << " dB; a moment 10 dB louder comes out " << juce::String (burst[0], 1) << " dB -> " << juce::String (burst[1], 1) << " dB louder\n";
        check (pres[1] < pres[0] - 2.0f, "Blend makes room for the lead's words");
        check (burst[1] < burst[0] - 1.5f && burst[1] > 4.0f, "Blend evens out the harmony's loudest moments, without flattening them");
    }

    // 5. presets by role, all different
    {
        juce::StringArray roles;
        for (const auto& pr : HarmoniesProcessor::presets()) roles.addIfNotAlreadyThere (pr.category);
        check (roles == juce::StringArray ({ "Lead", "Doubles", "Harmonies", "Stacks", "Effects" }), "presets grouped by role: Lead, Doubles, Harmonies, Stacks, Effects");
        bool sorted = true; juce::String last; juce::StringArray seen;
        for (const auto& pr : HarmoniesProcessor::presets())
        {
            if (juce::String (pr.category) != last) { sorted = sorted && ! seen.contains (pr.category); seen.add (pr.category); last = pr.category; }
        }
        check (sorted, "each role's presets sit together");
        // no two presets set the same voices
        bool distinct = true;
        const auto& list = HarmoniesProcessor::presets();
        for (size_t i = 0; i < list.size(); ++i)
            for (size_t j = i + 1; j < list.size(); ++j)
            {
                bool same = true;
                for (int k = 0; k < 4; ++k) same = same && list[i].v[k].interval == list[j].v[k].interval && std::abs (list[i].v[k].tone - list[j].v[k].tone) < 0.3f;
                if (same) { distinct = false; std::cout << "    same voices: " << list[i].name << " and " << list[j].name << "\n"; }
            }
        check (distinct, "every preset sings a different set of voices");
    }

    // 6. demos: 1.1 (before) and 1.2 (now)
    if (outDir != juce::File())
    {
        const auto m = singReal (false, sr, realMale, 72u);
        auto demo = [&] (const Vocal& voc, const juce::String& who, const juce::String& preset, const juce::String& label)
        {
            HarmoniesProcessor p; setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
            for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == preset) p.setCurrentProgram (i);
            std::vector<float> r; const auto l = render (p, voc.x, sr, true, &r);
            writeWav (outDir.getChildFile (who + " - " + (label.isEmpty() ? preset : label) + ".wav"), l, r, sr);
        };
        writeWav (outDir.getChildFile ("Higher voice - no harmony.wav"), v.x, v.x, sr);
        writeWav (outDir.getChildFile ("Lower voice - no harmony.wav"), m.x, m.x, sr);
        // the same parts as the 1.1 demos they replace, then a few of the new roles
        for (const char* pr : { "3rd Above", "Pop Stack", "Wide Doubles", "Gospel Choir", "R&B Stack", "Thicker Lead", "Tight Double", "Quad Doubles", "Choir Wash" })
            demo (v, "Higher voice", pr, {});
        for (const char* pr : { "3rds Above and Below", "6th Below", "Lead with Low Shadow" })
            demo (m, "Lower voice", pr, {});
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 4 && juce::String (argv[1]) == "--render")   // debug: HarmoniesTest --render in.wav out.wav interval
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (new juce::FileInputStream (juce::File (argv[2])), true));
        juce::AudioBuffer<float> b ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
        std::vector<float> x (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
        HarmoniesProcessor p; onlyVoice1 (p, juce::String (argv[4]).getIntValue());
        const auto y = render (p, x, rd->sampleRate);
        writeWav (juce::File (argv[3]), x, y, rd->sampleRate);
        return 0;
    }
    if (argc > 1 && juce::String (argv[1]) == "--sound")   // just the sound checks (and demos): HarmoniesTest --sound [folder]
    {
        soundSection (argc > 2 ? juce::File (argv[2]) : juce::File());
        std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "--human")   // just the 1.2 human and blend checks (and demos): HarmoniesTest --human [folder]
    {
        humanSection (argc > 2 ? juce::File (argv[2]) : juce::File());
        std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
        return failures == 0 ? 0 : 1;
    }
    if (argc > 1 && juce::String (argv[1]) == "--bleed")   // just the bleed and echo checks: HarmoniesTest --bleed [folder]
    {
        bleedSection (argc > 2 ? juce::File (argv[2]) : juce::File());
        std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
        return failures == 0 ? 0 : 1;
    }
    const juce::File outDir = argc > 1 ? juce::File (argv[1]) : juce::File();
    if (outDir != juce::File()) outDir.createDirectory();

    // ------------------------------------------------ 1. interval maths
    std::cout << "Intervals in key\n";
    {
        using namespace hm::music;
        const int C = 0, A = 9;
        check (harmonyNote (60, intervalIndex ("3rd above"), C, Major) == 64, "C major: 3rd above C4 is E4");
        check (harmonyNote (62, intervalIndex ("3rd above"), C, Major) == 65, "C major: 3rd above D4 is F4 (minor 3rd, stays in key)");
        check (harmonyNote (60, intervalIndex ("5th above"), C, Major) == 67, "C major: 5th above C4 is G4");
        check (harmonyNote (71, intervalIndex ("5th above"), C, Major) == 77, "C major: 5th above B4 is F5 (in key)");
        check (harmonyNote (60, intervalIndex ("9th above"), C, Major) == 74, "C major: 9th above C4 is D5");
        check (harmonyNote (64, intervalIndex ("9th above"), C, Major) == 77, "C major: 9th above E4 is F5");
        check (harmonyNote (64, intervalIndex ("3rd below"), C, Major) == 60, "C major: 3rd below E4 is C4");
        check (harmonyNote (69, intervalIndex ("3rd above"), A, Minor) == 72, "A minor: 3rd above A4 is C5");
        check (harmonyNote (69, intervalIndex ("6th above"), A, Minor) == 77, "A minor: 6th above A4 is F5");
        check (harmonyNote (69, intervalIndex ("Octave above"), A, Minor) == 81, "octave above is 12 semitones");
        check (harmonyNote (69, intervalIndex ("Octave below"), A, Minor) == 57, "octave below is 12 semitones");
        check (harmonyNote (69, intervalIndex ("Double"), A, Minor) == 69, "double is the same note");
        check (harmonyNote (62, intervalIndex ("3rd above"), C, Fixed) == 66, "no key: 3rd above is always 4 semitones");
        check (harmonyNote (62, intervalIndex ("9th above"), C, Fixed) == 76, "no key: 9th above is always 14 semitones");
        check (harmonyNote (68, intervalIndex ("3rd above"), A, HarmonicMinor) == 71, "A harmonic minor: 3rd above G#4 is B4");
        // a note outside the key is first placed on the nearest key note
        check (nearestInScale (61.2f, C, Major) == 60 || nearestInScale (61.2f, C, Major) == 62, "C# placed on a C major note");
        int key = -1; bool minor = false; double conf = 0;
        double hist[12] {}; for (int s : { 0, 2, 4, 5, 7, 9, 11 }) hist[(s + 7) % 12] = (s == 0 || s == 7 || s == 4) ? 3.0 : 1.5;
        estimateKey (hist, key, minor, conf);
        check (key == 7 && ! minor, "key finder: G major profile gives G major");
    }

    // ------------------------------------------------ 2. buses, latency, lead timing
    std::cout << "Layouts, latency and lead timing\n";
    {
        HarmoniesProcessor p;
        juce::AudioProcessor::BusesLayout mono, stereo, monoToStereo, quad;
        mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
        stereo.inputBuses.add (juce::AudioChannelSet::stereo()); stereo.outputBuses.add (juce::AudioChannelSet::stereo());
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono()); monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        quad.inputBuses.add (juce::AudioChannelSet::quadraphonic()); quad.outputBuses.add (juce::AudioChannelSet::quadraphonic());
        check (p.checkBusesLayoutSupported (mono), "mono track supported");
        check (p.checkBusesLayoutSupported (stereo), "stereo track supported");
        check (p.checkBusesLayoutSupported (monoToStereo), "mono in, stereo out supported");
        check (! p.checkBusesLayoutSupported (quad), "quad not offered");

        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            onlyVoice1 (p, 0);
            setParam (p, "lead", 0.0f);
            std::vector<float> x ((size_t) (sr * 0.5), 0.0f);
            x[1000] = 1.0f;
            const auto y = render (p, x, sr);
            const int lat = p.getLatencySamples();
            int peakAt = 0; for (int i = 0; i < (int) y.size(); ++i) if (std::abs (y[(size_t) i]) > std::abs (y[(size_t) peakAt])) peakAt = i;
            check (peakAt == 1000 + lat && std::abs (y[(size_t) peakAt] - 1.0f) < 1e-4f,
                   "lead comes out exactly " + juce::String (lat) + " samples late at " + juce::String (sr) + " Hz (got " + juce::String (peakAt - 1000) + ")");
            std::cout << "  latency at " << sr << " Hz: " << lat << " samples (" << juce::String (1000.0 * lat / sr, 1) << " ms)\n";
            check (lat < sr * 0.05, "latency under 50 ms");
        }
    }

    // ------------------------------------------------ 3. every interval lands on the right note
    std::cout << "Harmony notes (synthetic sung vocals, every interval, every note)\n";
    const std::vector<std::pair<int, double>> femaleLine = { { 60, .55 }, { 62, .45 }, { 64, .5 }, { 65, .45 }, { 67, .7 }, { 69, .5 },
                                                             { 71, .45 }, { 72, .8 }, { -1, .2 }, { 74, .5 }, { 76, .6 }, { 79, .6 }, { 72, .7 } };
    const std::vector<std::pair<int, double>> maleLine = { { 48, .6 }, { 50, .5 }, { 52, .5 }, { 53, .5 }, { 55, .7 }, { 57, .5 },
                                                           { 59, .5 }, { 60, .8 }, { -1, .2 }, { 47, .6 }, { 45, .6 }, { 43, .7 } };
    {
        HarmoniesProcessor p;
        setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
        const char* intervalNames[] = { "Octave below", "6th below", "5th below", "4th below", "3rd below", "Double", "2nd above",
                                        "3rd above", "4th above", "5th above", "6th above", "7th above", "Octave above",
                                        "9th above", "10th above", "11th above", "12th above" };
        for (int who = 0; who < 2; ++who)
        {
            const double sr = who == 0 ? 48000.0 : 44100.0;
            const auto v = sing (who == 0, sr, who == 0 ? femaleLine : maleLine, 11u + (unsigned) who);
            int total = 0, right = 0; double worst = 0, sumAbs = 0;
            for (auto* name : intervalNames)
            {
                const int iv = intervalIndex (name);
                onlyVoice1 (p, iv, 1.0f);
                const auto y = render (p, v.x, sr);
                int ivRight = 0, ivTotal = 0;
                for (const auto& nt : v.notes)
                {
                    const int want = hm::music::harmonyNote (nt.midi, iv, 0, hm::music::Major);
                    if (want < 36 || want > 96) continue;
                    const float got = notePitch (y, sr, nt, p.getLatencySamples());
                    const double err = got > 0 ? std::abs (got - (float) want) * 100.0 : 999.0;
                    ++total; ++ivTotal;
                    if (err <= 35.0) { ++right; ++ivRight; sumAbs += err; worst = std::max (worst, err); }
                    else std::cout << "    at " << juce::String (nt.start, 2) << " s, " << (who == 0 ? "female " : "male ") << name << ": sung " << HarmoniesProcessor::noteName (nt.midi)
                                   << ", wanted " << HarmoniesProcessor::noteName (want) << ", got " << (got > 0 ? juce::String (got, 2) : juce::String ("no pitch")) << "\n";
                }
                if (ivRight != ivTotal && outDir != juce::File())
                    writeWav (outDir.getChildFile (juce::String ("missed - ") + (who == 0 ? "female " : "male ") + name + ".wav"), v.x, y, sr);
                check (ivRight == ivTotal, juce::String (who == 0 ? "female " : "male ") + name + ": " + juce::String (ivRight) + " of " + juce::String (ivTotal) + " notes right");
            }
            std::cout << "  " << (who == 0 ? "female" : "male") << " voice: " << right << " of " << total << " harmony notes right, average "
                      << juce::String (sumAbs / std::max (1, right), 1) << " cents off, worst " << juce::String (worst, 1) << " cents\n";
        }
    }

    // ------------------------------------------------ 4. harmony level matches the lead
    std::cout << "Level match\n";
    {
        HarmoniesProcessor p;
        const auto v = sing (true, 48000.0, femaleLine, 21u);
        for (auto* name : { "3rd above", "5th above", "9th above", "Octave above", "12th above", "Octave below", "3rd below" })
        {
            onlyVoice1 (p, intervalIndex (name));
            const auto y = render (p, v.x, 48000.0);
            const int lat = p.getLatencySamples();
            double worst = 0, sum = 0;
            for (const auto& nt : v.notes)
            {
                const int a = (int) ((nt.start + 0.15) * 48000.0), b = (int) ((nt.end - 0.08) * 48000.0);
                const float d = rmsDb (y, a + lat, b + lat) - rmsDb (v.x, a, b);
                worst = std::max (worst, (double) std::abs (d)); sum += std::abs (d);
                if (std::abs (d) > 3.0f) std::cout << "    note " << HarmoniesProcessor::noteName (nt.midi) << " at " << juce::String (nt.start, 2) << " s: " << juce::String (d, 1) << " dB\n";
            }
            if (outDir != juce::File()) writeWav (outDir.getChildFile (juce::String ("level - ") + name + ".wav"), v.x, y, 48000.0);
            const double avg = sum / (double) v.notes.size();
            std::cout << "  " << name << ": harmony on average " << juce::String (avg, 1) << " dB from the lead, worst note " << juce::String (worst, 1) << " dB\n";
            check (avg < 2.0 && worst < 6.0, juce::String (name) + " level follows the lead");
        }
    }

    // ------------------------------------------------ 5. every preset, every rate, mono and stereo
    std::cout << "Presets\n";
    {
        HarmoniesProcessor p;
        setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto v = sing (true, sr, femaleLine, 31u);
            for (int i = 0; i < p.getNumPrograms(); ++i)
            {
                p.setCurrentProgram (i);
                for (bool stereo : { true, false })
                {
                    std::vector<float> r;
                    const auto l = render (p, v.x, sr, stereo, &r, 5u + (unsigned) i);
                    bool finite = true; float peak = 0;
                    for (size_t k = 0; k < l.size(); ++k)
                    {
                        finite = finite && std::isfinite (l[k]) && (! stereo || std::isfinite (r[k]));
                        peak = std::max (peak, std::abs (l[k]));
                        if (stereo) peak = std::max (peak, std::abs (r[k]));
                    }
                    const juce::String what = p.getProgramName (i) + " at " + juce::String (sr) + (stereo ? " stereo" : " mono");
                    check (finite, what + ": no NaN or infinite values");
                    check (peak < 2.0f && peak > 0.2f, what + ": sensible level (peak " + juce::String (peak, 2) + ")");
                    if (stereo && (int) sr == 48000 && outDir != juce::File())
                        writeWav (outDir.getChildFile ("female - " + p.getProgramName (i) + ".wav"), l, r, sr);
                }
            }
        }
        if (outDir != juce::File())
        {
            const auto v = sing (true, 48000.0, femaleLine, 31u);
            writeWav (outDir.getChildFile ("female - dry.wav"), v.x, v.x, 48000.0);
            const auto m = sing (false, 48000.0, maleLine, 32u);
            writeWav (outDir.getChildFile ("male - dry.wav"), m.x, m.x, 48000.0);
            for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "3rds Above and Below") p.setCurrentProgram (i);
            std::vector<float> r; const auto l = render (p, m.x, 48000.0, true, &r);
            writeWav (outDir.getChildFile ("male - 3rds Above and Below.wav"), l, r, 48000.0);
        }
    }

    // ------------------------------------------------ 6. find key
    std::cout << "Find key\n";
    {
        HarmoniesProcessor p;
        setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
        // a line in E minor, sung twice (about 14 s)
        std::vector<std::pair<int, double>> line = { { 64, .6 }, { 67, .5 }, { 71, .6 }, { 69, .5 }, { 67, .5 }, { 66, .5 },
                                                     { 64, .9 }, { -1, .2 }, { 59, .5 }, { 62, .5 }, { 64, .7 }, { 66, .4 }, { 67, .6 }, { 64, .9 } };
        auto twice = line; twice.insert (twice.end(), line.begin(), line.end());
        const auto v = sing (true, 48000.0, twice, 41u);
        p.prepareToPlay (48000.0, 512);
        p.startFindKey();
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
        for (size_t pos = 0; pos + 512 <= v.x.size(); pos += 512)
        {
            for (int c = 0; c < 2; ++c) std::copy (v.x.begin() + (long) pos, v.x.begin() + (long) pos + 512, buf.getWritePointer (c));
            p.processBlock (buf, midi);
        }
        for (int i = 0; i < 5; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        const int key = (int) p.state.getRawParameterValue ("key")->load();
        const int scale = (int) p.state.getRawParameterValue ("scale")->load();
        std::cout << "  heard E minor line, set to " << hm::music::keyNames()[key] << " " << hm::music::scaleName (scale)
                  << " (" << p.lastKeyResult << ")\n";
        check ((key == 4 && scale == hm::music::Minor) || (key == 7 && scale == hm::music::Major),
               "Find key picks E minor (or its relative, G major, which has the same notes)");
        check (! p.isFindingKey(), "Find key stops by itself");
    }

    // ------------------------------------------------ 7. save and reload
    std::cout << "Save and reload\n";
    {
        HarmoniesProcessor a;
        a.setCurrentProgram (6);
        setParam (a, "key", 9.0f); setParam (a, "scale", (float) hm::music::Minor);
        setParam (a, HarmoniesProcessor::voiceId (2, "tone"), 1.7f);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        HarmoniesProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.getCurrentProgram() == 6, "preset remembered");
        bool same = true;
        for (auto* prm : a.getParameters()) { auto* q = b.getParameters()[prm->getParameterIndex()]; same = same && std::abs (prm->getValue() - q->getValue()) < 1e-5f; }
        check (same, "every setting comes back the same");
    }

    // ------------------------------------------------ 8. CPU
    std::cout << "CPU\n";
    {
        HarmoniesProcessor p;
        for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "Pop Stack") p.setCurrentProgram (i);   // four voices
        const auto v = sing (true, 48000.0, femaleLine, 51u);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        render (p, v.x, 48000.0);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double pct = 100.0 * ms / (1000.0 * (double) v.x.size() / 48000.0);
        std::cout << "  four voices at 48 kHz: " << juce::String (pct, 1) << "% of one core\n";
        check (pct < 25.0, "CPU use is low");
    }

    // ------------------------------------------------ 10. bleed and echo
    bleedSection (outDir);

    // ------------------------------------------------ 11. smoother, more human sound
    soundSection (outDir);

    // ------------------------------------------------ 12. human voices, blend, presets by role
    humanSection (outDir);

    // ------------------------------------------------ 9. editor opens
    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr)
    {
        HarmoniesProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        for (int i = 0; i < 3; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (ed != nullptr && ed->getWidth() > 0, "editor opens");
        if (outDir != juce::File())
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            juce::FileOutputStream fos (outDir.getChildFile ("editor.png"));
            if (fos.openedOk()) { fos.setPosition (0); fos.truncate(); juce::PNGImageFormat().writeImageToStream (img, fos); }
            // the preset picker, as it pops out
            PresetPicker picker (p.getCurrentProgram(), [] (int) {});
            juce::Image pi (juce::Image::ARGB, picker.getWidth(), picker.getHeight(), true);
            { juce::Graphics g (pi); g.fillAll (juce::Colour (0xff15172e)); }
            auto pimg = picker.createComponentSnapshot (picker.getLocalBounds());
            { juce::Graphics g (pi); g.drawImageAt (pimg, 0, 0); }
            juce::FileOutputStream fp (outDir.getChildFile ("preset picker.png"));
            if (fp.openedOk()) { fp.setPosition (0); fp.truncate(); juce::PNGImageFormat().writeImageToStream (pi, fp); }
        }
    }
    else
        std::cout << "(no display: editor check skipped)\n";

    std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
    return failures == 0 ? 0 : 1;
}
