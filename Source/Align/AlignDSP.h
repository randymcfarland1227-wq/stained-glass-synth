#pragma once
// Vocal Align engine: lines up a "dub" vocal (a double, harmony or ad-lib) with a "guide" vocal.
//
//  1. Describe both takes every 4 ms: vowel and consonant shape (MFCCs, which don't care what note
//     is sung, so harmonies work), how fast the sound is starting (onsets), loudness, and whether
//     anything is being sung at all.
//  2. Find the best match between the two descriptions (dynamic time warping in a band around the
//     overall offset, never squashing or stretching more than 2x, preferring to just slide).
//  3. Turn that match into a smooth "how far to move each moment" curve. Consonants are moved in
//     one piece so T, K and S sounds are never smeared or doubled.
//  4. Re-render the dub with WSOLA: small pieces of the original recording are copied and joined
//     where their waveforms line up, so pitch and formants (the voice's character) are untouched.
//     Where a stretch is only a slide, the recording is copied sample for sample.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <functional>

#ifndef VA_WORD_OFFSET_MODE
 #define VA_WORD_OFFSET_MODE 0
#endif
namespace va
{
struct Settings
{
    float tightness = 1.0f;       // 0..1: how much of the timing difference to remove
    float maxShiftMs = 200.0f;    // how far any moment may move (on top of an overall offset)
    float smoothness = 0.6f;      // 0..1: how gently sung notes may be sped up or slowed down (1 = gentlest)
    bool matchEnds = false;       // fade the dub out where the guide has stopped singing
};

struct Result
{
    std::vector<std::vector<float>> audio;   // aligned dub, one vector per channel, same length as the dub
    std::vector<float> shiftMs;              // per feature frame: how far the dub was moved (+ = pulled earlier)
    std::vector<float> guideActivity;        // per feature frame, 0..1
    std::vector<float> rawShiftMs;           // the match before smoothing (for tests)
    double hopSeconds = 0.004;
    double globalOffsetMs = 0;               // the overall offset found before fine alignment
    int wordsMoved = 0;                      // onsets in the dub that moved by more than 5 ms
    double avgBeforeMs = 0, avgAfterMs = 0;  // average timing difference on sung parts, before and after
    bool ok = false;
};

using Progress = std::function<bool (float)>;   // return false to cancel

namespace detail
{
inline float sqr (float x) { return x * x; }

struct Frames
{
    int numFrames = 0, dims = 0;
    std::vector<float> feat;      // numFrames * dims
    std::vector<float> activity;  // 0..1
    std::vector<float> loudDb;    // frame level, dB
    std::vector<float> onset;     // onset strength (positive flux), normalised
    const float* row (int i) const { return feat.data() + (size_t) i * (size_t) dims; }
};

struct Analyser
{
    double sr; int hop, fftOrder, fftSize;
    static constexpr int kMel = 32, kCeps = 12, kFluxBands = 4;
    std::vector<float> window;
    std::vector<std::vector<std::pair<int, float>>> melW;   // per band: (bin, weight)

    explicit Analyser (double sampleRate) : sr (sampleRate)
    {
        hop = std::max (32, (int) std::lround (0.004 * sr));
        fftOrder = 9; while ((1 << fftOrder) < (int) (0.021 * sr)) ++fftOrder;
        fftSize = 1 << fftOrder;
        window.resize ((size_t) fftSize);
        for (int i = 0; i < fftSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) fftSize);
        auto hzToMel = [] (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); };
        auto melToHz = [] (double m) { return 700.0 * (std::pow (10.0, m / 2595.0) - 1.0); };
        const double lo = hzToMel (70.0), hi = hzToMel (std::min (10000.0, 0.45 * sr));
        melW.resize (kMel);
        for (int b = 0; b < kMel; ++b)
        {
            const double f0 = melToHz (lo + (hi - lo) * b / (kMel + 1)), f1 = melToHz (lo + (hi - lo) * (b + 1) / (kMel + 1)),
                         f2 = melToHz (lo + (hi - lo) * (b + 2) / (kMel + 1));
            for (int k = 1; k < fftSize / 2; ++k)
            {
                const double f = k * sr / fftSize;
                double w = 0;
                if (f > f0 && f <= f1) w = (f - f0) / (f1 - f0);
                else if (f > f1 && f < f2) w = (f2 - f) / (f2 - f1);
                if (w > 0) melW[(size_t) b].push_back ({ k, (float) w });
            }
            if (melW[(size_t) b].empty())   // very narrow low band: take the nearest bin
                melW[(size_t) b].push_back ({ juce::jlimit (1, fftSize / 2 - 1, (int) std::lround (f1 * fftSize / sr)), 1.0f });
        }
    }

    int framesFor (int numSamples) const { return std::max (1, (numSamples + hop - 1) / hop); }
    // centre of frame i in samples
    double frameCentre (int i) const { return (double) i * hop + fftSize * 0.5 - hop * 0.5; }

