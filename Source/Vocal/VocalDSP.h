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
inline float powToDb (float p)   { return 10.0f * std::log10 (std::max (p, 1.0e-18f)); }
inline float msToCoef (float ms, double sr) { return (float) std::exp (-1.0 / std::max (1.0, ms * 0.001 * sr)); }
template <typename T> T lerp (T a, T b, T t) { return a + (b - a) * t; }

// RBJ cookbook biquad in double precision (stable at low frequencies), transposed direct form II.
struct EQ
{
    enum Type { LowPass, HighPass, Peak, LowShelf, HighShelf, BandPass };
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
            case BandPass: nb0 = alpha; nb1 = 0; nb2 = -alpha; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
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
    // delay in samples, measured from the most recently pushed sample (0 = that sample).
    // 4-point Hermite interpolation: keeps the top end intact when the delay moves.
    inline float read (float d) const
    {
        const int n = (int) buf.size();
        d = std::min (std::max (d, 1.0f), (float) (n - 4));
        float rp = (float) (w - 1) - d;
        while (rp < 0) rp += (float) n;
        const int i1 = (int) rp; const float t = rp - (float) i1;
        const int i0 = (i1 - 1 + n) % n, i2 = (i1 + 1) % n, i3 = (i1 + 2) % n;
        const float y0 = buf[(size_t) i0], y1 = buf[(size_t) i1], y2 = buf[(size_t) i2], y3 = buf[(size_t) i3];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
};

// A second and third "take", left and right: each a copy of the voice a little late, with its timing
// drifting slowly and smoothly (a few cents of pitch at most), the way tape doubling (ADT) works.
// No grains or crossfades, so nothing flutters or swirls.
struct Doubler
{
    DelayLine dl, dr;
    EQ hpL, hpR, lpL, lpR;
    double sr = 48000;
    double ph1 = 0, ph2 = 0, ph3 = 0, ph4 = 0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        dl.prepare ((int) (0.05 * sr)); dr.prepare ((int) (0.05 * sr));
        hpL.design (EQ::HighPass, 220.0, 0.7, 0, sr); hpR.design (EQ::HighPass, 220.0, 0.7, 0, sr);
        lpL.design (EQ::LowPass, 9500.0, 0.6, 0, sr); lpR.design (EQ::LowPass, 9000.0, 0.6, 0, sr);
        reset();
    }
    void reset() { dl.reset(); dr.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset(); ph1 = 0; ph2 = 0.3; ph3 = 0.55; ph4 = 0.8; }

    inline void process (float mono, float& outL, float& outR)
    {
        auto step = [this] (double& p, double hz) { p += hz / sr; if (p >= 1) p -= 1; return std::sin (2 * kPi * p); };
        // two slow, unrelated drifts per side: about +-0.9 ms, which is at most about 2.5 cents of pitch
        const double mL = 0.6 * step (ph1, 0.21) + 0.4 * step (ph2, 0.34);
        const double mR = 0.6 * step (ph3, 0.17) + 0.4 * step (ph4, 0.29);
        const float x = hpL.process (mono), xr = hpR.process (mono);
        dl.push (x); dr.push (xr);
        outL = lpL.process (dl.read ((float) ((0.024 + 0.0009 * mL) * sr)));
        outR = lpR.process (dr.read ((float) ((0.033 + 0.0009 * mR) * sr)));
    }
};

