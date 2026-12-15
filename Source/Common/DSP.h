#pragma once
// Small, dependency-free DSP building blocks shared by Stained Glass and Marble.
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace sg
{
constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf (float v, float lo, float hi) { return std::min (hi, std::max (lo, v)); }
inline float semisToRatio (float s) { return std::exp2 (s / 12.0f); }
inline float midiToHz (float note) { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

// Fast white noise (xorshift32), output in [-1, 1).
struct Noise
{
    uint32_t state = 0x9E3779B9u;
    void seed (uint32_t s) { state = s ? s : 0x9E3779B9u; }
    inline float next()
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (float) (int32_t) state * (1.0f / 2147483648.0f);
    }
    inline float uni() { return 0.5f * (next() + 1.0f); }
};

// PolyBLEP band-limited step correction.
inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt;               return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt;   return t * t + t + t + 1.0f; }
    return 0.0f;
}

enum class Wave { Saw = 0, Square, Triangle, Sine };

struct Osc
{
    float phase = 0.0f;

    inline float next (Wave w, float dt) { return nextPM (w, dt, 0.0f); }

    // pm is a phase offset in cycles (used for FM growl). The band-limiting is approximate
    // while pm moves fast, which is part of the gritty character.
    inline float nextPM (Wave w, float dt, float pm)
    {
        float t = phase;
        if (pm != 0.0f) { t += pm; t -= std::floor (t); }
        const float out = shape (w, t, dt);
        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;
        return out;
    }

    static inline float shape (Wave w, float phase, float dt)
    {
        float out = 0.0f;
        switch (w)
        {
            case Wave::Saw:
                out = 2.0f * phase - 1.0f - polyBlep (phase, dt);
                break;
            case Wave::Square:
            {
                out = phase < 0.5f ? 1.0f : -1.0f;
                out += polyBlep (phase, dt);
                float t2 = phase + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
                out -= polyBlep (t2, dt);
                break;
            }
            case Wave::Triangle:
                out = 4.0f * std::abs (phase - 0.5f) - 1.0f;
                break;
            case Wave::Sine:
                out = std::sin (kTwoPi * phase);
                break;
        }
        return out;
    }
};

// Zero-delay-feedback state variable filter (Zavalishin TPT form).
struct SVF
{
    float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 2;

    void reset() { ic1 = ic2 = 0; }

    void set (float cutoffHz, float resonance01, float sampleRate)
    {
        const float fc = clampf (cutoffHz, 16.0f, sampleRate * 0.45f);
        const float g  = std::tan (kPi * fc / sampleRate);
        k  = 2.0f - 1.94f * clampf (resonance01, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    // mode 0 = low pass, 1 = band pass, 2 = high pass, 3 = notch
    inline float process (float v0, int mode)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        if (mode == 0) return v2;
        if (mode == 1) return v1 * k;
        if (mode == 3) return v0 - k * v1;
        return v0 - k * v1 - v2;
    }
};

// Attack is linear; decay and release are exponential (snappier plucks).
struct Envelope
{
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    Stage stage = Idle;
    float level = 0, attackInc = 1, decayCoef = 0, releaseCoef = 0, sustain = 1;

    void setParams (float a, float d, float s, float r, float sr)
    {
        attackInc   = 1.0f / std::max (1.0f, a * sr);
        decayCoef   = std::exp (-4.6f / std::max (1.0f, d * sr));
        releaseCoef = std::exp (-4.6f / std::max (1.0f, r * sr));
        sustain     = clampf (s, 0.0f, 1.0f);
    }
    void noteOn()  { stage = Attack; }
    void noteOff() { if (stage != Idle) stage = Release; }
    void kill()    { stage = Idle; level = 0; }
    bool isActive() const { return stage != Idle; }

    inline float next()
    {
        switch (stage)
        {
            case Attack:
                level += attackInc;
                if (level >= 1.0f) { level = 1.0f; stage = Decay; }
                break;
            case Decay:
                level = sustain + (level - sustain) * decayCoef;
                if (level - sustain < 1.0e-4f) { level = sustain; stage = Sustain; }
                break;
            case Sustain:
                level = sustain;
                if (sustain <= 0.0f) stage = Idle;
                break;
            case Release:
                level *= releaseCoef;
                if (level < 1.0e-4f) { level = 0; stage = Idle; }
                break;
            case Idle: default:
                level = 0;
                break;
        }
        return level;
    }
};

// RBJ biquad, transposed direct form II.
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    void design (int type, float f, float q, float sr) // 0 LP, 1 BP, 2 HP
    {
        f = clampf (f, 10.0f, sr * 0.45f);
        const float w = kTwoPi * f / sr, cw = std::cos (w), sw = std::sin (w);
        const float alpha = sw / (2.0f * std::max (0.05f, q));
        float nb0, nb1, nb2;
        if (type == 0)      { nb0 = (1 - cw) * 0.5f; nb1 = 1 - cw;    nb2 = nb0; }
        else if (type == 1) { nb0 = alpha;           nb1 = 0;         nb2 = -alpha; }
        else                { nb0 = (1 + cw) * 0.5f; nb1 = -(1 + cw); nb2 = nb0; }
        const float a0 = 1 + alpha;
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0;
        a1 = (-2 * cw) / a0; a2 = (1 - alpha) / a0;
    }

    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Shared musical clock: follows the host when it plays, free-runs otherwise.
struct Clock
{
    double internalPpq = 0.0;
    double bpm = 120.0;
    double blockStartPpq = 0.0;
    bool   hostPlaying = false;

    double ppqAt (int sampleOffset, double sampleRate) const
    {
        return blockStartPpq + (double) sampleOffset * bpm / (60.0 * sampleRate);
    }
};
} // namespace sg
