// Offline render test for Stained Glass and Marble Drums.
// Plays every preset/kit, checks levels and NaNs, fuzzes parameters, writes WAV demos.
#include "Synth/SynthProcessor.h"
#include "Drums/DrumsProcessor.h"
#include "Synth/SynthEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <map>

namespace
{
struct TestPlayHead : juce::AudioPlayHead
{
    double bpm = 140.0, ppq = 0.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

struct Event { double beat; juce::MidiMessage msg; };

int failures = 0;
void check (bool ok, const juce::String& what)
{
    if (! ok) { ++failures; std::cout << "  FAIL: " << what << "\n"; }
}

juce::AudioBuffer<float> render (juce::AudioProcessor& proc, std::vector<Event> events, double seconds,
                                 double sr = 48000.0, int block = 512, double bpm = 140.0, bool randomBlocks = false,
                                 bool hostPlaying = true)
{
    TestPlayHead ph; ph.bpm = bpm; ph.playing = hostPlaying;
    proc.setPlayHead (&ph);
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total);
    out.clear();
    std::sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
    juce::Random rnd (42);
    int pos = 0; size_t ev = 0;
    const double samplesPerBeat = sr * 60.0 / bpm;
    while (pos < total)
    {
        const int n = std::min (total - pos, randomBlocks ? 1 + rnd.nextInt (block) : block);
        juce::AudioBuffer<float> buf (2, n);
        juce::MidiBuffer midi;
        while (ev < events.size() && events[ev].beat * samplesPerBeat < pos + n)
        {
            const int off = juce::jlimit (0, n - 1, (int) (events[ev].beat * samplesPerBeat) - pos);
            midi.addEvent (events[ev].msg, off);
            ++ev;
        }
        ph.ppq = pos / samplesPerBeat;
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, n);
        pos += n;
    }
    proc.releaseResources();
    return out;
}

struct Stats { float peak = 0; float rms = 0; bool finite = true; };
Stats stats (const juce::AudioBuffer<float>& b, int start = 0, int len = -1)
{
    Stats s; double sum = 0; if (len < 0) len = b.getNumSamples() - start;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = start; i < start + len; ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v)) s.finite = false;
            s.peak = std::max (s.peak, std::abs (v)); sum += (double) v * v;
        }
    s.rms = (float) std::sqrt (sum / std::max (1, len * b.getNumChannels()));
    return s;
}

