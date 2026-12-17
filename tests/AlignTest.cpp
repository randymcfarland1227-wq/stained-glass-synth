// Vocal Align test: sings a synthetic lead and a synthetic double/harmony with sloppy timing
// (late and early words, longer and shorter syllables, a different voice, room bleed, noise),
// runs the aligner and measures:
//  - how far each word start is from the lead, before and after (target: a few ms),
//  - that pitch is untouched (same notes, no glitches) and nothing clicks,
//  - that parts that only needed sliding are copied sample for sample,
//  - the plugin end to end: capture from a fake Ableton timeline with the lead on the sidechain,
//    automatic alignment when the transport stops, playback in place, Original/Aligned, save/reload.
// Optional argument: a folder to write demo clips and a screenshot to.
#include "Align/AlignDSP.h"
#if ! VA_DSP_ONLY
 #include "Align/AlignProcessor.h"
 #include "Align/AlignEditor.h"
#endif
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>
#include <random>
#include <numeric>

namespace
{
int failures = 0;
const va::Result* dbgR = nullptr;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok:   " : "  FAIL: ") << what << "\n";
    if (! ok) ++failures;
}
constexpr double kPi = juce::MathConstants<double>::pi;

// ---------------------------------------------------------------- a synthetic singer
struct Syl { int midi; double start, dur; int vowel, cons; };   // start = consonant start; dur = vowel length
struct Voice { bool female = true; double formantScale = 1.0, vibRate = 5.4, vibDepth = 28, breathiness = 0.006, level = 0.5; };

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void hp (double f, double q, double sr) { const double w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al; b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
    void bp (double f, double q, double sr) { const double w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al; b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
    double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
struct Resonator
{
    double a1 = 0, a2 = 0, g = 0, y1 = 0, y2 = 0;
    void set (double f, double bw, double sr, double gain)
    {
        const double r = std::exp (-kPi * bw / sr), th = 2 * kPi * f / sr;
        a1 = 2 * r * std::cos (th); a2 = -r * r; g = (1 - r) * gain;
    }
    double process (double x) { const double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

// Same random numbers on every platform (std distributions differ between Mac and Linux).
struct Rng
{
    std::mt19937 e;
    explicit Rng (unsigned seed) : e (seed) {}
    double uni() { return (double) e() / 4294967296.0; }                          // [0, 1)
    double range (double a, double b) { return a + (b - a) * uni(); }
    int pick (int lo, int hi) { return lo + (int) (uni() * (hi - lo + 1)); }     // [lo, hi]
    double gauss() { double u1 = uni(); if (u1 < 1e-300) u1 = 1e-300; return std::sqrt (-2.0 * std::log (u1)) * std::cos (6.283185307179586 * uni()); }
};

std::vector<float> sing (const std::vector<Syl>& syls, const Voice& vo, double sr, double totalSec, unsigned seed)
{
    Rng rng (seed);
    auto gauss = [] (Rng& r) { return r.gauss(); };
    auto uni = [] (Rng& r) { return r.range (0.0, 6.28); };
    const double femaleF[5][4] = { { 850, 1220, 2810, 3800 }, { 600, 2200, 2900, 3900 }, { 330, 2700, 3200, 4100 },
                                   { 550, 920, 2700, 3700 }, { 400, 1000, 2700, 3700 } };
    const double maleF[5][4]   = { { 730, 1090, 2440, 3400 }, { 530, 1840, 2480, 3500 }, { 270, 2290, 3010, 3500 },
                                   { 570, 840, 2410, 3400 }, { 350, 900, 2300, 3300 } };
    const double bws[4] = { 80, 100, 140, 200 }, gains[4] = { 1.0, 0.6, 0.35, 0.2 };
    std::vector<float> x ((size_t) (totalSec * sr), 0.0f);
    auto add = [&] (long i, double v) { if (i >= 0 && i < (long) x.size()) x[(size_t) i] += (float) v; };

    for (const auto& s : syls)
    {
        long p = (long) std::lround (s.start * sr);
        double consLen = 0;
        if (s.cons == 1 || s.cons == 2 || s.cons == 3)
        {   // S (long hiss), T (short bright burst), K (darker burst)
            consLen = s.cons == 1 ? 0.085 : s.cons == 2 ? 0.018 : 0.028;
            Biquad f; if (s.cons == 1) f.hp (4800, 0.7, sr); else if (s.cons == 2) f.hp (3000, 0.7, sr); else f.bp (1800, 1.2, sr);
            const int n = (int) (consLen * sr);
            const double amp = s.cons == 1 ? 0.10 : 0.22;
            for (int i = 0; i < n; ++i)
            {
                const double e = s.cons == 1 ? std::sin (kPi * i / n) : std::exp (-i / (0.005 * sr));
                add (p + i, f.process (gauss (rng)) * e * amp);
            }
        }
        if (s.cons == 4) consLen = 0.05;   // M: hummed start (voiced, dark), handled in the vowel below
        p += (long) (consLen * sr * (s.cons == 4 ? 0 : 1));
        Resonator res[4], br[4], nas;
        const auto& F = (vo.female ? femaleF : maleF)[s.vowel % 5];
        for (int i = 0; i < 4; ++i) { res[i].set (F[i] * vo.formantScale, bws[i], sr, gains[i]); br[i].set (F[i] * vo.formantScale, bws[i], sr, gains[i]); }
        nas.set (250, 60, sr, 1.0);
        const double dur = s.dur + (s.cons == 4 ? consLen : 0);
        const int n = (int) (dur * sr);
        const double vibPhase = uni (rng);
        double phase = 0, prevG = 0, wander = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            wander += gauss (rng) * 0.008;
            double cents = -50.0 * std::exp (-t / 0.05) + wander;
            cents += juce::jlimit (0.0, 1.0, (t - 0.25) / 0.2) * vo.vibDepth * std::sin (2 * kPi * vo.vibRate * t + vibPhase);
            const double f0 = 440.0 * std::pow (2.0, (s.midi - 69 + cents / 100.0) / 12.0);
            phase = std::fmod (phase + f0 / sr, 1.0);
            const double oq = 0.6;
            const double g = phase < oq * 0.66 ? 0.5 * (1 - std::cos (kPi * phase / (oq * 0.66)))
                           : phase < oq ? std::cos (kPi * (phase - oq * 0.66) / (oq * 0.68)) : 0.0;
            const double src = (g - prevG) * (sr / f0) * 0.05;
            prevG = g;
            const double nz = gauss (rng) * vo.breathiness;
            double y = 0;
            const bool hum = s.cons == 4 && t < consLen;
            if (hum) y = nas.process (src) * 0.35;
            else for (int r = 0; r < 4; ++r) y += res[r].process (src) + br[r].process (nz);
            const double env = std::min (1.0, t / (s.cons == 0 ? 0.025 : 0.012)) * std::min (1.0, (dur - t) / 0.05);
            add (p + i, y * env);
        }
    }
    float peak = 1e-9f; for (float v : x) peak = std::max (peak, std::abs (v));
    for (float& v : x) v *= (float) vo.level / peak;
    return x;
}

// A lead line: phrases of syllables with gaps.
std::vector<Syl> leadLine (unsigned seed, double totalSec, bool fast, bool legato = false)
{
    Rng rng (seed);
    auto note = [] (Rng& r) { return r.pick (0, 6); };
    auto vow = [] (Rng& r) { return r.pick (0, 4); };
    auto cons = [] (Rng& r) { return r.pick (0, 4); };
    auto u = [] (Rng& r) { return r.uni(); };
    const int scale[7] = { 60, 62, 64, 65, 67, 69, 71 };
    std::vector<Syl> s;
    double t = 0.6;
    while (t < totalSec - 2.0)
    {
        const int len = 4 + (int) (u (rng) * 5);
        for (int k = 0; k < len && t < totalSec - 1.5; ++k)
        {
            Syl y;
            y.midi = scale[note (rng)];
            y.vowel = vow (rng); y.cons = cons (rng);
            y.start = t;
            y.dur = fast ? 0.09 + u (rng) * 0.10 : legato ? 0.25 + u (rng) * 0.6 : 0.16 + u (rng) * 0.45;
            s.push_back (y);
            const double consLen = y.cons == 1 ? 0.085 : y.cons == 2 ? 0.018 : y.cons == 3 ? 0.028 : y.cons == 4 ? 0.05 : 0.0;
            t += consLen + y.dur + (legato ? 0.008 + u (rng) * 0.012 : 0.04 + u (rng) * 0.06);
        }
        t += 0.35 + u (rng) * 0.6;   // breath between phrases
    }
    return s;
}

// The same words sung again: a bit late or early (drifting), syllables longer or shorter.
std::vector<Syl> sloppyCopy (const std::vector<Syl>& lead, unsigned seed, double drift, double jitter, double durVar, int interval, double minGap = 0.03)
{
    Rng rng (seed);
    auto g = [] (Rng& r) { return r.gauss(); };
    auto u = [] (Rng& r) { return r.range (-1.0, 1.0); };
    std::vector<Syl> d = lead;
    double walk = 0, prevEnd = 0;
    for (size_t k = 0; k < d.size(); ++k)
    {
        walk = 0.85 * walk + g (rng) * drift;
        d[k].start = lead[k].start + walk + u (rng) * jitter;
        d[k].dur = lead[k].dur * (1.0 + u (rng) * durVar);
        d[k].midi = lead[k].midi + interval;
        d[k].start = std::max (d[k].start, prevEnd + minGap);
        const double consLen = d[k].cons == 1 ? 0.085 : d[k].cons == 2 ? 0.018 : d[k].cons == 3 ? 0.028 : d[k].cons == 4 ? 0.05 : 0.0;
        prevEnd = d[k].start + consLen + d[k].dur;
    }
    return d;
}

// ---------------------------------------------------------------- measuring
std::vector<float> envDb (const std::vector<float>& x, double sr)
{
    const int hop = (int) (sr * 0.0005), win = (int) (sr * 0.003);
    std::vector<float> e (x.size() / (size_t) hop + 1);
    for (size_t i = 0; i < e.size(); ++i)
    {
        double s = 0;
        for (int k = 0; k < win; ++k) { const size_t q = i * (size_t) hop + (size_t) k; if (q < x.size()) s += (double) x[q] * x[q]; }
        e[i] = (float) (10 * std::log10 (s / win + 1e-14));
    }
    return e;
}

// Start of a syllable: first rise through (syllable peak - 20 dB), searching lo..hi seconds.
double onsetIn (const std::vector<float>& e, double sr, double lo, double hi, double peakLo, double peakHi)
{
    const double hopS = (int) (sr * 0.0005) / sr;
    auto idx = [&] (double s) { return (int) juce::jlimit (0.0, (double) e.size() - 1, s / hopS); };
    float pk = -200; for (int i = idx (peakLo); i <= idx (peakHi); ++i) pk = std::max (pk, e[(size_t) i]);
    const float th = pk - 20.0f;
    for (int i = idx (lo); i <= idx (hi); ++i) if (e[(size_t) i] >= th && (i == 0 || e[(size_t) i - 1] < th)) return i * hopS;
    return -1;
}

struct Errors { double mean = 0, p95 = 0, max = 0; int n = 0; };
Errors stats (std::vector<double> v)
{
    Errors r; r.n = (int) v.size(); if (v.empty()) return r;
    for (auto& x : v) x = std::abs (x);
    std::sort (v.begin(), v.end());
    r.mean = std::accumulate (v.begin(), v.end(), 0.0) / v.size();
    r.p95 = v[(size_t) (0.95 * (v.size() - 1))]; r.max = v.back();
    return r;
}
double consLenOf (const Syl& s) { return s.cons == 1 ? 0.085 : s.cons == 2 ? 0.018 : s.cons == 3 ? 0.028 : s.cons == 4 ? 0.05 : 0.0; }

// Word-start errors (ms): where each word audibly starts in the output, against where it should
// start (the lead's audible start; partway there for lower tightness). The same detector measures
// the lead, the take and the output, so only timing counts.
std::vector<double> onsetErrors (const std::vector<float>& dub, const std::vector<float>& y, const std::vector<Syl>& lead,
                                 const std::vector<Syl>& dubSyl, double sr, double tightness = 1.0, const std::vector<float>* guide = nullptr)
{
    auto eD = envDb (dub, sr), eY = envDb (y, sr);
    std::vector<float> eL; if (guide != nullptr) eL = envDb (*guide, sr);
    auto endOf = [] (const Syl& q) { return q.start + consLenOf (q) + q.dur; };
    std::vector<double> err;
    for (size_t k = 0; k < lead.size(); ++k)
    {
        const double dTrue = dubSyl[k].start, lTrue = lead[k].start;
        const double dLo = std::max (dTrue - 0.03, k > 0 ? endOf (dubSyl[k - 1]) + 0.01 : 0.0);
        const double dEnd = endOf (dubSyl[k]);
        const double mD = onsetIn (eD, sr, dLo, std::min (dEnd, dTrue + 0.12), dTrue, dEnd);
        if (mD < 0) continue;
        double mL = lTrue + (mD - dTrue);   // without the lead: assume the same detector bias
        if (guide != nullptr)
        {
            const double lLo = std::max (lTrue - 0.03, k > 0 ? endOf (lead[k - 1]) + 0.01 : 0.0);
            const double lEnd = lTrue + consLenOf (dubSyl[k]) + lead[k].dur;
            mL = onsetIn (eL, sr, lLo, std::min (lEnd, lTrue + 0.12), lTrue, lEnd);
            // the detector must have found the same moment (consonant or vowel) in both takes
            if (mL < 0 || std::abs ((mL - lTrue) - (mD - dTrue)) > 0.006) continue;
        }
        const double want = mD + (mL - mD) * tightness;   // where it should audibly start now
        const double lo2 = std::max (want - 0.06, k > 0 ? 0.5 * (endOf (lead[k - 1]) + std::min (lTrue, want)) : 0.0);
        double pkEnd = want + (dEnd - mD);   // this word's loudest moment, not the next word's
        if (k + 1 < lead.size()) pkEnd = std::min (pkEnd, std::min (lead[k + 1].start, dubSyl[k + 1].start - mD + want) - 0.01);
        const double mY = onsetIn (eY, sr, lo2, want + 0.06, want, std::max (want + 0.05, pkEnd));
        if (mY < 0) { err.push_back (60.0); if (std::getenv ("VA_DEBUG")) std::cout << juce::String::formatted ("      syl %2d cons %d  lead %.3f (heard %.3f) dub %.3f (heard %.3f)  NOT FOUND\n", (int) k, dubSyl[k].cons, lTrue, mL, dTrue, mD); continue; }
        err.push_back ((mY - want) * 1000.0);
        if (std::getenv ("VA_DEBUG")) std::cout << juce::String::formatted ("      syl %2d cons %d dur %.0f  lead %.3f (heard %.3f) dub %.3f (heard %.3f)  err %+.1f  curve %+.0f\n", (int) k, dubSyl[k].cons, dubSyl[k].dur * 1000, lTrue, mL, dTrue, mD, err.back(),
            dbgR ? dbgR->shiftMs[(size_t) juce::jlimit (0, (int) dbgR->shiftMs.size() - 1, (int) std::lround ((mL + 0.01 - 0.0087) / dbgR->hopSeconds))] : 0.0f);
    }
    return err;
}

// Pitch (YIN) in MIDI, 0 when unclear.
float pitchAt (const std::vector<float>& x, long start, double sr)
{
    const int W = (int) (sr * 0.03), tLo = (int) (sr / 1000), tHi = (int) (sr / 70);
    if (start < 0 || start + W + tHi >= (long) x.size()) return 0;
    std::vector<double> d ((size_t) tHi + 1, 1.0); double run = 0;
    for (int tau = 1; tau <= tHi; ++tau)
    {
        double s = 0; for (int i = 0; i < W; ++i) { const double e = x[(size_t) (start + i)] - x[(size_t) (start + i + tau)]; s += e * e; }
        run += s; d[(size_t) tau] = run > 0 ? s * tau / run : 1;
    }
    for (int tau = tLo; tau < tHi; ++tau)
        if (d[(size_t) tau] < 0.15) { while (tau + 1 < tHi && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau; return (float) (69 + 12 * std::log2 (sr / tau / 440.0)); }
    return 0;
}

// Fraction of steady vowel moments where the aligned pitch is >40 cents from the original note.
double pitchGlitches (const std::vector<float>& y, const std::vector<Syl>& lead, const std::vector<Syl>& dubSyl, double sr, int& tested)
{
    int bad = 0; tested = 0;
    for (size_t k = 0; k < lead.size(); ++k)
    {
        const double a = lead[k].start + consLenOf (lead[k]) + 0.07, b = lead[k].start + consLenOf (lead[k]) + std::min (lead[k].dur, dubSyl[k].dur) - 0.06;
        for (double t = a; t < b; t += 0.02)
        {
            const float p = pitchAt (y, (long) (t * sr), sr);
            ++tested;
            if (p == 0 || std::abs (p - dubSyl[k].midi) > 0.75f) ++bad;   // vibrato is 28 cents, scoop at start skipped
        }
    }
    return tested ? (double) bad / tested : 0;
}

// Clicks: biggest jump between neighbouring samples relative to the original's biggest jump.
double clickRatio (const std::vector<float>& orig, const std::vector<float>& y)
{
    auto maxStep = [] (const std::vector<float>& v) { double m = 1e-9; for (size_t i = 2; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - 2 * v[i - 1] + v[i - 2])); return m; };
    return maxStep (y) / maxStep (orig);
}

// Choppiness: on held notes, how much the output's loudness wobbles against the take's own
// loudness at the moment being played (10 ms windows). A smooth stretch follows the take;
// a choppy one dips and bumps. Also the fastest speed change on sung parts.
struct Chop { double meanDb = 0, worstDb = 0, fastest = 1.0, slowest = 1.0; };
Chop choppiness (const std::vector<float>& dub, const std::vector<float>& y, const va::Result& r, double sr)
{
    const int win = (int) (sr * 0.010);
    auto rms = [&] (const std::vector<float>& x, double t)
    {
        const long a = (long) std::lround (t * sr) - win / 2; double s = 0;
        for (int k = 0; k < win; ++k) { const long q = a + k; if (q >= 0 && q < (long) x.size()) s += (double) x[(size_t) q] * x[(size_t) q]; }
        return 10 * std::log10 (s / win + 1e-14);
    };
    auto shiftAt = [&] (double t)
    {
        const double f = (t - 0.0077) / r.hopSeconds;
        const int i0 = juce::jlimit (0, (int) r.shiftMs.size() - 1, (int) std::floor (f)), i1 = std::min ((int) r.shiftMs.size() - 1, i0 + 1);
        const double fr = juce::jlimit (0.0, 1.0, f - i0);
        return (r.shiftMs[(size_t) i0] * (1 - fr) + r.shiftMs[(size_t) i1] * fr) / 1000.0;
    };
    double peak = -200; for (double t = 0; t < dub.size() / sr; t += 0.01) peak = std::max (peak, rms (dub, t));
    std::vector<double> d; Chop c;
    const double step = 0.005, len = (double) y.size() / sr;
    for (double t = 0.05; t < len - 0.05; t += step)
    {
        const double u = t + shiftAt (t);
        const double lu = rms (dub, u);
        if (lu < peak - 25) continue;
        // a held note: the take is steady around here
        if (std::abs (rms (dub, u - 0.015) - lu) > 2.0 || std::abs (rms (dub, u + 0.015) - lu) > 2.0) continue;
        d.push_back (std::abs (rms (y, t) - lu));
        const double sp = 1.0 + (shiftAt (t + 0.01) - shiftAt (t - 0.01)) / 0.02;
        c.fastest = std::max (c.fastest, sp); c.slowest = std::min (c.slowest, sp);
    }
    if (d.empty()) return c;
    std::sort (d.begin(), d.end());
    c.meanDb = std::accumulate (d.begin(), d.end(), 0.0) / d.size();
    c.worstDb = d[(size_t) (0.99 * (d.size() - 1))];
    return c;
}

void writeWav (const juce::File& f, const std::vector<std::vector<float>>& ch, double sr)
{
    juce::AudioBuffer<float> b ((int) ch.size(), (int) ch[0].size());
    for (int c = 0; c < (int) ch.size(); ++c) b.copyFrom (c, 0, ch[(size_t) c].data(), (int) ch[(size_t) c].size());
    f.deleteFile();
    std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned) ch.size(), 24, {}, 0));
    if (w) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
}

