// Offline test for Vocal Tune. Builds a synthetic sung vocal (an "aah" with real vowel formants, vibrato,
// and every note sung a little sharp or flat), runs it through the tuner and measures the pitch of
// what comes out with its own detector (not the plugin's), checking that:
//   Natural settings pull notes in tune but keep the vibrato, Hard Tune lands dead on and flattens it,
//   formants stay put when notes shift an octave, reported latency matches the real delay,
//   "Hear original" is the untouched vocal, silence stays silent, nothing blows up under random knob moves,
//   Find key finds the key from the singing and from a beat on the side input, state restores,
//   it works at 44.1/48/96 kHz, for low and high voices, mono and stereo.
#include "Tune/TuneProcessor.h"
#include "Tune/TuneEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <cmath>
#include <numeric>
#include <cstdlib>
#include <cstdio>
#include "BleedMix.h"

namespace
{
constexpr double kPi = 3.14159265358979323846;
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok:   " : "  FAIL: ") << what << "\n";
    if (! ok) ++failures;
}

struct Vocal
{
    juce::AudioBuffer<float> audio;
    std::vector<float> target;     // the note the singer meant (MIDI), 0 when silent
    std::vector<float> sung;       // the pitch actually sung (MIDI)
    std::vector<int> noteIndex;    // which note, -1 when silent
    std::vector<std::pair<int,int>> notes;
};

double formantGain (double f, double formantScale)
{
    // "aah": three resonances plus a gentle tilt. formantScale moves them (a different singer).
    const double F[3] = { 780 * formantScale, 1180 * formantScale, 2850 * formantScale };
    const double B[3] = { 110, 140, 220 };
    const double A[3] = { 1.0, 0.6, 0.35 };
    double g = 0.03;
    for (int k = 0; k < 3; ++k) { const double x = (f - F[k]) / B[k]; g += A[k] / (1 + x * x); }
    return g / std::sqrt (1 + f / 900.0);
}

// A melody in A minor (same notes as C major). Each note is sung off by a set amount, with vibrato.
Vocal makeVocal (double sr, double seconds, int octaveShift = 0, double vibCents = 25, bool detune = true, uint32_t seed = 3, bool scoops = true)
{
    const int N = (int) (seconds * sr);
    Vocal v;
    v.audio.setSize (1, N); v.audio.clear();
    v.target.assign ((size_t) N, 0); v.sung.assign ((size_t) N, 0); v.noteIndex.assign ((size_t) N, -1);
    const int melody[] = { 57, 60, 64, 62, 60, 59, 57, 64, 65, 64, 62, 60, 59, 60, 57, 55 };
    const double detunes[] = { 38, -32, 22, -41, 15, -18, 30, -26, -35, 20, 40, -22, 28, -38, 18, -30 };
    const double noteLen = 0.75, gap = 0.12;
    double t0 = 0.25; int k = 0;
    while (t0 + noteLen < seconds - 0.2)
    {
        v.notes.push_back ({ (int) (t0 * sr), (int) ((t0 + noteLen) * sr) });
        t0 += noteLen + gap; ++k;
    }
    juce::Random rnd ((juce::int64) seed);
    auto* d = v.audio.getWritePointer (0);
    double phase = 0;
    for (size_t ni = 0; ni < v.notes.size(); ++ni)
    {
        const auto [a, b] = v.notes[ni];
        const double note = melody[ni % 16] + 12 * octaveShift;
        const double off = detune ? detunes[ni % 16] : 0.0;
        for (int i = a; i < b; ++i)
        {
            const double t = (i - a) / sr;
            const double vib = vibCents * std::sin (2 * kPi * 5.4 * t) * std::min (1.0, std::max (0.0, (t - 0.08) * 4));
            const double scoop = scoops ? -60.0 * std::exp (-t / 0.03) : 0.0;   // small scoop into each note
            const double midi = note + (off + vib + scoop) / 100.0;
            const double f0 = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
            phase += f0 / sr; if (phase > 1) phase -= 1;
            double s = 0;
            for (int h = 1; h * f0 < std::min (7500.0, sr * 0.45); ++h)
                s += formantGain (h * f0, 1.0) * std::sin (2 * kPi * h * phase);
            const double env = std::min (1.0, t / 0.02) * std::min (1.0, (b - i) / sr / 0.04);
            d[i] = (float) (s * env * 0.35 + (rnd.nextFloat() * 2 - 1) * 0.002 * env);
            v.target[(size_t) i] = (float) note;
            v.sung[(size_t) i] = (float) midi;
            v.noteIndex[(size_t) i] = (int) ni;
        }
    }
    return v;
}

double measurePitch (const float* x, int len, double sr, double expectedHz);

// A quick legato run (melisma), like a pop riff: 120 ms notes with no gaps, each a bit off, with breath noise.
Vocal makeRun (double sr, double seconds)
{
    const int N = (int) (seconds * sr);
    Vocal v;
    v.audio.setSize (1, N); v.audio.clear();
    v.target.assign ((size_t) N, 0); v.sung.assign ((size_t) N, 0); v.noteIndex.assign ((size_t) N, -1);
    const int riff[] = { 69, 67, 65, 64, 65, 67, 69, 72, 70, 69, 67, 65, 64, 62, 64, 65 };   // F major / D minor
    const double offs[] = { 25, -20, 30, -15, 18, -28, 12, -22, 26, -18, 20, -25, 15, -30, 22, -12 };
    const double noteLen = 0.12;
    juce::Random rnd (9);
    auto* d = v.audio.getWritePointer (0);
    double phase = 0, midiNow = riff[0];
    int i = (int) (0.2 * sr);
    for (int rep = 0; i < N - (int) (0.3 * sr); ++rep)
        for (int k = 0; k < 16 && i < N - (int) (0.3 * sr); ++k)
        {
            const int a = i, b = i + (int) (noteLen * sr);
            v.notes.push_back ({ a, b });
            const double want = riff[k] + offs[k] / 100.0;
            for (; i < b; ++i)
            {
                midiNow += (want - midiNow) * (1.0 - std::exp (-1.0 / (0.012 * sr)));   // quick glide between notes
                const double f0 = 440.0 * std::pow (2.0, (midiNow - 69) / 12.0);
                phase += f0 / sr; if (phase > 1) phase -= 1;
                double s = 0;
                for (int h = 1; h * f0 < 7500.0; ++h) s += formantGain (h * f0, 1.0) * std::sin (2 * kPi * h * phase);
                d[i] = (float) (s * 0.3 + (rnd.nextFloat() * 2 - 1) * 0.01);
                v.target[(size_t) i] = (float) riff[k]; v.sung[(size_t) i] = (float) midiNow; v.noteIndex[(size_t) i] = (int) v.notes.size() - 1;
            }
        }
    return v;
}

