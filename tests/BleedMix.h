#pragma once
// A "real world" recording for the vocal tests: the clean vocal plus what a real take picks up,
//  - bleed of the backing track (chords, bass, kick and hats in the same key) leaking in, and
//  - echo: the room/reverb tail of the backing and the vocal's own echo trailing after each phrase.
// The bleed level is set against the sung parts of the vocal (for example -15 dB under the voice).
#include <cmath>
#include <cstdint>
#include <vector>
#include <random>
#include <algorithm>

namespace bleedmix
{
constexpr double kPi = 3.14159265358979323846;

struct OnePole { double a = 0, y = 0; void lp (double fc, double sr) { a = 1.0 - std::exp (-2 * kPi * fc / sr); } double process (double x) { y += a * (x - y); return y; } };

inline double hz (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }

// Backing track in C major: I - vi - IV - V, two seconds each, looped.
inline std::vector<float> backing (size_t n, double sr, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    const int chords[4][3] = { { 60, 64, 67 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
    const int bass[4] = { 36, 33, 29, 31 };
    std::vector<float> y (n, 0.0f);
    double ph[3] = { 0, 0.3, 0.6 }, bph = 0, kickPh = 0;
    OnePole lpPad1, lpPad2, lpBass1, lpBass2, hatHp;
    lpPad1.lp (1800, sr); lpPad2.lp (1800, sr); lpBass1.lp (260, sr); lpBass2.lp (260, sr); hatHp.lp (6000, sr);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        const int c = (int) std::fmod (t / 2.0, 4.0);
        double pad = 0;
        for (int k = 0; k < 3; ++k)
        {
            ph[k] = std::fmod (ph[k] + hz (chords[c][k]) * (1.0 + 0.002 * k) / sr, 1.0);
            pad += 2.0 * ph[k] - 1.0;
        }
        pad = lpPad2.process (lpPad1.process (pad)) * 0.25;
        bph = std::fmod (bph + hz (bass[c]) / sr, 1.0);
        const double beat = std::fmod (t, 0.5);
        const double bassEnv = std::exp (-beat / 0.35);
        const double b = lpBass2.process (lpBass1.process (2.0 * bph - 1.0)) * 0.9 * (0.4 + 0.6 * bassEnv);
        double kick = 0;
        if (beat < 0.25)
        {
            const double f = 50.0 + 90.0 * std::exp (-beat / 0.02);
            kickPh += f / sr;
            kick = std::sin (2 * kPi * kickPh) * std::exp (-beat / 0.12) * 0.9;
        }
        else kickPh = 0;
        const double off = std::fmod (t + 0.25, 0.5);
        const double nz = gauss (rng);
        const double hat = off < 0.05 ? (nz - hatHp.process (nz)) * std::exp (-off / 0.012) * 0.15 : (hatHp.process (nz), 0.0);
        y[i] = (float) (pad + b + kick + hat);
    }
    return y;
}

// Small room plus a slap echo (feedback delay), like a speaker heard through the vocal mic. Returns dry*(1-wet) + wet*tail.
inline std::vector<float> room (const std::vector<float>& x, double sr, double echoSec, double fb, double wet)
{
    const double combSec[4] = { 0.0297, 0.0371, 0.0411, 0.0437 };
    std::vector<std::vector<float>> comb (4);
    std::vector<size_t> ci (4, 0);
    for (int k = 0; k < 4; ++k) comb[(size_t) k].assign ((size_t) (combSec[k] * sr), 0.0f);
    const size_t dl = (size_t) (echoSec * sr);
    std::vector<float> echo (dl, 0.0f); size_t ei = 0;
    OnePole damp; damp.lp (3500, sr);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        double rv = 0;
        for (int k = 0; k < 4; ++k)
        {
            auto& c = comb[(size_t) k];
            const double o = c[ci[(size_t) k]];
            c[ci[(size_t) k]] = (float) (x[i] + 0.78 * o);
            ci[(size_t) k] = (ci[(size_t) k] + 1) % c.size();
            rv += o;
        }
        const double e = echo[ei];
        echo[ei] = (float) damp.process (x[i] + rv * 0.1 + fb * e);
        ei = (ei + 1) % dl;
        y[i] = (float) (x[i] * (1.0 - wet) + wet * (0.05 * rv + e));
    }
    return y;
}

// The vocal with backing bleed 'bleedDb' under it and its own echo/room tail 'echoDb' under it
// (both as RMS over the sung parts). sungMask marks where the singer is singing.
inline std::vector<float> realWorld (const std::vector<float>& vocal, const std::vector<bool>& sungMask, double sr,
                                     double bleedDb, double echoDb = -12.0, unsigned seed = 5u)
{
    const auto bg = room (backing (vocal.size(), sr, seed), sr, 0.27, 0.35, 0.5);
    const auto tail = room (vocal, sr, 0.32, 0.3, 1.0);   // the voice's own echo and room, no dry
    auto level = [&] (const std::vector<float>& s)
    {
        double e = 0; size_t c = 0;
        for (size_t i = 0; i < s.size(); ++i) if (sungMask[i]) { e += (double) s[i] * s[i]; ++c; }
        return c > 0 ? std::sqrt (e / (double) c) : 0.0;
    };
    const double lv = level (vocal), lb = level (bg), lt = level (tail);
    const double gb = lb > 0 ? lv / lb * std::pow (10.0, bleedDb / 20.0) : 0.0;
    const double gt = lt > 0 ? lv / lt * std::pow (10.0, echoDb / 20.0) : 0.0;
    std::vector<float> y (vocal.size());
    float peak = 0;
    for (size_t i = 0; i < y.size(); ++i) { y[i] = (float) (vocal[i] + gt * tail[i] + gb * bg[i]); peak = std::max (peak, std::abs (y[i])); }
    if (peak > 0.9f) for (auto& s : y) s *= 0.9f / peak;
    return y;
}
} // namespace bleedmix
