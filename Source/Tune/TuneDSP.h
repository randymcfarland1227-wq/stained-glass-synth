#pragma once
// Vocal Tune DSP: pitch detection (YIN), formant-keeping pitch shifting (TD-PSOLA),
// a synth vocoder for the robot voice, scales and key finding. No JUCE dependency.
#include <cmath>
#include <cstdint>
#include <vector>
#include <array>
#include <algorithm>

namespace vt
{
constexpr double kPi = 3.14159265358979323846;

inline double midiFromHz (double hz) { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
inline double hzFromMidi (double m)  { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

// ---------------------------------------------------------------- filters
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    { b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0; }
    void lowPass (double fc, double q, double sr)
    {
        const double w = 2 * kPi * std::min (fc, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass (double fc, double q, double sr)
    {
        const double w = 2 * kPi * std::min (fc, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void bandPass (double fc, double q, double sr)   // 0 dB peak
    {
        const double w = 2 * kPi * std::min (fc, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
};

// ---------------------------------------------------------------- scales
enum Scale { Chromatic, Major, Minor, HarmonicMinor, MajorPenta, MinorPenta, Blues, Dorian, Mixolydian, Custom, NumScales };

inline uint16_t scaleIntervals (int scale)
{
    auto bits = [] (std::initializer_list<int> l) { uint16_t m = 0; for (int i : l) m |= (uint16_t) (1u << i); return m; };
    switch (scale)
    {
        case Major:         return bits ({ 0, 2, 4, 5, 7, 9, 11 });
        case Minor:         return bits ({ 0, 2, 3, 5, 7, 8, 10 });
        case HarmonicMinor: return bits ({ 0, 2, 3, 5, 7, 8, 11 });
        case MajorPenta:    return bits ({ 0, 2, 4, 7, 9 });
        case MinorPenta:    return bits ({ 0, 3, 5, 7, 10 });
        case Blues:         return bits ({ 0, 3, 5, 6, 7, 10 });
        case Dorian:        return bits ({ 0, 2, 3, 5, 7, 9, 10 });
        case Mixolydian:    return bits ({ 0, 2, 4, 5, 7, 9, 10 });
        default:            return 0x0fff;
    }
}

// Pitch classes (0 = C) the tuner may land on.
inline uint16_t scaleMask (int key, int scale)
{
    const uint16_t iv = scaleIntervals (scale);
    uint16_t m = 0;
    for (int i = 0; i < 12; ++i)
        if (iv & (1u << i)) m |= (uint16_t) (1u << ((i + key) % 12));
    return m;
}

// Nearest allowed note (whole MIDI number) to a pitch.
inline int nearestAllowed (double midi, uint16_t mask)
{
    if ((mask & 0x0fff) == 0) mask = 0x0fff;
    const int base = (int) std::lround (midi);
    int best = base; double bestD = 1e9;
    for (int d = -12; d <= 12; ++d)
    {
        const int n = base + d;
        if (mask & (1u << (((n % 12) + 12) % 12)))
        {
            const double dist = std::abs (midi - n);
            if (dist < bestD) { bestD = dist; best = n; }
        }
    }
    return best;
}

// ---------------------------------------------------------------- pitch detection (YIN)
// Runs on a decimated copy (about 11-12 kHz) for speed, then refines the period at the full rate.
class PitchDetector
{
public:
    struct Result { bool voiced = false; double period = 0; float clarity = 0; float rmsDb = -120; double freePeriod = 0; };

    void prepare (double sampleRate, double absoluteMinHz)
    {
        sr = sampleRate;
        D = std::max (1, (int) std::floor (sr / 11025.0));
        fsd = sr / D;
        aa1.lowPass (std::min (4200.0, fsd * 0.38), 0.5412, sr);
        aa2.lowPass (std::min (4200.0, fsd * 0.38), 1.3066, sr);
        hp.highPass (45.0, 0.707, sr);
        const int maxTauFull = (int) std::ceil (sr / absoluteMinHz) + 4 * D + 8;
        int n = 1; while (n < 3 * maxTauFull + 64) n <<= 1;
        full.assign ((size_t) n, 0.0f); fullMask = n - 1;
        const int maxTauD = (int) std::ceil (fsd / absoluteMinHz) + 4;
        int m = 1; while (m < 3 * maxTauD + 16) m <<= 1;
        dec.assign ((size_t) m, 0.0f); decMask = m - 1;
        work.assign ((size_t) (2 * maxTauD + 8), 0.0f);
        diff.assign ((size_t) (maxTauD + 4), 0.0f);
        setRange (75, 1000);
        reset();
    }

    void setRange (double minHz, double maxHz)
    {
        maxTau = std::max (8, (int) std::ceil (fsd / minHz));
        maxTau = std::min (maxTau, (int) diff.size() - 3);
        minTau = std::max (2, (int) std::floor (fsd / maxHz));
        W = maxTau;
    }

    // Length of the analysis window at the full rate.
    int windowSamples() const { return (W + maxTau) * D; }

    void reset()
    {
        std::fill (full.begin(), full.end(), 0.0f);
        std::fill (dec.begin(), dec.end(), 0.0f);
        fw = 0; dw = 0; phase = 0; aa1.reset(); aa2.reset(); hp.reset();
        wasVoiced = false;
    }

    void push (float x)
    {
        const float h = hp.process (x);
        full[(size_t) (fw & fullMask)] = h; ++fw;
        const float l = aa2.process (aa1.process (h));
        if (++phase >= D) { phase = 0; dec[(size_t) (dw & decMask)] = l; ++dw; }
    }

    Result analyse()
    {
        Result r;
        const int N = W + maxTau;
        if (dw < N + 2) return r;
        for (int i = 0; i < N; ++i) work[(size_t) i] = dec[(size_t) ((dw - N + i) & decMask)];
        // level over the newest window
        double e = 0;
        for (int i = maxTau; i < N; ++i) e += (double) work[(size_t) i] * work[(size_t) i];
        r.rmsDb = (float) (10.0 * std::log10 (e / W + 1e-20));
        if (r.rmsDb < -62.0f) { wasVoiced = false; return r; }
        // difference function and cumulative-mean normalised difference
        diff[0] = 1.0f;
        double running = 0;
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            double s = 0;
            const float* a = work.data();
            const float* b = work.data() + tau;
            for (int j = 0; j < W; ++j) { const double d = (double) a[j] - b[j]; s += d * d; }
            running += s;
            diff[(size_t) tau] = (float) (running > 0 ? s * tau / running : 1.0);
        }
        const float threshold = wasVoiced ? 0.20f : 0.14f;
        int tau = -1;
        for (int t = minTau; t < maxTau; ++t)
            if (diff[(size_t) t] < threshold)
            {
                while (t + 1 < maxTau && diff[(size_t) t + 1] < diff[(size_t) t]) ++t;
                tau = t; break;
            }
        bool weak = false;
        if (tau < 0)
        {
            int best = minTau;
            for (int t = minTau; t < maxTau; ++t) if (diff[(size_t) t] < diff[(size_t) best]) best = t;
            // The deepest dip can be a whole number of cycles (an octave or more too low) when the voice is just
            // starting or rough. Take the shortest dip that is nearly as deep instead.
            const float nearly = diff[(size_t) best] * 1.25f + 0.04f;
            for (int t = minTau + 1; t < best - 1; ++t)
                if (diff[(size_t) t] < nearly && diff[(size_t) t] <= diff[(size_t) t - 1] && diff[(size_t) t] <= diff[(size_t) t + 1])
                {
                    const double ratio = (double) best / t;
                    if (std::abs (ratio - std::round (ratio)) < 0.12) { best = t; break; }
                }
            if (diff[(size_t) best] < (wasVoiced ? 0.35f : 0.25f)) tau = best;
            else if (prefMaxTau > 0) { tau = best; weak = true; }   // too unclear, unless it's the track and the voice is in range
        }
        // The singer's own range (learned while they sing): a reading far outside it is usually the bass or
        // chords of the track leaking in. Look for the voice inside the range instead.
        if (tau >= minTau && ! weak) r.freePeriod = (double) tau * D;   // what it reads with no range
        if (weak && tau >= prefMinTau && tau <= prefMaxTau) tau = -1;
        else if (prefMaxTau > 0 && tau >= 0 && (tau < prefMinTau || tau > prefMaxTau))
        {
            // the first clear dip in the range (the shortest period, as above), so it can't land an octave low
            int best = -1;
            const int hiT = std::min (maxTau - 1, prefMaxTau);
            for (int t = std::max (minTau, prefMinTau); t <= hiT; ++t)
                if (diff[(size_t) t] < prefLimit)
                {
                    while (t + 1 <= hiT && diff[(size_t) t + 1] < diff[(size_t) t]) ++t;
                    best = t; break;
                }
            tau = best;
        }
        if (tau < 0 || tau <= minTau - 1) { wasVoiced = false; return r; }
        r.clarity = 1.0f - diff[(size_t) tau];
        double ft = tau;
        if (tau > 1 && tau < maxTau)
        {
            const double y0 = diff[(size_t) tau - 1], y1 = diff[(size_t) tau], y2 = diff[(size_t) tau + 1];
            const double den = y0 - 2 * y1 + y2;
            if (std::abs (den) > 1e-12) ft += std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5);
        }
        r.period = refine (ft * D);
        r.voiced = r.period > 0;
        wasVoiced = r.voiced;
        return r;
    }

    int windowFull() const { return (W + maxTau) * D; }   // samples of history used

    // Where the singer's voice is expected (Hz); outside it the reading looks for the voice instead.
    // minHz <= 0 turns it off. limit: how unclear a reading inside the range may be and still count.
    void setPreferred (double minHz, double maxHz, float limit)
    {
        if (minHz <= 0) { prefMinTau = prefMaxTau = 0; return; }
        prefMinTau = std::max (minTau, (int) std::floor (fsd / maxHz));
        prefMaxTau = std::min (maxTau - 1, (int) std::ceil (fsd / minHz));
        prefLimit = limit;
    }

private:
    double fullDiff (int tau, int Wf) const
    {
        double s = 0;
        const int64_t start = fw - Wf - tau;
        for (int j = 0; j < Wf; ++j)
        {
            const double d = (double) full[(size_t) ((start + j) & fullMask)] - full[(size_t) ((start + j + tau) & fullMask)];
            s += d * d;
        }
        return s;
    }

    double refine (double approx)
    {
        if (D == 1) return approx;
        const int Wf = std::min (W * D, (int) full.size() / 3);
        const int lo = std::max (2, (int) std::floor (approx) - D - 1), hi = (int) std::ceil (approx) + D + 1;
        if (hi + Wf + 2 > (int) full.size() || fw < hi + Wf + 2) return approx;
        int best = lo; double bestV = 1e300;
        std::array<double, 64> v {};
        const int count = std::min (hi - lo + 1, 64);
        for (int i = 0; i < count; ++i) { v[(size_t) i] = fullDiff (lo + i, Wf); if (v[(size_t) i] < bestV) { bestV = v[(size_t) i]; best = lo + i; } }
        double ft = best;
        const int bi = best - lo;
        if (bi > 0 && bi < count - 1)
        {
            const double y0 = v[(size_t) bi - 1], y1 = v[(size_t) bi], y2 = v[(size_t) bi + 1];
            const double den = y0 - 2 * y1 + y2;
            if (std::abs (den) > 1e-12) ft += std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5);
        }
        return ft;
    }

    double sr = 48000, fsd = 12000;
    int D = 4, W = 160, maxTau = 160, minTau = 10;
    std::vector<float> full, dec, work, diff;
    int64_t fw = 0, dw = 0; int fullMask = 0, decMask = 0, phase = 0;
    Biquad aa1, aa2, hp;
    bool wasVoiced = false;
    int prefMinTau = 0, prefMaxTau = 0; float prefLimit = 0.4f;
};

// ---------------------------------------------------------------- pitch shifting (TD-PSOLA)
// Cuts the voice into two-period grains at each pitch period and lays them back down closer
// together (higher) or further apart (lower). The grains keep their own shape, so the voice's
// formants (its character) stay put. Reading grains faster or slower moves the formants on purpose.
class Shifter
{
public:
    void prepare (double sampleRate, int bufferPow2 = 1 << 16)
    {
        sr = sampleRate;
        N = bufferPow2; mask = N - 1;
        in.assign ((size_t) N, 0.0f);
        ola.assign ((size_t) N, 0.0f);
        wsum.assign ((size_t) N, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (in.begin(), in.end(), 0.0f);
        std::fill (ola.begin(), ola.end(), 0.0f);
        std::fill (wsum.begin(), wsum.end(), 0.0f);
        n = 0; markCount = 0; markHead = 0; marking = false; synActive = false; nextSyn = 0; wetGain = 0;
        lastGrainAt = -1000000;
    }

    void setLatency (int samples) { L = samples; }

    // x: input sample. voiced/period: from the detector (period in samples).
    // The output pitch is the voice's own pitch, cycle by cycle (so its natural movement stays exactly as sung),
    // blended toward a steady note by 'flat' (0 = keep all of the voice's movement, 1 = a dead-steady note at
    // centrePeriod), then moved by 'shiftSemis'. formant: grain read speed (1 = keep the voice's character).
    float process (float x, bool voiced, double period, double centrePeriod, double flat, double shiftSemis, double formant)
    {
        lnCentre = std::log (std::clamp (centrePeriod, 8.0, (double) N / 16));
        flatNow = std::clamp (flat, 0.0, 1.0);
        shiftRatio = std::pow (2.0, -shiftSemis / 12.0);
        const double outPeriod = periodFor (period);
        in[(size_t) (n & mask)] = x;
        const double T = std::clamp (period, 16.0, (double) N / 16);

        if (voiced)
        {
            if (! marking)
            {
                // The voice was already sounding before the detector was sure, and grains are read about L
                // back, so start the marks far enough back to cover that.
                markCount = 0; marking = true; lastMarkT = T;
                lastMark = (double) n - std::ceil ((L + 2.0 * T) / T) * T;
                addMark (lastMark, T);
            }
            // Marks follow the voice's real cycles: each new one is placed where the last cycle repeats best,
            // searched around the detector's period. Pitch readings arrive late, so they only steer the search.
            for (int guard = 0; guard < 12 && lastMark + 1.3 * std::max (T, lastMarkT) <= (double) n; ++guard)
            {
                const double centre = std::abs (lastMarkT / T - 1.0) > 0.08 ? T : lastMarkT;
                const double tau = findCycle (lastMark, centre);
                lastMark += tau; lastMarkT = tau;
                addMark (lastMark, tau);
            }
            if (! synActive)
            {
                // start the output grid in step with the marks, so an in-tune voice comes out exactly L late
                synActive = true; nextSyn = (double) n;
                for (int k = markCount - 1; k >= 0; --k)
                {
                    const auto& m = marks[(size_t) ((markHead - 1 - k + (int) marks.size()) % (int) marks.size())];
                    if (m.pos + L >= (double) n) { nextSyn = m.pos + L; break; }
                }
            }
        }
        else
        {
            marking = false;
        }

        if (synActive)
        {
            int guard = 0;
            for (;;)
            {
                const double Tout = std::clamp (outPeriod, 8.0, (double) N / 16);
                const double H = std::max (T / formant, Tout);
                if (nextSyn - H > (double) n || ++guard > 16) break;
                placeGrain (nextSyn, H, Tout, formant);
            }
            // after the voice stops, keep going only until the output has caught up with the last cycle
            if (! voiced && (double) n - L > lastMark + 2 * T) synActive = false;
        }

        const size_t i = (size_t) (n & mask);
        const float w = wsum[i];
        const float wet = ola[i] / std::max (w, 1.0f);
        ola[i] = 0; wsum[i] = 0;
        coverage = w;
        ++n;
        return wet;
    }

    float dry() const { return in[(size_t) ((n - 1 - L) & mask)]; }   // input, delayed by the latency

    // The output period for a voice cycle of length T (samples).
    double periodFor (double T) const
    {
        const double lnT = std::log (std::clamp (T, 8.0, (double) N / 16));
        return std::exp ((1.0 - flatNow) * lnT + flatNow * lnCentre) * shiftRatio;
    }
    float lastCoverage() const { return coverage; }

private:
    struct Mark { double pos, T; };

    void addMark (double pos, double T)
    {
        marks[(size_t) markHead] = { pos, T };
        markHead = (markHead + 1) % (int) marks.size();
        markCount = std::min (markCount + 1, (int) marks.size());
    }

    void placeGrain (double s, double H, double Tout, double formant)
    {
        // The grain for this output cycle comes from where it sits in input time. Usually that falls between two
        // of the voice's cycles: the grain is then a blend of both, weighted by how close each is. (Picking just
        // the nearest one makes the output jump a whole cycle now and then, every time a cycle has to be repeated
        // or skipped to move the pitch; on a real voice, whose cycles all differ a little, that's a faint, regular
        // flutter.) Only cycles whose whole grain has already arrived can be used.
        const double want = s - L;
        const double latestIn = (double) n - 3;
        const double Hin = H * formant;
        int nearIdx = -1; double nearD = 1e300;
        int before = -1, after = -1;   // marks just before and just after 'want' (index 0 = newest)
        for (int k = 0; k < markCount; ++k)
        {
            const auto& m = mark (k);
            if (m.pos - Hin < (double) n - N + 8) break;
            const bool complete = m.pos + Hin <= latestIn;
            if (m.pos > want) { if (complete) after = k; continue; }
            before = k;
            if (complete)
            {
                const double d = want - m.pos;
                if (d < nearD) { nearD = d; nearIdx = k; }
            }
            break;
        }
        if (after >= 0 && std::abs (mark (after).pos - want) < nearD) { nearD = std::abs (mark (after).pos - want); nearIdx = after; }
        if (nearIdx < 0 || nearD >= 1.5 * std::max (Tout, 32.0)) { nextSyn = s + lastTout; return; }

        int ia = nearIdx, ib = nearIdx; double alpha = 0;
        if (before >= 0 && after >= 0 && after == before - 1)
        {
            const auto& ma = mark (before); const auto& mb = mark (after);
            const double span = mb.pos - ma.pos;
            if (span > 1.0 && span < 1.6 * std::max (ma.T, mb.T)) { ia = before; ib = after; alpha = std::clamp ((want - ma.pos) / span, 0.0, 1.0); }
        }
        const auto& ma = mark (ia); const auto& mb = mark (ib);
        const double T = (1.0 - alpha) * ma.T + alpha * mb.T;
        lastTout = Tout;
        H = std::max (T / formant, Tout);
        const int64_t j0 = std::max ((int64_t) std::ceil (s - H), n);
        const int64_t j1 = (int64_t) std::floor (s + H);
        const double invH = 1.0 / H;
        const float wa = (float) (1.0 - alpha), wb = (float) alpha;
        for (int64_t j = j0; j <= j1; ++j)
        {
            const double u = (double) j - s;
            const float win = (float) (0.5 + 0.5 * std::cos (kPi * u * invH));
            float v = wa * read (ma.pos + u * formant);
            if (wb > 0.0f) v += wb * read (mb.pos + u * formant);
            ola[(size_t) (j & mask)] += win * v;
            wsum[(size_t) (j & mask)] += win;
        }
        lastGrainAt = s;
        nextSyn = s + lastTout;
    }

    const Mark& mark (int k) const { return marks[(size_t) ((markHead - 1 - k + (int) marks.size()) % (int) marks.size())]; }

    // Length of the cycle that ends 'tau' after 'from', searched around 'centre' (samples).
    double findCycle (double from, double centre) const
    {
        const int64_t base = (int64_t) std::llround (from);
        const int W = (int) std::ceil (centre);
        const int stride = std::max (1, W / 360);
        const int lo = std::max (8, (int) std::floor (centre * 0.82)), hi = (int) std::ceil (centre * 1.22);
        if (hi + 2 >= N / 4 || base + hi > n) return centre;
        double best = -2, prev = 0, next = 0; int bestTau = -1;
        double e0 = 0;
        for (int j = 0; j < W; j += stride) { const float a = in[(size_t) ((base - W + j) & mask)]; e0 += (double) a * a; }
        auto corrAt = [&] (int tau)
        {
            double r = 0, e1 = 0;
            for (int j = 0; j < W; j += stride)
            {
                const float a = in[(size_t) ((base - W + j) & mask)], b = in[(size_t) ((base - W + j + tau) & mask)];
                r += (double) a * b; e1 += (double) b * b;
            }
            return r / std::sqrt (e0 * e1 + 1e-20);
        };
        std::array<double, 3> win3 { -2, -2, -2 };
        double c_m1 = corrAt (lo - 1), c0 = corrAt (lo);
        for (int tau = lo; tau <= hi; ++tau)
        {
            const double c1 = corrAt (tau + 1);
            if (c0 > best && c0 >= c_m1 && c0 >= c1) { best = c0; bestTau = tau; prev = c_m1; next = c1; }
            c_m1 = c0; c0 = c1;
        }
        (void) win3;
        if (bestTau < 0 || best < 0.5) return centre;
        const double den = prev - 2 * best + next;
        const double frac = std::abs (den) > 1e-12 ? std::clamp (0.5 * (prev - next) / den, -0.5, 0.5) : 0.0;
        return bestTau + frac;
    }

    float read (double p) const
    {
        const int64_t i = (int64_t) std::floor (p);
        const float f = (float) (p - (double) i);
        const float y0 = in[(size_t) ((i - 1) & mask)], y1 = in[(size_t) (i & mask)],
                    y2 = in[(size_t) ((i + 1) & mask)], y3 = in[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    double sr = 48000;
    int N = 1 << 16, mask = (1 << 16) - 1, L = 600;
    std::vector<float> in, ola, wsum;
    int64_t n = 0;
    std::array<Mark, 256> marks {};
    int markCount = 0, markHead = 0;
    bool marking = false, synActive = false;
    double lastMark = 0, lastMarkT = 100, nextSyn = 0, lastGrainAt = 0, lastTout = 100;
    float wetGain = 0, coverage = 0;
    double lnCentre = 5.0, flatNow = 0, shiftRatio = 1;
};

// ---------------------------------------------------------------- robot voice (channel vocoder)
// Your words shape a buzzing synth tone that plays the tuned pitch (the Daft Punk vocoder sound).
class Vocoder
{
public:
    static constexpr int kBands = 20;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int b = 0; b < kBands; ++b)
        {
            const double f = 140.0 * std::pow (7500.0 / 140.0, (double) b / (kBands - 1));
            const double q = 5.0;
            for (int s = 0; s < 2; ++s) { mod[b][s].bandPass (f, q, sr); car[b][s].bandPass (f, q, sr); }
            bandGain[b] = (float) std::sqrt (f / 1000.0) * 1.0f;   // tilt so it isn't dull
        }
        att = (float) (1 - std::exp (-1.0 / (0.003 * sr)));
        rel = (float) (1 - std::exp (-1.0 / (0.030 * sr)));
        agc = (float) (1 - std::exp (-1.0 / (0.15 * sr)));
        reset();
    }

    void reset()
    {
        for (int b = 0; b < kBands; ++b) { env[b] = 0; for (int s = 0; s < 2; ++s) { mod[b][s].reset(); car[b][s].reset(); } }
        ph1 = ph2 = 0; inPow = outPow = 1e-9f; noiseSeed = 22222u;
    }

    float process (float voice, double hz, bool voiced)
    {
        // carrier: two slightly detuned saws while singing, noise on consonants
        float c;
        const float noise = nextNoise();
        if (voiced && hz > 20)
        {
            const double dt1 = hz / sr, dt2 = hz * 1.004 / sr;
            c = 0.6f * saw (ph1, dt1) + 0.4f * saw (ph2, dt2);
            c += 0.08f * noise;
        }
        else c = noise * 0.7f;

        float out = 0;
        for (int b = 0; b < kBands; ++b)
        {
            const float m = mod[b][1].process (mod[b][0].process (voice));
            const float a = std::abs (m);
            env[b] += (a > env[b] ? att : rel) * (a - env[b]);
            const float cb = car[b][1].process (car[b][0].process (c));
            out += cb * env[b] * bandGain[b];
        }
        // keep the robot as loud as the voice
        inPow += agc * (voice * voice - inPow);
        outPow += agc * (out * out - outPow);
        const float g = std::clamp (std::sqrt (inPow / (outPow + 1e-12f)), 0.0f, 400.0f);
        return out * g;
    }

private:
    float saw (double& ph, double dt)
    {
        ph += dt; if (ph >= 1.0) ph -= 1.0;
        double v = 2.0 * ph - 1.0;
        // polyBLEP
        if (ph < dt) { const double t = ph / dt; v -= t + t - t * t - 1.0; }
        else if (ph > 1.0 - dt) { const double t = (ph - 1.0) / dt; v -= t * t + t + t + 1.0; }
        return (float) v;
    }
    float nextNoise() { noiseSeed = noiseSeed * 1664525u + 1013904223u; return (float) ((noiseSeed >> 9) * (1.0 / 4194304.0) - 1.0); }

    double sr = 48000;
    Biquad mod[kBands][2], car[kBands][2];
    float env[kBands] {}, bandGain[kBands] {};
    float att = 0, rel = 0, agc = 0, inPow = 1e-9f, outPow = 1e-9f;
    double ph1 = 0, ph2 = 0;
    uint32_t noiseSeed = 22222u;
};

// ---------------------------------------------------------------- key finding
// Krumhansl-Kessler key profiles, matched against how long each note was sung (and, if a beat
// is routed into the side input, how much of each note the beat has).
struct KeyGuess { int key = 0; bool minor = false; float confidence = 0; };

inline KeyGuess findKey (const std::array<double, 12>& weights)
{
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double min[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [&] (const double* prof, int key)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += weights[(size_t) i]; my += prof[(i - key + 12) % 12]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = weights[(size_t) i] - mx, y = prof[(i - key + 12) % 12] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return (sxx > 0 && syy > 0) ? sxy / std::sqrt (sxx * syy) : 0.0;
    };
    KeyGuess g; double best = -2, second = -2;
    for (int k = 0; k < 12; ++k)
        for (int mnr = 0; mnr < 2; ++mnr)
        {
            const double c = corr (mnr ? min : maj, k);
            // relative major/minor share the same notes, so they don't count as a rival
            if (c > best)
            {
                const bool relative = (mnr == 1 && ! g.minor && (k + 3) % 12 == g.key) || (mnr == 0 && g.minor && (g.key + 3) % 12 == k);
                if (! relative) second = best;
                best = c; g.key = k; g.minor = mnr == 1;
            }
            else if (c > second)
            {
                const bool relative = (mnr == 1 && ! g.minor && (k + 3) % 12 == g.key) || (mnr == 0 && g.minor && (g.key + 3) % 12 == k);
                if (! relative) second = c;
            }
        }
    g.confidence = (float) std::clamp ((best - second) * 4.0 + best * 0.5, 0.0, 1.0);
    return g;
}
} // namespace vt