// Average distance from the intended note in the middle of each run note.
double runError (const juce::AudioBuffer<float>& b, const Vocal& v, double sr, int latency)
{
    const int win = (int) (sr * 0.03);
    double sum = 0; int n = 0;
    for (auto [a, e] : v.notes)
    {
        const int s = a + (int) (0.06 * sr), o = s + latency;
        if (o + win >= b.getNumSamples()) continue;
        const double want = v.target[(size_t) s];
        const double hz = measurePitch (b.getReadPointer (0) + o, win, sr, 440.0 * std::pow (2.0, (want - 69) / 12.0));
        if (hz <= 0) continue;
        sum += std::abs (1200 * std::log2 (hz / 440.0) + 6900 - want * 100); ++n;
        if (std::getenv ("VT_RUN") && n <= 32) std::cout << juce::roundToInt (1200 * std::log2 (hz / 440.0) + 6900 - want * 100) << " ";
    }
    return n > 0 ? sum / n : 1000;
}

struct PH : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (120); p.setIsPlaying (true); return p; }
};

juce::AudioBuffer<float> run (VocalTuneProcessor& p, const juce::AudioBuffer<float>& in, double sr, int block,
                              bool randomBlocks = false, int outChannels = 2, std::function<void (int)> perBlock = {},
                              const juce::AudioBuffer<float>* side = nullptr)
{
    PH ph; p.setPlayHead (&ph);
    const int inCh = in.getNumChannels();
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    const int N = in.getNumSamples();
    juce::AudioBuffer<float> out (outChannels, N);
    juce::Random rnd (7);
    juce::MidiBuffer midi;
    int pos = 0, bi = 0;
    const int total = p.getTotalNumInputChannels();
    while (pos < N)
    {
        const int n = std::min (N - pos, randomBlocks ? 1 + rnd.nextInt (block) : block);
        juce::AudioBuffer<float> buf (std::max ({ inCh, outChannels, total }), n);
        buf.clear();
        for (int c = 0; c < inCh; ++c) buf.copyFrom (c, 0, in, c, pos, n);
        if (side != nullptr && total >= inCh + 2)
            for (int c = 0; c < 2; ++c) buf.copyFrom (inCh + c, 0, *side, c, pos, n);
        if (perBlock) perBlock (bi);
        p.processBlock (buf, midi);
        for (int c = 0; c < outChannels; ++c) out.copyFrom (c, pos, buf, c, 0, n);
        pos += n; ++bi;
    }
    p.releaseResources();
    return out;
}

void setParam (VocalTuneProcessor& p, const char* id, float v)
{
    auto* prm = p.state.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
float getParam (VocalTuneProcessor& p, const char* id)
{
    auto* prm = p.state.getParameter (id);
    return prm->convertFrom0to1 (prm->getValue());
}

int presetIndex (const juce::String& name)
{
    const auto& list = VocalTuneProcessor::presets();
    for (size_t i = 0; i < list.size(); ++i) if (name == list[i].name) return (int) i;
    jassertfalse; return 0;
}

juce::AudioBuffer<float> stereo (const juce::AudioBuffer<float>& mono)
{
    juce::AudioBuffer<float> s (2, mono.getNumSamples());
    s.copyFrom (0, 0, mono, 0, 0, mono.getNumSamples()); s.copyFrom (1, 0, mono, 0, 0, mono.getNumSamples());
    return s;
}

// Independent pitch measurement: normalized square difference (McLeod), searched near the expected note.
double measurePitch (const float* x, int len, double sr, double expectedHz)
{
    const int lo = std::max (2, (int) (sr / (expectedHz * 1.15))), hi = (int) (sr / (expectedHz / 1.15)) + 1;
    if (hi * 2 >= len) return 0;
    const int W = len - hi - 1;
    std::vector<double> nsdf ((size_t) (hi + 2), 0);
    for (int tau = lo - 1; tau <= hi + 1; ++tau)
    {
        double r = 0, m = 0;
        for (int i = 0; i < W; ++i) { r += x[i] * x[i + tau]; m += x[i] * x[i] + x[i + tau] * x[i + tau]; }
        nsdf[(size_t) tau] = m > 0 ? 2 * r / m : 0;
    }
    int best = lo;
    for (int tau = lo; tau <= hi; ++tau) if (nsdf[(size_t) tau] > nsdf[(size_t) best]) best = tau;
    if (nsdf[(size_t) best] < 0.6) return 0;
    const double a = nsdf[(size_t) best - 1], b = nsdf[(size_t) best], c = nsdf[(size_t) best + 1];
    const double den = a - 2 * b + c;
    const double shift = std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0;
    return sr / (best + shift);
}

struct PitchStats
{
    double meanAbsErr = 0;      // cents from the intended note, averaged over every reading
    double meanNoteOffset = 0;  // |average error per note|, averaged over notes (how far off the notes sit)
    double vibrato = 0;         // spread of pitch inside a note (standard deviation, cents)
    double maxErr = 0;
    int readings = 0;
};

// Measures the pitch of 'b' (channel 0) against what the singer meant, reading the source note 'latency' samples back.
PitchStats analyse (const juce::AudioBuffer<float>& b, const Vocal& v, double sr, int latency, float shiftSemis = 0)
{
    PitchStats st;
    const int win = (int) (sr * 0.04);
    std::vector<std::vector<double>> perNote (v.notes.size()), perNoteCycle (v.notes.size());
    for (size_t ni = 0; ni < v.notes.size(); ++ni)
    {
        const auto [a, e] = v.notes[ni];
        for (int s = a + (int) (0.16 * sr); s + win < e - (int) (0.05 * sr); s += (int) (0.01 * sr))
        {
            const int o = s + latency;
            if (o + win >= b.getNumSamples()) continue;
            const double want = v.target[(size_t) (s + win / 2)] + shiftSemis;
            const double hz = measurePitch (b.getReadPointer (0) + o, win, sr, 440.0 * std::pow (2.0, (want - 69) / 12.0));
            if (hz <= 0) continue;
            const double cents = 1200 * std::log2 (hz / 440.0) + 6900 - want * 100;
            perNote[ni].push_back (cents);
            if (s - a >= (int) (0.18 * sr) && s - a < (int) ((0.18 + 2.0 / 5.4) * sr)) perNoteCycle[ni].push_back (cents);
        }
    }
    double sumAbs = 0, sumOff = 0, sumVib = 0; int nNotes = 0;
    for (size_t ni = 0; ni < perNote.size(); ++ni)
    {
        auto& r = perNote[ni];
        if (r.size() < 5 || perNoteCycle[ni].empty()) continue;
        const double mean = std::accumulate (r.begin(), r.end(), 0.0) / r.size();
        const double cycleMean = std::accumulate (perNoteCycle[ni].begin(), perNoteCycle[ni].end(), 0.0) / perNoteCycle[ni].size();
        double var = 0;
        for (double c : r) { sumAbs += std::abs (c); var += (c - mean) * (c - mean); st.maxErr = std::max (st.maxErr, std::abs (c)); ++st.readings; }
        sumOff += std::abs (cycleMean); sumVib += std::sqrt (var / r.size()); ++nNotes;
    }
    if (std::getenv ("VT_NOTES"))
    {
        juce::String line ("    per note:");
        for (auto& r : perNoteCycle) line << " " << juce::String (r.empty() ? 0.0 : std::accumulate (r.begin(), r.end(), 0.0) / r.size(), 0);
        std::cout << line << "\n";
    }
    st.meanAbsErr = sumAbs / std::max (1, st.readings);
    st.meanNoteOffset = sumOff / std::max (1, nNotes);
    st.vibrato = sumVib / std::max (1, nNotes);
    return st;
}

void print (const juce::String& what, const PitchStats& s)
{
    std::cout << "  " << what.paddedRight (' ', 34) << " off by " << juce::String (s.meanAbsErr, 1) << " cents avg, notes sit "
              << juce::String (s.meanNoteOffset, 1) << " off, vibrato " << juce::String (s.vibrato, 1) << " cents, worst "
              << juce::String (s.maxErr, 0) << " (" << s.readings << " readings)\n";
}

// Spectral centroid over the sung parts (formant check).
double centroid (const juce::AudioBuffer<float>& b, const Vocal& v, double sr, int latency)
{
    const int order = 12, n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) n * 2);
    double num = 0, den = 0;
    for (auto [a, e] : v.notes)
        for (int s = a + (int) (0.15 * sr); s + n < e; s += n / 2)
        {
            const int o = s + latency;
            if (o + n >= b.getNumSamples()) continue;
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < n; ++i) buf[(size_t) i] = b.getSample (0, o + i) * (float) (0.5 - 0.5 * std::cos (2 * kPi * i / n));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int k = 1; k < n / 2; ++k)
            {
                const double f = k * sr / n;
                if (f > 6000) break;
                num += f * buf[(size_t) k] * buf[(size_t) k]; den += buf[(size_t) k] * buf[(size_t) k];
            }
        }
    return den > 0 ? num / den : 0;
}

