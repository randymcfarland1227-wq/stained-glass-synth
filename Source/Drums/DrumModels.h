#pragma once
// Drum sound "models": each one is a recipe for the drum engine. A kit picks a model for every pad,
// so kits differ in the actual sound source, not only in knob settings.
// Only append to these lists: saved projects store the model by its position in its family.
#include <array>
#include <initializer_list>
#include <vector>

namespace sg
{
enum DrumFamily { FKick, FSnare, FClap, FRim, FHat, FCymbal, FTom, FPerc, kNumFamilies };

struct Recipe
{
    const char* name = "";
    int family = FKick;
    int classic = -1; // >= 0: the original version 1 sound for that pad

    // tonal body: up to 8 decaying partials with an optional pitch drop
    float f0 = 0, pAmt = 0, pTau = 0.02f, pAmt2 = 0, pTau2 = 0.003f;
    int nModes = 0;
    std::array<float, 8> ratio {}, mgain {}, tauRel {};
    float bodyTau = 0.3f, bodyGain = 0, bodyDrive = 1; int wave = 0; // 0 sine, 1 triangle, 2 square
    int bfType = -1; float bfFreq = 1000, bfQ = 0.7f;

    // noise and metal path (shared filters and envelope)
    float noiseGain = 0, metalGain = 0, metalSpread = 1;
    float nAttack = 0.0005f, nTau = 0.1f, nDelay = 0;
    int bursts = 1; float burstGap = 0.01f, burstTau = 0.004f, jitter = 0;
    int f1Type = -1; float f1Freq = 1000, f1Q = 0.7f;
    int f2Type = -1; float f2Freq = 1000, f2Q = 0.7f;

    // stick or beater click
    float clickGain = 0, clickTau = 0.003f, clickFreq = 4000;

    // finish
    float drive = 1, crushHz = 0, bits = 0, gain = 1, send = 0.2f, humanize = 0;

    Recipe (const char* n, int fam) : name (n), family (fam) {}
    Recipe& original (int drumSlot) { classic = drumSlot; return *this; }
    Recipe& tone (float freq, float tau, float g = 1, float driveAmt = 1, int waveform = 0)
    {
        f0 = freq; bodyTau = tau; bodyGain = g; bodyDrive = driveAmt; wave = waveform;
        if (nModes == 0) { nModes = 1; ratio[0] = 1; mgain[0] = 1; tauRel[0] = 1; }
        return *this;
    }
    Recipe& modes (std::initializer_list<float> r, std::initializer_list<float> g, std::initializer_list<float> tr)
    {
        nModes = 0;
        auto gi = g.begin(); auto ti = tr.begin();
        for (float x : r)
        {
            if (nModes >= 8) break;
            ratio[(size_t) nModes] = x;
            mgain[(size_t) nModes] = gi != g.end() ? *gi++ : 0.5f;
            tauRel[(size_t) nModes] = ti != tr.end() ? *ti++ : 1.0f;
            ++nModes;
        }
        return *this;
    }
    Recipe& pitch (float amt, float tau, float amt2 = 0, float tau2 = 0.003f) { pAmt = amt; pTau = tau; pAmt2 = amt2; pTau2 = tau2; return *this; }
    Recipe& bodyFilter (int type, float f, float q) { bfType = type; bfFreq = f; bfQ = q; return *this; }
    Recipe& noise (float g, float tau, float attack = 0.0005f, float delay = 0) { noiseGain = g; nTau = tau; nAttack = attack; nDelay = delay; return *this; }
    Recipe& metal (float g, float spread) { metalGain = g; metalSpread = spread; return *this; }
    Recipe& claps (int n, float gap, float btau, float jit) { bursts = n; burstGap = gap; burstTau = btau; jitter = jit; return *this; }
    Recipe& filt (int t1, float fr1, float q1, int t2 = -1, float fr2 = 1000, float q2 = 0.7f)
    { f1Type = t1; f1Freq = fr1; f1Q = q1; f2Type = t2; f2Freq = fr2; f2Q = q2; return *this; }
    Recipe& click (float g, float tau, float freq) { clickGain = g; clickTau = tau; clickFreq = freq; return *this; }
    Recipe& fx (float driveAmt, float crush = 0, float bitDepth = 0) { drive = driveAmt; crushHz = crush; bits = bitDepth; return *this; }
    Recipe& mix (float g, float sendAmt, float human = 0) { gain = g; send = sendAmt; humanize = human; return *this; }
};

// Filter type codes for the recipes (match Biquad::design).
constexpr int LP = 0, BP = 1, HP = 2;

const std::vector<Recipe>& drumModels();          // every model, all families
const std::vector<int>& familyModels (int family); // indices into drumModels(), in saved order
float modelNorm (int modelIndex);                   // level match factor (1 for the originals)
} // namespace sg