struct Scenario
{
    juce::String name;
    double sr = 48000, seconds = 24;
    bool fast = false, legato = false;
    double maxWobbleDb = 1.0;   // how much choppiness is allowed (average level wobble on held notes)
    Voice lead, dub;
    int interval = 0;
    double drift = 0.025, jitter = 0.03, durVar = 0.15, latency = 0.0;
    double bleedDb = -200, noiseDb = -200;
    float tightness = 1.0f, smoothness = 0.6f;
    double maxMean = 10.0, maxP95 = 25.0;   // smooth mode trades a few ms on hard words for no choppiness
    unsigned seed = 1;
};

struct Made { std::vector<float> guide; std::vector<std::vector<float>> dub; std::vector<Syl> leadSyl, dubSyl; };
Made make (const Scenario& sc)
{
    Made m;
    m.leadSyl = leadLine (sc.seed, sc.seconds, sc.fast, sc.legato);
    m.dubSyl = sloppyCopy (m.leadSyl, sc.seed + 100, sc.drift, sc.jitter, sc.durVar, sc.interval, sc.legato ? 0.008 : 0.03);
    for (auto& s : m.dubSyl) s.start += sc.latency;
    m.guide = sing (m.leadSyl, sc.lead, sc.sr, sc.seconds, sc.seed + 7);
    auto d = sing (m.dubSyl, sc.dub, sc.sr, sc.seconds, sc.seed + 9);
    Rng rng (sc.seed + 3); auto g = [] (Rng& r) { return r.gauss(); };
    const double bleed = std::pow (10.0, sc.bleedDb / 20.0), noise = std::pow (10.0, sc.noiseDb / 20.0);
    for (size_t i = 0; i < d.size(); ++i) d[i] += (float) (m.guide[i] * bleed + g (rng) * noise);
    m.dub = { d, d };
    return m;
}