float peakOf (const juce::AudioBuffer<float>& b, bool& finite)
{
    float pk = 0; finite = true;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float x = b.getSample (c, i);
            if (! std::isfinite (x)) finite = false;
            pk = std::max (pk, std::abs (x));
        }
    return pk;
}

// Delay of 'out' against 'in': median gap between where each note rises past half its level.
int measureOnsetDelay (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, const Vocal& v, double sr)
{
    auto env = [&] (const juce::AudioBuffer<float>& b)
    {
        std::vector<float> e ((size_t) b.getNumSamples()); float s = 0;
        const float k = 1.0f - std::exp (-1.0f / (float) (0.002 * sr));
        for (int i = 0; i < b.getNumSamples(); ++i) { s += k * (std::abs (b.getSample (0, i)) - s); e[(size_t) i] = s; }
        return e;
    };
    const auto ei = env (in), eo = env (out);
    std::vector<int> gaps;
    for (auto [a, e] : v.notes)
    {
        auto rise = [&] (const std::vector<float>& en, int from)
        {
            float level = 0;
            for (int i = from + (int) (0.15 * sr); i < from + (int) (0.3 * sr) && i < (int) en.size(); ++i) level = std::max (level, en[(size_t) i]);
            for (int i = from - (int) (0.05 * sr); i < from + (int) (0.15 * sr) && i < (int) en.size(); ++i)
                if (i >= 0 && en[(size_t) i] > 0.5f * level) return i;
            return -1;
        };
        const int ri = rise (ei, a), ro = rise (eo, a + 400);
        if (ri >= 0 && ro >= 0) gaps.push_back (ro - ri);
    }
    if (gaps.empty()) return -1;
    std::nth_element (gaps.begin(), gaps.begin() + (long) gaps.size() / 2, gaps.end());
    return gaps[gaps.size() / 2];
}

// Delay of 'out' against 'in', from their loudness envelopes (5 ms steps refined to samples).
int measureDelay (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, int maxLag)
{
    const int N = std::min (in.getNumSamples(), out.getNumSamples());
    auto env = [&] (const juce::AudioBuffer<float>& b)
    {
        std::vector<float> e ((size_t) N); float s = 0;
        for (int i = 0; i < N; ++i) { s += 0.004f * (std::abs (b.getSample (0, i)) - s); e[(size_t) i] = s; }
        return e;
    };
    const auto ei = env (in), eo = env (out);
    int best = 0; double bestC = -1e30;
    for (int lag = 0; lag <= maxLag; ++lag)
    {
        double c = 0;
        for (int i = 0; i + lag < N; i += 4) c += ei[(size_t) i] * eo[(size_t) (i + lag)];
        if (c > bestC) { bestC = c; best = lag; }
    }
    return best;
}

void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    if (auto os = f.createOutputStream())
        if (auto* w = wav.createWriterFor (os.get(), sr, (unsigned) b.getNumChannels(), 24, {}, 0))
        {
            os.release();
            std::unique_ptr<juce::AudioFormatWriter> writer (w);
            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
}


// A test vocal closer to a real singer: every note drifts and wobbles on its own (slow, uneven movement of a
// third of a semitone or so, like a real voice, on top of the vibrato), notes are sung louder and softer, and
// the last note of each phrase fades away by about 20 dB while it is still being sung.
Vocal makeLiveVocal (double sr, double seconds)
{
    Vocal v = makeVocal (sr, seconds, 0, 18, true, 5, true);
    juce::Random rnd (21);
    v.audio.clear();
    auto* d = v.audio.getWritePointer (0);
    const int N = v.audio.getNumSamples();
    double phase = 0;
    for (size_t ni = 0; ni < v.notes.size(); ++ni)
    {
        const auto [a, b] = v.notes[ni];
        double ph[3], rate[3], amp[3];
        for (int k = 0; k < 3; ++k) { ph[k] = rnd.nextDouble() * 6.28; rate[k] = 0.6 + 2.8 * rnd.nextDouble(); amp[k] = 7 + 7 * rnd.nextDouble(); }
        const double levelDb = -10.0 * rnd.nextDouble();
        const bool fades = ni % 4 == 3;
        for (int i = a; i < b && i < N; ++i)
        {
            const double t = (i - a) / sr;
            double wob = 0;
            for (int k = 0; k < 3; ++k) wob += amp[k] * std::sin (2 * kPi * rate[k] * t + ph[k]);
            const double midi = v.sung[(size_t) i] + wob / 100.0;
            v.sung[(size_t) i] = (float) midi;
            const double f0 = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
            phase += f0 / sr; if (phase > 1) phase -= 1;
            double s = 0;
            for (int h = 1; h * f0 < std::min (7500.0, sr * 0.45); ++h) s += formantGain (h * f0, 1.0) * std::sin (2 * kPi * h * phase);
            double env = std::min (1.0, t / 0.02) * std::min (1.0, (b - i) / sr / 0.04) * std::pow (10.0, levelDb / 20.0);
            if (fades) env *= std::pow (10.0, -20.0 * (i - a) / (double) (b - a) / 20.0);
            d[i] = (float) (s * env * 0.35 + (rnd.nextFloat() * 2 - 1) * 0.002 * env);
        }
    }
    return v;
}