// Echo with three styles: ping-pong (left/right), slap (one short centred repeat, electroclash and rock),
// tape (warm, wobbly, saturating repeats).
struct Echo
{
    enum Style { PingPong = 0, Slap = 1, Tape = 2 };
    DelayLine l, r;
    EQ hpL, lpL, hpR, lpR;
    double sr = 48000;
    int style = -1;
    float wow = 0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        l.prepare ((int) (4.2 * sr)); r.prepare ((int) (4.2 * sr));
        style = -1; setStyle (PingPong);
        reset();
    }
    void reset() { l.reset(); r.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset(); wow = 0; }

    void setStyle (int s)
    {
        if (s == style) return;
        style = s;
        const double hp = s == Slap ? 380.0 : (s == Tape ? 200.0 : 280.0);
        const double lp = s == Slap ? 3600.0 : (s == Tape ? 2700.0 : 4800.0);
        for (auto* f : { &hpL, &hpR }) f->design (EQ::HighPass, hp, 0.7, 0, sr);
        for (auto* f : { &lpL, &lpR }) f->design (EQ::LowPass, lp, 0.7, 0, sr);
    }

    inline void process (float in, float delaySamples, float feedback, float& outL, float& outR)
    {
        const float d = std::max (1.0f, delaySamples - 1.0f);
        if (style == Slap)
        {
            const float y = lpL.process (hpL.process (l.read (d)));
            l.push (in + 0.5f * feedback * y);
            outL = y; outR = 0.92f * y;
            return;
        }
        if (style == Tape)
        {
            // gentle wow: +-0.1 ms, under 1 cent, so repeats sound warm, not seasick
            wow += (float) (0.5 / sr); if (wow >= 1) wow -= 1;
            const float m = (float) std::sin (2 * kPi * wow) * 0.0001f * (float) sr;
            const float yl = lpL.process (hpL.process (l.read (d + m)));
            const float yr = lpR.process (hpR.process (r.read (d - m + 0.011f * (float) sr)));
            l.push (in + std::tanh (1.4f * feedback * yl) / 1.4f);
            r.push (in + std::tanh (1.4f * feedback * yr) / 1.4f);
            outL = yl; outR = yr;
            return;
        }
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
    float size = -1, norm = 1, modPh = 0, preMs = 22, modDepth = 0.0004f;
    int type = -1;
    enum Type { Room = 0, Plate = 1, Hall = 2, Wash = 3 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& d : lines) d.prepare ((int) (0.2 * sr));
        pre.prepare ((int) (0.1 * sr));
        const int apLen[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) ap[i].prepare ((int) (apLen[i] * sr / 44100.0));
        inHP.design (EQ::HighPass, 220.0, 0.7, 0, sr);
        inLP.design (EQ::LowPass, 8000.0, 0.7, 0, sr);
        size = -1; type = -1;
        reset();
    }
    void reset()
    {
        for (auto& d : lines) d.reset();
        pre.reset(); for (auto& a : ap) a.reset();
        inHP.reset(); inLP.reset();
        std::fill (std::begin (damp), std::end (damp), 0.0f);
    }

    // s: 0..1 size within the type. Room: small and short. Plate: dense, bright vocal plate.
    // Hall: big and long. Wash: huge, blurred, ambient tail (Odesza-style).
    void setSize (float s, int t = Plate)
    {
        if (std::abs (s - size) < 1.0e-3f && t == type) return;
        if (t != type)
        {
            const double hp = t == Room ? 250.0 : (t == Plate ? 380.0 : (t == Hall ? 300.0 : 420.0));
            const double lp = t == Plate ? 10000.0 : (t == Wash ? 6500.0 : 8000.0);
            inHP.design (EQ::HighPass, hp, 0.7, 0, sr);
            inLP.design (EQ::LowPass, lp, 0.7, 0, sr);
            for (int i = 0; i < 4; ++i) ap[i].g = t == Plate ? 0.72f : (t == Wash ? 0.68f : 0.6f);
        }
        size = s; type = t;
        static const float baseMs[N] = { 31.7f, 37.3f, 41.9f, 47.1f, 53.3f, 59.9f, 67.1f, 73.7f };
        float scale, rt60, cutoff;
        switch (t)
        {
            case Room:  scale = 0.40f + 0.45f * s; rt60 = 0.35f + 0.9f * s;  cutoff = 6500.0f - 2000.0f * s; preMs = 6;  modDepth = 0.0f; break;
            case Hall:  scale = 0.85f + 0.75f * s; rt60 = 1.8f + 2.6f * s;   cutoff = 6000.0f - 2000.0f * s; preMs = 40; modDepth = 0.0f; break;
            case Wash:  scale = 1.00f + 0.60f * s; rt60 = 4.0f + 6.0f * s;   cutoff = 5200.0f - 1500.0f * s; preMs = 60; modDepth = 0.00006f; break;
            default:    scale = 0.45f + 0.50f * s; rt60 = 0.9f + 2.1f * s;   cutoff = 9500.0f - 2500.0f * s; preMs = 25; modDepth = 0.0f; break;
        }
        for (int i = 0; i < N; ++i)
        {
            lens[i]  = (float) (baseMs[i] * scale * 0.001 * sr);
            gains[i] = std::pow (10.0f, -3.0f * lens[i] / (rt60 * (float) sr));
        }
        dampCoef = (float) std::exp (-2.0 * kPi * cutoff / sr);
        norm = 1.18f * std::pow (rt60, -0.15f);   // about the same loudness at every size
    }

    inline void process (float in, float& outL, float& outR)
    {
        pre.push (in);
        float x = inLP.process (inHP.process (pre.read ((float) (preMs * 0.001 * sr))));
        for (auto& a : ap) x = a.process (x);

        modPh += (float) (0.35 / sr); if (modPh >= 1) modPh -= 1;
        const float mod = (float) (std::sin (2 * kPi * modPh) * modDepth * sr);

        float v[N];
        for (int i = 0; i < N; ++i)
        {
            const float d = lens[i] + (i == 0 ? mod : (i == 3 ? -mod : (i == 5 ? 0.7f * mod : (i == 6 ? -0.7f * mod : 0.0f))));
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

// Finds the sung pitch (YIN method) on a down-sampled copy of the voice. Updates about every 8 ms.
struct PitchTracker
{
    int dec = 4, decCount = 0, W = 384, minLag = 12, maxLag = 190, hop = 96, hopCount = 0, N = 0, w = 0;
    double dsr = 12000;
    EQ aa1, aa2;
    std::vector<float> buf, lin, diff;
    float f0 = 0, confidence = 0;

    void prepare (double sr)
    {
        dec = std::max (1, (int) std::round (sr / 12000.0));
        dsr = sr / dec;
        aa1.design (EQ::LowPass, 0.42 * dsr, 0.5412, 0, sr); aa2.design (EQ::LowPass, 0.42 * dsr, 1.3066, 0, sr);
        W = (int) std::round (0.032 * dsr);
        minLag = (int) std::floor (dsr / 1050.0); maxLag = (int) std::ceil (dsr / 65.0);
        hop = std::max (16, (int) std::round (0.008 * dsr));
        N = W + maxLag + 2;
        buf.assign ((size_t) N, 0.0f); lin.assign ((size_t) N, 0.0f); diff.assign ((size_t) maxLag + 2, 0.0f);
        reset();
    }
    void reset() { aa1.reset(); aa2.reset(); std::fill (buf.begin(), buf.end(), 0.0f); w = 0; decCount = 0; hopCount = 0; f0 = 0; confidence = 0; }

    inline void push (float x)
    {
        x = aa2.process (aa1.process (x));
        if (++decCount < dec) return;
        decCount = 0;
        buf[(size_t) w] = x; if (++w >= N) w = 0;
        if (++hopCount >= hop) { hopCount = 0; analyse(); }
    }

    void analyse()
    {
        for (int j = 0; j < N; ++j) lin[(size_t) j] = buf[(size_t) ((w + j) % N)];
        const float* x = lin.data() + (N - W - maxLag - 1);
        double e = 0;
        for (int j = 0; j < W; ++j) e += (double) x[j] * x[j];
        if (e / W < 1.0e-6) { confidence = 0; return; }          // below about -60 dBFS: silence
        diff[0] = 0;
        double run = 0;
        int best = -1;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double d = 0;
            for (int j = 0; j < W; ++j) { const float t = x[j] - x[j + tau]; d += (double) t * t; }
            run += d;
            diff[(size_t) tau] = (float) (d * tau / std::max (run, 1.0e-12));   // cumulative mean normalised
        }
        for (int tau = minLag; tau <= maxLag; ++tau)
            if (diff[(size_t) tau] < 0.18f)
            {
                while (tau + 1 <= maxLag && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0) { confidence = 0; return; }
        float t = (float) best;
        if (best > 1 && best < maxLag)
        {
            const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
            const float den = a - 2 * b + c;
            if (std::abs (den) > 1.0e-9f) t += 0.5f * (a - c) / den;
        }
        f0 = (float) (dsr / t);
        confidence = 1.0f - diff[(size_t) best];
    }
};

// Classic 20-band vocoder (like the analogue Sennheiser VSM201 on Daft Punk records): the voice's
// band levels shape a buzzy synth that follows the sung pitch, snapped to the nearest note,
// optionally as a chord. Each band is level-normalised so words stay clear.
struct Vocoder
{
    static constexpr int B = 20;
    EQ m1[B], m2[B], c1[B], c2[B];
    float menv[B] {}, cenv[B] {}, noiseW[B] {};
    float mAtt = 0, mRel = 0, cRel = 0;
    float ph[4] {}, freq = 130.0f, glide = 0, unvoiced = 0, uvC = 0;
    uint32_t rng = 22222u;
    float inMs = 0, outMs = 0, agcC = 0, agc = 1;
    EQ outHp;
    double sr = 48000;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int i = 0; i < B; ++i)
        {
            const double fc = 120.0 * std::pow (7600.0 / 120.0, (double) i / (B - 1));
            for (auto* f : { &m1[i], &m2[i], &c1[i], &c2[i] }) f->design (EQ::BandPass, fc, 5.0, 0, sr);
            noiseW[i] = (float) clamp01 ((fc - 2500.0) / 4000.0);
        }
        mAtt = msToCoef (2.0f, sr); mRel = msToCoef (22.0f, sr); cRel = msToCoef (40.0f, sr);
        glide = msToCoef (12.0f, sr); uvC = msToCoef (15.0f, sr); agcC = msToCoef (40.0f, sr);
        outHp.design (EQ::HighPass, 90.0, 0.7, 0, sr);
        reset();
    }
    static double clamp01 (double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
    void reset()
    {
        for (int i = 0; i < B; ++i) { m1[i].reset(); m2[i].reset(); c1[i].reset(); c2[i].reset(); menv[i] = cenv[i] = 0; }
        for (auto& p : ph) p = 0;
        inMs = outMs = 0; agc = 1; unvoiced = 0; outHp.reset();
    }

    static inline float saw (float& p, float inc)
    {
        p += inc; if (p >= 1.0f) p -= 1.0f;
        float y = 2.0f * p - 1.0f;
        if (p < inc) { const float t = p / inc; y -= t + t - t * t - 1.0f; }
        else if (p > 1.0f - inc) { const float t = (p - 1.0f) / inc; y -= t * t + t + t + 1.0f; }
        return y;
    }

    // targetHz: snapped pitch (0 keeps the last note); voiced: a clear pitch was found;
    // voicing: semitone offsets of up to 4 carrier voices
    inline float process (float mod, float targetHz, bool voiced, const int* voicing, int voices)
    {
        if (targetHz > 0) freq = targetHz + (freq - targetHz) * glide;
        unvoiced = (voiced ? 0.0f : 1.0f) + (unvoiced - (voiced ? 0.0f : 1.0f)) * uvC;
        float car = 0.0f;
        for (int v = 0; v < voices; ++v)
        {
            const float f = freq * std::pow (2.0f, voicing[v] / 12.0f);
            car += saw (ph[v], std::min (0.45f, (float) (f / sr)));
        }
        car *= 1.0f / std::sqrt ((float) voices);
        rng = rng * 1664525u + 1013904223u;
        const float noise = ((float) (rng >> 9) * (1.0f / 8388608.0f) - 1.0f);

        float out = 0.0f;
        for (int i = 0; i < B; ++i)
        {
            const float mb = m2[i].process (m1[i].process (mod));
            const float am = std::abs (mb);
            menv[i] = am > menv[i] ? am + (menv[i] - am) * mAtt : am + (menv[i] - am) * mRel;
            const float cin = car * (1.0f - 0.85f * unvoiced * noiseW[i]) + noise * (0.15f + 0.85f * unvoiced) * noiseW[i];
            const float cb = c2[i].process (c1[i].process (cin));
            const float ac = std::abs (cb);
            cenv[i] = ac > cenv[i] ? ac + (cenv[i] - ac) * mAtt : ac + (cenv[i] - ac) * cRel;
            out += cb * std::min (8.0f, menv[i] / (cenv[i] + 1.0e-4f));
        }
        out = outHp.process (out);
        // keep the robot about as loud as the voice
        inMs = agcC * inMs + (1.0f - agcC) * mod * mod;
        outMs = agcC * outMs + (1.0f - agcC) * out * out;
        const float target = std::min (6.0f, std::sqrt ((inMs + 1.0e-10f) / (outMs + 1.0e-10f)));
        agc = target + (agc - target) * agcC;
        return out * agc;
    }
};

} // namespace vc