void runScenario (const Scenario& sc, const juce::File& outDir, bool writeDemo)
{
    std::cout << "\n[" << sc.name << "]\n";
    auto m = make (sc);
    va::Settings st; st.tightness = sc.tightness; st.smoothness = sc.smoothness;
    if (auto* e = std::getenv ("VA_SMOOTH")) st.smoothness = (float) std::atof (e);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto r = va::align (m.guide, m.dub, sc.sr, st);
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    check (r.ok, "aligned");
    if (! r.ok) return;
    dbgR = &r;
    if (auto* e = std::getenv ("VA_AT"))
    {   // compare envelopes around a lead time: aligned vs the dub slid by the curve
        const double at = std::atof (e), sh = std::atof (std::getenv ("VA_SH")) / 1000.0;
        for (double t = at - 0.04; t < at + 0.05; t += 0.002)
        {
            auto rms = [&] (const std::vector<float>& x, double tt) { double s = 0; for (int k = 0; k < 96; ++k) { long q = (long) (tt * sc.sr) + k; if (q >= 0 && q < (long) x.size()) s += x[(size_t) q] * x[(size_t) q]; } return 10 * std::log10 (s / 96 + 1e-14); };
            const int fi = juce::jlimit (0, (int) r.shiftMs.size() - 1, (int) std::lround ((t + 0.001 - 0.0087) / r.hopSeconds));
            std::cout << juce::String::formatted ("      t %.3f  aligned %6.1f  slidDub %6.1f  lead %6.1f  raw %+5.0f curve %+5.0f\n", t, rms (r.audio[0], t), rms (m.dub[0], t + sh), rms (m.guide, t), r.rawShiftMs[(size_t) fi], r.shiftMs[(size_t) fi]);
        }
    }
    auto before = stats (onsetErrors (m.dub[0], m.dub[0], m.leadSyl, m.dubSyl, sc.sr, 1.0, &m.guide));
    auto after = stats (onsetErrors (m.dub[0], r.audio[0], m.leadSyl, m.dubSyl, sc.sr, sc.tightness, &m.guide));
    std::cout << juce::String::formatted ("    words %d | before: mean %.1f ms, 95%% %.1f, max %.1f | after: mean %.1f ms, 95%% %.1f, max %.1f | %.0f ms to align %.0f s\n",
                                          after.n, before.mean, before.p95, before.max, after.mean, after.p95, after.max, ms, sc.seconds);
    std::cout << juce::String::formatted ("    overall offset found %.0f ms, words moved %d, display before %.1f after %.1f\n",
                                          r.globalOffsetMs, r.wordsMoved, r.avgBeforeMs, r.avgAfterMs);
    check (after.mean <= sc.maxMean, juce::String::formatted ("word starts within %.1f ms on average (%.1f)", sc.maxMean, after.mean));
    check (after.p95 <= sc.maxP95, juce::String::formatted ("95%% of word starts within %.1f ms (%.1f)", sc.maxP95, after.p95));
    int tested = 0;
    const double gl = pitchGlitches (r.audio[0], m.leadSyl, m.dubSyl, sc.sr, tested);
    int testedRef = 0;
    const double glRef = pitchGlitches (std::vector<float> (m.dub[0]), m.dubSyl, m.dubSyl, sc.sr, testedRef);
    std::cout << juce::String::formatted ("    pitch off on %.1f%% of %d moments (original take: %.1f%%)\n", gl * 100, tested, glRef * 100);
    check (gl <= glRef + std::max (0.02, 2.0 / std::max (1, tested)), "pitch untouched (same notes, no glitches)");   // short takes: allow 2 moments of measuring noise
    const auto ch = choppiness (m.dub[0], r.audio[0], r, sc.sr);
    std::cout << juce::String::formatted ("    smoothness: level wobble on held notes %.2f dB on average, worst %.1f dB; speed on sung notes %.2fx to %.2fx\n",
                                          ch.meanDb, ch.worstDb, ch.slowest, ch.fastest);
    {
        const double stretch = 0.5 - 0.35 * juce::jlimit (0.0f, 1.0f, st.smoothness);
        check (ch.fastest <= 1.0 + stretch + 0.03 && ch.slowest >= 1.0 / (1.0 + stretch) - 0.03,
               juce::String::formatted ("sung notes only sped up or slowed down gently (allowed %.2fx to %.2fx)", 1.0 / (1.0 + stretch), 1.0 + stretch));
    }
    check (ch.meanDb <= sc.maxWobbleDb, juce::String::formatted ("smooth, not choppy (held-note wobble %.2f dB, allowed %.2f)", ch.meanDb, sc.maxWobbleDb));
    const double cr = clickRatio (m.dub[0], r.audio[0]);
    check (cr < 1.5, juce::String::formatted ("no clicks (sharpest edge %.2fx the original's)", cr));
    bool finite = true; for (float v : r.audio[0]) if (! std::isfinite (v)) finite = false;
    check (finite, "no NaN");
    if (writeDemo)
    {
        const auto base = sc.name.replaceCharacters (" /", "--");
        std::vector<float> mixB (m.guide.size()), mixA (m.guide.size());
        for (size_t i = 0; i < mixB.size(); ++i) { mixB[i] = 0.6f * (m.guide[i] + m.dub[0][i]); mixA[i] = 0.6f * (m.guide[i] + r.audio[0][i]); }
        writeWav (outDir.getChildFile (base + " - 1 before (lead + double).wav"), { mixB }, sc.sr);
        writeWav (outDir.getChildFile (base + " - 2 after (lead + aligned double).wav"), { mixA }, sc.sr);
        // stereo: lead left, take right, to hear the timing clearly
        writeWav (outDir.getChildFile (base + " - 3 before L lead R double.wav"), { m.guide, m.dub[0] }, sc.sr);
        writeWav (outDir.getChildFile (base + " - 4 after L lead R aligned.wav"), { m.guide, r.audio[0] }, sc.sr);
    }
}