// How much the tuner itself makes the pitch wobble: the output's pitch minus the input's, through each held
// note, with the slow part (the correction settling) taken out. 0 = the correction is a steady offset.
double tunerShake (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out, const Vocal& v, double sr, int latency)
{
    const int win = (int) (sr * 0.04), hopS = (int) (sr * 0.005);
    double sum = 0; int nNotes = 0;
    for (auto [a, e] : v.notes)
    {
        std::vector<double> diff;
        for (int s = a + (int) (0.2 * sr); s + win < e - (int) (0.05 * sr); s += hopS)
        {
            if (s + latency + win >= out.getNumSamples()) break;
            const double hz0 = 440.0 * std::pow (2.0, (v.sung[(size_t) (s + win / 2)] - 69) / 12.0);
            const double hi = measurePitch (in.getReadPointer (0) + s, win, sr, hz0);
            const double ho = measurePitch (out.getReadPointer (0) + s + latency, win, sr, hz0);
            if (hi > 0 && ho > 0) diff.push_back (1200 * std::log2 (ho / hi));
        }
        const int k = 40;   // 200 ms
        if ((int) diff.size() < 2 * k + 10) continue;
        double var = 0; int n = 0;
        for (int i = k / 2; i < (int) diff.size() - k / 2; ++i)
        {
            double m = 0; for (int j = i - k / 2; j < i + k / 2; ++j) m += diff[(size_t) j];
            const double x = diff[(size_t) i] - m / k; var += x * x; ++n;
        }
        sum += std::sqrt (var / n); ++nNotes;
    }
    return nNotes > 0 ? sum / nNotes : 1000;
}

// C major key (A minor has the same notes), mid voice.
void setKeyC (VocalTuneProcessor& p) { setParam (p, "key", 0); setParam (p, "scale", (float) vt::Major); setParam (p, "voice", 1); }
} // namespace


// ---- bleed and echo: what the tuner does when the track and an echo leak into the vocal mic
struct TuneReading { double right = 0, wrong = 0, gapCorrected = 0; };

// Runs the tuner and reads, every control step, which note it is pulling to (or that it is leaving
// the voice alone). lagSec lines the step up with the moment of singing it describes.
TuneReading readTuner (VocalTuneProcessor& p, const juce::AudioBuffer<float>& in, const Vocal& v, double sr, double lagSec)
{
    std::vector<float> targets, ins;   // one per control step, 0 = leaving the voice alone
    int lastW = 0;
    auto collect = [&] { const int w = p.histWrite.load(); while (lastW != w) { targets.push_back (p.histTarget[(size_t) lastW].load()); ins.push_back (p.histIn[(size_t) lastW].load()); lastW = (lastW + 1) % VocalTuneProcessor::kHistory; } };
    lastW = 0;
    run (p, in, sr, 128, false, 2, [&] (int) { collect(); });
    collect();
    const double hopSec = std::max (16, (int) std::round (sr / 375.0)) / sr;
    const int N = (int) v.target.size();
    int inN = 0, ok = 0, bad = 0, gN = 0, gOn = 0;
    for (size_t k = 0; k < targets.size(); ++k)
    {
        const double t = (double) (k + 1) * hopSec - lagSec;
        const int i = (int) (t * sr);
        if (i < 0 || i >= N) continue;
        const int ni = v.noteIndex[(size_t) i];
        if (ni >= 0)
        {
            const auto [a, e] = v.notes[(size_t) ni];
            if (i < a + (int) (0.1 * sr) || i > e - (int) (0.06 * sr)) continue;
            ++inN;
            if (targets[k] > 0) { if (std::abs (targets[k] - v.target[(size_t) i]) < 0.5f) ++ok; else { ++bad; if (std::getenv ("VT_DUMP")) std::printf ("    wrong t=%.3f want %.0f target %.0f heard %.2f\n", t, v.target[(size_t) i], targets[k], ins[k]); } }
        }
        else
        {
            // between phrases: well clear of the notes on both sides
            bool clear = true;
            for (int d = -(int) (0.12 * sr); d <= (int) (0.05 * sr) && clear; d += (int) (0.01 * sr))
            { const int j = i + d; if (j >= 0 && j < N && v.noteIndex[(size_t) j] >= 0) clear = false; }
            if (! clear) continue;
            ++gN; if (targets[k] > 0) ++gOn;
        }
    }
    TuneReading r;
    r.right = 100.0 * ok / std::max (1, inN); r.wrong = 100.0 * bad / std::max (1, inN); r.gapCorrected = 100.0 * gOn / std::max (1, gN);
    return r;
}

