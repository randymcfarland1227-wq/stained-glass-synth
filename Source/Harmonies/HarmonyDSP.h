#pragma once
// Harmonies DSP core (no JUCE, so it can be tested on its own).
//
// How it works, in the same way hardware and plugin vocal harmonizers do it:
//  1. Pitch tracking: a fast YIN detector (FFT-based difference function, cumulative mean
//     normalisation, parabolic refinement) on a band-limited copy of the vocal, every 5 ms.
//  2. Pitch marks: one mark per vocal cycle, each placed where the waveform best lines up with
//     the previous cycle, so every grain starts at the same point in the cycle.
//  3. Pitch shifting: PSOLA (pitch-synchronous overlap-add). Two-cycle grains around the marks are
//     laid down closer together (higher harmony) or further apart (lower). The grains keep the
//     voice's own spectral shape, so vowels and tone (formants) stay put and nothing is time
//     stretched: the take keeps its timing, vibrato and phrasing.
//  4. Harmony choice: the sung note is placed in the chosen key and scale, the harmony note is
//     found a number of scale steps away (so a 3rd is major or minor as the key needs), and the
//     shift follows the singer's own pitch drift. "Tune" pulls the harmony onto the exact note.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hm
{
constexpr double kPi = 3.14159265358979323846;
#ifndef SMOOTHBASE
#define SMOOTHBASE 0.4
#endif
#ifndef HM_GRAIN_SHRINK
#define HM_GRAIN_SHRINK 0.5
#endif
constexpr double kGrainShrink = HM_GRAIN_SHRINK;

// ---------------------------------------------------------------- small helpers
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    enum Type { LowPass, HighPass };
    void design (Type t, double f, double q, double sr)
    {
        f = std::min (f, sr * 0.45);
        const double w = 2.0 * kPi * f / sr, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        const double a0 = 1.0 + al;
        if (t == LowPass) { b0 = (float) ((1 - c) / 2 / a0); b1 = (float) ((1 - c) / a0); b2 = b0; }
        else              { b0 = (float) ((1 + c) / 2 / a0); b1 = (float) (-(1 + c) / a0); b2 = b0; }
        a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// Radix-2 complex FFT, buffers allocated in prepare().
class FFT
{
public:
    void prepare (int size)
    {
        n = size; bits = 0;
        while ((1 << bits) < n) ++bits;
        rev.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }
        cosT.resize ((size_t) n / 2); sinT.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) { cosT[(size_t) i] = (float) std::cos (2 * kPi * i / n); sinT[(size_t) i] = (float) std::sin (2 * kPi * i / n); }
    }
    int size() const { return n; }

    void transform (float* re, float* im, bool inverse) const
    {
        for (int i = 0; i < n; ++i)
        {
            const int r = rev[(size_t) i];
            if (r > i) { std::swap (re[i], re[r]); std::swap (im[i], im[r]); }
        }
        const float sgn = inverse ? 1.0f : -1.0f;
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosT[(size_t) (k * step)], wi = sgn * sinT[(size_t) (k * step)];
                    const int a = i + k, b = a + half;
                    const float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - xr; im[b] = im[a] - xi;
                    re[a] += xr; im[a] += xi;
                }
        }
        if (inverse) { const float s = 1.0f / (float) n; for (int i = 0; i < n; ++i) { re[i] *= s; im[i] *= s; } }
    }

private:
    int n = 0, bits = 0;
    std::vector<int> rev;
    std::vector<float> cosT, sinT;
};

// ---------------------------------------------------------------- keys, scales and intervals
namespace music
{
    inline const char* const* keyNames()
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names;
    }
    enum ScaleId { Major, Minor, HarmonicMinor, Dorian, Mixolydian, Fixed, NumScales };
    inline const char* scaleName (int s)
    {
        static const char* names[] = { "Major", "Minor", "Harmonic minor", "Dorian", "Mixolydian", "No key (fixed)" };
        return names[std::clamp (s, 0, NumScales - 1)];
    }
    inline const std::array<int, 7>& scaleSteps (int s)
    {
        static const std::array<int, 7> tables[] = {
            { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
            { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
        return tables[std::clamp (s, 0, NumScales - 1)];
    }

    struct Interval { const char* name; int steps; int fixedSemis; bool off; };
    inline const std::vector<Interval>& intervals()
    {
        static const std::vector<Interval> list = {
            { "Off", 0, 0, true },
            { "Octave below", -7, -12, false }, { "6th below", -5, -9, false }, { "5th below", -4, -7, false },
            { "4th below", -3, -5, false }, { "3rd below", -2, -4, false },
            { "Double", 0, 0, false },
            { "2nd above", 1, 2, false }, { "3rd above", 2, 4, false }, { "4th above", 3, 5, false },
            { "5th above", 4, 7, false }, { "6th above", 5, 9, false }, { "7th above", 6, 11, false },
            { "Octave above", 7, 12, false }, { "9th above", 8, 14, false }, { "10th above", 9, 16, false },
            { "11th above", 10, 17, false }, { "12th above", 11, 19, false },
            // added in 1.1 (kept at the end so songs saved with 1.0 open with the same intervals)
            { "2nd below", -1, -2, false }, { "7th below", -6, -11, false }, { "10th below", -9, -16, false } };
        return list;
    }

    inline int pc (int note) { return ((note % 12) + 12) % 12; }

    inline bool inScale (int note, int key, int scale)
    {
        if (scale == Fixed) return true;
        const int rel = pc (note - key);
        for (int s : scaleSteps (scale)) if (s == rel) return true;
        return false;
    }

    // Nearest note of the key to a (fractional) MIDI pitch.
    inline int nearestInScale (float midi, int key, int scale)
    {
        const int base = (int) std::lround (midi);
        int best = base; float bestD = 99.0f;
        for (int d = -2; d <= 2; ++d)
        {
            const int c = base + d;
            if (! inScale (c, key, scale)) continue;
            const float dist = std::abs (midi - (float) c);
            if (dist < bestD - 1e-4f) { bestD = dist; best = c; }
        }
        return best;
    }

    // Move a note of the key up or down by whole scale steps.
    inline int stepInScale (int note, int steps, int key, int scale)
    {
        if (scale == Fixed) return note;   // not used for fixed intervals
        int n = note;
        const int dir = steps > 0 ? 1 : -1;
        for (int s = 0; s < std::abs (steps); ++s)
        {
            do { n += dir; } while (! inScale (n, key, scale));
        }
        return n;
    }

    inline int harmonyNote (int sungNote, int intervalIndex, int key, int scale)
    {
        const auto& iv = intervals()[(size_t) std::clamp (intervalIndex, 0, (int) intervals().size() - 1)];
        if (iv.steps == 7 || iv.steps == -7 || iv.steps == 0) return sungNote + iv.fixedSemis;  // octaves and doubles are exact
        if (scale == Fixed) return sungNote + iv.fixedSemis;
        return stepInScale (sungNote, iv.steps, key, scale);
    }

    // Krumhansl-Schmuckler key finding from a pitch-class histogram. Returns key 0..11, minor flag.
    inline void estimateKey (const double* hist, int& keyOut, bool& minorOut, double& confidence)
    {
        static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        auto corr = [&] (const double* prof, int k)
        {
            double mx = 0, my = 0;
            for (int i = 0; i < 12; ++i) { mx += hist[(i + k) % 12]; my += prof[i]; }
            mx /= 12; my /= 12;
            double sxy = 0, sxx = 0, syy = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double a = hist[(i + k) % 12] - mx, b = prof[i] - my;
                sxy += a * b; sxx += a * a; syy += b * b;
            }
            return sxx > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
        };
        double best = -2, second = -2; keyOut = 0; minorOut = false;
        for (int k = 0; k < 12; ++k)
            for (int m = 0; m < 2; ++m)
            {
                const double c = corr (m ? mnr : maj, k);
                if (c > best) { second = best; best = c; keyOut = k; minorOut = m == 1; }
                else if (c > second) second = c;
            }
        confidence = best - second;
    }
}

// ---------------------------------------------------------------- Blend: helps the harmonies sit under the lead
// What a mix engineer does to backing vocals so they support the lead instead of competing with it:
//  - a dip in the presence range (about 3 kHz), where the ear finds the lead's words,
//  - a softer top end,
//  - gentle evening out of the level (the harmony's loud moments are pulled toward its average),
//  - a short, soft room that puts the harmonies a little behind the lead.
class BlendBus
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            const double apMs[2][4] = { { 4.7, 7.3, 11.1, 16.9 }, { 5.3, 8.1, 12.3, 18.1 } };
            for (int k = 0; k < 4; ++k) ap[c][k].prepare ((int) std::lround (apMs[c][k] * 0.001 * sr));
            comb[c].assign ((size_t) std::lround ((c == 0 ? 0.0371 : 0.0419) * sr), 0.0f); combPos[c] = 0; combLp[c] = 0;
            pre[c].assign ((size_t) std::lround (0.009 * sr) + 1, 0.0f); prePos[c] = 0;
        }
        fastCoefA = (float) (1.0 - std::exp (-1.0 / (0.02 * sr)));
        fastCoefR = fastCoefA;   // the same both ways: a steady note is not turned down at all
        slowCoef = (float) (1.0 - std::exp (-1.0 / (1.5 * sr)));
        slowCoefUp = (float) (1.0 - std::exp (-1.0 / (1.0 * sr)));
        gainCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
        lastBlend = -1.0f;
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            presence[c].reset(); shelf[c].reset();
            for (auto& a : ap[c]) a.clear();
            std::fill (comb[c].begin(), comb[c].end(), 0.0f); combLp[c] = 0;
            std::fill (pre[c].begin(), pre[c].end(), 0.0f);
        }
        envFast = envSlow = 0; gain = 1;
    }

    // L and R are the harmony bus (lead not included). blend 0..1
    void process (float& L, float& R, float blend)
    {
        if (std::abs (blend - lastBlend) > 0.002f) design (blend);
        if (blend <= 0.001f) return;
        float x[2] = { presence[0].process (L), presence[1].process (R) };
        x[0] = shelf[0].process (x[0]); x[1] = shelf[1].process (x[1]);
        // evening out: stereo linked, only ever turns down, never up
        const float e = 0.5f * (x[0] * x[0] + x[1] * x[1]);
        envFast += (e - envFast) * (e > envFast ? fastCoefA : fastCoefR);
        if (envSlow < 0.05f * envFast) envSlow = envFast;   // first entrance after a long silence: start the average there
        envSlow += (e - envSlow) * (e > envSlow ? slowCoefUp : slowCoef);
        float target = 1.0f;
        // only the loud moments are pulled toward the part's average (at most 6 dB)
        if (envSlow > 1e-10f && envFast > envSlow)
            target = std::max (0.5f, std::pow (envFast / envSlow, -0.5f * blend));   // 2.5:1 at the default 60%
        gain += (target - gain) * gainCoef;
        for (int c = 0; c < 2; ++c)
        {
            const float d = x[c] * gain;
            // small room: a short pre-delay, diffusion, and one soft, damped echo of the room
            auto& pd = pre[c];
            const float delayed = pd[(size_t) prePos[c]]; pd[(size_t) prePos[c]] = d; prePos[c] = (prePos[c] + 1) % (int) pd.size();
            float y = delayed;
            for (auto& a : ap[c]) y = a.process (y, 0.62f);
            auto& cb = comb[c];
            const float back = cb[(size_t) combPos[c]];
            combLp[c] += (back - combLp[c]) * 0.35f;
            cb[(size_t) combPos[c]] = y + combLp[c] * 0.42f;
            combPos[c] = (combPos[c] + 1) % (int) cb.size();
            const float wet = y + 0.6f * combLp[c];
            (c == 0 ? L : R) = d * (1.0f - 0.12f * blend) + wet * 0.2f * blend;
        }
    }

