#pragma once
// DSP blocks for Vocal Chain: EQ filters, followers, loudness meter, doubler, echo, reverb, limiter.
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdint>

namespace vc
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float msToCoef (float ms, double sr) { return (float) std::exp (-1.0 / std::max (1.0, ms * 0.001 * sr)); }
template <typename T> T lerp (T a, T b, T t) { return a + (b - a) * t; }

// RBJ cookbook biquad in double precision (stable at low frequencies), transposed direct form II.
struct EQ
{
    enum Type { LowPass, HighPass, Peak, LowShelf, HighShelf };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    void design (Type t, double f, double q, double gainDb, double sr)
    {
        f = std::min (std::max (f, 10.0), sr * 0.45);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * f / sr, cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / (2.0 * std::max (0.05, q));
        double nb0 = 1, nb1 = 0, nb2 = 0, na0 = 1, na1 = 0, na2 = 0;
        switch (t)
        {
            case LowPass:  nb0 = (1 - cw) * 0.5; nb1 = 1 - cw; nb2 = nb0; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
            case HighPass: nb0 = (1 + cw) * 0.5; nb1 = -(1 + cw); nb2 = nb0; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
            case Peak:
                nb0 = 1 + alpha * A; nb1 = -2 * cw; nb2 = 1 - alpha * A;
                na0 = 1 + alpha / A; na1 = -2 * cw; na2 = 1 - alpha / A; break;
            case LowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                nb0 = A * ((A + 1) - (A - 1) * cw + s); nb1 = 2 * A * ((A - 1) - (A + 1) * cw); nb2 = A * ((A + 1) - (A - 1) * cw - s);
                na0 = (A + 1) + (A - 1) * cw + s;       na1 = -2 * ((A - 1) + (A + 1) * cw);     na2 = (A + 1) + (A - 1) * cw - s; break;
            }
            case HighShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                nb0 = A * ((A + 1) + (A - 1) * cw + s); nb1 = -2 * A * ((A - 1) + (A + 1) * cw); nb2 = A * ((A + 1) + (A - 1) * cw - s);
                na0 = (A + 1) - (A - 1) * cw + s;       na1 = 2 * ((A - 1) - (A + 1) * cw);      na2 = (A + 1) - (A - 1) * cw - s; break;
            }
        }
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
    }

    inline float process (float xf)
    {
        const double x = xf;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

// Approximate loudness (K-weighting) with a fast window for gating and a slow window for the level.
struct LoudnessMeter
{
    EQ hp, shelf;
    float fastMs = 0, slowMs = 0, midMs = 0, fastCoef = 0, slowCoef = 0, midCoef = 0;
    bool  hasMid = false;
    bool  hasValue = false;

    void prepare (double sr)
    {
        hp.design (EQ::HighPass, 60.0, 0.5, 0, sr);
        shelf.design (EQ::HighShelf, 1700.0, 0.7, 4.0, sr);
        fastCoef = msToCoef (400.0f, sr);
        slowCoef = msToCoef (3000.0f, sr);
        midCoef  = msToCoef (150.0f, sr);
        reset();
    }
    void reset() { hp.reset(); shelf.reset(); fastMs = 0; slowMs = 0; midMs = 0; hasValue = false; hasMid = false; }

    // Returns the fast-window level in dB for this sample. Updates the slow level only when 'gateOpen'.
    inline float push (float monoSample, bool gateOpen)
    {
        const float k = shelf.process (hp.process (monoSample));
        fastMs = fastCoef * fastMs + (1.0f - fastCoef) * k * k;
        if (gateOpen)
        {
            if (! hasValue) { slowMs = fastMs; hasValue = true; }
            else slowMs = slowCoef * slowMs + (1.0f - slowCoef) * k * k;
            if (! hasMid) { midMs = k * k; hasMid = true; }
            else midMs = midCoef * midMs + (1.0f - midCoef) * k * k;
        }
        return 10.0f * std::log10 (fastMs + 1.0e-12f);
    }
    float fastDb() const { return 10.0f * std::log10 (fastMs + 1.0e-12f); }
    float slowDb (float fallback) const { return hasValue ? 10.0f * std::log10 (slowMs + 1.0e-12f) : fallback; }
};

// Fractional delay line (linear interpolation).
struct DelayLine
{
    std::vector<float> buf;
    int w = 0;
    void prepare (int maxSamples) { buf.assign ((size_t) std::max (4, maxSamples + 4), 0.0f); w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    // delay in samples, measured from the most recently pushed sample (0 = that sample)
    inline float read (float d) const
    {
        const int n = (int) buf.size();
        d = std::min (std::max (d, 0.0f), (float) (n - 3));
        float rp = (float) (w - 1) - d;
        while (rp < 0) rp += (float) n;
        const int i0 = (int) rp; const float fr = rp - (float) i0;
        const int i1 = (i0 + 1) % n;
        // reading backwards in time: i0 is older than i1
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * fr;
    }
};

// Two slowly drifting short delays, one per side, that sound like a second take.
struct Doubler
{
    DelayLine dl, dr;
    EQ hpL, hpR;
    double sr = 48000;
    float phL = 0, phR = 0.37f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        dl.prepare ((int) (0.05 * sr)); dr.prepare ((int) (0.05 * sr));
        hpL.design (EQ::HighPass, 220.0, 0.7, 0, sr); hpR.design (EQ::HighPass, 220.0, 0.7, 0, sr);
        reset();
    }
    void reset() { dl.reset(); dr.reset(); hpL.reset(); hpR.reset(); phL = 0; phR = 0.37f; }

    inline void process (float mono, float& outL, float& outR)
    {
        dl.push (mono); dr.push (mono);
        phL += (float) (0.31 / sr); if (phL >= 1) phL -= 1;
        phR += (float) (0.23 / sr); if (phR >= 1) phR -= 1;
        const float tL = (float) ((0.0115 + 0.0016 * std::sin (2 * kPi * phL)) * sr);
        const float tR = (float) ((0.0175 + 0.0019 * std::sin (2 * kPi * phR)) * sr);
        outL = hpL.process (dl.read (tL));
        outR = hpR.process (dr.read (tR));
    }
};

// Tempo-synced ping-pong echo with darkened, thinned repeats.
struct Echo
{
    DelayLine l, r;
    EQ hpL, lpL, hpR, lpR;
    double sr = 48000;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        l.prepare ((int) (4.2 * sr)); r.prepare ((int) (4.2 * sr));
        for (auto* f : { &hpL, &hpR }) f->design (EQ::HighPass, 280.0, 0.7, 0, sr);
        for (auto* f : { &lpL, &lpR }) f->design (EQ::LowPass, 4800.0, 0.7, 0, sr);
        reset();
    }
    void reset() { l.reset(); r.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset(); }

    inline void process (float in, float delaySamples, float feedback, float& outL, float& outR)
    {
        const float d = std::max (1.0f, delaySamples - 1.0f);
        const float yl = lpL.process (hpL.process (l.read (d)));
        const float yr = lpR.process (hpR.process (r.read (d)));
        l.push (in + feedback * yr);   // ping
        r.push (feedback * yl);        // pong
        outL = yl; outR = yr;
    }
};