// Share of moments inside the notes where what comes out sits within 35 cents of the intended note.
double landedShare (const juce::AudioBuffer<float>& b, const Vocal& v, double sr, int latency)
{
    const int win = (int) (sr * 0.04);
    int n = 0, good = 0;
    for (auto [a, e] : v.notes)
        for (int s = a + (int) (0.16 * sr); s + win < e - (int) (0.05 * sr); s += (int) (0.01 * sr))
        {
            const int o = s + latency;
            if (o + win >= b.getNumSamples()) continue;
            const double want = v.target[(size_t) (s + win / 2)];
            const double hz = measurePitch (b.getReadPointer (0) + o, win, sr, 440.0 * std::pow (2.0, (want - 69) / 12.0));
            ++n;
            if (hz > 0 && std::abs (1200 * std::log2 (hz / 440.0) + 6900 - want * 100) < 35.0) ++good;
        }
    return 100.0 * good / std::max (1, n);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    // Render mode: TuneTest --render in.wav out.wav "Preset name" key scale voice [param=value ...]
    // runs a recording through the plugin (for listening tests) and writes the result with the delay removed.
    if (argc >= 8 && juce::String (argv[1]) == "--render")
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[2])));
        if (rd == nullptr) { std::cout << "can't read " << argv[2] << "\n"; return 1; }
        const double rsr = rd->sampleRate;
        juce::AudioBuffer<float> src ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&src, 0, (int) rd->lengthInSamples, 0, true, true);
        juce::AudioBuffer<float> mono (1, src.getNumSamples()); mono.clear();
        for (int c = 0; c < src.getNumChannels(); ++c) mono.addFrom (0, 0, src, c, 0, src.getNumSamples(), 1.0f / src.getNumChannels());
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex (argv[4]));
        setParam (p, "key", (float) std::atoi (argv[5])); setParam (p, "scale", (float) std::atoi (argv[6])); setParam (p, "voice", (float) std::atoi (argv[7]));
        for (int a = 8; a < argc; ++a)
        {
            const juce::String kv (argv[a]);
            setParam (p, kv.upToFirstOccurrenceOf ("=", false, false).toRawUTF8(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        }
        auto out = run (p, stereo (mono), rsr, 256);
        const int lat = p.getLatencySamples();
        juce::AudioBuffer<float> aligned (1, mono.getNumSamples()); aligned.clear();
        aligned.copyFrom (0, 0, out, 0, lat, mono.getNumSamples() - lat);
        writeWav (aligned, juce::File (argv[3]), rsr);
        std::cout << "rendered " << argv[4] << ", latency " << lat << " samples\n";
        return 0;
    }
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile ("tune-renders").getFullPathName());
    outDir.createDirectory();
    const double sr = 48000;

    // ---- a fast pop run: notes land without smearing
    {
        auto run1 = makeRun (sr, 6.0);
        const double before = runError (stereo (run1.audio), run1, sr, 0);
        writeWav (stereo (run1.audio), outDir.getChildFile ("run-input.wav"), sr);
        for (const auto& name : { "Ari Pop Polish", "Hard Tune", "Natural Polish" })
        {
            if (std::getenv ("VT_ONLYRUN") && juce::String (name) != std::getenv ("VT_ONLYRUN")) continue;
            VocalTuneProcessor p; p.setCurrentProgram (presetIndex (name));
            setParam (p, "key", 5); setParam (p, "scale", (float) vt::Major); setParam (p, "voice", 1);
            auto out = run (p, stereo (run1.audio), sr, 512);
            const double after = runError (out, run1, sr, p.getLatencySamples());
            if (std::getenv ("VT_RUN")) std::cout << "\n";
            std::cout << "  Fast run, " << juce::String (name).paddedRight (' ', 16) << " " << juce::String (before, 1) << " cents off before, "
                      << juce::String (after, 1) << " after\n";
            check (after < before * (juce::String (name) == "Natural Polish" ? 0.8 : 0.5), juce::String (name) + " tightens a fast run");
            if (juce::String (name) == "Ari Pop Polish") writeWav (out, outDir.getChildFile ("run-pop.wav"), sr);
        }
    }

    if (std::getenv ("VT_ONLYRUN")) return 0;

    auto vocal = makeVocal (sr, 12.0);
    const auto in = stereo (vocal.audio);
    writeWav (in, outDir.getChildFile ("input.wav"), sr);

    // ---- the track and an echo leaking into the vocal mic
    std::cout << "Bleed and echo (Hard Tune, the track's chords, bass and drums leaking in, plus room and echo):\n";
    {
        std::vector<bool> sungMask (vocal.noteIndex.size());
        for (size_t i = 0; i < sungMask.size(); ++i) sungMask[i] = vocal.noteIndex[i] >= 0;
        const std::vector<float> clean (vocal.audio.getReadPointer (0), vocal.audio.getReadPointer (0) + vocal.audio.getNumSamples());
        auto toBuffer = [] (const std::vector<float>& x) { juce::AudioBuffer<float> b (2, (int) x.size()); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, x.data(), (int) x.size()); return b; };
        auto setup = [&] (VocalTuneProcessor& p, float focus) { p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p); if (focus >= 0 && p.state.getParameter ("focus") != nullptr) setParam (p, "focus", focus * 100.0f); };
        // line the control steps up with the singing on the clean take
        double lag = 0, bestRight = -1;
        for (double l = 0.0; l <= 0.08; l += 0.005)
        {
            VocalTuneProcessor p; setup (p, -1);
            const auto r = readTuner (p, toBuffer (clean), vocal, sr, l);
            if (r.right > bestRight) { bestRight = r.right; lag = l; }
        }
        {
            VocalTuneProcessor p; setup (p, -1);
            const auto r = readTuner (p, toBuffer (clean), vocal, sr, lag);
            std::cout << "  clean take: pulled to the right note " << juce::String (r.right, 1) << "%, wrong note " << juce::String (r.wrong, 1)
                      << "%, tuning between phrases " << juce::String (r.gapCorrected, 1) << "%\n";
            check (r.right > 97.0 && r.wrong < 1.0 && r.gapCorrected < 1.0, "clean take: tuner exact");
        }
        for (double db : { -20.0, -12.0, -6.0 })
        {
            const auto take = toBuffer (bleedmix::realWorld (clean, sungMask, sr, db));
            if (db > -13 && db < -11) writeWav (take, outDir.getChildFile ("bleed-12dB-input.wav"), sr);
            TuneReading atDefault;
            for (float fc : { 0.0f, 0.5f, 1.0f })
            {
                VocalTuneProcessor p; setup (p, fc);
                const auto r = readTuner (p, take, vocal, sr, lag);
                VocalTuneProcessor q; setup (q, fc);
                const auto out = run (q, take, sr, 512);
                const double landed = landedShare (out, vocal, sr, q.getLatencySamples());
                std::cout << "  bleed " << (int) db << " dB, ignore background " << (int) (fc * 100) << "%: right note " << juce::String (r.right, 1)
                          << "%, wrong note " << juce::String (r.wrong, 1) << "%, tuning between phrases " << juce::String (r.gapCorrected, 1)
                          << "%, output on the note " << juce::String (landed, 1) << "%\n";
                if (fc > 0.4f && fc < 0.6f && db > -13 && db < -11) writeWav (out, outDir.getChildFile ("bleed-12dB-hard.wav"), sr);
                const juce::String what = "bleed " + juce::String ((int) db) + " dB, ignore background " + juce::String ((int) (fc * 100)) + "%: ";
                if (fc > 0.4f && fc < 0.6f)
                {
                    // The version before this check: right 98/97/73%, wrong 1.7/2.6/16%, tuning between phrases
                    // 42/4/1% (the echo, warbled), output on the note 100/100/85% (bleed -20/-12/-6 dB).
                    check (r.right >= (db < -9 ? 95.0 : 75.0), what + "pulls to the sung note");
                    check (r.wrong <= (db < -9 ? 2.0 : 10.0), what + "few wrong notes");
                    check (r.gapCorrected <= (db < -15 ? 10.0 : 4.0), what + "leaves the echo and backing alone between phrases");
                    check (landed >= (db < -9 ? 98.0 : 88.0), what + "what comes out sits on the note");
                    atDefault = r;
                }
                if (fc > 0.9f)
                    check (r.wrong <= atDefault.wrong + 1.0 && r.gapCorrected <= atDefault.gapCorrected + 4.0, what + "strictest setting is no less careful than the default");
            }
        }
    }
    if (std::getenv ("VT_BLEED")) return failures == 0 ? 0 : 1;


    // ---- a voice that wobbles, drifts, sings softer and fades (closer to a real take)
    std::cout << "Real-voice movement (drift, wobble, soft and fading notes):\n";
    {
        auto live = makeLiveVocal (sr, 12.0);
        const auto lin = stereo (live.audio);
        writeWav (lin, outDir.getChildFile ("live-input.wav"), sr);
        const auto asSung = analyse (lin, live, sr, 0);
        print ("as sung", asSung);
        for (const auto& name : { "Natural Polish", "Ari Pop Polish" })
        {
            VocalTuneProcessor p; p.setCurrentProgram (presetIndex (name)); setKeyC (p);
            auto out = run (p, lin, sr, 512);
            const auto st = analyse (out, live, sr, p.getLatencySamples());
            const double shake = tunerShake (lin, out, live, sr, p.getLatencySamples());
            print (name, st);
            std::cout << "    wobble added by the tuner: " << juce::String (shake, 1) << " cents\n";
            check (st.meanNoteOffset < asSung.meanNoteOffset * 0.5, juce::String (name) + " pulls a moving voice in tune");
            check (shake < 3.5, juce::String (name) + " doesn't add its own wobble to a moving voice");
            if (juce::String (name) == "Natural Polish") writeWav (out, outDir.getChildFile ("live-natural.wav"), sr);
        }
        // fading notes stay tuned to the end (Hard Tune, so any untuned stretch shows)
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
        auto out = run (p, lin, sr, 512);
        const int win = (int) (sr * 0.04); int n = 0, onNote = 0;
        for (size_t ni = 3; ni < live.notes.size(); ni += 4)
        {
            const auto [a, e] = live.notes[ni];
            for (int s = a + (int) (0.5 * (e - a)); s + win < e - (int) (0.06 * sr); s += (int) (0.01 * sr))
            {
                const double want = live.target[(size_t) s];
                const double hz = measurePitch (out.getReadPointer (0) + s + p.getLatencySamples(), win, sr, 440.0 * std::pow (2.0, (want - 69) / 12.0));
                if (hz <= 0) continue;
                const double c = 1200 * std::log2 (hz / 440.0) + 6900 - want * 100;
                if (std::getenv ("VT_FADE")) std::printf ("    note %d at %.2f: %.1f cents\n", (int) ni, (s - a) / (double) (e - a), c);
                ++n; if (std::abs (c) < 8.0) ++onNote;
            }
        }
        const double pct = 100.0 * onNote / std::max (1, n);
        std::cout << "  fading notes, second half: " << juce::String (pct, 1) << "% on the note (" << n << " readings)\n";
        check (n > 50 && pct > 90, "notes fading away stay tuned to the end");
    }

    std::cout << "Pitch (cents from the intended note):\n";
    const auto dryStats = analyse (in, vocal, sr, 0);
    print ("as sung", dryStats);
    check (dryStats.meanNoteOffset > 20 && dryStats.vibrato > 12, "test vocal is out of tune with vibrato");

    PitchStats natural, hard;
    // ---- Natural Polish
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Natural Polish")); setKeyC (p);
        auto out = run (p, in, sr, 512);
        natural = analyse (out, vocal, sr, p.getLatencySamples());
        print ("Natural Polish", natural);
        check (natural.meanNoteOffset < dryStats.meanNoteOffset * 0.45, "Natural pulls notes most of the way in tune");
        check (natural.vibrato > dryStats.vibrato * 0.6, "Natural keeps most of the vibrato");
        writeWav (out, outDir.getChildFile ("natural.wav"), sr);
    }
    // ---- Ari Pop Polish
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Ari Pop Polish")); setKeyC (p);
        auto out = run (p, in, sr, 512);
        const auto s = analyse (out, vocal, sr, p.getLatencySamples());
        print ("Ari Pop Polish", s);
        check (s.meanNoteOffset < 8, "pop preset sits notes in tune");
        writeWav (out, outDir.getChildFile ("pop.wav"), sr);
    }
    // ---- Hard Tune
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
        auto out = run (p, in, sr, 512);
        hard = analyse (out, vocal, sr, p.getLatencySamples());
        if (std::getenv ("VT_DBG"))
        {
            // detector reading vs the truth, at different time offsets
            const int hopN = juce::jmax (16, (int) std::round (sr / 375.0));
            const int N = in.getNumSamples();
            const int w = p.histWrite.load();
            for (int off = -1200; off <= 1200; off += 120)
            {
                double se = 0; int n = 0;
                for (int k = 1; k < 1900; ++k)
                {
                    const int i = (w - k + VocalTuneProcessor::kHistory) % VocalTuneProcessor::kHistory;
                    const float m = p.histIn[(size_t) i].load();
                    const int t = N - (k - 1) * hopN - off;
                    if (m <= 0 || t < 0 || t >= N || vocal.sung[(size_t) t] <= 0) continue;
                    const int ni = vocal.noteIndex[(size_t) t];
                    if (ni < 0 || t - vocal.notes[(size_t) ni].first < (int) (0.16 * sr)) continue;
                    const double e = (m - vocal.sung[(size_t) t]) * 100; se += e * e; ++n;
                }
                std::cout << "    detector offset " << off << ": rms err " << std::sqrt (se / std::max (1, n)) << " cents (" << n << ")\n";
            }
        }
        print ("Hard Tune", hard);
        check (hard.meanAbsErr < 6, "Hard Tune lands on the note");
        check (hard.vibrato < 5, "Hard Tune flattens vibrato");
        bool finite; const float pk = peakOf (out, finite);
        check (finite && pk < 1.0f, "Hard Tune output finite and unclipped");
        writeWav (out, outDir.getChildFile ("hard.wav"), sr);
    }
    // ---- timing: an in-tune vocal comes out lined up with the latency Ableton is told about
    {
        auto v0 = makeVocal (sr, 5.0, 0, 0, false, 3, false);
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
        auto o = run (p, stereo (v0.audio), sr, 512);
        const int L = p.getLatencySamples();
        int best = 0; double bc = -1e30;
        for (int lag = L - 100; lag <= L + 100; ++lag)
        {
            double c = 0;
            for (int i = (int) (0.5 * sr); i < (int) (4.5 * sr); ++i) c += v0.audio.getSample (0, i) * o.getSample (0, i + lag);
            if (c > bc) { bc = c; best = lag; }
        }
        std::cout << "  reported latency " << L << " samples, the voice comes out " << best << " samples late\n";
        if (std::getenv ("VT_DBG"))
            for (auto [a, e] : v0.notes)
            {
                int bl = 0; double bcc = -1e30;
                for (int lag = L - 150; lag <= L + 150; ++lag)
                {
                    double c = 0;
                    for (int i = a + 2000; i < e - 2000; ++i) c += v0.audio.getSample (0, i) * o.getSample (0, i + lag);
                    if (c > bcc) { bcc = c; bl = lag; }
                }
                std::cout << "    note at " << a << ": " << bl << " (period " << juce::roundToInt (sr / (440 * std::pow (2.0, (v0.target[(size_t) a + 10] - 69) / 12.0))) << ")\n";
            }
        check (std::abs (best - L) <= 24, "reported latency matches the real delay (within half a millisecond)");
    }
    // ---- speed knob in between: slower = more of the original pitch left
    {
        double last = -1;
        for (float speed : { 20.0f, 50.0f, 80.0f, 100.0f })
        {
            VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
            setParam (p, "speed", speed); setParam (p, "humanize", 0); setParam (p, "flex", 0); setParam (p, "vibrato", 0);
            auto out = run (p, in, sr, 512);
            const auto s = analyse (out, vocal, sr, p.getLatencySamples());
            print ("Speed " + juce::String (speed, 0), s);
            if (last >= 0) check (s.meanAbsErr <= last + 1.0, "faster speed = closer to the note");
            last = s.meanAbsErr;
        }
    }
    // ---- other presets: sound sane
    for (const auto& name : { "Instant Crush Robot", "Full Robot", "Flume Glitch Tune", "Odesza Glow", "PinkPantheress Sped-Up",
                              "The Dare Deadpan", "Tight Stacks", "Live Tracking", "Octave Down Layer" })
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex (name)); setKeyC (p);
        auto out = run (p, in, sr, 512);
        bool finite; const float pk = peakOf (out, finite);
        double inRms = 0, outRms = 0;
        for (int i = 0; i < in.getNumSamples(); ++i) inRms += in.getSample (0, i) * in.getSample (0, i);
        for (int i = 0; i < out.getNumSamples(); ++i) outRms += out.getSample (0, i) * out.getSample (0, i);
        const double diff = 10 * std::log10 ((outRms + 1e-12) / (inRms + 1e-12));
        std::cout << "  " << juce::String (name).paddedRight (' ', 26) << " level " << juce::String (diff, 1) << " dB, peak " << juce::String (pk, 2) << "\n";
        check (finite && pk < 1.0f && std::abs (diff) < 4.5, juce::String (name) + " output healthy");
        if (juce::String (name) == "Instant Crush Robot") writeWav (out, outDir.getChildFile ("robot.wav"), sr);
        if (juce::String (name) == "Flume Glitch Tune") writeWav (out, outDir.getChildFile ("flume.wav"), sr);
    }

    // ---- octave up keeps formants (no chipmunk)
    std::cout << "Formants (brightness of the voice, Hz):\n";
    {
        const double c0 = centroid (in, vocal, sr, 0);
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Octave Up Chop")); setKeyC (p);
        auto out = run (p, in, sr, 512);
        const double c1 = centroid (out, vocal, sr, p.getLatencySamples());
        const auto s = analyse (out, vocal, sr, p.getLatencySamples(), 12);
        print ("Octave Up (pitch vs note+12)", s);
        std::cout << "  input " << juce::roundToInt (c0) << ", octave up " << juce::roundToInt (c1) << "\n";
        check (s.meanAbsErr < 15, "octave up lands an octave up");
        check (c1 < c0 * 1.35, "octave up keeps the voice's formants");
        writeWav (out, outDir.getChildFile ("octave-up.wav"), sr);

        VocalTuneProcessor q; q.setCurrentProgram (presetIndex ("Natural Polish")); setKeyC (q);
        setParam (q, "formant", 4.0f);
        auto bright = run (q, in, sr, 512);
        const double c2 = centroid (bright, vocal, sr, q.getLatencySamples());
        const auto s2 = analyse (bright, vocal, sr, q.getLatencySamples());
        std::cout << "  Character +4: " << juce::roundToInt (c2) << "\n";
        check (c2 > c0 * 1.1, "Character knob makes the voice brighter");
        check (s2.meanNoteOffset < dryStats.meanNoteOffset * 0.5, "Character doesn't change the notes");
    }

    // ---- hear original = untouched vocal, delayed by the latency
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
        p.hearOriginal.store (true);
        auto out = run (p, in, sr, 512);
        const int L = p.getLatencySamples();
        float maxDiff = 0;
        for (int i = (int) (0.5 * sr); i < in.getNumSamples() - L; ++i)
            maxDiff = std::max (maxDiff, std::abs (out.getSample (0, i + L) - in.getSample (0, i)));
        check (maxDiff < 1.0e-4f, "Hear original is the untouched vocal, in time");
    }

    // ---- sample rates, voices, odd block sizes
    std::cout << "Sample rates and voices:\n";
    for (double rate : { 44100.0, 96000.0 })
    {
        auto v2 = makeVocal (rate, 6.0);
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
        auto out = run (p, stereo (v2.audio), rate, 1024, true);
        const auto s = analyse (out, v2, rate, p.getLatencySamples());
        print ("Hard Tune at " + juce::String (rate / 1000, 1) + " kHz", s);
        check (s.meanAbsErr < 7, "Hard Tune works at " + juce::String (rate / 1000, 1) + " kHz");
    }
    for (int voice : { 0, 2 })
    {
        auto v2 = makeVocal (sr, 6.0, voice == 0 ? 1 : -1);
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p); setParam (p, "voice", (float) voice);
        auto out = run (p, stereo (v2.audio), sr, 256);
        const auto s = analyse (out, v2, sr, p.getLatencySamples());
        const juce::String name = voice == 0 ? "High voice" : "Low voice";
        print (name + " (latency " + juce::String (p.getLatencySamples() * 1000.0 / sr, 1) + " ms)", s);
        check (s.meanAbsErr < 7, name + " tunes correctly");
    }

    // ---- mono in, mono out
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Hard Tune")); setKeyC (p);
        juce::AudioProcessor::BusesLayout lay;
        lay.inputBuses.add (juce::AudioChannelSet::mono()); lay.inputBuses.add (juce::AudioChannelSet::disabled());
        lay.outputBuses.add (juce::AudioChannelSet::mono());
        check (p.setBusesLayout (lay), "mono layout accepted");
        auto out = run (p, vocal.audio, sr, 512, false, 1);
        const auto s = analyse (out, vocal, sr, p.getLatencySamples());
        print ("Mono track", s);
        check (s.meanAbsErr < 6, "mono works");
    }

    // ---- silence and quiet noise
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Instant Crush Robot")); setKeyC (p);
        juce::AudioBuffer<float> zero (2, (int) (3 * sr)); zero.clear();
        auto out = run (p, zero, sr, 512);
        bool finite; const float pk = peakOf (out, finite);
        check (finite && pk < 1.0e-6f, "silence stays silent");
        juce::Random r (5);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < zero.getNumSamples(); ++i) zero.setSample (c, i, (r.nextFloat() * 2 - 1) * 0.0003f);
        VocalTuneProcessor q; q.setCurrentProgram (presetIndex ("Instant Crush Robot")); setKeyC (q);
        out = run (q, zero, sr, 512);
        const float pk2 = peakOf (out, finite);
        check (finite && pk2 < 0.01f, "room noise doesn't make the robot buzz");
    }

    // ---- random knob moves every block
    {
        VocalTuneProcessor p; setKeyC (p);
        juce::Random r (11);
        auto out = run (p, in, sr, 256, true, 2, [&] (int)
        {
            for (auto* prm : p.getParameters())
                if (r.nextFloat() < 0.15f) prm->setValueNotifyingHost (r.nextFloat());
            if (r.nextFloat() < 0.02f) p.hearOriginal.store (r.nextBool());
        });
        bool finite; const float pk = peakOf (out, finite);
        std::cout << "  random knobs peak " << pk << "\n";
        check (finite && pk < 1.5f, "random knob moves stay safe");
    }

    // ---- Find key from the singing
    std::cout << "Find key:\n";
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Natural Polish"));
        p.keyReset.store (true); p.keyListen.store (true);
        run (p, in, sr, 512);
        const auto g = p.currentKeyGuess();
        std::cout << "  from the voice: " << VocalTuneProcessor::keyNames()[g.key] << (g.minor ? " minor" : " major")
                  << " (" << juce::String (p.keyVocalSeconds.load(), 1) << " s heard, confidence " << juce::String (g.confidence, 2) << ")\n";
        check ((g.key == 9 && g.minor) || (g.key == 0 && ! g.minor), "finds A minor / C major from the singing");
    }
    // ---- Find key from a beat on the side input (E minor chords), with no singing
    {
        const int N = (int) (12 * sr);
        juce::AudioBuffer<float> side (2, N); side.clear();
        const int chords[4][3] = { { 52, 55, 59 }, { 48, 52, 55 }, { 55, 59, 62 }, { 50, 54, 57 } };   // Em C G D
        for (int i = 0; i < N; ++i)
        {
            const int c = (int) (i / (sr * 1.5)) % 4;
            const double t = i / sr;
            double s = 0;
            for (int k = 0; k < 3; ++k)
            {
                const double f = 440 * std::pow (2.0, (chords[c][k] - 69) / 12.0);
                for (int h = 1; h <= 4; ++h) s += std::sin (2 * kPi * f * h * t) / (h * h);
            }
            const double bass = std::sin (2 * kPi * 440 * std::pow (2.0, (chords[c][0] - 12 - 69) / 12.0) * t);
            side.setSample (0, i, (float) (0.08 * s + 0.15 * bass)); side.setSample (1, i, (float) (0.08 * s + 0.15 * bass));
        }
        VocalTuneProcessor p;
        juce::AudioProcessor::BusesLayout lay;
        lay.inputBuses.add (juce::AudioChannelSet::stereo()); lay.inputBuses.add (juce::AudioChannelSet::stereo());
        lay.outputBuses.add (juce::AudioChannelSet::stereo());
        check (p.setBusesLayout (lay), "side input can be turned on");
        p.keyReset.store (true); p.keyListen.store (true);
        juce::AudioBuffer<float> silentVox (2, N); silentVox.clear();
        auto out = run (p, silentVox, sr, 512, false, 2, {}, &side);
        const auto g = p.currentKeyGuess();
        std::cout << "  from the beat: " << VocalTuneProcessor::keyNames()[g.key] << (g.minor ? " minor" : " major")
                  << " (" << juce::String (p.keyBeatSeconds.load(), 1) << " s heard, confidence " << juce::String (g.confidence, 2) << ")\n";
        check ((g.key == 4 && g.minor) || (g.key == 7 && ! g.minor), "finds E minor / G major from the beat");
        bool finite; const float pk = peakOf (out, finite);
        check (finite && pk < 1.0e-6f, "beat on the side input is not heard in the output");
        p.setKeyAndScale (g.key, g.minor ? vt::Minor : vt::Major);
        check ((int) getParam (p, "key") == g.key, "Find key sets the key knob");
    }

    // ---- custom notes, state restore, presets
    {
        VocalTuneProcessor p; setKeyC (p);
        p.toggleNote (1);   // add C#
        check ((int) getParam (p, "scale") == vt::Custom && ((p.allowedNotes() >> 1) & 1u), "clicking a key adds the note (scale becomes Custom)");
        p.setCurrentProgram (presetIndex ("Odesza Glow"));
        check ((int) getParam (p, "key") == 0, "presets keep your key");
        setParam (p, "speed", 77.0f);
        juce::MemoryBlock mb; p.getStateInformation (mb);
        VocalTuneProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (getParam (q, "speed") - 77.0f) < 0.5f && q.getCurrentProgram() == p.getCurrentProgram()
                   && q.allowedNotes() == p.allowedNotes(), "settings restore when the set reopens");
        for (int i = 0; i < p.getNumPrograms(); ++i) check (p.getProgramName (i).isNotEmpty(), "preset " + juce::String (i) + " has a name");
    }

    // ---- editor snapshot
    {
        VocalTuneProcessor p; p.setCurrentProgram (presetIndex ("Ari Pop Polish")); setKeyC (p); setParam (p, "scale", (float) vt::Minor); setParam (p, "key", 9);
        auto v2 = makeVocal (sr, 4.0);
        run (p, stereo (v2.audio), sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        for (int i = 0; i < 40; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile ("vocal-tune.png"); f.deleteFile();
        if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
    }

    std::cout << (failures == 0 ? "ALL PASSED\n" : juce::String (failures) + " FAILURES\n");
    return failures == 0 ? 0 : 1;
}