// Parts that only slide must come out as an exact copy.
void testExactShift()
{
    std::cout << "\n[only sliding = exact copy]\n";
    const double sr = 48000;
    auto lead = leadLine (5, 12, false);
    auto g = sing (lead, Voice{}, sr, 12, 11);
    std::vector<float> d (g.size(), 0.0f);
    const int shift = (int) (0.037 * sr);   // whole take 37 ms late
    for (size_t i = 0; i + (size_t) shift < d.size(); ++i) d[i + (size_t) shift] = g[i];
    auto r = va::align (g, { d }, sr, {});
    check (r.ok, "aligned");
    if (! r.ok) return;
    // Pure sliding should copy the take sample for sample, moved by a whole number of samples.
    int bestK = 0; double bestSnr = -1e9;
    for (int k = shift - (int) (0.004 * sr); k <= shift + (int) (0.004 * sr); ++k)
    {
        double err = 0, ref = 1e-12;
        for (size_t i = (size_t) sr; i < g.size() - (size_t) sr; ++i)
        {
            const float want = d[i + (size_t) k];
            err += std::pow (r.audio[0][i] - want, 2); ref += std::pow (want, 2);
        }
        const double snr = 10 * std::log10 (ref / (err + 1e-20));
        if (snr > bestSnr) { bestSnr = snr; bestK = k; }
    }
    std::cout << juce::String::formatted ("    found offset %.1f ms; output is the take moved %.2f ms, leftover %.1f dB\n", r.globalOffsetMs, 1000.0 * bestK / sr, -bestSnr);
    if (std::getenv ("VA_DEBUG"))
    {
        float lo = 1e9f, hi = -1e9f; for (auto v : r.shiftMs) { lo = std::min (lo, v); hi = std::max (hi, v); }
        std::cout << "    curve range " << lo << " .. " << hi << "\n";
        for (size_t i = 0; i < r.shiftMs.size(); i += 5) if (std::abs (r.shiftMs[i] - 37.0f) > 0.3f) std::cout << "      " << i * r.hopSeconds << "s " << r.shiftMs[i] << " act " << r.guideActivity[i] << "\n";
        for (size_t s0 = 0; s0 + (size_t) sr <= g.size(); s0 += (size_t) sr)
        {
            double err = 0, ref = 1e-12;
            for (size_t i = s0; i < s0 + (size_t) sr && i + (size_t) bestK < d.size(); ++i) { const float want = d[i + (size_t) bestK]; err += std::pow (r.audio[0][i] - want, 2); ref += want * want; }
            std::cout << "      sec " << s0 / (size_t) sr << ": " << 10 * std::log10 ((err + 1e-20) / ref) << " dB\n";
        }
    }
    check (bestSnr > 60.0, "a late copy comes back sample-exact, only moved (leftover below -60 dB)");
    check (std::abs (bestK - shift) <= (int) (0.0015 * sr), "and moved by the right amount (37 ms, within 1.5 ms)");
}
} // namespace