private:
    struct Allpass
    {
        std::vector<float> buf; int pos = 0;
        void prepare (int n) { buf.assign ((size_t) std::max (1, n), 0.0f); pos = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
        float process (float x, float g)
        {
            const float d = buf[(size_t) pos];
            const float v = x + g * d;
            buf[(size_t) pos] = v;
            pos = (pos + 1) % (int) buf.size();
            return d - g * v;
        }
    };
    static void peaking (Biquad& b, double f, double q, double db, double sr)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        const double a0 = 1 + al / A;
        b.b0 = (float) ((1 + al * A) / a0); b.b1 = (float) (-2 * c / a0); b.b2 = (float) ((1 - al * A) / a0);
        b.a1 = (float) (-2 * c / a0); b.a2 = (float) ((1 - al / A) / a0);
    }
    static void highShelf (Biquad& b, double f, double db, double sr)
    {
        const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
        const double a0 = (A + 1) - (A - 1) * c + sq;
        b.b0 = (float) (A * ((A + 1) + (A - 1) * c + sq) / a0);
        b.b1 = (float) (-2 * A * ((A - 1) + (A + 1) * c) / a0);
        b.b2 = (float) (A * ((A + 1) + (A - 1) * c - sq) / a0);
        b.a1 = (float) (2 * ((A - 1) - (A + 1) * c) / a0);
        b.a2 = (float) (((A + 1) - (A - 1) * c - sq) / a0);
    }
    void design (float blend)
    {
        lastBlend = blend;
        for (int c = 0; c < 2; ++c)
        {
            peaking (presence[c], 3000.0, 0.7, -8.0 * blend, sr);
            highShelf (shelf[c], std::min (8000.0, 0.4 * sr), -4.0 * blend, sr);
        }
    }

    double sr = 48000;
    Biquad presence[2], shelf[2];
    Allpass ap[2][4];
    std::vector<float> comb[2], pre[2];
    int combPos[2] {}, prePos[2] {};
    float combLp[2] {};
    float envFast = 0, envSlow = 0, gain = 1, fastCoefA = 0, fastCoefR = 0, slowCoef = 0, slowCoefUp = 0, gainCoef = 0, lastBlend = -1;
};

// ---------------------------------------------------------------- the engine
struct PitchFrame
{
    int64_t time = 0;     // input sample the estimate belongs to
    float period = 0;     // samples
    float midi = 0;
    float clarity = 0;
    float centre = 0;     // slow average pitch of the held note (vibrato left out)
    int note = 60;        // sung note placed in the key (with hysteresis)
    bool voiced = false;
    float consonant = 0;  // 1 when this moment is an S, T or breath of the singer (not bleed)
};

struct VoiceSettings
{
    int interval = 0;           // index into music::intervals()
    float formantSemis = 0;     // voice tone: + lighter, - deeper
};

struct EngineSettings
{
    int key = 0, scale = music::Major;
    float tune = 0.7f;          // 0 = follow the singer's own pitch drift, 1 = harmony exactly on the note
    float humanize = 0.3f;      // 0..1 timing and pitch spread between voices
    float consonants = 0.35f;   // how much of S, T, breaths go into the harmony voices
    float focus = 0.5f;         // 0..1 how hard the pitch reader ignores bleed and echo behind the voice
    float glideMs = 60.0f;      // about how long a harmony takes to slide to its next note (a real singer never jumps)
    float vibrato = 0.8f;       // 0..1 how much of the singer's vibrato and wobble each harmony copies
    float smooth = 0.7f;        // 0..1 takes the machine-like buzz out of the shifted voice's top and eases each phrase in
    float air = 0.5f;           // 0..1 the singer's own breathy top, unshifted, laid over the harmonies
    std::array<VoiceSettings, 4> voices {};
};

class HarmonyEngine
{
public:
    static constexpr int kVoices = 4;
    static constexpr int kRing = 1 << 17;      // input history (2.7 s at 48 kHz)
    static constexpr int kMask = kRing - 1;
    static constexpr int kOutRing = 1 << 15;
    static constexpr int kOutMask = kOutRing - 1;
    static constexpr int kFrames = 1024;
    static constexpr int kMarks = 4096;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        // pitch is detected on a 1 kHz band-limited copy read every few samples (about 16 kHz)
        decim = std::max (1, (int) std::lround (sr / 16000.0));
        const double dsr = sr / decim;
        tauMax = (int) std::ceil (dsr / 65.0);
        tauMin = std::max (2, (int) std::floor (dsr / 1150.0));
        win = tauMax;
        int nf = 1; while (nf < 2 * win + tauMax) nf <<= 1;
        fft.prepare (nf);
        fre.assign ((size_t) nf, 0); fim.assign ((size_t) nf, 0);
        seg.assign ((size_t) (win + tauMax), 0); cum.assign ((size_t) (win + tauMax + 1), 0);
        dprime.assign ((size_t) tauMax + 2, 0);
        specRe.assign ((size_t) nf, 0); specIm.assign ((size_t) nf, 0);
        hop = std::max (32, (int) std::lround (sr * 0.005));
        unvoicedPeriod = (float) (sr / 200.0);
        envCoef = (float) (1.0 - std::exp (-1.0 / (0.03 * sr)));
        centreHist.assign ((size_t) std::max (4, (int) std::lround (0.2 * sr / hop)), 0.0f);
        matchCoef = (float) (1.0 - std::exp (-1.0 / (0.08 * sr)));
        fastCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
        // Latency: room for a two-cycle grain at the lowest comfortable sung pitch (about 80 Hz).
        latencySamples = (int) std::ceil (2.6 * sr / 80.0) + 32;
        grainBuf.assign ((size_t) (sr / 15.0) + 16, 0.0f); grainWin.assign (grainBuf.size(), 0.0f); grainAlt.assign (grainBuf.size(), 0.0f);
        decHp.design (Biquad::HighPass, 3500.0, 0.707, sr);

