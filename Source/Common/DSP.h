#pragma once
// Small, dependency-free DSP building blocks shared by Stained Glass and Marble.
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <vector>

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

enum class Wave { Saw = 0, Square, Triangle, Sine, Pulse, Organ };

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
            case Wave::Pulse:   // thin 25% pulse: nasal, chiptune-bright
            {
                out = phase < 0.25f ? 1.0f : -0.333f;
                out += polyBlep (phase, dt) * 0.667f;
                float t2 = phase + 0.75f; if (t2 >= 1.0f) t2 -= 1.0f;
                out -= polyBlep (t2, dt) * 0.667f;
                break;
            }
            case Wave::Organ:   // sine with soft octave and twelfth: rounded, hollow
            {
                const float w = kTwoPi * phase;
                out = 0.62f * std::sin (w) + 0.3f * (dt < 0.2f ? std::sin (2.0f * w) : 0.0f)
                    + 0.18f * (dt < 0.13f ? std::sin (3.0f * w) : 0.0f);
                break;
            }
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
// Karplus-Strong plucked string: a tuned delay loop with a damping filter.
// The delay buffer is owned by the voice and sized in prepare().
struct PluckString
{
    std::vector<float> buf;
    int write = 0;
    float apState = 0.0f, apIn = 0.0f, lpPrev = 0.0f, dcX = 0.0f, dcY = 0.0f;
    float loopGain = 0.99f, damp = 0.3f, apCoef = 0.0f;
    int   intDelay = 100;
    // excitation
    int   exciteLeft = 0, exciteLen = 0, pickTap = 0;
    float exciteLp = 0.0f, exciteCoef = 0.5f, exciteAmp = 1.0f;
    std::vector<float> exciteHist;
    int exciteHistPos = 0;

    void prepare (int maxDelay)
    {
        buf.assign ((size_t) maxDelay + 4, 0.0f);
        exciteHist.assign ((size_t) maxDelay + 4, 0.0f);
        clear();
    }
    void clear()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        std::fill (exciteHist.begin(), exciteHist.end(), 0.0f);
        write = 0; apState = apIn = lpPrev = dcX = dcY = 0.0f; exciteLeft = 0; exciteHistPos = 0;
    }

    // hz: pitch. bright 0..1: pick and string brightness. sustainSec: time to fade by 60 dB.
    void tune (float hz, float bright, float sustainSec, float sr)
    {
        if (buf.empty()) return;
        damp = 0.5f - 0.47f * clampf (bright, 0.0f, 1.0f);           // two-tap loop filter weight
        const float period = clampf (sr / std::max (hz, 10.0f), 4.0f, (float) buf.size() - 3.0f);
        const float p = period - damp;                                  // filter adds 'damp' samples of delay
        intDelay = std::max (2, (int) std::floor (p - 0.1f));
        const float frac = p - (float) intDelay;                        // 0.1 .. 1.1
        apCoef = (1.0f - frac) / (1.0f + frac);
        loopGain = std::pow (10.0f, -3.0f / (std::max (0.05f, sustainSec) * sr / period));
    }

    // Start a pluck: a short burst of filtered noise, shaped by where on the string it was picked.
    void pluck (float bright, float pickPos, float amp, uint32_t seed, bool fresh)
    {
        if (buf.empty()) return;
        if (fresh) clear();
        exciteLen = std::max (8, intDelay);
        exciteLeft = exciteLen;
        exciteCoef = 0.08f + 0.9f * clampf (bright, 0.0f, 1.0f) * clampf (bright, 0.0f, 1.0f);
        exciteAmp = amp;
        pickTap = std::max (1, (int) (clampf (pickPos, 0.02f, 0.5f) * (float) intDelay));
        noise.seed (seed);
    }

    Noise noise;

    inline float next()
    {
        if (buf.empty()) return 0.0f;
        float in = 0.0f;
        if (exciteLeft > 0)
        {
            const float n = noise.next();
            exciteLp += exciteCoef * (n - exciteLp);
            const float env = (float) exciteLeft / (float) exciteLen;
            const float e = exciteLp * (0.6f + 0.4f * env) * exciteAmp;
            // comb at the pick point removes harmonics, like plucking nearer the middle
            const int hs = (int) exciteHist.size();
            int rp = exciteHistPos - pickTap; if (rp < 0) rp += hs;
            in = e - 0.9f * exciteHist[(size_t) rp];
            exciteHist[(size_t) exciteHistPos] = e;
            if (++exciteHistPos >= hs) exciteHistPos = 0;
            --exciteLeft;
        }
        const int size = (int) buf.size();
        int rp = write - intDelay; if (rp < 0) rp += size;
        const float d = buf[(size_t) rp];
        // first-order allpass for the fractional part of the delay
        const float ap = apCoef * d + apIn - apCoef * apState;
        apIn = d; apState = ap;
        // two-tap low pass: higher harmonics fade faster
        const float lp = (1.0f - damp) * ap + damp * lpPrev;
        lpPrev = ap;
        float fb = lp * loopGain;
        fb = std::abs (fb) > 1.5f ? 1.5f * (fb > 0 ? 1.0f : -1.0f) : fb;
        const float out = in + fb;     // output the newly written sample, so the pluck is heard at once
        buf[(size_t) write] = out;
        if (++write >= size) write = 0;
        // DC blocker on the output
        dcY = out - dcX + 0.995f * dcY; dcX = out;
        return dcY;
    }
};

// Octave-up pitch shifter (two crossfading taps) used by the shimmer reverb.
struct OctaveUp
{
    std::vector<float> buf;
    int write = 0;
    float phase = 0.0f;
    int window = 2048;

    void prepare (double sr)
    {
        window = std::max (256, (int) (sr * 0.045));
        buf.assign ((size_t) window * 2 + 8, 0.0f);
        write = 0; phase = 0.0f;
    }
    inline float tap (float delay) const
    {
        const int size = (int) buf.size();
        float rp = (float) write - delay;
        while (rp < 0) rp += (float) size;
        const int i0 = (int) rp, i1 = (i0 + 1) % size;
        const float f = rp - (float) i0;
        return buf[(size_t) i0] + f * (buf[(size_t) i1] - buf[(size_t) i0]);
    }
    inline float process (float x)
    {
        if (buf.empty()) return 0.0f;
        buf[(size_t) write] = x;
        // delay shrinks one sample per sample, so the read head runs at twice speed: one octave up
        const float w = (float) window;
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        const float y = tap (2.0f + w * (1.0f - phase)) * std::sin (kPi * phase)
                      + tap (2.0f + w * (1.0f - p2)) * std::sin (kPi * p2);
        phase += 1.0f / w; if (phase >= 1.0f) phase -= 1.0f;
        if (++write >= (int) buf.size()) write = 0;
        return y;
    }
};
} // namespace sg