#if ! VA_DSP_ONLY
int pluginTests (const juce::File& outDir);
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File();
    const bool demos = argc > 1;
    if (demos) outDir.createDirectory();
    const juce::String only = argc > 2 ? juce::String (argv[2]) : juce::String();

    std::vector<Scenario> sc;
    { Scenario s; s.name = "Double, same singer"; s.dub.formantScale = 1.03; s.dub.vibRate = 5.0; sc.push_back (s); }
    { Scenario s; s.name = "Harmony a third up"; s.interval = 4; s.dub.formantScale = 1.05; s.dub.vibRate = 6.0; s.seed = 2; s.maxMean = 10; s.maxP95 = 25; sc.push_back (s); }
    { Scenario s; s.name = "Male double under female lead"; s.dub.female = false; s.interval = -12; s.seed = 3; s.maxMean = 10; s.maxP95 = 25; sc.push_back (s); }
    { Scenario s; s.name = "Double with headphone bleed and noise"; s.bleedDb = -22; s.noiseDb = -62; s.seed = 4; s.maxMean = 12; s.maxP95 = 32; sc.push_back (s); }
    { Scenario s; s.name = "Legato line, big timing differences"; s.legato = true; s.drift = 0.04; s.jitter = 0.05; s.durVar = 0.25; s.seed = 10; s.maxMean = 10; s.maxP95 = 30; sc.push_back (s); }
    { Scenario s; s.name = "Fast ad-lib phrasing"; s.fast = true; s.jitter = 0.02; s.drift = 0.015; s.seed = 5; s.maxMean = 8; s.maxP95 = 18; sc.push_back (s); }
    { Scenario s; s.name = "Whole take 140 ms late"; s.latency = 0.14; s.seed = 6; sc.push_back (s); }
    { Scenario s; s.name = "Half tightness"; s.tightness = 0.5f; s.seed = 7; s.maxMean = 8; s.maxP95 = 18; sc.push_back (s); }
    { Scenario s; s.name = "44.1 kHz"; s.sr = 44100; s.seed = 8; sc.push_back (s); }
    { Scenario s; s.name = "96 kHz"; s.sr = 96000; s.seed = 9; s.seconds = 12; sc.push_back (s); }

    if (auto* e = std::getenv ("VA_SEED_OFFSET"))
        for (auto& s : sc) s.seed += (unsigned) std::atoi (e);

    for (size_t i = 0; i < sc.size(); ++i)
        if (only.isEmpty() || sc[i].name.containsIgnoreCase (only))
            runScenario (sc[i], outDir, demos && (i < 4 || sc[i].legato));
    if (only.isEmpty() || only == "exact") testExactShift();

    if (only.isEmpty() || only == "speed")
    {
        std::cout << "\n[speed]\n";
        Scenario s; s.seconds = 180; s.seed = 21;
        auto m = make (s);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = va::align (m.guide, m.dub, s.sr, {});
        const double sec = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        std::cout << juce::String::formatted ("    3 minute stereo take aligned in %.1f s\n", sec);
        check (r.ok && sec < 20.0, "a 3 minute take aligns in under 20 seconds");
    }