    Frames analyse (const float* x, int n, const Progress& progress, float p0, float p1) const
    {
        Frames F;
        F.numFrames = framesFor (n);
        F.dims = kCeps + kFluxBands + 1;
        std::vector<float> logMel ((size_t) F.numFrames * kMel);
        F.loudDb.resize ((size_t) F.numFrames);
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> buf ((size_t) fftSize * 2);
        const int start0 = -(fftSize / 2 - hop / 2);
        for (int i = 0; i < F.numFrames; ++i)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            const int s = start0 + i * hop;
            double e = 0;
            for (int k = 0; k < fftSize; ++k)
            {
                const int idx = s + k;
                const float v = (idx >= 0 && idx < n) ? x[idx] : 0.0f;
                buf[(size_t) k] = v * window[(size_t) k];
                e += (double) v * v * window[(size_t) k];
            }
            F.loudDb[(size_t) i] = (float) (10.0 * std::log10 (e / (fftSize * 0.5) + 1e-12));
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int b = 0; b < kMel; ++b)
            {
                double acc = 0;
                for (auto& [bin, w] : melW[(size_t) b]) acc += (double) w * buf[(size_t) bin] * buf[(size_t) bin];
                logMel[(size_t) i * kMel + (size_t) b] = (float) (10.0 * std::log10 (acc + 1e-10));
            }
            if (progress && (i & 1023) == 0 && ! progress (p0 + (p1 - p0) * (float) i / (float) F.numFrames)) return {};
        }

        // activity: relative to how loud this take gets
        std::vector<float> sorted = F.loudDb;
        std::sort (sorted.begin(), sorted.end());
        const float loud = sorted[(size_t) (0.97 * (sorted.size() - 1))];
        const float floorDb = sorted[(size_t) (0.10 * (sorted.size() - 1))];
        // sung material sits within ~25 dB of the loudest parts; quieter than 40 dB below is silence
        // (or bleed / room noise). If the take is nearly flat (noise only), nothing is active.
        const float onDb = std::max (loud - 22.0f, floorDb + 8.0f), offDb = std::max (loud - 40.0f, floorDb + 3.0f);
        F.activity.resize ((size_t) F.numFrames);
        for (int i = 0; i < F.numFrames; ++i)
            F.activity[(size_t) i] = juce::jlimit (0.0f, 1.0f, (F.loudDb[(size_t) i] - offDb) / std::max (1.0f, onDb - offDb));

        // MFCCs from the log mel bands, mean/variance normalised over the sung frames
        std::vector<float> ceps ((size_t) F.numFrames * kCeps);
        for (int i = 0; i < F.numFrames; ++i)
            for (int c = 1; c <= kCeps; ++c)
            {
                double acc = 0;
                for (int b = 0; b < kMel; ++b)
                    acc += logMel[(size_t) i * kMel + (size_t) b] * std::cos (juce::MathConstants<double>::pi * c * (b + 0.5) / kMel);
                ceps[(size_t) i * kCeps + (size_t) (c - 1)] = (float) (acc * std::sqrt (2.0 / kMel));
            }
        double wsum = 1e-9;
        std::vector<double> mean (kCeps, 0.0), var (kCeps, 0.0);
        for (int i = 0; i < F.numFrames; ++i) { const double w = F.activity[(size_t) i]; wsum += w; for (int c = 0; c < kCeps; ++c) mean[(size_t) c] += w * ceps[(size_t) i * kCeps + (size_t) c]; }
        for (auto& m : mean) m /= wsum;
        for (int i = 0; i < F.numFrames; ++i) { const double w = F.activity[(size_t) i]; for (int c = 0; c < kCeps; ++c) var[(size_t) c] += w * sqr ((float) (ceps[(size_t) i * kCeps + (size_t) c] - mean[(size_t) c])); }
        for (auto& v : var) v = std::sqrt (v / wsum) + 1e-3;

        // onsets: rise in level per band group, over 2 frames (8 ms)
        std::vector<float> flux ((size_t) F.numFrames * kFluxBands, 0.0f);
        F.onset.assign ((size_t) F.numFrames, 0.0f);
        for (int i = 2; i < F.numFrames; ++i)
            for (int g = 0; g < kFluxBands; ++g)
            {
                double now = 0, before = 0;
                for (int b = g * kMel / kFluxBands; b < (g + 1) * kMel / kFluxBands; ++b)
                {
                    now += std::max (logMel[(size_t) i * kMel + (size_t) b], loud - 60.0f);
                    before += std::max (logMel[(size_t) (i - 2) * kMel + (size_t) b], loud - 60.0f);
                }
                const float d = (float) std::max (0.0, (now - before) / (kMel / kFluxBands));
                flux[(size_t) i * kFluxBands + (size_t) g] = std::min (d / 12.0f, 2.0f);
                F.onset[(size_t) i] += flux[(size_t) i * kFluxBands + (size_t) g];
            }

        // feature vector; silent frames blend to a fixed "silence" point so silence matches silence
        F.feat.resize ((size_t) F.numFrames * (size_t) F.dims);
        for (int i = 0; i < F.numFrames; ++i)
        {
            const float a = F.activity[(size_t) i];
            float* f = F.feat.data() + (size_t) i * (size_t) F.dims;
            for (int c = 0; c < kCeps; ++c)
                f[c] = a * (float) ((ceps[(size_t) i * kCeps + (size_t) c] - mean[(size_t) c]) / var[(size_t) c]) * (c < 4 ? 0.45f : 0.3f);
            for (int g = 0; g < kFluxBands; ++g)
                f[kCeps + g] = flux[(size_t) i * kFluxBands + (size_t) g] * 1.1f;
            f[kCeps + kFluxBands] = juce::jlimit (-1.0f, 0.2f, (F.loudDb[(size_t) i] - loud) / 30.0f) * 2.2f;
        }
        return F;
    }
};

inline float dist (const Frames& A, int i, const Frames& B, int j)
{
    const float* a = A.row (i); const float* b = B.row (j);
    float s = 0;
    for (int k = 0; k < A.dims; ++k) s += sqr (a[k] - b[k]);
    return std::sqrt (s);
}