        // the pitch reader ignores the bass and kick of any track bleed (a sung voice has little below 70 Hz)
        detHp.design (Biquad::HighPass, 70.0, 0.5412, sr);
        detHp2.design (Biquad::HighPass, 70.0, 1.3066, sr);
        hfHp.design (Biquad::HighPass, 3000.0, 0.707, sr);
        setSrcCutoff (60.0);
        vbHp1.design (Biquad::HighPass, 800.0, 0.5412, sr); vbHp2.design (Biquad::HighPass, 800.0, 1.3066, sr);
        vbLp.design (Biquad::LowPass, std::min (5000.0, 0.45 * sr), 0.707, sr);
        detLp1.design (Biquad::LowPass, 1000.0, 0.707, sr);
        detLp2.design (Biquad::LowPass, 1000.0, 0.707, sr);
        // pitch marks use a gentler low cut than the reader: the steeper one shifts where in the cycle
        // the marks land from note to note, which a harmony far above (an octave and a 5th) can hear
        mkHp.design (Biquad::HighPass, 60.0, 0.707, sr);
        mkLp1.design (Biquad::LowPass, 1000.0, 0.707, sr);
        mkLp2.design (Biquad::LowPass, 1000.0, 0.707, sr);
        // the voice's breathy top (above about 5 kHz), for Air
        airHp1.design (Biquad::HighPass, 5000.0, 0.5412, sr); airHp2.design (Biquad::HighPass, 5000.0, 1.3066, sr);
        smoothFc = -1.0;
        reset();
    }

    void reset()
    {
        raw.assign ((size_t) kRing, 0.0f); airBuf.assign ((size_t) kRing, 0.0f); det.assign ((size_t) kRing, 0.0f); mk.assign ((size_t) kRing, 0.0f); src.assign ((size_t) kRing, 0.0f); vb.assign ((size_t) kRing, 0.0f);
        w = 0; nextHop = hop + (int64_t) (win + tauMax) * decim;
        detHp.reset(); detHp2.reset(); detLp1.reset(); detLp2.reset(); mkHp.reset(); mkLp1.reset(); mkLp2.reset(); airHp1.reset(); airHp2.reset(); hfHp.reset(); srcHp1.reset(); srcHp2.reset(); vbHp1.reset(); vbHp2.reset(); vbLp.reset();
        setSrcCutoff (60.0);
        rangeValid = false; voiceCentre = 60; centreLevel = 0; holdHops = 0; lastGoodPeriod = 0; lastGoodMidi = 0;
        echoHist.assign ((size_t) (1.3 * sr / hop) + 4, EchoSlot {}); echoPos = 0; echoLock = false; echoCleared = false; notePeak = 0; prevM = 0; noteFrames = 0;
        jumpCount = 0; jumpMidi = 0; eFull = eHf = 0; envMaxFull = 0; sinceVoiced = 1000;
        frameCount = 0; frames.assign ((size_t) kFrames, PitchFrame {});
        lastPeriods[0] = lastPeriods[1] = lastPeriods[2] = 0; lastVoiced[0] = lastVoiced[1] = lastVoiced[2] = false;
        heldNote = -1; envMax = 0; centreValid = false;
        marks.assign ((size_t) kMarks, Mark {}); markCount = 0;
        pushMark ({ 0, unvoicedPeriod, false });
        for (int v = 0; v < kVoices; ++v)
        {
            auto& vs = voices[(size_t) v];
            vs = VoiceState {};
            vs.acc.assign ((size_t) kOutRing, 0.0f);
            vs.nextS = (double) latencySamples;
            vs.pending = false;
            vs.markCursor = 0;
            vs.lfoPhase1 = 0.37 * (v + 1); vs.lfoPhase2 = 0.71 * (v + 2);
            vs.lfoRate1 = (0.11 + 0.07 * v) / sr; vs.lfoRate2 = (0.23 + 0.05 * v) / sr;
            vs.sinceVoiced = 1e9;
            vs.rng = 0x9e3779b9u * (uint32_t) (v + 1) + 12345u;
            vs.wanderPhase = vs.rand01(); vs.wanderRate = (0.09 + 0.05 * vs.rand01()) / sr;
            vs.vibPhase = vs.rand01(); vs.vibRate = 4.9 + 0.9 * vs.rand01();
            vs.levelPhase1 = vs.rand01(); vs.levelPhase2 = vs.rand01();
        }
        for (auto& h : keyHist) h = 0;
        keySeconds = 0;
    }

    int latency() const { return latencySamples; }
    double sampleRate() const { return sr; }
    void setSettings (const EngineSettings& s)
    {
        settings = s;
        // Smooth: a gentle low pass on each sung grain (never on S sounds and breaths), from about
        // 16 kHz at 0% down to about 5 kHz at 100%, which takes off the buzzy, "pitched" edge
        // (a voice shifted up gets a lower cut, since its shifted harmonics are what sound buzzy)
        const double fc = 16000.0 * std::pow (SMOOTHBASE, (double) std::clamp (s.smooth, 0.0f, 1.0f));
        if (std::abs (fc - smoothFc) > 1.0)
        {
            smoothFc = fc;
            for (int b = 0; b < kSmoothBands; ++b)
                smoothLps[(size_t) b].design (Biquad::LowPass, std::min (0.45 * sr, fc / std::sqrt (smoothRatio (b))), 0.6, sr);
        }
    }
    const EngineSettings& getSettings() const { return settings; }

    // Key finder: while listening, voiced notes are counted per pitch class.
    void setListening (bool on) { if (on && ! listening) { for (auto& h : keyHist) h = 0; keySeconds = 0; } listening = on; }
    bool isListening() const { return listening; }
    double heardSeconds() const { return keySeconds; }
    void currentKeyGuess (int& key, bool& minor, double& conf) const { music::estimateKey (keyHist, key, minor, conf); }

    // Latest analysis, for the display.
    PitchFrame latestFrame() const { return frameCount > 0 ? frames[(size_t) ((frameCount - 1) % kFrames)] : PitchFrame {}; }
    int voiceTarget (int v) const { return voices[(size_t) v].lastTarget; }

    // Mono vocal in, one mono signal per harmony voice out (out[v] may be null for unused voices).
    void process (const float* in, float* const* out, int n)
    {
        int done = 0;
        while (done < n)
        {
            const int chunk = std::min (32, n - done);
            for (int i = 0; i < chunk; ++i)
            {
                const float x = in[done + i];
                raw[(size_t) (w & kMask)] = x;
                det[(size_t) (w & kMask)] = detLp2.process (detLp1.process (detHp2.process (detHp.process (x))));
                mk[(size_t) (w & kMask)] = mkLp2.process (mkLp1.process (mkHp.process (x)));
                airBuf[(size_t) (w & kMask)] = airHp2.process (airHp1.process (x));
                // what the harmony grains are cut from: the voice with everything well below its own
                // pitch taken out (bass and kick bleed would otherwise be chopped into a rumble)
                src[(size_t) (w & kMask)] = srcHp2.process (srcHp1.process (x));
                vb[(size_t) (w & kMask)] = vbLp.process (vbHp2.process (vbHp1.process (x)));
                const float hx = hfHp.process (x);
                eFull += (double) x * x; eHf += (double) hx * hx;
                ++w;
                if (w >= nextHop) { analyse(); nextHop += hop; }
            }
            generateMarks();
            for (int v = 0; v < kVoices; ++v)
            {
                auto& vs = voices[(size_t) v];
                const bool active = ! music::intervals()[(size_t) std::clamp (settings.voices[(size_t) v].interval, 0, (int) music::intervals().size() - 1)].off;
                float* o = out != nullptr ? out[v] : nullptr;
                for (int i = 0; i < chunk; ++i)
                {
                    const int64_t nOut = w - chunk + i;
                    // lay down every grain that starts by now
                    for (int guard = 0; guard < 64; ++guard)
                    {
                        if (! vs.pending) planGrain (v, vs, active);
                        if (vs.g.s - vs.g.h > (double) nOut) break;
                        placeGrain (vs);
                        vs.nextS = vs.g.s + vs.g.spacing;
                        vs.pending = false;
                    }
                    float& a = vs.acc[(size_t) (nOut & kOutMask)];
                    // level match: each harmony follows the lead's loudness, whatever the vowel and interval
                    const float lead = raw[(size_t) ((nOut - latencySamples - (int64_t) vs.delay) & kMask)];
                    vs.envIn += (lead * lead - vs.envIn) * envCoef;
                    const float unswelled = a / std::max (vs.g.swell, 0.05f);
                    vs.envOut += (unswelled * unswelled - vs.envOut) * envCoef;
                    if (vs.g.voiced && vs.envOut > 1e-9f && vs.envIn > 1e-9f)
                        vs.matchTarget = std::clamp (std::sqrt (vs.envIn / vs.envOut), 0.3f, 20.0f);
                    vs.match += (vs.matchTarget - vs.match) * matchCoef;
                    // the level match only lifts sung notes; S sounds and breaths keep their own level
                    vs.applied += ((vs.g.voiced ? vs.match : std::min (vs.match, 1.0f)) - vs.applied) * fastCoef;
                    // Air: the singer's own breath above 5 kHz, a few ms later per voice so it doesn't just
                    // add up with the lead's, laid over the harmony while it sings. Shifted breath turns into
                    // a buzz at the new pitch; real breath keeps the stack sounding like people
                    vs.airGate += ((vs.g.voiced ? 1.0f : 0.0f) * vs.g.swell - vs.airGate) * fastCoef;
                    float airNow = 0.0f;
                    if (settings.air > 0.0f && vs.airGate > 1e-4f)
                    {
                        const double ap = (double) nOut - latencySamples - vs.delay - (0.002 + 0.0015 * v) * sr;
                        airNow = settings.air * vs.airGate * airBuf[(size_t) (((int64_t) ap) & kMask)];
                    }
                    // Humanize: each voice's level drifts slowly by a dB or so, as a singer's does, so the stack
                    // doesn't swell and fade in perfect step with the lead
                    if ((nOut & 31) == 0)
                    {
                        vs.levelPhase1 += 32.0 * 0.13 / sr; vs.levelPhase2 += 32.0 * 0.29 / sr;
                        vs.levelDrift = 1.0f + (float) (settings.humanize * 0.16 * (0.6 * std::sin (2 * kPi * vs.levelPhase1) + 0.4 * std::sin (2 * kPi * vs.levelPhase2)));
                    }
                    if (o) o[done + i] = active ? (a * vs.applied + airNow) * vs.levelDrift : 0.0f;
                    a = 0.0f;
                }
            }
            done += chunk;
        }
    }