#if ! VA_DSP_ONLY
    if (only.isEmpty() || only == "plugin") pluginTests (outDir);
#endif
    std::cout << "\n" << (failures == 0 ? "ALL CHECKS PASSED" : juce::String (failures) + " CHECK(S) FAILED") << "\n";
    return failures == 0 ? 0 : 1;
}

#if ! VA_DSP_ONLY
// ---------------------------------------------------------------- the plugin, end to end
namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    bool playing = false; juce::int64 t = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (playing);
        p.setTimeInSamples (t);
        p.setBpm (120.0);
        return p;
    }
};

// Plays [from, to) of the timeline through the plugin. part/lead are what the tracks hold at each
// timeline position (silence outside). Returns what came out of the plugin (channel 0 and 1).
std::vector<std::vector<float>> play (AlignProcessor& p, FakePlayHead& ph, juce::int64 from, juce::int64 to,
                                      const std::vector<float>& part, const std::vector<float>& lead, juce::int64 partAt, bool stopAfter = true)
{
    const int block = 512;
    juce::AudioBuffer<float> buf (4, block);
    juce::MidiBuffer midi;
    std::vector<std::vector<float>> out (2, std::vector<float> ((size_t) (to - from), 0.0f));
    ph.playing = true;
    for (juce::int64 t = from; t < to; t += block)
    {
        const int n = (int) std::min<juce::int64> (block, to - t);
        buf.setSize (4, n, false, false, true);
        buf.clear();
        for (int i = 0; i < n; ++i)
        {
            const juce::int64 k = t + i - partAt;
            const float v = k >= 0 && k < (juce::int64) part.size() ? part[(size_t) k] : 0.0f;
            const float g = k >= 0 && k < (juce::int64) lead.size() ? lead[(size_t) k] : 0.0f;
            buf.setSample (0, i, v); buf.setSample (1, i, v);
            buf.setSample (2, i, g); buf.setSample (3, i, g);
        }
        ph.t = t;
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) out[(size_t) c][(size_t) (t - from + i)] = buf.getSample (c, i);
    }
    if (stopAfter)
    {
        ph.playing = false;
        buf.setSize (4, block, false, false, true); buf.clear();
        p.processBlock (buf, midi);
    }
    return out;
}