// Overall offset (in frames) between the two takes, from their loudness envelopes. + means the dub is late.
inline int globalOffset (const Frames& G, const Frames& D, int maxLag)
{
    auto env = [] (const Frames& F, int i) { return F.activity[(size_t) i] + 0.5f * std::min (1.0f, F.onset[(size_t) i]); };
    double best = -1e30; int bestLag = 0;
    const int n = std::min (G.numFrames, D.numFrames);
    for (int lag = -maxLag; lag <= maxLag; lag += 2)
    {
        double s = 0;
        for (int i = 0; i < n; i += 2) { const int j = i + lag; if (j >= 0 && j < D.numFrames) s += env (G, i) * env (D, j); }
        s *= 1.0 - 0.15 * std::abs (lag) / (double) maxLag;   // gentle preference for small offsets
        if (s > best) { best = s; bestLag = lag; }
    }
    return bestLag;
}

// Banded DTW. Returns for every guide frame the matching dub frame (fractional).
inline std::vector<float> warpPath (const Frames& G, const Frames& D, int centre, int W, const Progress& progress, float p0, float p1)
{
    const int N = G.numFrames, M = D.numFrames, B = 2 * W + 1;
    const float INF = 1e30f;
    std::vector<uint8_t> back ((size_t) N * (size_t) B, 0);
    std::vector<float> D0 ((size_t) B, INF), D1 ((size_t) B, INF), D2 ((size_t) B, INF);   // rows i, i-1, i-2
    std::vector<float> d0 ((size_t) B, INF), d1 ((size_t) B, INF);                          // local costs rows i, i-1
    const float slopePenalty = 0.12f, offPenalty = 0.002f;

    auto jOf = [&] (int i, int k) { return i + centre + (k - W); };
    for (int i = 0; i < N; ++i)
    {
        for (int k = 0; k < B; ++k)
        {
            const int j = jOf (i, k);
            d0[(size_t) k] = (j >= 0 && j < M) ? dist (G, i, D, j) + offPenalty * (float) std::abs (k - W) : INF;
        }
        for (int k = 0; k < B; ++k)
        {
            const float dij = d0[(size_t) k];
            if (dij >= INF) { D0[(size_t) k] = INF; continue; }
            if (i == 0) { D0[(size_t) k] = dij; back[(size_t) k] = 3; continue; }   // open start
            float best = D1[(size_t) k] < INF ? D1[(size_t) k] + 2 * dij : INF; uint8_t bp = 0;
            if (i >= 2 && k + 1 < B && D2[(size_t) k + 1] < INF && d1[(size_t) k + 1] < INF)
            {
                const float c = D2[(size_t) k + 1] + 2 * d1[(size_t) k + 1] + dij + slopePenalty;
                if (c < best) { best = c; bp = 1; }
            }
            if (k >= 1 && D1[(size_t) k - 1] < INF && d0[(size_t) k - 1] < INF)
            {
                const float c = D1[(size_t) k - 1] + 2 * d0[(size_t) k - 1] + dij + slopePenalty;
                if (c < best) { best = c; bp = 2; }
            }
            if (best >= INF) { best = dij * 2 + 1000.0f; bp = 3; }   // restart (should be rare)
            D0[(size_t) k] = best; back[(size_t) i * (size_t) B + (size_t) k] = bp;
        }
        std::swap (D2, D1); std::swap (D1, D0); std::swap (d1, d0);
        if (progress && (i & 2047) == 0 && ! progress (p0 + (p1 - p0) * (float) i / (float) N)) return {};
    }
    // open end: best cell on the last row (D1 now holds row N-1)
    int bk = W; float bc = INF;
    for (int k = 0; k < B; ++k) if (D1[(size_t) k] < bc) { bc = D1[(size_t) k]; bk = k; }

    std::vector<double> jSum ((size_t) N, 0.0); std::vector<int> jCnt ((size_t) N, 0);
    auto put = [&] (int i, int k) { if (i >= 0 && i < N) { jSum[(size_t) i] += jOf (i, k); jCnt[(size_t) i]++; } };
    int i = N - 1, k = bk;
    while (i >= 0)
    {
        put (i, k);
        const uint8_t bp = back[(size_t) i * (size_t) B + (size_t) k];
        if (bp == 3 || i == 0) { --i; continue; }   // restart / start: carry on straight down
        if (bp == 0) { --i; }
        else if (bp == 1) { put (i - 1, k + 1); i -= 2; k += 1; }
        else { put (i, k - 1); i -= 1; k -= 1; }
        k = juce::jlimit (0, B - 1, k);
    }
    std::vector<float> j ((size_t) N);
    for (int q = 0; q < N; ++q) j[(size_t) q] = jCnt[(size_t) q] ? (float) (jSum[(size_t) q] / jCnt[(size_t) q]) : (float) (q + centre);
    return j;
}

inline void gaussSmooth (std::vector<double>& v, double sigma)
{
    if (sigma < 0.3 || v.size() < 3) return;
    const int R = (int) std::ceil (sigma * 3);
    std::vector<double> k ((size_t) (2 * R + 1));
    for (int r = -R; r <= R; ++r) k[(size_t) (r + R)] = std::exp (-0.5 * r * r / (sigma * sigma));
    std::vector<double> out (v.size(), 0.0);
    const int n = (int) v.size();
    for (int i = 0; i < n; ++i)
    {
        double s = 0, w = 0;
        for (int r = -R; r <= R; ++r) { const int q = i + r; if (q >= 0 && q < n) { s += v[(size_t) q] * k[(size_t) (r + R)]; w += k[(size_t) (r + R)]; } }
        out[(size_t) i] = s / w;
    }
    v.swap (out);
}

