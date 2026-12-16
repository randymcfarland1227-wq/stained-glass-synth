// Sound check for the Synths sounds: measures what each sound does in a track.
//  - Loudness, how much of the energy sits in the low end, and spectral brightness, per sound and per type,
//    so bass sounds and the other synths stay clearly apart.
//  - For bass sounds: a bass line written the way piano-roll and MIDI tools write them (notes a little
//    shorter than the grid, uneven velocities, repeated notes, octave jumps). It measures how far the level
//    drops between notes and how much it jumps from note to note.
// Usage: SoundCheck [--csv]   Exit code 1 when a bass sound chops between notes or jumps in level.
#include "Synth/SynthProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <iostream>
#include <map>

namespace
{
struct TestPlayHead : juce::AudioPlayHead
{
    double bpm = 140.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (true);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

struct Note { int pitch; double beat, len; float vel; };

juce::AudioBuffer<float> render (sg::StainedGlassProcessor& proc, const std::vector<Note>& notes, double seconds,
                                 double sr = 48000.0, double bpm = 140.0)
{
    struct Ev { double beat; juce::MidiMessage m; };
    std::vector<Ev> ev;
    for (auto& n : notes)
    {
        ev.push_back ({ n.beat, juce::MidiMessage::noteOn (1, n.pitch, n.vel) });
        ev.push_back ({ n.beat + n.len, juce::MidiMessage::noteOff (1, n.pitch) });
    }
    std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
    TestPlayHead ph; ph.bpm = bpm;
    proc.setPlayHead (&ph);
    const int block = 256;
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total);
    const double spb = sr * 60.0 / bpm;
    int pos = 0; size_t e = 0;
    while (pos < total)
    {
        const int n = std::min (block, total - pos);
        juce::AudioBuffer<float> buf (2, n);
        juce::MidiBuffer midi;
        while (e < ev.size() && ev[e].beat * spb < pos + n)
        {
            midi.addEvent (ev[e].m, juce::jlimit (0, n - 1, (int) (ev[e].beat * spb) - pos));
            ++e;
        }
        ph.ppq = pos / spb;
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, n);
        pos += n;
    }
    proc.releaseResources();
    return out;
}

float db (double x) { return (float) (10.0 * std::log10 (std::max (1.0e-12, x))); }