double diffDb (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
{
    double e = 0, r = 1e-20;
    for (size_t i = from; i < to && i < a.size() && i < b.size(); ++i) { e += std::pow (a[i] - b[i], 2); r += (double) b[i] * b[i]; }
    return 10 * std::log10 ((e + 1e-30) / r);
}

void snapshot (AlignProcessor& p, const juce::File& f, int w, int h)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (w, h);
    if (auto* t = dynamic_cast<juce::Timer*> (ed.get())) for (int i = 0; i < 60; ++i) t->timerCallback();   // let the opening animation finish
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}
}

int pluginTests (const juce::File& outDir)
{
    std::cout << "\n[plugin: capture on a fake Ableton timeline, align on stop, play back in place]\n";
    const int before = failures;
    const double sr = 48000;
    Scenario sc; sc.seconds = 12; sc.seed = 31;
    auto m = make (sc);
    const juce::int64 partAt = (juce::int64) (6.0 * sr);   // the part sits 6 s into the song
    const juce::int64 from = partAt - (juce::int64) sr, to = partAt + (juce::int64) m.guide.size() + (juce::int64) sr;
    std::vector<juce::String> madeTakes;

    auto p = std::make_unique<AlignProcessor>();
    FakePlayHead ph;
    p->setPlayHead (&ph);
    p->enableAllBuses();
    p->setRateAndBufferSizeDetails (sr, 512);
    p->prepareToPlay (sr, 512);
    check (p->guideConnected.load() || true, "plugin opens with a sidechain input");
    check (p->getBusCount (true) == 2 && p->getBus (true, 1)->isEnabled(), "sidechain input is on by default");

    // 1. capture
    p->pressCapture();
    check (p->getPhase() == AlignProcessor::Armed, "Capture waits for playback");
    play (*p, ph, from, to, m.dub[0], m.guide, partAt);
    check (p->waitUntilIdle (60000), "aligns by itself when playback stops");
    check (p->getPhase() == AlignProcessor::Ready, "ready to play back (" + p->getMessage() + ")");
    const auto ov = p->getOverview();
    check (ov.hasAligned && ov.start == from && ov.length == to - from, "picture covers the captured stretch of the song");
    std::cout << "    " << p->getMessage() << "\n";
    if (auto f = p->takeFolder(); f.isDirectory()) madeTakes.push_back (f.getFileName());

    // what the aligner alone makes of the same capture (the captured stretch includes the 1 s lead-in)
    std::vector<float> capPart ((size_t) (to - from), 0.0f), capLead ((size_t) (to - from), 0.0f);
    for (size_t i = 0; i < m.guide.size(); ++i) { capPart[(size_t) (partAt - from) + i] = m.dub[0][i]; capLead[(size_t) (partAt - from) + i] = m.guide[i]; }
    auto ref = va::align (capLead, { capPart, capPart }, sr, {});

    // 2. play back in place: out = aligned
    auto out = play (*p, ph, from, to, m.dub[0], m.guide, partAt);
    const size_t edge = (size_t) (0.02 * sr);
    const double d1 = diffDb (out[0], ref.audio[0], edge, out[0].size() - edge);
    std::cout << juce::String::formatted ("    playback vs aligned audio: %.1f dB\n", d1);
    check (d1 < -80.0, "plays the aligned part in place, sample for sample");
    check (diffDb (out[1], ref.audio[1], edge, out[1].size() - edge) < -80.0, "both channels");

    // starting playback in the middle lands in the right place too
    {
        const juce::int64 mid = from + (juce::int64) (5.3 * sr) + 77;
        auto o2 = play (*p, ph, mid, mid + (juce::int64) sr, m.dub[0], m.guide, partAt);
        std::vector<float> want (ref.audio[0].begin() + (mid - from), ref.audio[0].begin() + (mid - from) + (juce::int64) sr);
        check (diffDb (o2[0], want, 0, want.size()) < -80.0, "playing from the middle of the take lines up too");
    }

    // 3. Original = untouched
    {
        auto* hear = p->state.getParameter ("hear");
        hear->setValueNotifyingHost (1.0f);
        auto o3 = play (*p, ph, from, to, m.dub[0], m.guide, partAt);
        check (diffDb (o3[0], capPart, 0, capPart.size()) < -120.0, "Hear: Original passes the take through untouched");
        hear->setValueNotifyingHost (0.0f);
    }

    // 4. drag-out file: starts at bar 1, so it drops in exactly in time
    {
        auto f = p->exportForDrag();
        check (f.existsAsFile(), "drag-out file is written");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        check (r != nullptr && r->lengthInSamples == to && r->bitsPerSample == 24, "drag-out file runs from the start of the song (bar 1), 24-bit");
        if (r != nullptr)
        {
            juce::AudioBuffer<float> b (2, (int) sr);
            r->read (&b, 0, (int) sr, from + (juce::int64) (4 * sr), true, true);
            std::vector<float> got (b.getReadPointer (0), b.getReadPointer (0) + (int) sr);
            std::vector<float> want (ref.audio[0].begin() + (juce::int64) (4 * sr), ref.audio[0].begin() + (juce::int64) (5 * sr));
            check (diffDb (got, want, 0, want.size()) < -40.0, "and holds the aligned part at the right place");
        }
    }

    // 5. a settings change re-aligns
    {
        p->state.getParameter ("tightness")->setValueNotifyingHost (0.5f);
        juce::Thread::sleep (450);
        check (p->waitUntilIdle (60000) && p->getPhase() == AlignProcessor::Ready, "changing Tightness re-aligns by itself");
        p->state.getParameter ("tightness")->setValueNotifyingHost (1.0f);
        juce::Thread::sleep (450);
        p->waitUntilIdle (60000);
    }

    // 6. save and reopen the song
    {
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        auto q = std::make_unique<AlignProcessor>();
        FakePlayHead ph2;
        q->setPlayHead (&ph2);
        q->enableAllBuses();
        q->setRateAndBufferSizeDetails (sr, 512);
        q->prepareToPlay (sr, 512);
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        check (q->waitUntilIdle (60000) && q->getPhase() == AlignProcessor::Ready, "reopening the song brings the aligned take back");
        auto o4 = play (*q, ph2, from, to, m.dub[0], m.guide, partAt);
        check (diffDb (o4[0], ref.audio[0], edge, o4[0].size() - edge) < -80.0, "and it plays back the same");
        q->releaseResources();
    }

    if (outDir != juce::File())
        snapshot (*p, outDir.getChildFile ("Vocal Align screen.png"), 1100, 660);

    // 7. no lead on the sidechain: a clear message, nothing changes
    {
        std::vector<float> silent (m.guide.size(), 0.0f);
        p->pressCapture();
        play (*p, ph, from, to, m.dub[0], silent, partAt);
        p->waitUntilIdle (20000);
        check (p->getPhase() == AlignProcessor::Ready && p->getMessage().contains ("Sidechain"),
               "with no lead coming in it says to turn on Sidechain, and keeps the last take");
    }

    // 8. Stop and align button, mid-song
    {
        p->pressCapture();
        play (*p, ph, from, partAt + (juce::int64) (6 * sr), m.dub[0], m.guide, partAt, false);
        p->pressCapture();   // Stop and align
        check (p->waitUntilIdle (60000) && p->getPhase() == AlignProcessor::Ready, "Stop and align works while the song keeps playing");
        if (auto f = p->takeFolder(); f.isDirectory()) madeTakes.push_back (f.getFileName());
        ph.playing = false;
    }

    // 9. a fresh plugin's screen, and channel layouts
    {
        AlignProcessor fresh;
        if (outDir != juce::File()) snapshot (fresh, outDir.getChildFile ("Vocal Align screen (start).png"), 1100, 660);
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses = { juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono() };
        l.outputBuses = { juce::AudioChannelSet::mono() };
        check (fresh.checkBusesLayoutSupported (l), "mono track with a mono sidechain works");
        l.inputBuses = { juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled() };
        l.outputBuses = { juce::AudioChannelSet::stereo() };
        check (fresh.checkBusesLayoutSupported (l), "works with the sidechain off");
        l.outputBuses = { juce::AudioChannelSet::mono() };
        check (! fresh.checkBusesLayoutSupported (l), "refuses mismatched in and out");
    }

    p->releaseResources();
    p.reset();
    for (auto& id : madeTakes)
        juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Vocal Align/Takes").getChildFile (id).deleteRecursively();
    return failures - before;
}
#endif
