// Harmonies sound test: sings synthetic vocals (a female and a male voice, with vibrato, scoops,
// different vowels, breaths and S/T sounds) through the plugin and checks that
//  - every interval lands on the right note of the key, for every sung note,
//  - harmonies come out as loud as the lead at 0 dB,
//  - the lead is delayed by exactly the reported latency (so Ableton lines it up),
//  - every preset is clean (no NaN, no runaway level) at 44.1, 48 and 96 kHz, mono and stereo,
//  - Find key finds the key, settings survive a save and reload, CPU use is low.
// Optional argument: a folder to write example renders to.
#include "Harmonies/HarmoniesProcessor.h"
#include "Harmonies/HarmoniesEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <random>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    if (! ok) { ++failures; std::cout << "  FAIL: " << what << "\n"; }
}

struct SungNote { int midi; double start, end; };
struct Vocal { std::vector<float> x; std::vector<SungNote> notes; double sr; };

// ---------------------------------------------------------------- a synthetic singer
struct Resonator
{
    double a1 = 0, a2 = 0, g = 0, y1 = 0, y2 = 0;
    void set (double f, double bw, double sr, double gain)
    {
        const double r = std::exp (-juce::MathConstants<double>::pi * bw / sr), th = 2 * juce::MathConstants<double>::pi * f / sr;
        a1 = 2 * r * std::cos (th); a2 = -r * r; g = (1 - r) * gain;
    }
    double process (double x) { const double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

Vocal sing (bool female, double sr, const std::vector<std::pair<int, double>>& melody, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    std::uniform_real_distribution<double> uni (0.0, 6.28);
    const double femaleF[5][4] = { { 850, 1220, 2810, 3800 }, { 600, 2200, 2900, 3900 }, { 330, 2700, 3200, 4100 },
                                   { 550, 920, 2700, 3700 }, { 400, 1000, 2700, 3700 } };
    const double maleF[5][4]   = { { 730, 1090, 2440, 3400 }, { 530, 1840, 2480, 3500 }, { 270, 2290, 3010, 3500 },
                                   { 570, 840, 2410, 3400 }, { 350, 900, 2300, 3300 } };
    const double bws[4] = { 80, 100, 140, 200 }, gains[4] = { 1.0, 0.6, 0.35, 0.2 };

    Vocal v; v.sr = sr;
    auto silence = [&] (double s) { v.x.insert (v.x.end(), (size_t) (s * sr), 0.0f); };
    auto noiseBurst = [&] (double dur, double amp, double cutoff, bool fadeBoth)
    {
        hm::Biquad hp; hp.design (hm::Biquad::HighPass, cutoff, 0.707, sr);
        const int n = (int) (dur * sr);
        for (int i = 0; i < n; ++i)
        {
            const double e = fadeBoth ? std::sin (juce::MathConstants<double>::pi * i / n) : std::exp (-i / (0.004 * sr));
            v.x.push_back ((float) (hp.process ((float) gauss (rng)) * e * amp));
        }
    };

    silence (0.3);
    for (size_t k = 0; k < melody.size(); ++k)
    {
        const int midi = melody[k].first; const double dur = melody[k].second;
        if (midi < 0) { silence (dur); continue; }
        if (k % 4 == 1) noiseBurst (0.09, 0.08, 4500, true);   // S
        if (k % 5 == 3) noiseBurst (0.02, 0.12, 2500, false);  // T
        Resonator res[4], br[4];
        const auto& F = (female ? femaleF : maleF)[k % 5];
        for (int i = 0; i < 4; ++i) { res[i].set (F[i], bws[i], sr, gains[i]); br[i].set (F[i], bws[i], sr, gains[i]); }
        const int n = (int) (dur * sr);
        const double vibPhase = uni (rng), scoop = (k % 3 == 0) ? 0.6 : 0.0;
        double phase = 0, prevG = 0, wander = 0;
        const size_t start = v.x.size();
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            wander += gauss (rng) * 0.008;
            double cents = -scoop * 100.0 * std::exp (-t / 0.06) + wander;
            cents += juce::jlimit (0.0, 1.0, (t - 0.25) / 0.2) * 28.0 * std::sin (2 * juce::MathConstants<double>::pi * 5.4 * t + vibPhase);
            const double f0 = 440.0 * std::pow (2.0, (midi - 69 + cents / 100.0) / 12.0);
            phase = std::fmod (phase + f0 / sr, 1.0);
            const double oq = 0.6;
            const double g = phase < oq * 0.66 ? 0.5 * (1 - std::cos (juce::MathConstants<double>::pi * phase / (oq * 0.66)))
                           : phase < oq ? std::cos (juce::MathConstants<double>::pi * (phase - oq * 0.66) / (oq * 0.68)) : 0.0;
            const double src = (g - prevG) * (sr / f0) * 0.05 * (1 + 0.06 * std::sin (2 * juce::MathConstants<double>::pi * 3.1 * t));
            prevG = g;
            const double nz = gauss (rng) * 0.006;
            double y = 0;
            for (int r = 0; r < 4; ++r) y += res[r].process (src) + br[r].process (nz);
            const double env = std::min (1.0, t / 0.04) * std::min (1.0, (dur - t) / 0.06);
            v.x.push_back ((float) (y * env));
        }
        v.notes.push_back ({ midi, (double) start / sr, (double) (start + (size_t) n) / sr });
        silence (0.06);
    }
    silence (0.4);
    float peak = 0; for (float s : v.x) peak = std::max (peak, std::abs (s));
    for (float& s : v.x) s *= 0.5f / peak;
    return v;
}

// ---------------------------------------------------------------- measuring
// Pitch of a short piece of output (YIN, 60 Hz to 2.6 kHz, with an octave check), in MIDI. 0 when unclear.
// The search is not limited to the expected note, so a harmony an octave off counts as wrong.
float measurePitch (const float* x, int n, double sr)
{
    const int tLo = (int) std::floor (sr / 2600.0), tHi = (int) std::ceil (sr / 60.0);
    const int W = (int) (sr * 0.025);
    if (n < W + tHi + 2) return 0;
    std::vector<double> dp ((size_t) tHi + 2, 1.0);
    double run = 0;
    for (int tau = 1; tau <= tHi + 1; ++tau)
    {
        double s = 0;
        for (int i = 0; i < W; ++i) { const double e = x[i] - x[i + tau]; s += e * e; }
        run += s; dp[(size_t) tau] = run > 0 ? s * tau / run : 1.0;
    }
    int best = -1;
    for (int tau = tLo; tau < tHi; ++tau)
        if (dp[(size_t) tau] < 0.15) { while (tau + 1 < tHi && dp[(size_t) tau + 1] < dp[(size_t) tau]) ++tau; best = tau; break; }
    if (best < 0) { best = tLo; for (int tau = tLo; tau < tHi; ++tau) if (dp[(size_t) tau] < dp[(size_t) best]) best = tau; }
    const int base = best; double bestD = dp[(size_t) base];
    for (int k = 2; k <= 3; ++k)
    {
        const int c = base * k, r = std::max (2, c / 30);
        if (c + r >= tHi) break;
        int cb = c; for (int t = c - r; t <= c + r; ++t) if (dp[(size_t) t] < dp[(size_t) cb]) cb = t;
        if (dp[(size_t) cb] < 0.5 * dp[(size_t) base] - 0.02 && dp[(size_t) cb] < bestD) { best = cb; bestD = dp[(size_t) cb]; }
    }
    if (dp[(size_t) best] > 0.35 || best <= tLo) return 0;
    const double a = dp[(size_t) best - 1], b = dp[(size_t) best], c = dp[(size_t) best + 1];
    const double den = a - 2 * b + c;
    const double tau = best + (std::abs (den) > 1e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0);
    return (float) (69.0 + 12.0 * std::log2 (sr / tau / 440.0));
}

// Median pitch over the steady middle of a note, in the output (which is delayed by the latency).
float notePitch (const std::vector<float>& y, double sr, const SungNote& nt, int latency)
{
    std::vector<float> got;
    const double a = nt.start + 0.15, b = nt.end - 0.08;
    for (double t = a; t + 0.04 < b; t += 0.02)
    {
        const int i0 = (int) (t * sr) + latency;
        if (i0 + (int) (sr * 0.06) >= (int) y.size()) break;
        const float m = measurePitch (y.data() + i0, (int) (sr * 0.06), sr);
        if (m > 0) got.push_back (m);
    }
    if (got.size() < 3) return 0;
    std::nth_element (got.begin(), got.begin() + (long) got.size() / 2, got.end());
    return got[got.size() / 2];
}

float rmsDb (const std::vector<float>& y, int a, int b)
{
    double s = 0; int c = 0;
    for (int i = std::max (0, a); i < std::min ((int) y.size(), b); ++i) { s += (double) y[(size_t) i] * y[(size_t) i]; ++c; }
    return 10.0f * std::log10 ((float) (s / std::max (1, c)) + 1.0e-12f);
}

// ---------------------------------------------------------------- driving the plugin
void setParam (HarmoniesProcessor& p, const juce::String& id, float v)
{
    auto* param = p.state.getParameter (id);
    jassert (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}

void onlyVoice1 (HarmoniesProcessor& p, int interval, float tune = 1.0f)
{
    for (int v = 0; v < 4; ++v)
    {
        setParam (p, HarmoniesProcessor::voiceId (v, "interval"), v == 0 ? (float) interval : 0.0f);
        setParam (p, HarmoniesProcessor::voiceId (v, "level"), 0.0f);
        setParam (p, HarmoniesProcessor::voiceId (v, "pan"), 0.0f);
        setParam (p, HarmoniesProcessor::voiceId (v, "tone"), 0.0f);
    }
    setParam (p, "tune", tune); setParam (p, "humanize", 0.0f); setParam (p, "consonants", 0.35f);
    setParam (p, "low_cut", 20.0f); setParam (p, "lead", -60.0f); setParam (p, "harmonies", 0.0f);
}

// Runs a mono signal through the plugin (stereo in/out by default) in uneven block sizes. Returns left (or mono) out.
std::vector<float> render (HarmoniesProcessor& p, const std::vector<float>& x, double sr, bool stereo = true,
                           std::vector<float>* rightOut = nullptr, unsigned blockSeed = 1)
{
    const int maxBlock = 512;
    const auto layout = stereo ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
    juce::AudioProcessor::BusesLayout bl; bl.inputBuses.add (layout); bl.outputBuses.add (layout);
    p.setBusesLayout (bl);
    p.setRateAndBufferSizeDetails (sr, maxBlock);
    p.prepareToPlay (sr, maxBlock);
    std::mt19937 rng (blockSeed);
    std::uniform_int_distribution<int> blk (1, maxBlock);
    std::vector<float> out (x.size(), 0.0f);
    if (rightOut) rightOut->assign (x.size(), 0.0f);
    juce::AudioBuffer<float> buf (stereo ? 2 : 1, maxBlock);
    juce::MidiBuffer midi;
    for (size_t pos = 0; pos < x.size();)
    {
        const int n = (int) std::min ((size_t) blk (rng), x.size() - pos);
        buf.setSize (stereo ? 2 : 1, n, false, false, true);
        for (int c = 0; c < buf.getNumChannels(); ++c) std::copy (x.begin() + (long) pos, x.begin() + (long) pos + n, buf.getWritePointer (c));
        p.processBlock (buf, midi);
        std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, out.begin() + (long) pos);
        if (rightOut && stereo) std::copy (buf.getReadPointer (1), buf.getReadPointer (1) + n, rightOut->begin() + (long) pos);
        pos += (size_t) n;
    }
    p.releaseResources();
    return out;
}

void writeWav (const juce::File& f, const std::vector<float>& l, const std::vector<float>& r, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (os == nullptr) return;
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24);
    if (auto w = wav.createWriterFor (os, opts))
    {
        juce::AudioBuffer<float> b (2, (int) l.size());
        std::copy (l.begin(), l.end(), b.getWritePointer (0));
        std::copy (r.begin(), r.end(), b.getWritePointer (1));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int intervalIndex (const char* name)
{
    const auto& list = hm::music::intervals();
    for (size_t i = 0; i < list.size(); ++i) if (juce::String (list[i].name) == name) return (int) i;
    jassertfalse; return 0;
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 4 && juce::String (argv[1]) == "--render")   // debug: HarmoniesTest --render in.wav out.wav interval
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (new juce::FileInputStream (juce::File (argv[2])), true));
        juce::AudioBuffer<float> b ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&b, 0, (int) rd->lengthInSamples, 0, true, true);
        std::vector<float> x (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
        HarmoniesProcessor p; onlyVoice1 (p, juce::String (argv[4]).getIntValue());
        const auto y = render (p, x, rd->sampleRate);
        writeWav (juce::File (argv[3]), x, y, rd->sampleRate);
        return 0;
    }
    const juce::File outDir = argc > 1 ? juce::File (argv[1]) : juce::File();
    if (outDir != juce::File()) outDir.createDirectory();

    // ------------------------------------------------ 1. interval maths
    std::cout << "Intervals in key\n";
    {
        using namespace hm::music;
        const int C = 0, A = 9;
        check (harmonyNote (60, intervalIndex ("3rd above"), C, Major) == 64, "C major: 3rd above C4 is E4");
        check (harmonyNote (62, intervalIndex ("3rd above"), C, Major) == 65, "C major: 3rd above D4 is F4 (minor 3rd, stays in key)");
        check (harmonyNote (60, intervalIndex ("5th above"), C, Major) == 67, "C major: 5th above C4 is G4");
        check (harmonyNote (71, intervalIndex ("5th above"), C, Major) == 77, "C major: 5th above B4 is F5 (in key)");
        check (harmonyNote (60, intervalIndex ("9th above"), C, Major) == 74, "C major: 9th above C4 is D5");
        check (harmonyNote (64, intervalIndex ("9th above"), C, Major) == 77, "C major: 9th above E4 is F5");
        check (harmonyNote (64, intervalIndex ("3rd below"), C, Major) == 60, "C major: 3rd below E4 is C4");
        check (harmonyNote (69, intervalIndex ("3rd above"), A, Minor) == 72, "A minor: 3rd above A4 is C5");
        check (harmonyNote (69, intervalIndex ("6th above"), A, Minor) == 77, "A minor: 6th above A4 is F5");
        check (harmonyNote (69, intervalIndex ("Octave above"), A, Minor) == 81, "octave above is 12 semitones");
        check (harmonyNote (69, intervalIndex ("Octave below"), A, Minor) == 57, "octave below is 12 semitones");
        check (harmonyNote (69, intervalIndex ("Double"), A, Minor) == 69, "double is the same note");
        check (harmonyNote (62, intervalIndex ("3rd above"), C, Fixed) == 66, "no key: 3rd above is always 4 semitones");
        check (harmonyNote (62, intervalIndex ("9th above"), C, Fixed) == 76, "no key: 9th above is always 14 semitones");
        check (harmonyNote (68, intervalIndex ("3rd above"), A, HarmonicMinor) == 71, "A harmonic minor: 3rd above G#4 is B4");
        // a note outside the key is first placed on the nearest key note
        check (nearestInScale (61.2f, C, Major) == 60 || nearestInScale (61.2f, C, Major) == 62, "C# placed on a C major note");
        int key = -1; bool minor = false; double conf = 0;
        double hist[12] {}; for (int s : { 0, 2, 4, 5, 7, 9, 11 }) hist[(s + 7) % 12] = (s == 0 || s == 7 || s == 4) ? 3.0 : 1.5;
        estimateKey (hist, key, minor, conf);
        check (key == 7 && ! minor, "key finder: G major profile gives G major");
    }

    // ------------------------------------------------ 2. buses, latency, lead timing
    std::cout << "Layouts, latency and lead timing\n";
    {
        HarmoniesProcessor p;
        juce::AudioProcessor::BusesLayout mono, stereo, monoToStereo, quad;
        mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
        stereo.inputBuses.add (juce::AudioChannelSet::stereo()); stereo.outputBuses.add (juce::AudioChannelSet::stereo());
        monoToStereo.inputBuses.add (juce::AudioChannelSet::mono()); monoToStereo.outputBuses.add (juce::AudioChannelSet::stereo());
        quad.inputBuses.add (juce::AudioChannelSet::quadraphonic()); quad.outputBuses.add (juce::AudioChannelSet::quadraphonic());
        check (p.checkBusesLayoutSupported (mono), "mono track supported");
        check (p.checkBusesLayoutSupported (stereo), "stereo track supported");
        check (p.checkBusesLayoutSupported (monoToStereo), "mono in, stereo out supported");
        check (! p.checkBusesLayoutSupported (quad), "quad not offered");

        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            onlyVoice1 (p, 0);
            setParam (p, "lead", 0.0f);
            std::vector<float> x ((size_t) (sr * 0.5), 0.0f);
            x[1000] = 1.0f;
            const auto y = render (p, x, sr);
            const int lat = p.getLatencySamples();
            int peakAt = 0; for (int i = 0; i < (int) y.size(); ++i) if (std::abs (y[(size_t) i]) > std::abs (y[(size_t) peakAt])) peakAt = i;
            check (peakAt == 1000 + lat && std::abs (y[(size_t) peakAt] - 1.0f) < 1e-4f,
                   "lead comes out exactly " + juce::String (lat) + " samples late at " + juce::String (sr) + " Hz (got " + juce::String (peakAt - 1000) + ")");
            std::cout << "  latency at " << sr << " Hz: " << lat << " samples (" << juce::String (1000.0 * lat / sr, 1) << " ms)\n";
            check (lat < sr * 0.05, "latency under 50 ms");
        }
    }

    // ------------------------------------------------ 3. every interval lands on the right note
    std::cout << "Harmony notes (synthetic sung vocals, every interval, every note)\n";
    const std::vector<std::pair<int, double>> femaleLine = { { 60, .55 }, { 62, .45 }, { 64, .5 }, { 65, .45 }, { 67, .7 }, { 69, .5 },
                                                             { 71, .45 }, { 72, .8 }, { -1, .2 }, { 74, .5 }, { 76, .6 }, { 79, .6 }, { 72, .7 } };
    const std::vector<std::pair<int, double>> maleLine = { { 48, .6 }, { 50, .5 }, { 52, .5 }, { 53, .5 }, { 55, .7 }, { 57, .5 },
                                                           { 59, .5 }, { 60, .8 }, { -1, .2 }, { 47, .6 }, { 45, .6 }, { 43, .7 } };
    {
        HarmoniesProcessor p;
        setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
        const char* intervalNames[] = { "Octave below", "6th below", "5th below", "4th below", "3rd below", "Double", "2nd above",
                                        "3rd above", "4th above", "5th above", "6th above", "7th above", "Octave above",
                                        "9th above", "10th above", "11th above", "12th above" };
        for (int who = 0; who < 2; ++who)
        {
            const double sr = who == 0 ? 48000.0 : 44100.0;
            const auto v = sing (who == 0, sr, who == 0 ? femaleLine : maleLine, 11u + (unsigned) who);
            int total = 0, right = 0; double worst = 0, sumAbs = 0;
            for (auto* name : intervalNames)
            {
                const int iv = intervalIndex (name);
                onlyVoice1 (p, iv, 1.0f);
                const auto y = render (p, v.x, sr);
                int ivRight = 0, ivTotal = 0;
                for (const auto& nt : v.notes)
                {
                    const int want = hm::music::harmonyNote (nt.midi, iv, 0, hm::music::Major);
                    if (want < 36 || want > 96) continue;
                    const float got = notePitch (y, sr, nt, p.getLatencySamples());
                    const double err = got > 0 ? std::abs (got - (float) want) * 100.0 : 999.0;
                    ++total; ++ivTotal;
                    if (err <= 35.0) { ++right; ++ivRight; sumAbs += err; worst = std::max (worst, err); }
                    else std::cout << "    at " << juce::String (nt.start, 2) << " s, " << (who == 0 ? "female " : "male ") << name << ": sung " << HarmoniesProcessor::noteName (nt.midi)
                                   << ", wanted " << HarmoniesProcessor::noteName (want) << ", got " << (got > 0 ? juce::String (got, 2) : juce::String ("no pitch")) << "\n";
                }
                if (ivRight != ivTotal && outDir != juce::File())
                    writeWav (outDir.getChildFile (juce::String ("missed - ") + (who == 0 ? "female " : "male ") + name + ".wav"), v.x, y, sr);
                check (ivRight == ivTotal, juce::String (who == 0 ? "female " : "male ") + name + ": " + juce::String (ivRight) + " of " + juce::String (ivTotal) + " notes right");
            }
            std::cout << "  " << (who == 0 ? "female" : "male") << " voice: " << right << " of " << total << " harmony notes right, average "
                      << juce::String (sumAbs / std::max (1, right), 1) << " cents off, worst " << juce::String (worst, 1) << " cents\n";
        }
    }

    // ------------------------------------------------ 4. harmony level matches the lead
    std::cout << "Level match\n";
    {
        HarmoniesProcessor p;
        const auto v = sing (true, 48000.0, femaleLine, 21u);
        for (auto* name : { "3rd above", "5th above", "9th above", "Octave above", "12th above", "Octave below", "3rd below" })
        {
            onlyVoice1 (p, intervalIndex (name));
            const auto y = render (p, v.x, 48000.0);
            const int lat = p.getLatencySamples();
            double worst = 0, sum = 0;
            for (const auto& nt : v.notes)
            {
                const int a = (int) ((nt.start + 0.15) * 48000.0), b = (int) ((nt.end - 0.08) * 48000.0);
                const float d = rmsDb (y, a + lat, b + lat) - rmsDb (v.x, a, b);
                worst = std::max (worst, (double) std::abs (d)); sum += std::abs (d);
                if (std::abs (d) > 3.0f) std::cout << "    note " << HarmoniesProcessor::noteName (nt.midi) << " at " << juce::String (nt.start, 2) << " s: " << juce::String (d, 1) << " dB\n";
            }
            if (outDir != juce::File()) writeWav (outDir.getChildFile (juce::String ("level - ") + name + ".wav"), v.x, y, 48000.0);
            const double avg = sum / (double) v.notes.size();
            std::cout << "  " << name << ": harmony on average " << juce::String (avg, 1) << " dB from the lead, worst note " << juce::String (worst, 1) << " dB\n";
            check (avg < 2.0 && worst < 6.0, juce::String (name) + " level follows the lead");
        }
    }

    // ------------------------------------------------ 5. every preset, every rate, mono and stereo
    std::cout << "Presets\n";
    {
        HarmoniesProcessor p;
        setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto v = sing (true, sr, femaleLine, 31u);
            for (int i = 0; i < p.getNumPrograms(); ++i)
            {
                p.setCurrentProgram (i);
                for (bool stereo : { true, false })
                {
                    std::vector<float> r;
                    const auto l = render (p, v.x, sr, stereo, &r, 5u + (unsigned) i);
                    bool finite = true; float peak = 0;
                    for (size_t k = 0; k < l.size(); ++k)
                    {
                        finite = finite && std::isfinite (l[k]) && (! stereo || std::isfinite (r[k]));
                        peak = std::max (peak, std::abs (l[k]));
                        if (stereo) peak = std::max (peak, std::abs (r[k]));
                    }
                    const juce::String what = p.getProgramName (i) + " at " + juce::String (sr) + (stereo ? " stereo" : " mono");
                    check (finite, what + ": no NaN or infinite values");
                    check (peak < 2.0f && peak > 0.2f, what + ": sensible level (peak " + juce::String (peak, 2) + ")");
                    if (stereo && (int) sr == 48000 && outDir != juce::File())
                        writeWav (outDir.getChildFile ("female - " + p.getProgramName (i) + ".wav"), l, r, sr);
                }
            }
        }
        if (outDir != juce::File())
        {
            const auto v = sing (true, 48000.0, femaleLine, 31u);
            writeWav (outDir.getChildFile ("female - dry.wav"), v.x, v.x, 48000.0);
            const auto m = sing (false, 48000.0, maleLine, 32u);
            writeWav (outDir.getChildFile ("male - dry.wav"), m.x, m.x, 48000.0);
            p.setCurrentProgram (1);
            std::vector<float> r; const auto l = render (p, m.x, 48000.0, true, &r);
            writeWav (outDir.getChildFile ("male - 3rd Above and Below.wav"), l, r, 48000.0);
        }
    }

    // ------------------------------------------------ 6. find key
    std::cout << "Find key\n";
    {
        HarmoniesProcessor p;
        setParam (p, "key", 0.0f); setParam (p, "scale", (float) hm::music::Major);
        // a line in E minor, sung twice (about 14 s)
        std::vector<std::pair<int, double>> line = { { 64, .6 }, { 67, .5 }, { 71, .6 }, { 69, .5 }, { 67, .5 }, { 66, .5 },
                                                     { 64, .9 }, { -1, .2 }, { 59, .5 }, { 62, .5 }, { 64, .7 }, { 66, .4 }, { 67, .6 }, { 64, .9 } };
        auto twice = line; twice.insert (twice.end(), line.begin(), line.end());
        const auto v = sing (true, 48000.0, twice, 41u);
        p.prepareToPlay (48000.0, 512);
        p.startFindKey();
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
        for (size_t pos = 0; pos + 512 <= v.x.size(); pos += 512)
        {
            for (int c = 0; c < 2; ++c) std::copy (v.x.begin() + (long) pos, v.x.begin() + (long) pos + 512, buf.getWritePointer (c));
            p.processBlock (buf, midi);
        }
        for (int i = 0; i < 5; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        const int key = (int) p.state.getRawParameterValue ("key")->load();
        const int scale = (int) p.state.getRawParameterValue ("scale")->load();
        std::cout << "  heard E minor line, set to " << hm::music::keyNames()[key] << " " << hm::music::scaleName (scale)
                  << " (" << p.lastKeyResult << ")\n";
        check ((key == 4 && scale == hm::music::Minor) || (key == 7 && scale == hm::music::Major),
               "Find key picks E minor (or its relative, G major, which has the same notes)");
        check (! p.isFindingKey(), "Find key stops by itself");
    }

    // ------------------------------------------------ 7. save and reload
    std::cout << "Save and reload\n";
    {
        HarmoniesProcessor a;
        a.setCurrentProgram (6);
        setParam (a, "key", 9.0f); setParam (a, "scale", (float) hm::music::Minor);
        setParam (a, HarmoniesProcessor::voiceId (2, "tone"), 1.7f);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        HarmoniesProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.getCurrentProgram() == 6, "preset remembered");
        bool same = true;
        for (auto* prm : a.getParameters()) { auto* q = b.getParameters()[prm->getParameterIndex()]; same = same && std::abs (prm->getValue() - q->getValue()) < 1e-5f; }
        check (same, "every setting comes back the same");
    }

    // ------------------------------------------------ 8. CPU
    std::cout << "CPU\n";
    {
        HarmoniesProcessor p;
        p.setCurrentProgram (6);   // four voices
        const auto v = sing (true, 48000.0, femaleLine, 51u);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        render (p, v.x, 48000.0);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double pct = 100.0 * ms / (1000.0 * (double) v.x.size() / 48000.0);
        std::cout << "  four voices at 48 kHz: " << juce::String (pct, 1) << "% of one core\n";
        check (pct < 25.0, "CPU use is low");
    }

    // ------------------------------------------------ 9. editor opens
    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr)
    {
        HarmoniesProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        for (int i = 0; i < 3; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (ed != nullptr && ed->getWidth() > 0, "editor opens");
        if (outDir != juce::File())
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            juce::FileOutputStream fos (outDir.getChildFile ("editor.png"));
            if (fos.openedOk()) { fos.setPosition (0); fos.truncate(); juce::PNGImageFormat().writeImageToStream (img, fos); }
        }
    }
    else
        std::cout << "(no display: editor check skipped)\n";

    std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
    return failures == 0 ? 0 : 1;
}