private:
    struct Mark { double pos = 0; float period = 0; bool voiced = false; };   // pos: fractional input sample
    struct Grain { double s = 0, h = 1, spacing = 1, a = 0, phi = 1, P = 0, ratio = 1; float gain = 0, swell = 1; bool voiced = false; };
    struct VoiceState
    {
        std::vector<float> acc;
        double nextS = 0;
        bool pending = false;
        Grain g;
        int64_t markCursor = 0;
        double delay = 0;
        double lfoPhase1 = 0, lfoPhase2 = 0, lfoRate1 = 0, lfoRate2 = 0;
        int lastTarget = -1;
        float envOut = 0, envIn = 0, match = 1, matchTarget = 1, applied = 1;
        double musical = 0, sinceVoiced = 1e9;   // smoothed harmony offset (semitones), time since last sung grain
        float swell = 1, airGate = 0;
        bool flip = false;
        // 1.2: each voice behaves like its own singer (all of it scaled by Humanize)
        uint32_t rng = 1;
        double phraseDelay = 0;                  // this phrase's lateness, as a share of the voice's usual
        bool restPicked = false;
        double wanderPhase = 0, wanderRate = 0;  // slow timing drift within a phrase
        double vibPhase = 0, vibRate = 0;        // the voice's own vibrato
        double sinceNote = 0;                    // samples since this voice's note began
        double scoop = 0, scoopTau = 1;          // semitones off the note at its start, easing away
        double leadVib = 0;                      // how much the lead is moving around its note (semitones, average)
        double levelPhase1 = 0, levelPhase2 = 0; // slow level drift
        float levelDrift = 1;
        double rand01() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (double) (rng & 0xffffff) / (double) 0x1000000; }
    };

    // ---- pitch tracking (fast YIN)
    // How well a period fits the voice's upper harmonics (800 Hz to 5 kHz, above most bass and chord
    // bleed): 0 = repeats exactly, 1 = no relation. -1 when there is too little up there to tell.
    // within 0.4 semitone of the same note in any octave (an echo is often read an octave off)
    static bool sameNoteName (float a, float b) { const float d = std::fmod (std::abs (a - b), 12.0f); return std::min (d, 12.0f - d) < 0.4f; }

    float upperFit (double tauDec, int64_t start, int n) const
    {
        const int T = (int) std::lround (tauDec * decim);
        float bestFit = 2.0f; double energy = 0;
        for (int t = std::max (1, T - decim); t <= T + decim; ++t)
        {
            double num = 0, den = 0;
            for (int i = 0; i < n; i += 2)
            {
                const float a = vb[(size_t) ((start + i) & kMask)], b = vb[(size_t) ((start + i + t) & kMask)];
                num += (double) (a - b) * (a - b); den += (double) a * a + (double) b * b;
            }
            energy = den;
            if (den > 1e-12) bestFit = std::min (bestFit, (float) (num / den));
        }
        return energy > 1e-9 * n ? bestFit : -1.0f;
    }

    // Between a period and a whole multiple of it: does the voice itself repeat at the shorter one? A
    // voice an octave lower would leave its odd harmonics out of step there, so the shorter period fits
    // the upper harmonics clearly worse than the longer one. Bleed lining up every few cycles does not.
    static bool shortIsVoice (float fitShort, float fitLong, float focus)
    {
        if (fitShort < 0 || fitLong < 0) return false;   // too little up there to tell
        return fitShort < 0.04f + 0.04f * focus + 2.5f * fitLong;
    }

    void analyse()
    {
        const int M = win + tauMax;
        const int nf = fft.size();
        const int64_t start = w - (int64_t) M * decim;
        double energy = 0;
        for (int j = 0; j < M; ++j)
            seg[(size_t) j] = det[(size_t) ((start + (int64_t) j * decim) & kMask)];
        cum[0] = 0;
        for (int j = 0; j < M; ++j) cum[(size_t) j + 1] = cum[(size_t) j] + (double) seg[(size_t) j] * seg[(size_t) j];
        energy = cum[(size_t) M] / M;

        // correlation C(tau) = sum_{j<win} x[j] x[j+tau], two real FFTs packed in one complex FFT
        std::fill (fre.begin(), fre.end(), 0.0f); std::fill (fim.begin(), fim.end(), 0.0f);
        for (int j = 0; j < win; ++j) fre[(size_t) j] = seg[(size_t) j];
        for (int j = 0; j < M; ++j) fim[(size_t) j] = seg[(size_t) j];
        fft.transform (fre.data(), fim.data(), false);
        // A_k = (Z_k + conj Z_-k)/2, B_k = (Z_k - conj Z_-k)/(2i); P_k = conj(A_k) B_k
        std::vector<float>& pr = specRe; std::vector<float>& pi = specIm;
        for (int k = 0; k < nf; ++k)
        {
            const int nk = (nf - k) & (nf - 1);
            const float zr = fre[(size_t) k], zi = fim[(size_t) k], zr2 = fre[(size_t) nk], zi2 = -fim[(size_t) nk];
            const float ar = 0.5f * (zr + zr2), ai = 0.5f * (zi + zi2);
            const float dr = 0.5f * (zr - zr2), di = 0.5f * (zi - zi2);
            const float br = di, bi = -dr;   // divide by i
            pr[(size_t) k] = ar * br + ai * bi;
            pi[(size_t) k] = ar * bi - ai * br;
        }
        std::copy (pr.begin(), pr.end(), fre.begin());
        std::copy (pi.begin(), pi.end(), fim.begin());
        fft.transform (fre.data(), fim.data(), true);

        const double A = cum[(size_t) win];
        double run = 0;
        dprime[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            const double B = cum[(size_t) (tau + win)] - cum[(size_t) tau];
            const double d = std::max (0.0, A + B - 2.0 * (double) fre[(size_t) tau]);
            run += d;
            dprime[(size_t) tau] = run > 1e-12 ? (float) (d * tau / run) : 1.0f;
        }
        const float focus = std::clamp (settings.focus, 0.0f, 1.0f);
        const float rms = (float) std::sqrt (energy);
        envMax = std::max (rms, envMax * 0.9985f);
        const double dsr = sr / decim;

        // Where to look. Once the singer's range is known, readings far below or above it are ignored:
        // the bass line and chords of any bleed, or an old note ringing in the echo an octave away.
        // A clearly louder moment than the singing so far is read over the full range (the voice taking over).
        int lo = tauMin, hi = tauMax - 1;
        // Bass register: a bass line or kick in the bleed lives down here, singers almost never do.
        {
            const double floorMidi = 31.0 + 18.0 * std::min (focus, 0.8f);   // G1 when relaxed, E2 at the default
            const double fFloor = 440.0 * std::pow (2.0, (floorMidi - 69.0) / 12.0);
            hi = std::clamp ((int) std::ceil (dsr / fFloor), tauMin + 2, tauMax - 1);
        }
        const bool takeOver = rangeValid && rms > centreLevel * 2.5f;
        if (rangeValid && ! takeOver)
        {
            const double half = 24.0 - 10.0 * focus;   // semitones either side of where the singer usually is
            const double fLo = 440.0 * std::pow (2.0, (voiceCentre - half - 69.0) / 12.0);
            const double fHi = 440.0 * std::pow (2.0, (voiceCentre + half - 69.0) / 12.0);
            lo = std::clamp ((int) std::floor (dsr / fHi), tauMin, tauMax - 3);
            hi = std::clamp ((int) std::ceil (dsr / fLo), lo + 2, hi);
        }
        float wmin = 1e30f; int wbest = lo;
        for (int tau = lo; tau <= hi; ++tau) if (dprime[(size_t) tau] < wmin) { wmin = dprime[(size_t) tau]; wbest = tau; }
        // The first clear dip wins over a slightly deeper one further out. When the voice sits on a chord or
        // a bass note in the bleed, the whole mix only repeats after several of the voice's cycles, which
        // would otherwise read as a note far below the one sung.
        const float pickThr = std::max (0.15f, std::min (wmin + 0.12f, 0.3f));
        int best = wbest;
        for (int tau = lo; tau <= hi; ++tau)
            if (dprime[(size_t) tau] < pickThr)
            {
                while (tau + 1 <= hi && dprime[(size_t) tau + 1] < dprime[(size_t) tau]) ++tau;
                best = tau; break;
            }
        // octave check: when the voice's fundamental is weak (a vowel whose first resonance sits on the
        // 2nd harmonic), half the true period can dip below the threshold first. If twice (or three
        // times) the chosen period fits clearly better, that is the real pitch, unless the voice's upper
        // harmonics already repeat cleanly at the shorter period (then the longer one is bleed lining up).
        {
            const int base = best;
            float bestD = dprime[(size_t) base];
            const float baseFit = upperFit ((double) base, start, win * decim);
            for (int k = 2; k <= 3; ++k)
            {
                const int c = base * k, r = std::max (2, c / 30);
                if (c + r > hi) break;
                int cb = c;
                for (int t = c - r; t <= c + r; ++t) if (dprime[(size_t) t] < dprime[(size_t) cb]) cb = t;
                // a near perfect repeat at the longer period is the voice itself (nothing in bleed repeats that cleanly)
                // ...as long as the voice's upper harmonics agree. A bass note an octave or two under the voice
                // in the bleed also repeats cleanly at the longer period, but adds nothing up there.
                const float cbFit = upperFit ((double) cb, start, win * decim);
                const bool upperAgrees = cbFit >= 0 && baseFit >= 0 && cbFit < 0.5f * baseFit;
                const bool clearlyLonger = upperAgrees && dprime[(size_t) cb] < 0.06f && dprime[(size_t) cb] < 0.35f * dprime[(size_t) base];
                if (! clearlyLonger && shortIsVoice (baseFit, cbFit, focus)) continue;
                if (dprime[(size_t) cb] < 0.5f * dprime[(size_t) base] - 0.02f && dprime[(size_t) cb] < bestD) { best = cb; bestD = dprime[(size_t) cb]; }
            }
        }
        // The voice above the bleed. When the whole mix picks a period that the voice's upper harmonics
        // don't support, look for the shorter period that they do: either a whole fraction of it (the
        // backing lining up with the voice every few cycles) or any other clear dip.
        float bestFit = upperFit ((double) best, start, win * decim);
        {
            bool moved = false;
            for (int k = 4; k >= 3 && ! moved; --k)   // not 2: half the period is where octave slips come from
            {
                const int c = (int) std::lround ((double) best / k), r = std::max (1, c / 25);
                if (c - r < lo) continue;
                int cb = c;
                for (int t = c - r; t <= c + r; ++t) if (dprime[(size_t) t] < dprime[(size_t) cb]) cb = t;
                if (dprime[(size_t) cb] > 0.5f) continue;
                const float fs = upperFit ((double) cb, start, win * decim);
                if (shortIsVoice (fs, bestFit, focus) && fs < 0.15f) { best = cb; bestFit = fs; moved = true; }
            }
            // Half the period, only when that puts the reading back where this singer has been singing:
            // a chord or bass note an octave under the voice is the usual cause of a low slip.
            if (! moved && rangeValid)
            {
                const int c = (int) std::lround ((double) best / 2), r = std::max (1, c / 25);
                if (c - r >= lo)
                {
                    int cb = c;
                    for (int t = c - r; t <= c + r; ++t) if (dprime[(size_t) t] < dprime[(size_t) cb]) cb = t;
                    const double mBest = 69.0 + 12.0 * std::log2 (dsr / (double) best / 440.0);
                    const double mHalf = mBest + 12.0;
                    // never when the longer period is a near perfect repeat and the shorter one isn't (that is the voice itself)
                    const bool longIsClean = dprime[(size_t) best] < 0.06f && dprime[(size_t) best] < 0.35f * dprime[(size_t) cb];
                    if (! longIsClean && dprime[(size_t) cb] < 0.35f && std::abs (mHalf - voiceCentre) + 3.0 < std::abs (mBest - voiceCentre))
                    {
                        const float fs = upperFit ((double) cb, start, win * decim);
                        if (shortIsVoice (fs, bestFit, focus)) { best = cb; bestFit = fs; moved = true; }
                    }
                }
            }
            // Half the period, when the voice's upper harmonics say so on their own: they repeat just as
            // cleanly there, which a voice really an octave lower can't do (its odd harmonics would be out of
            // step). Under heavy bleed the low end (bass, kick, the echo of the last note) can hide this from
            // the whole-mix reading.
            if (! moved && bestFit >= 0)
            {
                const int c = (int) std::lround ((double) best / 2), r = std::max (1, c / 25);
                if (c - r >= lo)
                {
                    int cb = c;
                    for (int t = c - r; t <= c + r; ++t) if (dprime[(size_t) t] < dprime[(size_t) cb]) cb = t;
                    const float fs = upperFit ((double) cb, start, win * decim);
                    if (fs >= 0 && fs < 0.05f && fs < 1.6f * bestFit && dprime[(size_t) cb] < 0.9f) { best = cb; bestFit = fs; moved = true; }
                }
            }
            if (! moved && bestFit > 0.25f)
            {
                int pickT = -1; float pickF = 0.12f; int tried = 0;
                for (int tau = std::max (lo, 1); tau < best && tried < 6; ++tau)
                {
                    const float d = dprime[(size_t) tau];
                    if (d < 0.5f && d <= dprime[(size_t) tau - 1] && d <= dprime[(size_t) tau + 1])
                    {
                        ++tried;
                        const float fs = upperFit ((double) tau, start, win * decim);
                        if (fs >= 0 && fs < pickF) { pickF = fs; pickT = tau; }
                    }
                }
                if (pickT > 0) { best = pickT; bestFit = pickF; }
            }
        }
        // Stay on the note being sung. While a note is held, the bleed under it can make a whole multiple
        // of its period (an octave or a 12th below) look slightly cleaner than the voice itself. If the
        // note just heard still fits well, keep it.
        if (lastGoodPeriod > 0 && sinceVoiced <= 2)
        {
            const double gp = lastGoodPeriod / decim;
            const int c = (int) std::lround (gp), r = std::max (2, (int) std::lround (gp * 0.06));
            if (c - r >= tauMin && c + r < tauMax && best > c + r)   // only a reading lower than the held note; a leap up is always taken
            {
                int cb = c;
                for (int t = c - r; t <= c + r; ++t) if (dprime[(size_t) t] < dprime[(size_t) cb]) cb = t;
                const float keep = 0.12f + 0.18f * focus;   // how much worse the held note may fit and still win
                // ...but only if the voice's upper harmonics really repeat at the held note. If they don't,
                // the held reading was half the real period (a jump to the octave above) and the lower one is right.
                const bool heldIsVoice = shortIsVoice (upperFit ((double) cb, start, win * decim), upperFit ((double) best, start, win * decim), focus);
                const bool clearlyLonger = dprime[(size_t) best] < 0.06f && dprime[(size_t) best] < 0.35f * dprime[(size_t) cb];
                if (heldIsVoice && ! clearlyLonger && cb > tauMin && cb < tauMax - 1 && dprime[(size_t) cb - 1] >= dprime[(size_t) cb] && dprime[(size_t) cb + 1] >= dprime[(size_t) cb]
                    && dprime[(size_t) cb] < 0.4f && dprime[(size_t) cb] < dprime[(size_t) best] + keep)
                    best = cb;
            }
        }
        float period = (float) best, dmin = dprime[(size_t) best];
        if (best > tauMin && best < tauMax - 1)
        {
            const float y0 = dprime[(size_t) best - 1], y1 = dprime[(size_t) best], y2 = dprime[(size_t) best + 1];
            const float den = y0 - 2 * y1 + y2;
            if (std::abs (den) > 1e-9f) period += std::clamp (0.5f * (y0 - y2) / den, -0.5f, 0.5f);
        }

        // Level gate: the voice is the loudest thing on a vocal track, so anything well under the singing
        // (room noise, bleed and echo between phrases) is not sung. Ignore background raises the bar.
        // Once the singing level is known the gate follows it: a new note has to start within openDb of
        // how loud the singer usually is, and an ongoing note may fade a further 12 dB before it stops.
        const float gateDb = 30.0f - 14.0f * focus;
        float gate = envMax * std::pow (10.0f, -gateDb / 20.0f);
        if (rangeValid)
        {
            const float openDb = 30.0f - 12.0f * focus + (lastVoiced[2] ? 10.0f : 0.0f);   // the usual level, not the loudest
            gate = std::max (gate, centreLevel * std::pow (10.0f, -openDb / 20.0f));
        }
        const bool loud = rms > 0.0008f && rms > gate;
        const float clarityMax = 0.33f - 0.16f * focus;
        // Bleed makes the whole mix less regular even while the voice is perfectly steady; if the voice's
        // own upper harmonics repeat cleanly, it is being sung.
        const float bestFitNow = upperFit ((double) best, start, win * decim);
        bool voiced = loud && (dmin < clarityMax || (dmin < 0.5f && bestFitNow >= 0 && bestFitNow < 0.1f - 0.04f * focus));

        period *= (float) decim;
        // median of three to remove single-frame octave slips
        lastPeriods[0] = lastPeriods[1]; lastPeriods[1] = lastPeriods[2]; lastPeriods[2] = period;
        lastVoiced[0] = lastVoiced[1]; lastVoiced[1] = lastVoiced[2]; lastVoiced[2] = voiced;
        if (lastVoiced[0] && lastVoiced[1] && lastVoiced[2])
        {
            float a = lastPeriods[0], b = lastPeriods[1], c = lastPeriods[2];
            period = std::max (std::min (a, b), std::min (std::max (a, b), c));
        }
        auto midiOf = [this] (float per) { return (float) (69.0 + 12.0 * std::log2 (sr / per / 440.0)); };

        // Echo: a note that starts out of nowhere at the pitch of something sung a moment ago, and much
        // quieter than it was, is that note coming back off the walls or the delay, not new singing.
        // (Not the last 0.15 s: a new note sliding up or down out of the one before passes through its pitch.)
        {
            const float m = midiOf (period);
            const bool newNote = voiced && (! lastVoiced[1] || std::abs (m - prevM) > 0.8f);
            const float stepM = std::abs (m - prevM);
            prevM = m;
            noteFrames = (voiced && ! newNote) ? noteFrames + 1 : (voiced ? 1 : 0);
            if (! loud) echoCleared = false;
            if (newNote && ! echoLock && ! echoCleared)
            {
                const float needDb = 4.0f + 8.0f * focus;
                const float quieter = std::pow (10.0f, needDb / 20.0f);
                const int back0 = (int) (0.15 * sr / hop), back1 = (int) (1.2 * sr / hop);
                for (int k = back0; k <= back1 && k < (int) echoHist.size(); ++k)
                {
                    const auto& h = echoHist[(size_t) ((echoPos - k + (int) echoHist.size() * 4) % (int) echoHist.size())];
                    if (h.level > 0 && std::abs (h.midi - m) < 0.25f && h.level > rms * quieter) { echoLock = true; echoLevel = h.level; echoMidi = m; echoFloor = rms; echoTail = false; echoAge = k; echoMisses = 0; break; }
                }
            }
            // The end of a note: once it has faded well under how loud it was sung, what is left is its
            // tail ringing in the room or the delay. Stop there, and treat that pitch as echo until the
            // singer starts something new.
            if (voiced && lastVoiced[1] && ! echoLock)
            {
                notePeak = std::max (notePeak, rms);
                const float relDb = 16.0f - 8.0f * focus;
                // a new note (also sung straight on from the last one) starts its own peak. That includes a
                // legato slide to another note, which moves a little each moment: a tail stays on its pitch,
                // so once the pitch has moved more than half a semitone from where the peak was, it is singing.
                // (1.1 read a slide into a softer note as the last note's tail and dropped the harmony.)
                // (Only on a very clear reading: echo and backing under it blur the reading and wander in pitch.)
                if (newNote || (std::abs (m - notePeakMidi) > 0.6f && dmin < 0.06f)) { notePeak = rms; notePeakMidi = m; }
                if (rms < notePeak * std::pow (10.0f, -relDb / 20.0f)) { echoLock = true; echoLevel = notePeak; echoMidi = m; echoFloor = rms; echoTail = true; }
            }
            else if (voiced && ! echoLock) { notePeak = rms; notePeakMidi = m; }
            if (echoLock)
            {
                if (! loud) echoLock = false;
                else if (! echoTail)
                {
                    // A delay repeats what was sung exactly that long ago, moment by moment. Once this stops
                    // following the moment it was matched to, it is new singing.
                    bool follows = false, known = false;
                    for (int k = echoAge - 2; k <= echoAge + 2 && ! follows; ++k)
                    {
                        if (k < 1 || k >= (int) echoHist.size()) continue;
                        const auto& h = echoHist[(size_t) ((echoPos - k + (int) echoHist.size() * 4) % (int) echoHist.size())];
                        if (h.level <= 0) continue;   // nothing clear was sung then: can't tell
                        known = true;
                        follows = h.level > rms && std::abs (h.midi - m) < 0.3f;
                    }
                    echoMisses = (! known || follows) ? 0 : echoMisses + 1;
                    // ...and once sung out, an echo stays much quieter than what it repeats
                    if (echoMisses >= 4 || rms * std::pow (10.0f, (4.0f + 8.0f * focus) / 20.0f) > echoLevel) { echoLock = false; echoCleared = true; }
                }
                // Sung after all (don't catch it again): a tail that swells back up, or a note caught at its
                // soft start that, once sung out, is no longer much quieter than what it seemed to echo.
                else if (rms > echoLevel * (echoTail ? 0.7f : std::pow (10.0f, -(4.0f + 8.0f * focus) / 20.0f))) { echoLock = false; echoCleared = true; }
                else if (std::abs (m - echoMidi) > 0.4f)
                {
                    // the tail moved to another pitch: still echo if that pitch was also sung a moment ago, louder
                    echoLock = false;
                    const float quieter = std::pow (10.0f, (4.0f + 8.0f * focus) / 20.0f);
                    const int back0 = (int) (0.15 * sr / hop), back1 = (int) (1.2 * sr / hop);
                    for (int k = back0; k <= back1 && k < (int) echoHist.size(); ++k)
                    {
                        const auto& h = echoHist[(size_t) ((echoPos - k + (int) echoHist.size() * 4) % (int) echoHist.size())];
                        if (h.level > 0 && std::abs (h.midi - m) < 0.25f && h.level > rms * quieter) { echoLock = true; echoLevel = h.level; echoMidi = m; echoFloor = rms; echoTail = false; break; }
                    }
                }
                if (echoLock) { voiced = false; if (! echoTail) notePeak = 0; }   // a note that comes out of an echo caught at its start has its own peak
            }
            // only the settled middle of a note is remembered: its sliding start and end are where the
            // next note (sung, not echoed) passes through on its way in
            const bool settled = noteFrames >= (int) (0.06 * sr / hop) && stepM < 0.15f;
            auto& slot = echoHist[(size_t) (echoPos % (int) echoHist.size())];
            slot.midi = m; slot.level = (voiced && 1.0f - dmin > 0.7f && settled) ? rms : 0.0f;
            ++echoPos;
        }

        // A sudden leap away from the note being sung has to be heard twice in a row before the harmony
        // follows it, so one moment of bleed or echo can't throw the harmony onto a wrong note.
        bool held = false;
        if (voiced && lastGoodPeriod > 0 && sinceVoiced <= 3)
        {
            const float m = midiOf (period);
            if (std::abs (m - lastGoodMidi) > 2.5f)
            {
                if (jumpCount > 0 && std::abs (m - jumpMidi) < 0.7f) ++jumpCount; else { jumpCount = 1; jumpMidi = m; }
                const int confirm = 1 + (int) std::lround (2.0f * focus);
                if (jumpCount < confirm) { period = lastGoodPeriod; held = true; }
            }
            else jumpCount = 0;
        }
        // Hold the note through a short unclear moment (a drum hit or echo masking the voice) instead of
        // dropping out and back in, which is what makes harmonies flutter.
        const int maxHold = (int) std::lround ((0.02 + 0.06 * focus) * sr / hop);
        if (! voiced && lastGoodPeriod > 0 && sinceVoiced < maxHold && rms > gate * 0.5f)
        {
            voiced = true; held = true; period = lastGoodPeriod;
        }
        if (voiced && ! held) { lastGoodPeriod = period; lastGoodMidi = midiOf (period); }
        if (voiced && ! held) sinceVoiced = 0; else if (! voiced) sinceVoiced = std::min (sinceVoiced + 1, 100000);
        else ++sinceVoiced;

        // Learn where the singer is: clear, loud moments only (bleed sits under the voice).
        if (voiced && ! held && 1.0f - dmin > 0.8f)
        {
            const float m = midiOf (period);
            // Starting over (first notes, or the voice clearly taking over) only from a moment that is
            // unmistakable, so the first instant of a note read an octave off can't move the whole range.
            const bool sure = dmin < 0.1f;
            if (! rangeValid || takeOver) { if (sure) { voiceCentre = m; centreLevel = rms; rangeValid = true; } }
            else if (rms > centreLevel * 0.3f) { voiceCentre += 0.02f * (m - voiceCentre); centreLevel += 0.02f * (rms - centreLevel); }
        }

        // the grains' low cut follows the voice: a little under its own pitch
        if (voiced)
        {
            const double f0 = sr / period;
            srcFc += 0.3 * (std::clamp (0.45 * f0, 50.0, 200.0) - srcFc);
            setSrcCutoff (srcFc);
        }

        // S, T and breaths: bright, and not far under the singing. Bleed between phrases is neither.
        const double rmsFull = std::sqrt (eFull / std::max (1, hop));
        envMaxFull = std::max ((float) rmsFull, envMaxFull * 0.9985f);
        const bool bright = eFull > 0 && eHf / eFull > 0.35;
        const float consonant = (! voiced && bright && rmsFull > envMaxFull * std::pow (10.0f, -(28.0f - 10.0f * focus) / 20.0f)) ? 1.0f : 0.0f;
        eFull = eHf = 0;

        PitchFrame f;
        f.time = w - (int64_t) tauMax * decim;
        f.voiced = voiced;
        f.clarity = 1.0f - dmin;
        f.consonant = consonant;
        f.period = voiced ? period : unvoicedPeriod;
        f.midi = voiced ? (float) (69.0 + 12.0 * std::log2 (sr / period / 440.0)) : (frameCount > 0 ? latestFrame().midi : 60.0f);
        if (voiced)
        {
            const int cand = music::nearestInScale (f.midi, settings.key, settings.scale);
            if (heldNote < 0 || ! music::inScale (heldNote, settings.key, settings.scale)) heldNote = cand;
            else if (cand != heldNote && std::abs (f.midi - (float) heldNote) - std::abs (f.midi - (float) cand) > 0.3f) heldNote = cand;
            if (listening)
            {
                keyHist[music::pc ((int) std::lround (f.midi))] += hop / sr * f.clarity;
                keySeconds += hop / sr;
            }
        }
        f.note = heldNote < 0 ? (int) std::lround (f.midi) : heldNote;
        // the note's centre: average pitch over the last 0.2 s of this note, so "Tune" corrects where
        // the note sits while the singer's vibrato and expression pass straight through
        if (voiced)
        {
            if (! centreValid || f.note != centreNote) { centreCount = 0; centreSum = 0; centreNote = f.note; centreValid = true; }
            const int K = (int) centreHist.size();
            if (centreCount >= K) centreSum -= centreHist[(size_t) (centreCount % K)];
            centreHist[(size_t) (centreCount % K)] = f.midi; centreSum += f.midi; ++centreCount;
            centre = (float) (centreSum / std::min (centreCount, K));
        }
        else centreValid = false;
        f.centre = centreValid ? centre : f.midi;
        frames[(size_t) (frameCount % kFrames)] = f;
        ++frameCount;
    }

    // Frame nearest a time (clamped to what has been analysed).
    PitchFrame frameAt (double t) const
    {
        if (frameCount == 0) { PitchFrame f; f.period = unvoicedPeriod; return f; }
        const int64_t newest = frameCount - 1, oldest = std::max<int64_t> (0, frameCount - kFrames);
        const auto& last = frames[(size_t) (newest % kFrames)];
        if (t >= (double) last.time) return last;
        // frames are evenly spaced by hop
        int64_t idx = newest - (int64_t) std::ceil (((double) last.time - t) / hop);
        idx = std::clamp (idx, oldest, newest);
        const auto& a = frames[(size_t) (idx % kFrames)];
        if (idx == newest) return a;
        const auto& b = frames[(size_t) ((idx + 1) % kFrames)];
        PitchFrame f = ((t - (double) a.time) < ((double) b.time - t)) ? a : b;
        if (a.voiced && b.voiced)
        {
            const double frac = std::clamp ((t - (double) a.time) / (double) std::max<int64_t> (1, b.time - a.time), 0.0, 1.0);
            f.period = (float) (a.period + (b.period - a.period) * frac);
            f.midi = (float) (a.midi + (b.midi - a.midi) * frac);
        }
        return f;
    }

    // ---- pitch marks
    void pushMark (const Mark& m) { marks[(size_t) (markCount % kMarks)] = m; ++markCount; }
    const Mark& markAt (int64_t i) const { return marks[(size_t) (i % kMarks)]; }

    void generateMarks()
    {
        for (int guard = 0; guard < 256; ++guard)
        {
            const Mark last = markAt (markCount - 1);
            const PitchFrame f = frameAt (last.pos + last.period);
            if (! f.voiced)
            {
                const double c = last.pos + (double) unvoicedPeriod;
                if (c + (double) unvoicedPeriod >= (double) w) return;
                pushMark ({ c, unvoicedPeriod, false });
                continue;
            }
            const float P = f.period;
            const int h = std::max (2, (int) (P * 0.5f));
            const int64_t lastInt = (int64_t) std::lround (last.pos);
            if (! last.voiced)
            {
                // voice onset: start on the strongest peak of the next cycle
                const int64_t s0 = lastInt + 1;
                if (s0 + (int64_t) P + h + 2 >= w) return;
                int64_t bestPos = s0; float bestV = -1;
                for (int64_t p = s0; p < s0 + (int64_t) P; ++p)
                {
                    const float v = mk[(size_t) (p & kMask)];
                    if (v > bestV) { bestV = v; bestPos = p; }
                }
                pushMark ({ (double) bestPos, P, true });
                continue;
            }
            const int R = std::max (2, (int) (P / 6.0f));
            const int64_t c0 = (int64_t) std::lround (last.pos + P);
            if (c0 + R + h + 2 >= w) return;
            // normalised cross-correlation with the previous cycle; the detection copy is band-limited
            // to 1 kHz, so it is compared every few samples (coarse search, then a fine pass, then a
            // sub-sample refinement so every grain starts at exactly the same point in its cycle)
            const int D = decim;
            auto corr = [&] (int64_t c)
            {
                double xy = 0, e = 0, er = 0;
                for (int k = -h; k < h; k += D)
                {
                    const float a = mk[(size_t) ((lastInt + k) & kMask)], b = mk[(size_t) ((c + k) & kMask)];
                    xy += (double) a * b; e += (double) b * b; er += (double) a * a;
                }
                return xy / std::sqrt (er * e + 1e-20);
            };
            auto ncc = [&] (int64_t c) { return corr (c) - 0.05 * std::abs ((double) (c - c0)) / R; };
            double best = -2; int64_t bestPos = c0;
            for (int64_t c = c0 - R; c <= c0 + R; c += D) { const double v = ncc (c); if (v > best) { best = v; bestPos = c; } }
            const int64_t coarse = bestPos;
            for (int64_t c = coarse - D + 1; c <= coarse + D - 1; ++c) { if (c == coarse) continue; const double v = ncc (c); if (v > best) { best = v; bestPos = c; } }
            double frac = 0.0;
            {
                const double y0 = corr (bestPos - 1), y1 = corr (bestPos), y2 = corr (bestPos + 1);
                const double den = y0 - 2.0 * y1 + y2;
                if (den < -1e-12) frac = std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5);
            }
            // the comparison cycle sat at lastInt, so carry the previous mark's own fraction forward
            const double pos = (double) bestPos + frac + (last.pos - (double) lastInt);
            const float measured = (float) (pos - last.pos);
            pushMark ({ pos, (measured > P * 0.7f && measured < P * 1.4f) ? measured : P, true });
        }
    }

    // nearest mark to time t, moving a per-voice cursor forward
    const Mark& nearestMark (VoiceState& vs, double t) const
    {
        const int64_t oldest = std::max<int64_t> (0, markCount - kMarks + 8);
        if (vs.markCursor < oldest) vs.markCursor = oldest;
        while (vs.markCursor + 1 < markCount && markAt (vs.markCursor + 1).pos <= t) ++vs.markCursor;
        const Mark& a = markAt (vs.markCursor);
        if (vs.markCursor + 1 < markCount)
        {
            const Mark& b = markAt (vs.markCursor + 1);
            if (b.pos - t < t - a.pos) return b;
        }
        return a;
    }

    // ---- synthesis
    void planGrain (int v, VoiceState& vs, bool active)
    {
        const auto& vset = settings.voices[(size_t) v];
        const auto& iv = music::intervals()[(size_t) std::clamp (vset.interval, 0, (int) music::intervals().size() - 1)];
        const bool isDouble = ! iv.off && iv.steps == 0;

        // humanize: each voice is its own singer. It comes in a little late (by a different amount every
        // phrase, as real backing singers do), drifts in time within the phrase, and drifts a few cents.
        // A real double sits further behind than a harmony: close copies of the same voice comb-filter.
        const double hz = settings.humanize;
        const double baseMs[kVoices] = { 9.0, 14.0, 19.0, 24.0 };
        const bool resting = vs.sinceVoiced > 0.06 * sr;
        if (! resting) vs.restPicked = false;
        else if (! vs.restPicked)
        {
            vs.restPicked = true;
            // a new phrase is coming: pick this voice's lateness for it (between about 0.5x and 1.5x its usual)
            vs.phraseDelay = (0.55 + 0.9 * vs.rand01());
            vs.wanderRate = (0.09 + 0.08 * vs.rand01()) / sr;
        }
        const double usualMs = isDouble ? 20.0 : baseMs[v];
        const double wanderMs = 4.0 * std::sin (2 * kPi * vs.wanderPhase);
        const double targetDelay = (hz * (usualMs * (vs.phraseDelay > 0 ? vs.phraseDelay : 1.0) + wanderMs)
                                    + (isDouble ? 12.0 : 0.0)) * sr / 1000.0;
        vs.wanderPhase += vs.wanderRate * std::max (1.0, vs.g.spacing);
        // between phrases the timing can move straight to the new lateness (nothing is sounding);
        // while singing it glides slowly, never jumps
        const double maxStep = hz < 0.01 ? 0.002 * sr : (resting ? 1.0e9 : 0.004 * std::max (1.0, vs.g.spacing));
        vs.delay += std::clamp (targetDelay - vs.delay, -maxStep, maxStep);

        vs.lfoPhase1 += vs.lfoRate1 * vs.g.spacing; vs.lfoPhase2 += vs.lfoRate2 * vs.g.spacing;
        const double s = vs.nextS;
        const double t = s - latencySamples - vs.delay;
        const PitchFrame f = frameAt (t);

        Grain g;
        g.s = s;
        double ratio = 1.0, phi = 1.0, P = unvoicedPeriod;
        // between notes only the singer's own S, T and breaths go into the harmonies, never bleed or echo
        float gain = settings.consonants * std::max (f.consonant, 1.0f - 2.0f * std::clamp (settings.focus, 0.0f, 1.0f));
        const double dt = std::max (1.0, vs.g.spacing);
        const bool newPhrase = vs.sinceVoiced > 0.06 * sr;
        const bool freshNote = vs.sinceVoiced > 0.02 * sr;   // after any dropout the harmony lands right on the note
        if (f.voiced && active)
        {
            P = f.period;
            const int target = music::harmonyNote (f.note, vset.interval, settings.key, settings.scale);
            const double exact = (double) (target - f.note);
            // Glide: the harmony slides to its next note over a few tens of ms, like a singer, instead of
            // jumping there between two grains. A new phrase starts right on its note.
            const double musicalTarget = exact + settings.tune * ((double) f.note - f.centre);
            // a new note for this voice: real singers rarely land dead on it. They scoop up into it (now and
            // then fall into it from above) and settle over the first tens of milliseconds.
            if (target != vs.lastTarget || freshNote)
            {
                const double size = (freshNote ? 0.35 : 0.15) * (0.4 + 0.8 * vs.rand01());
                vs.scoop = -hz * size * (vs.rand01() < 0.2 ? -0.6 : 1.0);
                vs.scoopTau = (0.035 + 0.05 * vs.rand01()) * sr;
                vs.sinceNote = 0;
            }
            if (freshNote || settings.glideMs < 1.0f) vs.musical = musicalTarget;
            else vs.musical += (musicalTarget - vs.musical) * (1.0 - std::exp (-dt / (0.001 / 3.0 * settings.glideMs * sr)));   // there in about glideMs
            // Vibrato: how much of the singer's vibrato and wobble the harmony copies (the rest is left out,
            // so the stack doesn't move in perfect lockstep with the lead)
            const double notCopied = 1.0 - std::clamp ((double) settings.vibrato, 0.0, 1.0);
            const double leadDev = (double) f.midi - f.centre;
            double shift = vs.musical - notCopied * leadDev;
            // ...and in place of the part not copied, the voice sings its own vibrato: about as deep as yours,
            // at its own speed, starting a moment into each held note, so the stack breathes instead of
            // wobbling in lockstep
            vs.leadVib += (std::min (std::abs (leadDev), 0.8) - vs.leadVib) * (1.0 - std::exp (-dt / (0.3 * sr)));
            vs.sinceNote += dt;
            vs.vibPhase += vs.vibRate * (1.0 + 0.08 * std::sin (2 * kPi * 0.37 * vs.levelPhase2)) * dt / sr;   // its speed drifts a little too
            {
                const double own = std::min (1.0, 2.0 * hz) * notCopied;
                const double depth = std::min (0.45, vs.leadVib * 1.4) * 0.85;   // average to peak of a sine, a little shallower than yours
                const double ramp = std::clamp ((vs.sinceNote / sr - 0.18) / 0.3, 0.0, 1.0);
                shift += own * depth * ramp * std::sin (2 * kPi * vs.vibPhase);
            }
            shift += vs.scoop;
            vs.scoop *= std::exp (-dt / vs.scoopTau);
            const double driftCents = (hz * 9.0 + (isDouble ? 6.0 : 0.0))
                                      * (0.6 * std::sin (2 * kPi * vs.lfoPhase1) + 0.4 * std::sin (2 * kPi * vs.lfoPhase2));
            shift += driftCents / 100.0;
            ratio = std::clamp (std::pow (2.0, shift / 12.0), 0.25, 4.0);
            // every singer's voice is shaped a little differently: a small, fixed tone offset per voice
            const double ownTone[kVoices] = { 0.35, -0.3, 0.2, -0.4 };
            phi = std::pow (2.0, ((double) vset.formantSemis + hz * ownTone[v]) / 12.0);
            gain = 1.0f;
            vs.lastTarget = target;
            // each phrase eases in over a few tens of ms (Smooth), rather than starting at full level
            const double attack = (0.002 + 0.04 * std::clamp ((double) settings.smooth, 0.0, 1.0)) * sr;
            if (newPhrase) vs.swell = 0.0f;
            vs.swell += (1.0f - vs.swell) * (float) (1.0 - std::exp (-dt / attack));
            vs.sinceVoiced = 0;
        }
        else vs.sinceVoiced += dt;
        const double spacing = P / ratio;
        const Mark& m = nearestMark (vs, t);
        g.a = m.pos;
        // two-cycle grain (one cycle each side of the mark); the formant control squeezes or
        // stretches the grain itself, which moves the vowel colour without changing the pitch
        // Grain length: two input cycles keeps the vowel exactly. For big upward shifts the grains are
        // shortened a little, which smooths the vowel's resonances just enough that a harmony far
        // above (octave, 9th, 12th) still carries the voice's body instead of thinning out.
        double h = P / phi / std::pow (std::max (1.0, ratio), kGrainShrink);
        h = std::min (h, (s - g.a - 2.0) / (1.0 + phi));
        h = std::max (h, 4.0);
        g.ratio = ratio;
        g.h = h; g.phi = phi; g.spacing = spacing; g.P = (m.voiced && m.period > 0) ? (double) m.period : P;
        g.gain = gain * (float) (spacing / h);   // keeps each cycle's level the same however the grains overlap
        g.voiced = f.voiced && active;
        g.swell = g.voiced ? vs.swell : 1.0f;
        g.gain *= g.swell;
        if (! active) g.gain = 0.0f;
        vs.g = g;
        vs.pending = true;
    }

    float readSrc (double pos) const
    {
        const int64_t i = (int64_t) std::floor (pos);
        const float fr = (float) (pos - (double) i);
        const float y0 = src[(size_t) ((i - 1) & kMask)], y1 = src[(size_t) (i & kMask)],
                    y2 = src[(size_t) ((i + 1) & kMask)], y3 = src[(size_t) ((i + 2) & kMask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * fr + c2) * fr + c1) * fr + y1;
    }

    void setSrcCutoff (double fc)
    {
        srcFc = fc;
        srcHp1.design (Biquad::HighPass, fc, 0.5412, sr);
        srcHp2.design (Biquad::HighPass, fc, 1.3066, sr);
    }

    float readRaw (double pos) const
    {
        const int64_t i = (int64_t) std::floor (pos);
        const float fr = (float) (pos - (double) i);
        const float y0 = raw[(size_t) ((i - 1) & kMask)], y1 = raw[(size_t) (i & kMask)],
                    y2 = raw[(size_t) ((i + 1) & kMask)], y3 = raw[(size_t) ((i + 2) & kMask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * fr + c2) * fr + c1) * fr + y1;
    }

    void placeGrain (VoiceState& vs)
    {
        const Grain& g = vs.g;
        if (g.gain <= 0.0f) return;
        const int64_t m0 = (int64_t) std::ceil (g.s - g.h), m1 = (int64_t) std::floor (g.s + g.h);
        const int len = (int) std::min<int64_t> (m1 - m0 + 1, (int64_t) grainBuf.size());
        if (len <= 0) return;
        const double inv = kPi / g.h;
        // read the windowed grain and take out its average, so short grains (big upward shifts)
        // add no low rumble or thump
        // Cleaner voice: on sung notes each grain is blended with the same moment one cycle earlier and
        // one cycle later. The voice repeats from cycle to cycle and adds up; bleed and echo don't line
        // up with the voice's cycles and partly cancel, so less of the backing gets pitch shifted.
        // Far above the voice (an octave and a 5th) the harmony is built from the voice's upper harmonics
        // only, which this cleaning would thin out, so those grains read the voice as it is.
        const bool far = g.ratio > 2.2;
        const float blend = g.voiced && ! far ? 0.6f * std::clamp (settings.focus, 0.0f, 1.0f) : 0.0f;
        const bool ahead = g.a + g.P + g.h * g.phi < g.s - 4.0;
        // Smooth, part 1: in a shifted voice the same cycle of breath noise is laid down over and over,
        // which is what turns the voice's breathy top into a machine-like buzz. Each grain takes its top
        // (above about 3.5 kHz) from the cycle just before or just after, alternating, so neighbouring
        // cycles carry different breath, as they do in a real voice. The sung harmonics are the same in
        // every cycle, so they stay put; only the noise changes.
        const float dec = g.voiced ? std::clamp (settings.smooth, 0.0f, 1.0f) : 0.0f;
        int off = (vs.flip = ! vs.flip) ? 1 : -1;
        if (off > 0 && ! ahead) off = -1;
        double sw = 0, swx = 0;
        for (int j = 0; j < len; ++j)
        {
            const double u = (double) (m0 + j) - g.s;
            const float wv = (float) (0.5 * (1.0 + std::cos (u * inv)));
            const double pos = g.a + u * g.phi;
            const float x0 = far ? readRaw (pos) : readSrc (pos);
            float x = x0;
            if (dec > 0.0f) grainAlt[(size_t) j] = (far ? readRaw (pos + off * g.P) : readSrc (pos + off * g.P)) - x0;
            if (blend > 0.0f)
            {
                const float xb = readSrc (pos - g.P), xf = ahead ? readSrc (pos + g.P) : xb;
                x = (1.0f - blend) * x + 0.5f * blend * (xb + xf);
            }
            grainWin[(size_t) j] = wv; grainBuf[(size_t) j] = x;
            sw += wv; swx += (double) wv * x;
        }
        if (dec > 0.0f)
        {
            Biquad hp = decHp;
            swx = 0;
            for (int j = 0; j < len; ++j)
            {
                grainBuf[(size_t) j] += dec * hp.process (grainAlt[(size_t) j]);
                swx += (double) grainWin[(size_t) j] * grainBuf[(size_t) j];
            }
        }
        // Smooth, part 2: low pass the sung grain itself (its edges are already near zero under the window)
        if (g.voiced && settings.smooth > 0.01f)
        {
            const double rb = std::clamp (std::log2 (std::max (1.0, g.ratio)) * (kSmoothBands - 1) / 2.0, 0.0, (double) (kSmoothBands - 1));
            Biquad lp = smoothLps[(size_t) std::lround (rb)];
            // start the filter as if it had been running on the grain's first sample (no start-up click)
            const float x0 = grainBuf[0];
            lp.z1 = x0 * (1.0f - lp.b0); lp.z2 = x0 * (lp.b2 - lp.a2);
            swx = 0;
            for (int j = 0; j < len; ++j)
            {
                grainBuf[(size_t) j] = lp.process (grainBuf[(size_t) j]);
                swx += (double) grainWin[(size_t) j] * grainBuf[(size_t) j];
            }
        }
        const float mean = sw > 1e-9 ? (float) (swx / sw) : 0.0f;
        for (int j = 0; j < len; ++j)
            vs.acc[(size_t) ((m0 + j) & kOutMask)] += g.gain * grainWin[(size_t) j] * (grainBuf[(size_t) j] - mean);
    }

    double sr = 48000;
    int tauMax = 740, tauMin = 40, win = 740, hop = 240, latencySamples = 1600, decim = 3;
    float unvoicedPeriod = 240, envCoef = 0.001f, matchCoef = 0.0003f, fastCoef = 0.002f;
    FFT fft;
    std::vector<float> fre, fim, seg, dprime, specRe, specIm;
    std::vector<double> cum;
    std::vector<float> raw, airBuf, det, mk, src, vb, grainBuf, grainWin, grainAlt;
    int64_t w = 0, nextHop = 0;
    static constexpr int kSmoothBands = 9;   // shift ratios 1 to 4 in quarter octaves
    static double smoothRatio (int b) { return std::pow (2.0, 2.0 * b / (kSmoothBands - 1)); }
    std::array<Biquad, kSmoothBands> smoothLps; double smoothFc = -1.0;
    Biquad airHp1, airHp2, decHp;
    Biquad detHp, detHp2, detLp1, detLp2, mkHp, mkLp1, mkLp2, hfHp, srcHp1, srcHp2, vbHp1, vbHp2, vbLp;
    double srcFc = 60.0, eFull = 0, eHf = 0;
    float envMaxFull = 0;
    // bleed and echo handling: the singer's usual pitch, the last clearly sung period, held moments
    bool rangeValid = false; float voiceCentre = 60, centreLevel = 0;
    float lastGoodPeriod = 0, lastGoodMidi = 0, jumpMidi = 0; int jumpCount = 0, sinceVoiced = 1000;
    int holdHops = 0;
    struct EchoSlot { float midi = 0, level = 0; };
    std::vector<EchoSlot> echoHist; int echoPos = 0; bool echoLock = false; float echoLevel = 0, echoMidi = 0, echoFloor = 0, notePeak = 0, notePeakMidi = 0, prevM = 0; bool echoCleared = false, echoTail = false; int echoAge = 0, echoMisses = 0, noteFrames = 0;
    std::vector<PitchFrame> frames; int64_t frameCount = 0;
    float lastPeriods[3] {}; bool lastVoiced[3] {};
    int heldNote = -1, centreNote = -1;
    float centre = 0; bool centreValid = false;
    std::vector<float> centreHist; double centreSum = 0; int centreCount = 0;
    float envMax = 0;
    std::vector<Mark> marks; int64_t markCount = 0;
    std::array<VoiceState, kVoices> voices;
    EngineSettings settings;
    bool listening = false;
    double keyHist[12] {};
    double keySeconds = 0;
};
} // namespace hm