// Loudness contours in 4 bands every 1 ms, for fine timing of word starts.
struct FineEnvelope
{
    double sr; int hop; int frames = 0;
    std::vector<float> e[4];
    struct Bq { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; float run (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; } };
    static Bq make (int type, double f, double q, double sr)
    {
        const double w = 2 * juce::MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
        if (type == 0) return { (1 - c) / 2 / a0, (1 - c) / a0, (1 - c) / 2 / a0, -2 * c / a0, (1 - al) / a0 };
        if (type == 1) return { al / a0, 0, -al / a0, -2 * c / a0, (1 - al) / a0 };
        return { (1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0, -2 * c / a0, (1 - al) / a0 };
    }
    FineEnvelope (const float* x, int n, double sampleRate) : sr (sampleRate)
    {
        hop = std::max (1, (int) std::lround (0.001 * sr));
        frames = n / hop + 1;
        Bq f[4] = { make (0, 300, 0.7, sr), make (1, 800, 0.8, sr), make (1, 2500, 0.8, sr), make (2, 4500, 0.7, sr) };
        for (int b = 0; b < 4; ++b)
        {
            std::vector<double> acc ((size_t) frames, 0.0);
            for (int i = 0; i < n; ++i) { const float y = f[b].run (x[i]); acc[(size_t) (i / hop)] += (double) y * y; }
            e[b].resize ((size_t) frames);
            for (int k = 0; k < frames; ++k)
            {
                double s = 0; for (int q = k - 1; q <= k + 2; ++q) if (q >= 0 && q < frames) s += acc[(size_t) q];
                e[b][(size_t) k] = (float) (10 * std::log10 (s / (4.0 * hop) + 1e-12));
            }
            std::vector<float> srt = e[b]; std::sort (srt.begin(), srt.end());
            const float top = srt[(size_t) (0.97 * (srt.size() - 1))];
            for (auto& v : e[b]) v = std::max (v - top, -50.0f);
        }
    }
    float at (int b, int k) const { return k >= 0 && k < frames ? e[b][(size_t) k] : -50.0f; }
    // How much later (seconds) than td the dub's contour best matches the guide's around tg.
    double bestShift (const FineEnvelope& d, double tg, double td, double range) const
    {
        const int R = std::max (1, (int) std::lround (range * 1000)), w0 = -20, w1 = 50;
        const int kg = (int) std::lround (tg * 1000), kd = (int) std::lround (td * 1000);
        std::vector<double> cost ((size_t) (2 * R + 1));
        for (int s = -R; s <= R; ++s)
        {
            double c = 0;
            for (int b = 0; b < 4; ++b)
            {
                double mean = 0;
                for (int w = w0; w <= w1; ++w) mean += at (b, kg + w) - d.at (b, kd + s + w);
                mean /= (w1 - w0 + 1);
                for (int w = w0; w <= w1; ++w) { const double x = at (b, kg + w) - d.at (b, kd + s + w) - mean; c += x * x; }
            }
            cost[(size_t) (s + R)] = c;
        }
        int bi = 0; for (int i = 1; i < (int) cost.size(); ++i) if (cost[(size_t) i] < cost[(size_t) bi]) bi = i;
        double frac = 0;
        if (bi > 0 && bi + 1 < (int) cost.size())
        {
            const double a = cost[(size_t) bi - 1], b = cost[(size_t) bi], c = cost[(size_t) bi + 1], den = a - 2 * b + c;
            if (den > 1e-9 && b > 1e-6 * (a + c)) frac = juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den);
        }
        return (kd + bi - R + frac - kg) / 1000.0;   // absolute: dub time minus guide time
    }
};

// WSOLA: y(t) ~ x(u(t)), u given per output sample through inputPos(t).
struct Wsola
{
    int N, Hs, tol;
    std::vector<float> win;
    explicit Wsola (double sr)
    {
        N = (int) std::lround (0.030 * sr) & ~3;
        Hs = N / 4;
        tol = (int) std::lround (0.0065 * sr);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);   // periodic Hann: 4 overlaps sum to 2
    }

    static float at (const std::vector<float>& x, long i) { return (i >= 0 && i < (long) x.size()) ? x[(size_t) i] : 0.0f; }

    // normalised correlation of x[a..a+len) with x[b..b+len), stepping by 'step'
    static double ncc (const std::vector<float>& x, long a, long b, int len, int step)
    {
        double s = 0, ea = 1e-12, eb = 1e-12;
        for (int i = 0; i < len; i += step) { const double p = at (x, a + i), q = at (x, b + i); s += p * q; ea += p * p; eb += q * q; }
        return s / std::sqrt (ea * eb);
    }

    // Synthesis frame k covers output [k*Hs - N/2, k*Hs + N/2). pos[k - kFirst] = where its input window starts.
    int firstFrame() const { return -(N / Hs); }

    std::vector<long> choose (const std::vector<float>& mono, long outLen, const std::function<double (double)>& inputPos,
                              const Progress& progress, float p0, float p1) const
    {
        const long k0 = firstFrame(), k1 = outLen / Hs + N / Hs + 1;
        std::vector<long> pos ((size_t) (k1 - k0));
        long prev = std::lround (inputPos ((double) (k0 - 1) * Hs)) - N / 2;
        const int coarseStep = 4;
        for (long k = k0; k < k1; ++k)
        {
            const long nominal = std::lround (inputPos ((double) k * Hs)) - N / 2;
            const long cont = prev + Hs;     // what would naturally come next
            long chosen = nominal;
            if (std::abs (nominal - cont) <= 1) chosen = cont;
            else
            {
                double best = -2; long bestLag = 0;
                for (long lag = -tol; lag <= tol; lag += coarseStep)
                {
                    const double c = ncc (mono, cont, nominal + lag, N, coarseStep) - 0.08 * std::abs ((double) lag) / tol;
                    if (c > best) { best = c; bestLag = lag; }
                }
                best = -2;
                for (long lag = bestLag - coarseStep + 1; lag <= bestLag + coarseStep - 1; ++lag)
                {
                    if (std::abs (lag) > tol) continue;
                    const double c = ncc (mono, cont, nominal + lag, N, 1) - 0.08 * std::abs ((double) lag) / tol;
                    if (c > best) { best = c; chosen = nominal + lag; }
                }
                if (std::abs (cont - nominal) <= tol)
                {
                    const double c = 1.0 - 0.08 * std::abs ((double) (cont - nominal)) / tol;   // natural continuation correlates perfectly
                    if (c >= best) chosen = cont;
                }
            }
            pos[(size_t) (k - k0)] = chosen;
            prev = chosen;
            if (progress && (k & 4095) == 0 && ! progress (p0 + (p1 - p0) * (float) (k - k0) / (float) (k1 - k0))) return {};
        }
        return pos;
    }

    void render (const std::vector<float>& x, const std::vector<long>& pos, std::vector<float>& y) const
    {
        std::fill (y.begin(), y.end(), 0.0f);
        const long outLen = (long) y.size(), k0 = firstFrame();
        for (size_t q = 0; q < pos.size(); ++q)
        {
            const long t0 = ((long) q + k0) * Hs - N / 2;
            for (int i = 0; i < N; ++i)
            {
                const long t = t0 + i;
                if (t < 0 || t >= outLen) continue;
                y[(size_t) t] += 0.5f * win[(size_t) i] * at (x, pos[q] + i);
            }
        }
    }
};
} // namespace detail