// 8-line feedback delay network reverb with input diffusion: a smooth vocal plate/room.
struct Reverb
{
    static constexpr int N = 8;
    DelayLine lines[N];
    float lens[N] {}, gains[N] {}, damp[N] {}, dampCoef = 0.3f;
    DelayLine pre;
    struct Allpass { std::vector<float> b; int i = 0; float g = 0.6f;
        void prepare (int n) { b.assign ((size_t) std::max (1, n), 0.0f); i = 0; }
        void reset() { std::fill (b.begin(), b.end(), 0.0f); i = 0; }
        inline float process (float x) { const float d = b[(size_t) i]; const float y = -g * x + d; b[(size_t) i] = x + g * y; if (++i >= (int) b.size()) i = 0; return y; } };
    Allpass ap[4];
    EQ inHP, inLP;
    double sr = 48000;
    float size = -1, norm = 1, modPh = 0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& d : lines) d.prepare ((int) (0.2 * sr));
        pre.prepare ((int) (0.1 * sr));
        const int apLen[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) ap[i].prepare ((int) (apLen[i] * sr / 44100.0));
        inHP.design (EQ::HighPass, 220.0, 0.7, 0, sr);
        inLP.design (EQ::LowPass, 8000.0, 0.7, 0, sr);
        size = -1;
        reset();
    }
    void reset()
    {
        for (auto& d : lines) d.reset();
        pre.reset(); for (auto& a : ap) a.reset();
        inHP.reset(); inLP.reset();
        std::fill (std::begin (damp), std::end (damp), 0.0f);
    }

    void setSize (float s)
    {
        if (std::abs (s - size) < 1.0e-3f) return;
        size = s;
        static const float baseMs[N] = { 31.7f, 37.3f, 41.9f, 47.1f, 53.3f, 59.9f, 67.1f, 73.7f };
        const float scale = 0.55f + 0.95f * s;
        const float rt60 = 0.5f + 3.3f * std::pow (s, 1.3f);
        for (int i = 0; i < N; ++i)
        {
            lens[i]  = (float) (baseMs[i] * scale * 0.001 * sr);
            gains[i] = std::pow (10.0f, -3.0f * lens[i] / (rt60 * (float) sr));
        }
        const float cutoff = 7000.0f - 3500.0f * s;
        dampCoef = (float) std::exp (-2.0 * kPi * cutoff / sr);
        norm = 1.18f * std::pow (rt60, -0.15f);   // about the same loudness at every room size
    }

    inline void process (float in, float& outL, float& outR)
    {
        pre.push (in);
        float x = inLP.process (inHP.process (pre.read ((float) (0.022 * sr))));
        for (auto& a : ap) x = a.process (x);

        modPh += (float) (0.6 / sr); if (modPh >= 1) modPh -= 1;
        const float mod = (float) (std::sin (2 * kPi * modPh) * 0.0004 * sr);

        float v[N];
        for (int i = 0; i < N; ++i)
        {
            const float d = lens[i] + (i == 0 ? mod : (i == 3 ? -mod : 0.0f));
            float y = lines[i].read (d);
            damp[i] = y * (1.0f - dampCoef) + damp[i] * dampCoef;   // high frequencies fade faster
            v[i] = damp[i] * gains[i];
        }
        // fast Walsh-Hadamard mixing, normalised
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h << 1)
                for (int j = i; j < i + h; ++j) { const float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
        const float s = 0.35355339f;
        for (int i = 0; i < N; ++i) lines[i].push (v[i] * s + (i % 2 == 0 ? x : -x) * 0.5f);

        outL = norm * (damp[0] - damp[2] + damp[4] + damp[6] - damp[1] * 0.5f);
        outR = norm * (damp[1] + damp[3] - damp[5] + damp[7] - damp[2] * 0.5f);
    }
};