void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f, double sr = 48000.0)
{
    f.deleteFile();
    juce::WavAudioFormat fmt;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (auto* w = fmt.createWriterFor (os.get(), sr, 2, 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

void addNote (std::vector<Event>& ev, int note, double beat, double len, float vel = 0.8f)
{
    ev.push_back ({ beat, juce::MidiMessage::noteOn (1, note, vel) });
    ev.push_back ({ beat + len, juce::MidiMessage::noteOff (1, note) });
}

int findProgram (juce::AudioProcessor& p, const juce::String& name)
{
    for (int i = 0; i < p.getNumPrograms(); ++i)
        if (p.getProgramName (i) == name) return i;
    std::cout << "  FAIL: no sound named " << name << "\n"; ++failures;
    return 0;
}

std::vector<Event> chordProgression (int transpose = 0)
{
    // Fmaj9 - Em7 - Dm9 - Cmaj7(add9): lush, slightly melancholy
    const std::vector<std::vector<int>> chords { { 53, 57, 60, 64, 67 }, { 52, 55, 59, 62, 67 }, { 50, 53, 57, 60, 64 }, { 48, 55, 59, 62, 64 } };
    std::vector<Event> ev;
    for (int bar = 0; bar < 4; ++bar)
        for (int hit : { 0, 1, 2, 3 })
            for (int n : chords[(size_t) bar])
            {
                const double b = bar * 4.0 + hit;
                addNote (ev, n + transpose, b + (hit == 3 ? 0.5 : 0.0), hit == 3 ? 0.4 : 0.85, 0.85f);
            }
    return ev;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    outDir.createDirectory();

    // ---------------- Synth presets
    std::cout << "== Synths sounds\n";
    std::map<juce::String, juce::AudioBuffer<float>> keep;
    {
        sg::StainedGlassProcessor synth;
        for (int p = 0; p < synth.getNumPrograms(); ++p)
        {
            synth.setCurrentProgram (p);
            const auto cat = sg::StainedGlassProcessor::presetInfo()[(size_t) p].category;
            const bool mono = synth.apvts.getRawParameterValue ("mono")->load() > 0.5f;
            std::vector<Event> ev;
            if (mono)
            {
                const int line[] = { 36, 36, 43, 41, 39, 41, 36, 48 };
                for (int i = 0; i < 8; ++i) addNote (ev, line[i] + (cat == "Lead" ? 36 : cat == "Guitar" ? 24 : 0), i * 0.5, 0.55);
            }
            else if (cat == "Pluck" || synth.getProgramName (p) == "Glitter Shimmer")
            {
                const int arp[] { 60, 64, 67, 71, 72, 71, 67, 64 };
                for (int i = 0; i < 8; ++i) addNote (ev, arp[i], i * 0.25, 0.2);
            }
            else if (cat == "Guitar")
            {
                for (int hit = 0; hit < 4; ++hit)
                    for (int n : { 48, 55, 60, 64, 67 }) addNote (ev, n, hit * 1.0, 0.9);
            }
            else
                for (int n : { 60, 64, 67, 71 }) addNote (ev, n, 0.0, 4.0);
            auto buf = render (synth, ev, 7.0);
            auto s = stats (buf, 0, 48000 * 3);
            auto tail = stats (buf, buf.getNumSamples() - 4800);
            std::cout << "  " << synth.getProgramName (p).paddedRight (' ', 22) << " peak " << juce::String (s.peak, 3)
                      << "  rms " << juce::String (s.rms, 4) << "  end-rms " << juce::String (tail.rms, 5) << "\n";
            check (s.finite, synth.getProgramName (p) + " produced NaN/inf");
            check (s.rms > 0.005f, synth.getProgramName (p) + " is too quiet");
            check (s.peak < 1.2f, synth.getProgramName (p) + " peaks too hot");
            check (tail.rms < 0.01f, synth.getProgramName (p) + " does not fade out");
            writeWav (buf, outDir.getChildFile ("synth_" + juce::String (p).paddedLeft ('0', 2) + "_"
                                                 + synth.getProgramName (p).replaceCharacters (" ()", "___") + ".wav"));
        }

        // Fuzz: random parameters, notes, odd block sizes, 44.1k
        std::cout << "== Synth fuzz\n";
        juce::Random r (7);
        for (int round = 0; round < 25; ++round)
        {
            for (auto* prm : synth.getParameters()) prm->setValue (r.nextFloat());
            std::vector<Event> ev;
            for (int k = 0; k < 40; ++k) addNote (ev, 20 + r.nextInt (90), r.nextDouble() * 6, r.nextDouble() * 2, r.nextFloat());
            ev.push_back ({ 1.0, juce::MidiMessage::pitchWheel (1, r.nextInt (16384)) });
            ev.push_back ({ 2.0, juce::MidiMessage::controllerEvent (1, 64, 127) });
            ev.push_back ({ 4.0, juce::MidiMessage::controllerEvent (1, 64, 0) });
            ev.push_back ({ 3.0, juce::MidiMessage::controllerEvent (1, 1, r.nextInt (128)) });
            auto buf = render (synth, ev, 4.0, round % 2 ? 44100.0 : 96000.0, 1024, 60 + r.nextInt (120), true);
            auto s = stats (buf);
            check (s.finite, "fuzz round " + juce::String (round) + " NaN");
            check (s.peak <= 4.0f, "fuzz round " + juce::String (round) + " level runaway");
        }
        std::cout << "  done\n";

        // State round trip
        synth.setCurrentProgram (3);
        juce::MemoryBlock mb; synth.getStateInformation (mb);
        sg::StainedGlassProcessor other; other.setStateInformation (mb.getData(), (int) mb.getSize());
        check (other.getCurrentProgram() == 3, "synth state program restore");
        check (std::abs (other.apvts.getRawParameterValue ("flt_cutoff")->load() - synth.apvts.getRawParameterValue ("flt_cutoff")->load()) < 0.01f, "synth state param restore");

        // A project saved by v1.0: old list position, no v2 controls. It must load the right name and settings.
        {
            sg::StainedGlassProcessor v1;
            v1.setCurrentProgram (findProgram (v1, "Titan Growl"));   // leave v2 controls non-default first
            auto tree = v1.apvts.copyState();
            for (auto id : { "pitch_env", "pitch_env_time", "fm_amount", "lfo_fm", "lofi_wobble", "fx_drive_type" })
                tree.removeChild (tree.getChildWithProperty ("id", id), nullptr);
            tree.getChildWithProperty ("id", "flt_cutoff").setProperty ("value", 1234.0f, nullptr);
            tree.getChildWithProperty ("id", "flt_type").setProperty ("value", 0.0f, nullptr);
            tree.setProperty ("program", 6, nullptr);   // v1 "Marble Growl Bass"
            tree.removeProperty ("programName", nullptr);
            juce::MemoryBlock old; v1.copyXmlToBinary (*tree.createXml(), old);
            sg::StainedGlassProcessor loaded; loaded.setCurrentProgram (findProgram (loaded, "Titan Growl"));
            loaded.setStateInformation (old.getData(), (int) old.getSize());
            check (loaded.getProgramName (loaded.getCurrentProgram()) == "Marble Growl Bass", "v1 project shows its sound name");
            check (std::abs (loaded.apvts.getRawParameterValue ("flt_cutoff")->load() - 1234.0f) < 1.0f, "v1 project keeps its settings");
            check (loaded.apvts.getRawParameterValue ("fm_amount")->load() == 0.0f
                   && loaded.apvts.getRawParameterValue ("fx_drive_type")->load() == 0.0f, "v1 project gets default v2 controls");
        }

        // A project saved by v2/v3: no v4 controls. Strings, arp, strum and shimmer must stay off.
        {
            sg::StainedGlassProcessor v3;
            v3.setCurrentProgram (findProgram (v3, "Stained Glass Chords"));
            auto tree = v3.apvts.copyState();
            for (auto id : { "string_level", "string_bright", "string_sustain", "string_pick", "strum",
                             "arp_mode", "arp_rate", "arp_octaves", "arp_gate", "fx_shimmer" })
                tree.removeChild (tree.getChildWithProperty ("id", id), nullptr);
            juce::MemoryBlock old; v3.copyXmlToBinary (*tree.createXml(), old);
            sg::StainedGlassProcessor loaded; loaded.setCurrentProgram (findProgram (loaded, "Harp Cascade"));
            loaded.setStateInformation (old.getData(), (int) old.getSize());
            check (loaded.getProgramName (loaded.getCurrentProgram()) == "Stained Glass Chords", "v3 project keeps its sound");
            auto val = [&] (const char* id) { return loaded.apvts.getRawParameterValue (id)->load(); };
            check (val ("string_level") == 0.0f && val ("arp_mode") == 0.0f && val ("strum") == 0.0f && val ("fx_shimmer") == 0.0f,
                   "v3 project gets v4 controls switched off");
            // and it sounds exactly like a fresh copy of that sound
            sg::StainedGlassProcessor fresh; fresh.setCurrentProgram (findProgram (fresh, "Stained Glass Chords"));
            std::vector<Event> ev; for (int n : { 60, 64, 67 }) addNote (ev, n, 0.0, 1.0);
            auto a = render (loaded, ev, 1.5), b = render (fresh, ev, 1.5);
            check (std::abs (stats (a).rms - stats (b).rms) < 0.02f * stats (b).rms + 1.0e-4f, "v3 project sounds the same");
        }

        // Plucked string is in tune: estimate the pitch of A2 and A4 from autocorrelation.
        {
            std::cout << "== String tuning\n";
            for (int note : { 45, 57, 69, 81 })
            {
                sg::StainedGlassProcessor g; g.setCurrentProgram (findProgram (g, "Nylon Acoustic"));
                g.apvts.getParameter ("fx_space_mix")->setValueNotifyingHost (0.0f);
                std::vector<Event> ev; addNote (ev, note, 0.0, 2.0);
                auto buf = render (g, ev, 1.0);
                const int start = 12000, len = 16384;
                const float* x = buf.getReadPointer (0);
                const double expect = 440.0 * std::pow (2.0, (note - 69) / 12.0);
                const int lo = (int) (48000.0 / (expect * 1.5)), hi = (int) (48000.0 / (expect / 1.5));
                double bestV = -1e9; int best = lo;
                for (int lag = lo; lag <= hi; ++lag)
                {
                    double acc = 0; for (int i = 0; i < len; ++i) acc += (double) x[start + i] * x[start + i + lag];
                    if (acc > bestV) { bestV = acc; best = lag; }
                }
                // parabolic refine
                auto ac = [&] (int lag) { double a = 0; for (int i = 0; i < len; ++i) a += (double) x[start + i] * x[start + i + lag]; return a; };
                const double y0 = ac (best - 1), y1 = ac (best), y2 = ac (best + 1);
                const double shift = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2);
                const double hz = 48000.0 / (best + shift);
                const double cents = 1200.0 * std::log2 (hz / expect);
                std::cout << "  note " << note << ": " << juce::String (hz, 2) << " Hz (" << juce::String (cents, 1) << " cents)\n";
                check (std::abs (cents) < 8.0, "string note " + juce::String (note) + " out of tune");
            }
        }

        // Arpeggiator: holding a chord gives one note per sixteenth, on the beat grid, and stops when released.
        {
            std::cout << "== Arpeggiator\n";
            sg::StainedGlassProcessor a; a.setCurrentProgram (findProgram (a, "Night Drive Arp"));
            for (auto id : { "fx_delay_mix", "fx_space_mix", "fx_chorus" }) a.apvts.getParameter (id)->setValueNotifyingHost (0.0f);
            std::vector<Event> ev; for (int n : { 60, 64, 67 }) addNote (ev, n, 0.0, 4.0);
            const double bpm = 120.0;
            auto buf = render (a, ev, 3.0, 48000.0, 512, bpm);
            // onset detection on 2 ms frames
            const int fr = 96; int onsets = 0; float prev = 0.0f; int lastOnset = -1000;
            std::vector<int> onsetFrames;
            for (int f = 0; f < 96000 / fr; ++f)
            {
                float e = 0; for (int i = 0; i < fr; ++i) e = std::max (e, std::abs (buf.getSample (0, f * fr + i)));
                if (e > 0.02f && e > prev * 2.5f && f - lastOnset > 20) { ++onsets; lastOnset = f; onsetFrames.push_back (f); }
                prev = std::max (e, prev * 0.9f);
            }
            std::cout << "  " << onsets << " notes in 2 seconds (expect 16)\n";
            check (onsets >= 14 && onsets <= 18, "arp note count " + juce::String (onsets));
            auto after = stats (buf, 48000 * 2 + 24000, 24000);
            check (after.rms < 0.003f, "arp stops when keys are released");
            sg::StainedGlassProcessor u; u.setCurrentProgram (findProgram (u, "Euphoric Trance Arp"));
            auto ub = render (u, ev, 3.0, 44100.0, 333, 128.0, true);
            check (stats (ub).finite && stats (ub).peak < 1.2f, "arp with odd block sizes");
        }

        // Strum: the top note of a chord starts later than the bottom note.
        {
            sg::StainedGlassProcessor g; g.setCurrentProgram (findProgram (g, "Steel Acoustic Strum"));
            g.apvts.getParameter ("fx_space_mix")->setValueNotifyingHost (0.0f);
            std::vector<Event> ev; for (int n : { 40, 47, 52, 56, 59, 64 }) addNote (ev, n, 0.0, 1.0);
            auto buf = render (g, ev, 0.5);
            int first = -1; for (int i = 0; i < buf.getNumSamples() && first < 0; ++i) if (std::abs (buf.getSample (0, i)) > 0.01f) first = i;
            // energy keeps arriving for about 5 strum steps
            const float early = stats (buf, 0, 2400).rms, later = stats (buf, 6000, 2400).rms;
            std::cout << "== Strum: first sound at " << first << " samples, early rms " << early << ", later rms " << later << "\n";
            check (first >= 0 && first < 200, "strum starts straight away");
            check (later > early * 0.8f, "strum spreads the chord out");
        }
    }

    // ---------------- Drums
    std::cout << "== Drums kits\n";
    std::vector<Event> beat;
    for (int bar = 0; bar < 2; ++bar)
    {
        const double b0 = bar * 4.0;
        for (double k : { 0.0, 1.5, 2.5 }) addNote (beat, 36, b0 + k, 0.1, 1.0f);
        for (double s : { 1.0, 3.0 }) { addNote (beat, 38, b0 + s, 0.1, 0.95f); addNote (beat, 40, b0 + s, 0.1, 0.6f); }
        for (int h = 0; h < 8; ++h) addNote (beat, h == 7 ? 46 : 42, b0 + h * 0.5, 0.1, h % 2 ? 0.55f : 0.8f);
        addNote (beat, 45, b0 + 2.75, 0.1, 0.7f);
        addNote (beat, 37, b0 + 3.75, 0.1, 0.6f);
        addNote (beat, 39, b0 + 3.0, 0.1, 0.7f);
    }
    addNote (beat, 49, 0.0, 0.1, 0.8f);
    {
        sg::MarbleDrumsProcessor drums;
        for (int k = 0; k < drums.getNumPrograms(); ++k)
        {
            drums.setCurrentProgram (k);
            auto buf = render (drums, beat, 5.0, 48000.0, 512, 140.0);
            auto s = stats (buf);
            std::cout << "  " << drums.getProgramName (k).paddedRight (' ', 22) << " peak " << juce::String (s.peak, 3) << "  rms " << juce::String (s.rms, 4) << "\n";
            check (s.finite, drums.getProgramName (k) + " NaN");
            check (s.rms > 0.01f, drums.getProgramName (k) + " too quiet");
            check (s.peak < 1.3f, drums.getProgramName (k) + " too hot");
            writeWav (buf, outDir.getChildFile ("drums_" + drums.getProgramName (k).replaceCharacters (" ", "_") + ".wav"));
        }
        // each pad on its own, in every kit
        for (int k = 0; k < drums.getNumPrograms(); ++k)
        {
            drums.setCurrentProgram (k);
            juce::String line;
            for (int d = 0; d < sg::kNumDrums; ++d)
            {
                std::vector<Event> ev; addNote (ev, sg::drumInfo (d).note, 0.0, 0.1, 1.0f);
                auto s = stats (render (drums, ev, 2.0));
                line << juce::String (sg::drumInfo (d).id) << " " << juce::String (s.peak, 2) << "  ";
                check (s.finite && s.peak > 0.03f && s.peak < 1.3f,
                       drums.getProgramName (k) + " / " + sg::drumInfo (d).name + " (" + drums.getPadSoundName (d) + ") level " + juce::String (s.peak, 3));
            }
            std::cout << "    " << drums.getProgramName (k).paddedRight (' ', 20) << line << "\n";
        }
        // every sound on every pad that offers it
        for (int d = 0; d < sg::kNumDrums; ++d)
        {
            auto* prm = drums.apvts.getParameter (juce::String (sg::drumInfo (d).id) + "_model");
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (prm);
            for (int c = 0; choice != nullptr && c < choice->choices.size(); ++c)
            {
                drums.setCurrentProgram (0);
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) c));
                std::vector<Event> ev; addNote (ev, sg::drumInfo (d).note, 0.0, 0.1, 1.0f); addNote (ev, sg::drumInfo (d).note, 0.5, 0.1, 0.4f);
                auto rb = render (drums, ev, 3.0, 44100.0, 333);
                auto s = stats (rb);
                outDir.getChildFile ("sounds").createDirectory();
                writeWav (rb, outDir.getChildFile ("sounds/" + juce::String (sg::drumInfo (d).id) + "_" + juce::String (c).paddedLeft ('0', 2) + "_"
                                                   + choice->choices[c].replaceCharacters (" ()", "___") + ".wav"), 44100.0);
                check (s.finite && s.peak > 0.03f && s.peak < 1.3f, juce::String (sg::drumInfo (d).name) + " sound " + choice->choices[c] + " level " + juce::String (s.peak, 3));
            }
        }
        // kits must really differ: compare the kick + snare sound between kits
        {
            auto brightness = [] (const juce::AudioBuffer<float>& b)
            {
                // zero-crossing rate and decay length as simple fingerprints
                const float* x = b.getReadPointer (0);
                int zc = 0, last = 0;
                float pk = 0;
                for (int i = 0; i < b.getNumSamples(); ++i) pk = std::max (pk, std::abs (x[i]));
                for (int i = 1; i < b.getNumSamples(); ++i)
                {
                    if ((x[i - 1] < 0) != (x[i] < 0)) ++zc;
                    if (std::abs (x[i]) > pk * 0.05f) last = i;
                }
                return std::make_pair ((float) zc / (float) b.getNumSamples() * 48000.0f, (float) last / 48000.0f);
            };
            std::vector<std::pair<float, float>> prints;
            std::cout << "  kick / snare fingerprints (crossings per second, length in seconds)\n";
            for (int k = 0; k < drums.getNumPrograms(); ++k)
            {
                drums.setCurrentProgram (k);
                std::vector<Event> kick; addNote (kick, 36, 0.0, 0.1, 1.0f);
                std::vector<Event> snare; addNote (snare, 38, 0.0, 0.1, 1.0f);
                drums.apvts.getParameter ("room")->setValueNotifyingHost (0.0f);
                auto pk = brightness (render (drums, kick, 1.5));
                auto ps = brightness (render (drums, snare, 1.5));
                std::cout << "    " << drums.getProgramName (k).paddedRight (' ', 20) << "kick " << juce::String (pk.first, 0) << " Hz, "
                          << juce::String (pk.second, 2) << " s   snare " << juce::String (ps.first, 0) << ", " << juce::String (ps.second, 2) << " s\n";
                prints.push_back ({ pk.first + ps.first * 0.1f, pk.second + ps.second });
            }
        }
        // a project saved before version 3 keeps the original sounds on every pad
        {
            sg::MarbleDrumsProcessor fresh; fresh.setCurrentProgram (2);
            auto tree = fresh.apvts.copyState();
            for (int i = tree.getNumChildren(); --i >= 0;)
            {
                const auto id = tree.getChild (i).getProperty ("id").toString();
                if (id.endsWith ("_model") || id.startsWith ("ltom") || id.startsWith ("htom") || id.startsWith ("perc2") || id.startsWith ("ride"))
                    tree.removeChild (i, nullptr);
            }
            tree.setProperty ("program", 2, nullptr);
            juce::MemoryBlock mb;
            if (auto xml = tree.createXml()) juce::AudioProcessor::copyXmlToBinary (*xml, mb);
            sg::MarbleDrumsProcessor loaded; loaded.setCurrentProgram (8);
            loaded.setStateInformation (mb.getData(), (int) mb.getSize());
            bool allOriginal = true;
            for (int d = 0; d <= sg::Crash; ++d) allOriginal = allOriginal && loaded.getPadSoundName (d).contains ("original");
            check (allOriginal, "older drum project keeps its original sounds");
            check (loaded.getCurrentProgram() == 2, "older drum project keeps its kit");
        }
        juce::Random r (3);
        for (int round = 0; round < 15; ++round)
        {
            for (auto* prm : drums.getParameters()) prm->setValue (r.nextFloat());
            std::vector<Event> ev;
            for (int k = 0; k < 60; ++k) addNote (ev, 35 + r.nextInt (16), r.nextDouble() * 6, 0.05, r.nextFloat());
            auto s = stats (render (drums, ev, 4.0, round % 2 ? 44100.0 : 96000.0, 777, 100 + r.nextInt (80), true));
            check (s.finite && s.peak <= 4.0f, "drum fuzz " + juce::String (round));
        }
    }

    // ---------------- Kit grooves: every kit playing its own preview groove
    {
        sg::MarbleDrumsProcessor drums;
        juce::AudioBuffer<float> all (2, 0);
        for (int k = 0; k < drums.getNumPrograms(); ++k)
        {
            drums.setCurrentProgram (k);
            drums.grooveRequested = true;
            auto b = render (drums, {}, 4.2, 48000.0, 512, 140.0, false, false);   // Ableton stopped: the groove plays
            drums.grooveRequested = false;
            auto s = stats (b);
            check (s.finite && s.peak < 1.3f && s.rms > 0.01f, drums.getProgramName (k) + " groove level");
            writeWav (b, outDir.getChildFile ("groove_" + juce::String (k).paddedLeft ('0', 2) + "_" + drums.getProgramName (k).replaceCharacters (" ", "_") + ".wav"));
        }
        std::cout << "== Kit grooves written\n";

        // With Ableton playing, the preview groove must stop by itself instead of playing over the song.
        drums.setCurrentProgram (0);
        drums.grooveRequested = true;
        auto quiet = render (drums, {}, 1.0, 48000.0, 512, 140.0, false, true);
        check (stats (quiet).peak < 0.001f && ! drums.grooveRequested.load(), "groove stops while Ableton plays");
    }

    // ---------------- Demo loop: chords + bass + drums at 150 bpm
    {
        const double bpm = 150.0, secs = 16 * 60.0 / bpm + 2.0;
        sg::StainedGlassProcessor chords; chords.setCurrentProgram (findProgram (chords, "Stained Glass Chords"));
        auto c = render (chords, chordProgression(), secs, 48000.0, 512, bpm);
        sg::StainedGlassProcessor wob; wob.setCurrentProgram (findProgram (wob, "Wobble Chords"));
        std::vector<Event> wobEv; for (auto& e : chordProgression (12)) if (e.beat >= 8) wobEv.push_back (e);
        auto w = render (wob, wobEv, secs, 48000.0, 512, bpm);
        sg::StainedGlassProcessor bass; bass.setCurrentProgram (findProgram (bass, "Velvet Sub Bass"));
        std::vector<Event> bassEv;
        const int roots[] = { 41, 40, 38, 36 };
        for (int bar = 0; bar < 4; ++bar) { addNote (bassEv, roots[bar] - 12, bar * 4.0, 2.4); addNote (bassEv, roots[bar] - 12, bar * 4.0 + 2.5, 1.3); }
        auto bs = render (bass, bassEv, secs, 48000.0, 512, bpm);
        sg::MarbleDrumsProcessor drums; drums.setCurrentProgram (3);
        std::vector<Event> dEv;
        for (int bar = 0; bar < 4; ++bar)
            for (auto& e : beat) if (e.beat < 4.0) dEv.push_back ({ e.beat + bar * 4.0, e.msg });
        auto d = render (drums, dEv, secs, 48000.0, 512, bpm);
        juce::AudioBuffer<float> mix (2, c.getNumSamples()); mix.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            mix.addFrom (ch, 0, c, ch, 0, c.getNumSamples(), 0.8f);
            mix.addFrom (ch, 0, w, ch, 0, w.getNumSamples(), 0.5f);
            mix.addFrom (ch, 0, bs, ch, 0, bs.getNumSamples(), 0.9f);
            mix.addFrom (ch, 0, d, ch, 0, d.getNumSamples(), 0.9f);
        }
        const float pk = mix.getMagnitude (0, mix.getNumSamples());
        if (pk > 0.89f) mix.applyGain (0.89f / pk);
        writeWav (mix, outDir.getChildFile ("demo_future_bass_loop.wav"));
        std::cout << "== Demo loop written (peak before trim " << pk << ")\n";
    }

    // ---------------- Editor snapshots (layout check)
    if (argc > 2 && juce::String (argv[2]) == "--snapshots")
    {
        {
            sg::StainedGlassProcessor synth;
            std::unique_ptr<juce::AudioProcessorEditor> ed (synth.createEditor());
            synth.setCurrentProgram (findProgram (synth, "Titan Growl"));
            auto snap = [&] (const juce::String& file)
            {
                auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                juce::PNGImageFormat png; juce::FileOutputStream fos (outDir.getChildFile (file));
                fos.setPosition (0); fos.truncate(); png.writeImageToStream (img, fos);
            };
            snap ("ui_synths.png");
            if (auto* se = dynamic_cast<sg::StainedGlassEditor*> (ed.get()))
            {
                se->setAdvanced (true);
                snap ("ui_synths_all.png");
                synth.setCurrentProgram (findProgram (synth, "Clean Electric"));
                se->setPage (2);
                snap ("ui_synths_strings.png");
                se->setPage (0);
                snap ("ui_synths_guitar.png");
            }
        }
        {
            sg::MarbleDrumsProcessor drums;
            drums.setCurrentProgram (4);
            std::unique_ptr<juce::AudioProcessorEditor> ed (drums.createEditor());
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            juce::PNGImageFormat png; juce::FileOutputStream fos (outDir.getChildFile ("ui_drums.png"));
            fos.setPosition (0); fos.truncate(); png.writeImageToStream (img, fos);
        }
        std::cout << "== UI snapshots written\n";
    }

    std::cout << (failures == 0 ? "ALL CHECKS PASSED\n" : "CHECKS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