// Main entry. guide: mono. dub: one or two channels. All the same sample rate; dub may be any length.
inline Result align (const std::vector<float>& guide, const std::vector<std::vector<float>>& dub, double sr,
                     const Settings& st, const Progress& progress = {})
{
    using namespace detail;
    Result R;
    if (dub.empty() || dub[0].size() < (size_t) (0.2 * sr) || guide.size() < (size_t) (0.2 * sr)) return R;
    const int len = (int) dub[0].size();
    std::vector<float> mono ((size_t) len, 0.0f);
    for (auto& ch : dub) for (int i = 0; i < len; ++i) mono[(size_t) i] += ch[(size_t) i] / (float) dub.size();

    Analyser an (sr);
    R.hopSeconds = an.hop / sr;
    auto G = an.analyse (guide.data(), (int) guide.size(), progress, 0.0f, 0.15f);
    if (G.numFrames == 0) return R;
    auto D = an.analyse (mono.data(), len, progress, 0.15f, 0.30f);
    if (D.numFrames == 0) return R;

    const double hopMs = 1000.0 * an.hop / sr;
    const int W = std::max (3, (int) std::lround (st.maxShiftMs / hopMs));
    const int centre = globalOffset (G, D, (int) std::lround (1000.0 / hopMs));
    R.globalOffsetMs = centre * hopMs;

    auto jPath = warpPath (G, D, centre, W, progress, 0.30f, 0.60f);
    if (jPath.empty()) return R;

    // offsets per output (= guide) frame, with confidence where both are singing
    const int N = G.numFrames;
    std::vector<double> off ((size_t) N), wt ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        const int j = juce::jlimit (0, D.numFrames - 1, (int) std::lround (jPath[(size_t) i]));
        off[(size_t) i] = jPath[(size_t) i] - i;
        wt[(size_t) i] = G.activity[(size_t) i] * D.activity[(size_t) j] + 1e-4;
    }
    // confidence-weighted smoothing (about 8 ms), then fill quiet gaps by straight lines
    std::vector<double> wo ((size_t) N), ww = wt;
    for (int i = 0; i < N; ++i) wo[(size_t) i] = off[(size_t) i] * wt[(size_t) i];
    gaussSmooth (wo, 2.0); gaussSmooth (ww, 2.0);
    std::vector<double> o ((size_t) N, 0.0); std::vector<bool> valid ((size_t) N);
    for (int i = 0; i < N; ++i) { valid[(size_t) i] = ww[(size_t) i] > 0.15; o[(size_t) i] = wo[(size_t) i] / ww[(size_t) i]; }
    {
        int last = -1;
        for (int i = 0; i <= N; ++i)
        {
            if (i < N && ! valid[(size_t) i]) continue;
            const double a = last >= 0 ? o[(size_t) last] : (i < N ? o[(size_t) i] : centre);
            const double b = i < N ? o[(size_t) i] : a;
            for (int q = last + 1; q < i; ++q)
            {
                const double f = (last < 0 || i >= N) ? 0.0 : (double) (q - last) / (i - last);
                o[(size_t) q] = (last < 0) ? b : (i >= N ? a : a + (b - a) * f);
            }
            last = i;
        }
        if (last < 0) std::fill (o.begin(), o.end(), (double) centre);
    }
    gaussSmooth (o, 1.0);

    // before/after measure (sung parts only), in ms
    {
        double sw = 0, sb = 0;
        for (int i = 0; i < N; ++i) if (valid[(size_t) i]) { sw += 1; sb += std::abs (o[(size_t) i]); }
        R.avgBeforeMs = sw > 0 ? sb / sw * hopMs : 0;
    }

    // tightness: keep part of the original timing
    const double t = juce::jlimit (0.0f, 1.0f, st.tightness);
    for (auto& v : o) v *= t;

    // Word starts. Each start in the dub (a clear onset, or the first sound after a pause, which
    // takes in the consonant up to the vowel attack) becomes an anchor:
    //  - its timing is refined to about 1 ms by matching fine loudness contours of both takes,
    //  - the offset is held constant from 24 ms before to 24 ms after it (longer than a rendering
    //    window), so the attack is copied whole, never smeared or echoed early.
    // The speed limits below are then met by the frames around the anchors.
    std::vector<int> fixedOut ((size_t) N, 0);   // which word start holds this frame (1-based), 0 = free
    {
        const std::vector<float>& on = D.onset;
        const int pre = (int) std::ceil (0.024 * sr / an.hop), post = (int) std::ceil (0.024 * sr / an.hop);
        const int quiet = (int) std::ceil (0.03 * sr / an.hop), attack = (int) std::ceil (0.06 * sr / an.hop);
        const int mergeGap = (int) std::ceil (0.040 * sr / an.hop);
        struct Anchor { int ja, lo, hi; float strength; };
        std::vector<Anchor> anchors;
        for (int j = 2; j + 2 < D.numFrames; ++j)
            if (on[(size_t) j] > 0.35f && on[(size_t) j] >= on[(size_t) j - 1] && on[(size_t) j] > on[(size_t) j + 1] && D.activity[(size_t) std::min (D.numFrames - 1, j + 3)] > 0.3f)
                anchors.push_back ({ j, j - pre, j + post, on[(size_t) j] });
        for (int j = quiet, run = 0; j < D.numFrames; ++j)
        {
            if (D.activity[(size_t) j - 1] < 0.1f) ++run; else run = 0;
            if (run >= quiet && D.activity[(size_t) j] >= 0.1f)
            {
                int ja = j; float best = 0;
                for (int q = j; q <= j + attack && q < D.numFrames; ++q) if (on[(size_t) q] > best) { best = on[(size_t) q]; ja = q; }
                anchors.push_back ({ ja, j - pre, ja + post, best + 0.5f });
            }
        }
        std::sort (anchors.begin(), anchors.end(), [] (const Anchor& x, const Anchor& y) { return x.ja < y.ja; });
        std::vector<Anchor> merged;
        for (auto& x : anchors)
        {
            if (! merged.empty() && x.ja - merged.back().ja <= mergeGap)
            {
                auto& m = merged.back();
                m.lo = std::min (m.lo, x.lo); m.hi = std::max (m.hi, x.hi);
                if (x.strength > m.strength) { m.ja = x.ja; m.strength = x.strength; }
                continue;
            }
            merged.push_back (x);
        }
        // Hold each word start back to where its sound begins (up to 150 ms before the attack), so
        // the consonant leading into the word moves with it. The silence before that stays free, so
        // timing changes happen there, where they can't be heard.
        std::vector<int> valley (merged.size(), -1);
        {
            const int back = (int) std::ceil (0.150 * sr / an.hop);
            for (size_t q = 0; q < merged.size(); ++q)
            {
                const int ja = merged[q].ja;
                float peak = -1e9f;
                for (int j = ja; j <= std::min (D.numFrames - 1, ja + attack); ++j) peak = std::max (peak, D.loudDb[(size_t) j]);
                const int stop = std::max ({ 1, ja - back, q > 0 ? merged[q - 1].ja + mergeGap / 2 : 1 });
                int j = ja;
                while (j > stop && D.loudDb[(size_t) j - 1] > peak - 25.0f) --j;
                if (j > stop)   // found the silence before the word
                {
                    valley[q] = j - 1;
                    merged[q].lo = std::min (merged[q].lo, j - 2);
                }
            }
        }
        for (size_t q = 0; q + 1 < merged.size(); ++q)
            if (merged[q].hi >= merged[q + 1].lo)
            {
                int cut = (merged[q].ja + merged[q + 1].ja) / 2;
                if (valley[q + 1] > merged[q].ja) cut = juce::jlimit (merged[q].ja + 1, merged[q + 1].ja - 1, valley[q + 1]);
                merged[q].hi = cut; merged[q + 1].lo = cut + 1;
            }

        FineEnvelope fg (guide.data(), (int) guide.size(), sr), fd (mono.data(), len, sr);
        std::vector<std::pair<int, double>> deltas;   // fine corrections, spread to the frames between word starts
        std::vector<uint8_t> refined ((size_t) N, 0);
        int anchorId = 0;
        for (auto& A : merged)
        {
            ++anchorId;
            // output frame whose input lands closest to the anchor
            int ia = -1; double bestD = 1e9;
            const int guess = (int) std::lround (A.ja - o[(size_t) juce::jlimit (0, N - 1, A.ja - centre)]);
            for (int i = std::max (0, guess - W - 2); i <= std::min (N - 1, guess + W + 2); ++i)
            {
                const double d = std::abs (i + o[(size_t) i] - A.ja);
                if (d < bestD) { bestD = d; ia = i; }
            }
            if (ia < 0 || bestD > 2.0) continue;
            double v = o[(size_t) ia];
            // A word start often sits in the gap before the guide's word, where the offset is only
            // interpolated. Take it from inside the word instead (both singing, first ~100 ms).
            if (VA_WORD_OFFSET_MODE == 1 || ! valid[(size_t) ia])
            {
                std::vector<double> vals;
                for (int i = ia + 3; i <= std::min (N - 1, ia + 25); ++i) if (valid[(size_t) i]) vals.push_back (o[(size_t) i]);
                if (vals.size() >= 4)
                {
                    std::nth_element (vals.begin(), vals.begin() + (long) vals.size() / 2, vals.end());
                    const double vw = vals[vals.size() / 2];
                    const int ib = (int) std::lround (A.ja - vw);
                    if (ib >= 0 && ib < N) { v = vw; ia = ib; }
                }
            }
            // refine where the guide is starting something too
            bool didRefine = false;
            float gOn = 0, gAct = 0;
            for (int i = std::max (0, ia - 4); i <= std::min (N - 1, ia + 4); ++i) gOn = std::max (gOn, G.onset[(size_t) i]);
            for (int i = ia; i <= std::min (N - 1, ia + 10); ++i) gAct = std::max (gAct, G.activity[(size_t) i]);
            if (gOn > 0.25f && gAct > 0.5f)
            {
                const double tg = an.frameCentre (ia) / sr, td = tg + v * an.hop / sr;
                const double sh = fg.bestShift (fd, tg, td, 0.008 * t);   // seconds, searched within +-8 ms
                const double d = sh * sr / an.hop - v;
                v += d;
                deltas.push_back ({ ia, d });
                didRefine = true;
            }
           #ifdef VA_TRACE
            if (std::getenv ("VA_TRACE")) fprintf (stderr, "anchor t=%.3f raw=%.2f final=%.2f gOn=%.2f gAct=%.2f ref=%d\n", an.frameCentre (ia) / sr, o[(size_t) ia] * an.hop * 1000.0 / sr, v * an.hop * 1000.0 / sr, gOn, gAct, (int) didRefine);
           #endif
            const int i0 = std::max (0, ia - (A.ja - A.lo)), i1 = std::min (N - 1, ia + (A.hi - A.ja));
            for (int i = i0; i <= i1; ++i) if (! fixedOut[(size_t) i]) { o[(size_t) i] = v; fixedOut[(size_t) i] = anchorId; refined[(size_t) i] = didRefine; }
        }
        // Between two refined word starts: if the rough curve only wobbles (within 1.5 frames of the
        // straight line joining them) it is measurement grain, so use the line; otherwise keep its shape.
        if (! deltas.empty())
        {
            std::sort (deltas.begin(), deltas.end());
            const int fa = deltas.front().first, fb = deltas.back().first;
            for (int i = 0; i < fa; ++i) if (! refined[(size_t) i]) o[(size_t) i] += deltas.front().second;
            for (int i = fb + 1; i < N; ++i) if (! refined[(size_t) i]) o[(size_t) i] += deltas.back().second;
            for (size_t q = 0; q + 1 < deltas.size(); ++q)
            {
                const int a0 = deltas[q].first, a1 = deltas[q + 1].first;
                if (a1 <= a0 + 1) continue;
                const double v0 = o[(size_t) a0], v1 = o[(size_t) a1];
                const double r0 = v0 - deltas[q].second, r1 = v1 - deltas[q + 1].second;   // rough values there
                double worst = 0;
                for (int i = a0 + 1; i < a1; ++i)
                    if (! refined[(size_t) i]) worst = std::max (worst, std::abs (o[(size_t) i] - (r0 + (r1 - r0) * (i - a0) / (double) (a1 - a0))));
                for (int i = a0 + 1; i < a1; ++i)
                {
                    if (refined[(size_t) i]) continue;
                    const double x = (i - a0) / (double) (a1 - a0);
                    if (worst <= 3.0) o[(size_t) i] = v0 + (v1 - v0) * x;
                    else o[(size_t) i] += deltas[q].second + (deltas[q + 1].second - deltas[q].second) * x;
                }
            }
        }
    }
    // Speed limits, so nothing sounds chopped. On sung notes the take may only be sped up or slowed
    // down gently (how gently is the Smoothness setting); in gaps it may move freely; each word
    // start is held whole. Where a word can't reach its spot within those limits it lands a little
    // off rather than being squeezed.
    {
        const double s = juce::jlimit (0.0f, 1.0f, st.smoothness);
        const double stretch = 0.5 - 0.35 * s;                  // sung notes: up to (1 + stretch)x faster
        const double sungUp = stretch, sungDn = stretch / (1.0 + stretch);
        // A frame counts as sung if the take is heard singing there, where it is now or where a
        // move puts it; repeat until no new sung frames turn up.
        const std::vector<double> target = o;
        std::vector<char> sungMark ((size_t) N, 0);
        for (int pass = 0; pass < 5; ++pass)
        {
            bool grew = false;
            for (int i = 0; i < N; ++i)
            {
                const int j = juce::jlimit (0, D.numFrames - 1, (int) std::lround (i + o[(size_t) i]));
                if (! sungMark[(size_t) i] && D.activity[(size_t) j] > 0.2f) { sungMark[(size_t) i] = 1; grew = true; }   // only the take being played can sound chopped
            }
            if (pass > 0 && ! grew) break;
            o = target;
            std::vector<double> up ((size_t) N, 3.0), dn ((size_t) N, 0.75);
            for (int i = 1; i < N; ++i)
            {
                if (fixedOut[(size_t) i] != 0 && fixedOut[(size_t) i] == fixedOut[(size_t) i - 1]) { up[(size_t) i] = 0; dn[(size_t) i] = 0; }
                else if (sungMark[(size_t) i]) { up[(size_t) i] = sungUp; dn[(size_t) i] = sungDn; }
            }
            // Word starts first: where two neighbours can't both be reached within the limits, each
            // gives up half of the difference, so no single word lands far off.
            struct Hold { int a, b; double v; };
            std::vector<Hold> holds;
            for (int i = 0; i < N; ++i)
                if (fixedOut[(size_t) i] != 0 && (i == 0 || fixedOut[(size_t) i - 1] != fixedOut[(size_t) i]))
                {
                    int e = i; while (e + 1 < N && fixedOut[(size_t) e + 1] == fixedOut[(size_t) i]) ++e;
                    holds.push_back ({ i, e, o[(size_t) i] });
                }
            std::vector<double> capUp (holds.size(), 0.0), capDn (holds.size(), 0.0);
            for (size_t k = 0; k + 1 < holds.size(); ++k)
                for (int i = holds[k].b + 1; i <= holds[k + 1].a; ++i) { capUp[k] += up[(size_t) i]; capDn[k] += dn[(size_t) i]; }
            for (int iter = 0; iter < 20000; ++iter)
            {
                bool changed = false;
                for (size_t k = 0; k + 1 < holds.size(); ++k)
                {
                    const double d = holds[k + 1].v - holds[k].v;
                    double e = 0;
                    if (d > capUp[k] + 1e-4) e = d - capUp[k] + 1e-5;
                    else if (d < -capDn[k] - 1e-4) e = d + capDn[k] - 1e-5;
                    if (e != 0) { holds[k].v += 0.5 * e; holds[k + 1].v -= 0.5 * e; changed = true; }
                }
                if (! changed) break;
            }
            for (auto& h : holds) for (int i = h.a; i <= h.b; ++i) o[(size_t) i] = h.v;

            // Everything between follows the match as closely as the limits allow, always staying able
            // to reach the next word start in time.
            const double inf = 1e18;
            std::vector<double> rlo ((size_t) N), rhi ((size_t) N);
            for (int i = N - 1; i >= 0; --i)
            {
                if (fixedOut[(size_t) i] != 0) { rlo[(size_t) i] = rhi[(size_t) i] = o[(size_t) i]; continue; }
                rlo[(size_t) i] = i + 1 < N ? rlo[(size_t) i + 1] - up[(size_t) i + 1] : -inf;
                rhi[(size_t) i] = i + 1 < N ? rhi[(size_t) i + 1] + dn[(size_t) i + 1] : inf;
            }
            for (int i = 0; i < N; ++i)
            {
                double lo = rlo[(size_t) i], hi = rhi[(size_t) i];
                if (i > 0 && fixedOut[(size_t) i] == 0) { lo = std::max (lo, o[(size_t) i - 1] - dn[(size_t) i]); hi = std::min (hi, o[(size_t) i - 1] + up[(size_t) i]); }
                if (fixedOut[(size_t) i] == 0) o[(size_t) i] = lo <= hi ? juce::jlimit (lo, hi, o[(size_t) i]) : 0.5 * (lo + hi);
            }
        }
    }

    R.shiftMs.resize ((size_t) N); R.guideActivity = G.activity;
    R.rawShiftMs.resize ((size_t) N);
    for (int i = 0; i < N; ++i) R.rawShiftMs[(size_t) i] = (float) (off[(size_t) i] * hopMs);
    double sa = 0, sw = 0;
    for (int i = 0; i < N; ++i)
    {
        R.shiftMs[(size_t) i] = (float) (o[(size_t) i] * hopMs);
        if (valid[(size_t) i]) { sw += 1; sa += std::abs (off[(size_t) i] - o[(size_t) i]); }
    }
    R.avgAfterMs = sw > 0 ? sa / sw * hopMs : 0;
    {   // count moved onsets
        for (int i = 1; i + 1 < N; ++i)
        {
            const int j = juce::jlimit (0, D.numFrames - 1, (int) std::lround (i + o[(size_t) i]));
            if (D.onset[(size_t) j] > 0.8f && std::abs (o[(size_t) i]) * hopMs > 5.0 && G.activity[(size_t) std::min (N - 1, i + 3)] > 0.5f
                && ! (D.onset[(size_t) std::max (0, j - 1)] > D.onset[(size_t) j]))
                ++R.wordsMoved, i += 25;
        }
    }

    // render: output sample t reads input t + offset(t)
    const int outLen = len;
    auto inputPos = [&] (double ts)
    {
        const double f = (ts - (an.fftSize * 0.5 - an.hop * 0.5)) / an.hop;
        const int i0 = juce::jlimit (0, N - 1, (int) std::floor (f));
        const int i1 = std::min (N - 1, i0 + 1);
        const double fr = juce::jlimit (0.0, 1.0, f - i0);
        return ts + (o[(size_t) i0] * (1 - fr) + o[(size_t) i1] * fr) * an.hop;
    };
    Wsola ws (sr);
    auto pos = ws.choose (mono, outLen, inputPos, progress, 0.60f, 0.95f);
    if (pos.empty()) return R;
    R.audio.resize (dub.size());
    for (size_t c = 0; c < dub.size(); ++c)
    {
        R.audio[c].assign ((size_t) outLen, 0.0f);
        ws.render (dub[c], pos, R.audio[c]);
    }

    if (st.matchEnds)
    {
        // gate: open 10 ms before the guide sings, close 25 ms after it stops, 20 ms fade
        std::vector<double> g ((size_t) N);
        for (int i = 0; i < N; ++i) g[(size_t) i] = G.activity[(size_t) i] > 0.25f ? 1.0 : 0.0;
        std::vector<double> held = g;
        const int pre = 3, post = 6;
        for (int i = 0; i < N; ++i) if (g[(size_t) i] > 0) for (int q = std::max (0, i - pre); q <= std::min (N - 1, i + post); ++q) held[(size_t) q] = 1;
        gaussSmooth (held, 2.0);
        for (int s = 0; s < outLen; ++s)
        {
            const double f = (s - (an.fftSize * 0.5 - an.hop * 0.5)) / an.hop;
            const int i0 = juce::jlimit (0, N - 1, (int) std::floor (f)), i1 = std::min (N - 1, i0 + 1);
            const double fr = juce::jlimit (0.0, 1.0, f - i0);
            const float gain = (float) juce::jlimit (0.0, 1.0, held[(size_t) i0] * (1 - fr) + held[(size_t) i1] * fr);
            for (auto& ch : R.audio) ch[(size_t) s] *= gain;
        }
    }
    if (progress) progress (1.0f);
    R.ok = true;
    return R;
}
} // namespace va