// Look-ahead peak limiter: catches the odd loud peak so the output never clips.
struct Limiter
{
    int lookahead = 64;
    std::vector<float> bufL, bufR;
    int w = 0;
    // monotonic queue of (sample index, required gain) over the look-ahead window, fixed size (no allocation)
    std::vector<int64_t> qi; std::vector<float> qv; int qHead = 0, qSize = 0, qCap = 1;
    int64_t counter = 0;
    float g = 1, attCoef = 0, relCoef = 0, ceiling = 0.891f;
    float lastReductionDb = 0;

    void prepare (double sr)
    {
        lookahead = std::max (8, (int) std::round (0.0015 * sr));
        bufL.assign ((size_t) lookahead + 1, 0.0f); bufR.assign ((size_t) lookahead + 1, 0.0f);
        qCap = lookahead + 4; qi.assign ((size_t) qCap, 0); qv.assign ((size_t) qCap, 1.0f);
        attCoef = (float) std::exp (-1.0 / (lookahead / 5.0));
        relCoef = msToCoef (80.0f, sr);
        reset();
    }
    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f); std::fill (bufR.begin(), bufR.end(), 0.0f);
        w = 0; qHead = 0; qSize = 0; counter = 0; g = 1;
    }

    inline void process (float& l, float& r)
    {
        const float peak = std::max (std::abs (l), std::abs (r));
        const float need = peak > ceiling ? ceiling / peak : 1.0f;
        const int64_t idx = counter++;
        while (qSize > 0 && qv[(size_t) ((qHead + qSize - 1) % qCap)] >= need) --qSize;
        { const int t = (qHead + qSize) % qCap; qi[(size_t) t] = idx; qv[(size_t) t] = need; ++qSize; }
        while (qSize > 0 && idx - qi[(size_t) qHead] > lookahead) { qHead = (qHead + 1) % qCap; --qSize; }
        const float target = qv[(size_t) qHead];
        g = target < g ? target + (g - target) * attCoef : target + (g - target) * relCoef;

        const float dl = bufL[(size_t) w], dr = bufR[(size_t) w];
        bufL[(size_t) w] = l; bufR[(size_t) w] = r;
        if (++w > lookahead) w = 0;
        float gg = g;
        // guarantee: never exceed the ceiling
        const float p = std::max (std::abs (dl), std::abs (dr)) * gg;
        if (p > ceiling) gg *= ceiling / p;
        l = dl * gg; r = dr * gg;
        lastReductionDb = gainToDb (gg);
    }
};
} // namespace vc