// Loudness (rough K-weighting: high-pass at 60 Hz and +4 dB shelf above 2 kHz), low-end share
// (energy below 150 Hz) and spectral centroid in Hz.
struct Profile { float loud = -100, lowShare = 0, centroid = 0, sideLow = 0; };
Profile profile (const juce::AudioBuffer<float>& b, int start, int len, double sr = 48000.0)
{
    Profile p;
    constexpr int order = 13, N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win (N), data (2 * N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (sg::kTwoPi * (float) i / (float) N);
    std::vector<double> mag (N / 2 + 1, 0.0), side (N / 2 + 1, 0.0);
    for (int off = start; off + N <= start + len; off += N / 2)
        for (int which = 0; which < 2; ++which)   // 0 = mid, 1 = side
        {
            for (int i = 0; i < N; ++i)
            {
                const float l = b.getSample (0, off + i), r = b.getSample (1, off + i);
                data[(size_t) i] = (which == 0 ? 0.5f * (l + r) : 0.5f * (l - r)) * win[(size_t) i];
            }
            std::fill (data.begin() + N, data.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (data.data());
            for (int k = 0; k <= N / 2; ++k)
                (which == 0 ? mag : side)[(size_t) k] += (double) data[(size_t) k] * data[(size_t) k];
        }
    double tot = 0, low = 0, cen = 0, k = 0, sideLowE = 0;
    for (int i = 1; i <= N / 2; ++i)
    {
        const double f = i * sr / N;
        const double e = mag[(size_t) i] + side[(size_t) i];
        double w = f < 60.0 ? std::pow (f / 60.0, 4.0) : 1.0;
        if (f > 2000.0) w *= 2.5;
        tot += e; k += e * w; cen += e * f;
        if (f < 150.0) { low += e; sideLowE += side[(size_t) i]; }
    }
    // Scale the weighted energy to a mean-square level comparable with plain RMS.
    const int frames = std::max (1, (len - N) / (N / 2) + 1);
    const double ms = k / ((double) frames * (double) N * 0.375 * (double) N / 2.0);
    p.loud = db (ms);
    p.lowShare = tot > 0 ? (float) (low / tot) : 0.0f;
    p.centroid = tot > 0 ? (float) (cen / tot) : 0.0f;
    p.sideLow = low > 0 ? (float) (sideLowE / low) : 0.0f;
    return p;
}

// A two-bar bass line the way MIDI tools write it: grid notes cut a little short, uneven
// velocities, a repeated note, an octave jump and a held note.
std::vector<Note> bassLine()
{
    std::vector<Note> v;
    auto add = [&] (int p, double b, double steps, float vel) { v.push_back ({ p, b, steps * 0.25 * 0.86, vel }); };
    const int r = 33;   // A1 (A0 in some DAWs): typical for a sub line
    add (r, 0.0, 2, 0.9f);  add (r, 0.5, 1, 0.62f); add (r, 0.75, 1, 0.78f); add (r + 12, 1.0, 2, 0.95f);
    add (r + 10, 1.5, 2, 0.7f); add (r + 7, 2.0, 2, 0.85f); add (r + 7, 2.5, 1, 0.6f); add (r + 5, 2.75, 1, 0.74f);
    add (r + 3, 3.0, 4, 0.9f);
    add (r - 2, 4.0, 2, 0.95f); add (r - 2, 4.5, 2, 0.66f); add (r + 5, 5.0, 2, 0.82f); add (r + 3, 5.5, 2, 0.7f);
    add (r, 6.0, 3, 1.0f); add (r + 12, 6.75, 1, 0.58f); add (r + 10, 7.0, 4, 0.88f);
    return v;
}

struct JoinStats { float worstDip = 0, meanDip = 0, spread = 0; };
JoinStats joins (const juce::AudioBuffer<float>& b, const std::vector<Note>& notes, double bpm = 140.0, double sr = 48000.0)
{
    // 25 ms windows (longer than one cycle of a low bass note, so the wave itself doesn't read as a dip), 4 ms apart
    const int hop = (int) (0.004 * sr), win = (int) (0.025 * sr);
    std::vector<float> env;
    for (int i = 0; i + win <= b.getNumSamples(); i += hop)
    {
        double s = 0;
        for (int j = 0; j < win; ++j) { const float m = 0.5f * (b.getSample (0, i + j) + b.getSample (1, i + j)); s += m * m; }
        env.push_back (db (s / win));
    }
    auto frame0 = [&] (double beat) { return beat * sr * 60.0 / bpm / hop - 0.5 * win / hop; };
    const double spb = sr * 60.0 / bpm;
    juce::ignoreUnused (spb);
    auto frame = [&] (double beat) { return juce::jlimit (0, (int) env.size() - 1, (int) frame0 (beat)); };
    // Level of each note: median of the frames in its middle half.
    std::vector<float> lv;
    for (auto& n : notes)
    {
        std::vector<float> f;
        for (int k = frame (n.beat + n.len * 0.25); k <= frame (n.beat + n.len * 0.75); ++k) f.push_back (env[(size_t) k]);
        std::sort (f.begin(), f.end());
        lv.push_back (f.empty() ? -100.0f : f[f.size() / 2]);
    }
    JoinStats js;
    double mean = 0, sq = 0;
    for (float x : lv) mean += x;
    mean /= (double) lv.size();
    for (float x : lv) sq += (x - mean) * (x - mean);
    js.spread = (float) std::sqrt (sq / (double) lv.size());
    double sum = 0; int cnt = 0;
    for (size_t k = 0; k + 1 < notes.size(); ++k)
    {
        const auto& a = notes[k];
        const auto& c = notes[k + 1];
        float lo = 1000.0f;
        for (int f = frame (a.beat + a.len * 0.8); f <= frame (c.beat + 0.012 * 140.0 / 60.0); ++f) lo = std::min (lo, env[(size_t) f]);
        const float dip = std::min (lv[k], lv[k + 1]) - lo;
        js.worstDip = std::max (js.worstDip, dip);
        sum += dip; ++cnt;
    }
    js.meanDip = cnt ? (float) (sum / cnt) : 0.0f;
    return js;
}
} // namespace

// Character fingerprint of a bass sound playing the test line, used to check that no two basses sound alike:
// the shape of the spectrum (11 bands), how much each note "plucks" (first 40 ms against the rest of the note),
// and how much the tone moves over time (wobble, filter sweeps, talking filters).
std::vector<float> fingerprint (const juce::AudioBuffer<float>& b, const std::vector<Note>& notes, double bpm = 140.0, double sr = 48000.0)
{
    constexpr int order = 11, N = 1 << order;
    juce::dsp::FFT fft (order);
    const float edges[] { 30, 55, 90, 150, 250, 400, 650, 1000, 1600, 2600, 4200, 9000 };
    std::vector<double> band (11, 0.0);
    std::vector<float> cents;
    std::vector<float> data (2 * N);
    const float* L = b.getReadPointer (0);
    const float* R = b.getReadPointer (1);
    for (int off = 0; off + N <= b.getNumSamples(); off += N / 2)
    {
        for (int i = 0; i < N; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos (sg::kTwoPi * (float) i / (float) N);
            data[(size_t) i] = 0.5f * (L[off + i] + R[off + i]) * w;
        }
        std::fill (data.begin() + N, data.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (data.data());
        double e = 0, c = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = k * sr / N, m2 = (double) data[(size_t) k] * data[(size_t) k];
            for (int j = 0; j < 11; ++j) if (f >= edges[j] && f < edges[j + 1]) band[(size_t) j] += m2;
            e += m2; c += m2 * f;
        }
        if (e > 1e-9) cents.push_back ((float) std::log2 (c / e));
    }
    double tot = 0; for (double x : band) tot += x;
    std::vector<float> v;
    for (double x : band) v.push_back (db (x / std::max (1e-12, tot)) / 6.0f);
    // pluck: energy of the first 40 ms of each note against the next 160 ms
    double pl = 0; int cnt = 0;
    const double spb = sr * 60.0 / bpm;
    for (auto& n : notes)
    {
        const int s0 = (int) (n.beat * spb), a = (int) (0.04 * sr), d = (int) (0.16 * sr);
        if (s0 + a + d >= b.getNumSamples()) continue;
        double e1 = 0, e2 = 0;
        for (int i = 0; i < a; ++i) e1 += L[s0 + i] * L[s0 + i];
        for (int i = a; i < a + d; ++i) e2 += L[s0 + i] * L[s0 + i];
        pl += db ((e1 / a) / std::max (1e-12, e2 / d)); ++cnt;
    }
    v.push_back ((float) (cnt ? pl / cnt : 0) / 3.0f);
    // movement: spread of the spectral centre over time, in octaves
    float mean = 0; for (float c : cents) mean += c; mean /= std::max<size_t> (1, cents.size());
    float var = 0; for (float c : cents) var += (c - mean) * (c - mean); var /= std::max<size_t> (1, cents.size());
    v.push_back (std::sqrt (var) * 4.0f);
    // flutter: fast changes in the mids (wobbles, chops, growls), from 5 ms level steps of a 200 Hz to 2 kHz band
    {
        juce::IIRFilter hp, lp;
        hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 200.0));
        lp.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 2000.0));
        const int hop = (int) (0.005 * sr);
        float prev = 0, acc = 0; int nn = 0;
        for (int off = 0; off + hop <= b.getNumSamples(); off += hop)
        {
            double e = 0;
            for (int i = 0; i < hop; ++i) { const float x = lp.processSingleSampleRaw (hp.processSingleSampleRaw (L[off + i])); e += x * x; }
            const float d = db (e / hop + 1e-9);
            if (off > 0 && d > -70.0f) { acc += std::abs (d - prev); ++nn; }
            prev = d;
        }
        v.push_back ((nn ? acc / (float) nn : 0.0f) / 1.5f);
    }
    return v;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const bool csv = argc > 1 && juce::String (argv[1]) == "--csv";
    int fails = 0;
    sg::StainedGlassProcessor synth;
    const auto& info = sg::StainedGlassProcessor::presetInfo();
    std::map<juce::String, std::vector<Profile>> byCat;
    std::vector<std::pair<juce::String, std::vector<float>>> bassPrints;
    if (csv) std::cout << "name,category,loud_db,low_share,centroid_hz,side_low,worst_dip_db,mean_dip_db,note_spread_db\n";
    for (int p = 0; p < synth.getNumPrograms(); ++p)
    {
        synth.setCurrentProgram (p);
        const auto& pi = info[(size_t) p];
        const auto cat = pi.category;
        const bool bassRole = cat == "Bass" || pi.name.contains ("Bass Guitar");
        std::vector<Note> notes;
        double secs = 5.0;
        if (bassRole)
        {
            notes = bassLine();
            if (cat == "Guitar") for (auto& n : notes) n.pitch += 7;
        }
        else if (synth.apvts.getRawParameterValue ("mono")->load() > 0.5f || cat == "Lead")
        {
            const int line[] { 67, 70, 72, 74, 72, 70, 67, 65 };
            for (int i = 0; i < 8; ++i) notes.push_back ({ line[i], i * 0.5, 0.45, 0.85f });
        }
        else if (cat == "Pluck" || cat == "Arp" || cat == "Keys" || cat == "Guitar")
        {
            for (int bar = 0; bar < 2; ++bar)
                for (int n : { 57, 60, 64, 67 }) notes.push_back ({ n, bar * 2.0, cat == "Pluck" ? 0.4 : 1.8, 0.85f });
            for (int i = 0; i < 8; ++i) notes.push_back ({ 64 + (i % 4) * 3, 4.0 + i * 0.25, 0.2, 0.8f });
        }
        else
            for (int n : { 53, 57, 60, 64, 67 }) notes.push_back ({ n, 0.0, 6.0, 0.85f });
        auto buf = render (synth, notes, secs);
        const auto pr = profile (buf, 4800, (int) (48000 * 3.6));
        byCat[bassRole ? juce::String ("Bass*") : cat].push_back (pr);
        JoinStats js;
        if (bassRole && cat == "Bass") bassPrints.push_back ({ pi.name, fingerprint (buf, notes) });
        if (bassRole)
        {
            js = joins (buf, notes);
            const bool wobbles = synth.apvts.getRawParameterValue ("lfo_cutoff")->load() > 0.25f
                              || synth.apvts.getRawParameterValue ("lfo_volume")->load() > 0.2f
                              || synth.apvts.getRawParameterValue ("lfo_fm")->load() > 0.15f
                              || synth.apvts.getRawParameterValue ("amp_sustain")->load() < 0.6f
                              || synth.apvts.getRawParameterValue ("string_level")->load() > 0.1f;
            if (! wobbles && js.worstDip > 9.0f) { ++fails; if (! csv) std::cout << "  CHOPPY: " << pi.name << "\n"; }
            if (! wobbles && js.spread > 2.5f) { ++fails; if (! csv) std::cout << "  UNEVEN: " << pi.name << "\n"; }
        }
        if (csv)
            std::cout << pi.name << "," << cat << "," << pr.loud << "," << pr.lowShare << "," << pr.centroid << "," << pr.sideLow
                      << "," << js.worstDip << "," << js.meanDip << "," << js.spread << "\n";
        else
            std::cout << "  " << pi.name.paddedRight (' ', 26) << cat.paddedRight (' ', 13)
                      << " loud " << juce::String (pr.loud, 1).paddedLeft (' ', 6)
                      << "  low " << juce::String (pr.lowShare * 100.0f, 0).paddedLeft (' ', 3) << "%"
                      << "  bright " << juce::String (pr.centroid, 0).paddedLeft (' ', 5) << " Hz"
                      << (bassRole ? "  dip " + juce::String (js.worstDip, 1) + "/" + juce::String (js.meanDip, 1)
                                     + " dB  spread " + juce::String (js.spread, 1) + " dB" : juce::String())
                      << "\n";
    }
    if (! csv)
    {
        std::cout << "== By type (average)\n";
        for (auto& [c, v] : byCat)
        {
            Profile a; a.loud = 0;
            for (auto& x : v) { a.loud += x.loud; a.lowShare += x.lowShare; a.centroid += x.centroid; }
            const float n = (float) v.size();
            std::cout << "  " << c.paddedRight (' ', 14) << " loud " << juce::String (a.loud / n, 1) << "  low "
                      << juce::String (a.lowShare / n * 100.0f, 0) << "%  bright " << juce::String (a.centroid / n, 0) << " Hz\n";
        }
        // How different each bass is from its closest neighbour. Below 1.0 two basses would be hard to tell apart.
        std::cout << "== Bass character: closest other bass (distance; under 1.0 = too similar)\n";
        for (size_t a = 0; a < bassPrints.size(); ++a)
        {
            float best = 1e9f; size_t bi = a;
            for (size_t c = 0; c < bassPrints.size(); ++c)
            {
                if (c == a) continue;
                float d = 0;
                for (size_t k = 0; k < bassPrints[a].second.size(); ++k)
                    d += (bassPrints[a].second[k] - bassPrints[c].second[k]) * (bassPrints[a].second[k] - bassPrints[c].second[k]);
                d = std::sqrt (d);
                if (d < best) { best = d; bi = c; }
            }
            std::cout << "  " << bassPrints[a].first.paddedRight (' ', 26) << " nearest " << bassPrints[bi].first.paddedRight (' ', 26)
                      << juce::String (best, 2) << (best < 1.0f ? "  TOO SIMILAR" : "") << "\n";
            if (best < 1.0f) ++fails;
        }
        std::cout << (fails == 0 ? "SOUND CHECK PASSED\n" : "SOUND CHECK FAILED: " + std::to_string (fails) + "\n");
    }
    return fails == 0 ? 0 : 1;
}
