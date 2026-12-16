#include "DrumsProcessor.h"
#include "DrumsEditor.h"
#include <cstring>

namespace sg
{
namespace
{
// Note numbers follow Ableton's Drum Rack layout (C1 = MIDI 36).
const DrumInfo kDrums[kNumDrums] = {
    { "kick",  "Kick",       36, "C1",  "Punch",      FKick,   "Marble (original)" },
    { "rim",   "Rim",        37, "C#1", "Click",      FRim,    "Marble (original)" },
    { "snare", "Snare",      38, "D1",  "Snap",       FSnare,  "Marble (original)" },
    { "clap",  "Clap",       39, "D#1", "Brightness", FClap,   "Marble (original)" },
    { "snap",  "Snap",       40, "E1",  "Brightness", FPerc,   "Finger Snap (original)" },
    { "chat",  "Closed Hat", 42, "F#1", "Brightness", FHat,    "Marble (original)" },
    { "perc",  "Perc",       45, "A1",  "Shimmer",    FPerc,   "Glass Perc (original)" },
    { "ohat",  "Open Hat",   46, "A#1", "Brightness", FHat,    "Marble (original)" },
    { "crash", "Crash",      49, "C#2", "Brightness", FCymbal, "Marble (original)" },
    { "ltom",  "Low Tom",    41, "F1",  "Tone",       FTom,    "808 Tom" },
    { "htom",  "High Tom",   43, "G1",  "Tone",       FTom,    "808 Tom" },
    { "perc2", "Perc 2",     47, "B1",  "Tone",       FPerc,   "Shaker" },
    { "ride",  "Ride",       51, "D#2", "Tone",       FCymbal, "Ride" },
};

// Reverb send of the original version 1 sounds.
const float kSends[9] = { 0.04f, 0.3f, 0.55f, 0.6f, 0.5f, 0.12f, 0.5f, 0.2f, 0.3f };
const float kMetalRatios[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };

using Models = std::vector<std::pair<const char*, const char*>>; // pad id, sound name
struct Kit { const char* name; const char* category; const char* description;
             std::vector<std::pair<juce::String, float>> values; Models models; };

// Only append kits: projects store the kit's position.
const std::vector<Kit>& kits()
{
    static const std::vector<Kit> list {
        { "Marble Club", "Future Bass", "The original kit: warm kick, glassy perc, airy claps.", {}, {} },
        { "Glass Garage", "Future Bass", "Tighter and brighter, with crisp hats and a quick snare.", {
            { "kick_decay", 0.7f }, { "kick_tone", 0.65f }, { "kick_tune", 2 },
            { "snare_tone", 0.75f }, { "snare_decay", 0.8f }, { "snare_tune", 3 },
            { "chat_tone", 0.8f }, { "chat_decay", 0.8f }, { "chat_level", 0.6f },
            { "ohat_decay", 0.7f }, { "rim_level", 0.6f }, { "room", 0.15f }, { "glue", 0.35f } }, {} },
        { "Velvet Night", "Future Bass", "Darker and longer, with a big soft room.", {
            { "kick_decay", 1.8f }, { "kick_tune", -3 }, { "kick_tone", 0.3f },
            { "snare_decay", 1.4f }, { "snare_tune", -2 }, { "snare_tone", 0.4f },
            { "clap_decay", 1.5f }, { "chat_tone", 0.3f }, { "ohat_tone", 0.3f },
            { "room", 0.45f }, { "room_size", 0.85f }, { "glue", 0.2f } }, {} },
        { "Future Bounce", "Future Bass", "Punchy snare and claps up front for drops.", {
            { "kick_tone", 0.8f }, { "kick_decay", 1.1f },
            { "snare_level", 0.9f }, { "snare_decay", 1.3f }, { "snare_tone", 0.65f },
            { "clap_level", 0.7f }, { "snap_level", 0.7f },
            { "room", 0.35f }, { "room_size", 0.7f }, { "glue", 0.45f } }, {} },

        // ---- UK house
        { "Southbank Garage", "UK House", "Two-step UK garage: tight kick, cracking snare, shakers and bongos.", {
            { "kick_tune", 1 }, { "chat_decay", 0.7f }, { "chat_tone", 0.6f }, { "ohat_decay", 0.8f },
            { "snap_level", 0.5f }, { "perc_level", 0.55f }, { "perc2_level", 0.45f },
            { "room", 0.18f }, { "room_size", 0.45f }, { "glue", 0.4f } },
          { { "kick", "Garage Tight" }, { "snare", "Garage Crack" }, { "clap", "Garage Tight" }, { "rim", "909 Rim" },
            { "snap", "Shaker" }, { "chat", "909 Crisp" }, { "ohat", "909 Crisp" }, { "perc", "Bongo" }, { "perc2", "Tambourine" },
            { "ltom", "Low Conga" }, { "htom", "Low Conga" }, { "crash", "Sizzle" }, { "ride", "909 Ride" } } },
        { "Peckham Warehouse", "UK House", "Punchy 909 house: big clap, open hats, cowbell and claves.", {
            { "kick_decay", 1.1f }, { "clap_level", 0.75f }, { "ohat_level", 0.5f }, { "perc_level", 0.45f },
            { "room", 0.22f }, { "glue", 0.45f } },
          { { "kick", "House 909" }, { "snare", "House 909" }, { "clap", "House 909" }, { "rim", "Clave" },
            { "snap", "Shaker" }, { "chat", "909 Crisp" }, { "ohat", "909 Crisp" }, { "perc", "808 Cowbell" }, { "perc2", "Shaker" },
            { "ltom", "909 Tom" }, { "htom", "909 Tom" }, { "crash", "Festival Crash" }, { "ride", "909 Ride" } } },
        { "Night Bus Deep", "UK House", "Deep, dusty house: round kick, real hand claps, congas and a ride bell.", {
            { "kick_tune", -1 }, { "chat_tone", 0.4f }, { "room", 0.35f }, { "room_size", 0.7f }, { "glue", 0.3f } },
          { { "kick", "Deep House Round" }, { "snare", "Lo-Fi Snare" }, { "clap", "Real Hands" }, { "rim", "Wood Tick" },
            { "snap", "Shaker" }, { "chat", "Dusty Hat" }, { "ohat", "Dusty Hat" }, { "perc", "Conga" }, { "perc2", "Bongo" },
            { "ltom", "Low Conga" }, { "htom", "Low Conga" }, { "crash", "Sizzle" }, { "ride", "Ride Bell" } } },

        // ---- EDM
        { "Mainstage", "EDM", "Big-room festival kit: distorted kick, stacked claps, huge crash and a laser.", {
            { "kick_decay", 1.1f }, { "room", 0.3f }, { "room_size", 0.75f }, { "glue", 0.55f } },
          { { "kick", "Big Room Distorted" }, { "snare", "Festival Big" }, { "clap", "Festival Stack" }, { "rim", "909 Rim" },
            { "snap", "Shaker" }, { "chat", "Trap Tick" }, { "ohat", "909 Crisp" }, { "perc", "Laser Zap" }, { "perc2", "Tambourine" },
            { "ltom", "909 Tom" }, { "htom", "909 Tom" }, { "crash", "Festival Crash" }, { "ride", "Sizzle" } } },
        { "Drop Zone", "EDM", "Heavy bass-music drops: punchy kick, giant snare, metallic hats and zaps.", {
            { "snare_level", 0.9f }, { "snare_decay", 1.4f }, { "snare_tune", -2 },
            { "room", 0.4f }, { "room_size", 0.85f }, { "glue", 0.5f } },
          { { "kick", "Pop Punch" }, { "snare", "Festival Big" }, { "clap", "808 Clap" }, { "rim", "909 Rim" },
            { "snap", "Laser Zap" }, { "chat", "808 Metal" }, { "ohat", "808 Metal" }, { "perc", "Clave" }, { "perc2", "Laser Zap" },
            { "ltom", "808 Tom" }, { "htom", "808 Tom" }, { "crash", "Festival Crash" }, { "ride", "Sizzle" } } },
        { "Neon Festival", "EDM", "Progressive and electro: long 909 kick, snappy 808 snare, ride and tambourine.", {
            { "kick_decay", 1.4f }, { "kick_tone", 0.7f }, { "room", 0.3f }, { "glue", 0.4f } },
          { { "kick", "House 909" }, { "snare", "808 Snappy" }, { "clap", "House 909" }, { "rim", "Clave" },
            { "snap", "Tambourine" }, { "chat", "909 Crisp" }, { "ohat", "808 Metal" }, { "perc", "808 Cowbell" }, { "perc2", "Shaker" },
            { "ltom", "909 Tom" }, { "htom", "909 Tom" }, { "crash", "Festival Crash" }, { "ride", "Ride" } } },

        // ---- General
        { "Live Room", "General", "A played acoustic kit: real kick, snare with wires, side stick, toms and cymbals.", {
            { "ohat_decay", 0.8f }, { "room", 0.35f }, { "room_size", 0.55f }, { "glue", 0.25f }, { "master_vol", -3.0f } },
          { { "kick", "Acoustic Kick" }, { "snare", "Acoustic Snare" }, { "clap", "Real Hands" }, { "rim", "Side Stick" },
            { "snap", "Tambourine" }, { "chat", "Acoustic Hat" }, { "ohat", "Acoustic Hat" }, { "perc", "Conga" }, { "perc2", "Shaker" },
            { "ltom", "Acoustic Tom" }, { "htom", "Acoustic Tom" }, { "crash", "Acoustic Crash" }, { "ride", "Ride" } } },
        { "808 Classic", "General", "The classic drum machine: booming kick, snappy snare, cowbell and claves.", {
            { "room", 0.15f }, { "glue", 0.3f } },
          { { "kick", "808 Boom" }, { "snare", "808 Snappy" }, { "clap", "808 Clap" }, { "rim", "Clave" },
            { "snap", "Shaker" }, { "chat", "808 Metal" }, { "ohat", "808 Metal" }, { "perc", "808 Cowbell" }, { "perc2", "Conga" },
            { "ltom", "808 Tom" }, { "htom", "808 Tom" }, { "crash", "Sizzle" }, { "ride", "909 Ride" } } },
        { "Lo-Fi Tape", "General", "Crunchy, dusty beats with soft hands, woodblock and a triangle.", {
            { "chat_tone", 0.35f }, { "room", 0.3f }, { "glue", 0.35f } },
          { { "kick", "Dusty Lo-Fi" }, { "snare", "Lo-Fi Snare" }, { "clap", "Real Hands" }, { "rim", "Wood Tick" },
            { "snap", "Shaker" }, { "chat", "Dusty Hat" }, { "ohat", "Dusty Hat" }, { "perc", "Woodblock" }, { "perc2", "Triangle" },
            { "ltom", "Low Conga" }, { "htom", "Low Conga" }, { "crash", "Sizzle" }, { "ride", "Ride Bell" } } },
        { "Pop Clean", "General", "Modern pop and trap: tight punchy kick, crisp snare, finger snaps and ticking hats.", {
            { "snap_level", 0.7f }, { "room", 0.2f }, { "glue", 0.35f } },
          { { "kick", "Pop Punch" }, { "snare", "Trap Tight" }, { "clap", "Garage Tight" }, { "rim", "909 Rim" },
            { "snap", "Finger Snap (original)" }, { "chat", "Trap Tick" }, { "ohat", "909 Crisp" }, { "perc", "Clave" }, { "perc2", "Shaker" },
            { "ltom", "808 Tom" }, { "htom", "808 Tom" }, { "crash", "Festival Crash" }, { "ride", "Ride" } } },
        // ---- v6: kits after Randy's reference artists
        { "Sweetener Pop", "Pop & Trap", "Ariana-style pop and R&B: a knocking kick, layered clap and snap, shimmering hats and rolls.", {
            { "kick_level", 0.95f }, { "clap_level", 0.75f }, { "snap_level", 0.6f }, { "chat_level", 0.55f },
            { "room", 0.2f }, { "room_size", 0.5f }, { "glue", 0.45f }, { "crunch", 0.25f } },
          { { "kick", "Pop Knock" }, { "snare", "Trap Tight" }, { "clap", "Layered Pop Clap" }, { "rim", "909 Rim" },
            { "snap", "Trap Snap" }, { "chat", "Pop Shimmer Hat" }, { "ohat", "909 Crisp" }, { "perc", "Glass Perc (original)" }, { "perc2", "Shaker" },
            { "ltom", "808 Tom" }, { "htom", "808 Tom" }, { "crash", "Sizzle" }, { "ride", "Ride Bell" } } },
        { "Wonky Crunch", "Pop & Trap", "Flume-style: a crunchy short kick, a hard snap snare, ticking hats and a heavy, squashed sound.", {
            { "kick_decay", 0.8f }, { "snare_level", 0.85f }, { "room", 0.2f }, { "room_size", 0.4f }, { "glue", 0.6f }, { "crunch", 0.55f } },
          { { "kick", "Electroclash Crunch" }, { "snare", "Garage Crack" }, { "clap", "808 Clap" }, { "rim", "909 Rim" },
            { "snap", "Trap Snap" }, { "chat", "Trap Tick" }, { "ohat", "808 Metal" }, { "perc", "Laser Zap" }, { "perc2", "Clave" },
            { "ltom", "808 Tom" }, { "htom", "808 Tom" }, { "crash", "Sizzle" }, { "ride", "909 Ride" } } },
        { "Robot Disco", "Disco & French House", "Daft Punk disco: a warm thump on every beat, a real snare and claps, open hats on the offbeat and a syndrum.", {
            { "ohat_level", 0.55f }, { "clap_level", 0.6f }, { "room", 0.25f }, { "room_size", 0.55f }, { "glue", 0.5f }, { "crunch", 0.15f } },
          { { "kick", "Disco Thump" }, { "snare", "Disco Snare" }, { "clap", "Disco Hand Clap" }, { "rim", "Side Stick" },
            { "snap", "Tambourine" }, { "chat", "Acoustic Hat" }, { "ohat", "Disco Open Hat" }, { "perc", "808 Cowbell" }, { "perc2", "Shaker" },
            { "ltom", "Disco Syndrum" }, { "htom", "Disco Syndrum" }, { "crash", "Acoustic Crash" }, { "ride", "Ride" } } },
        { "Cinematic Glow", "Cinematic", "Odesza-style: a deep boom, a huge clap, marching snare rolls, big toms and woodblock fills.", {
            { "kick_decay", 1.2f }, { "clap_level", 0.8f }, { "ltom_level", 0.8f }, { "htom_level", 0.7f },
            { "room", 0.45f }, { "room_size", 0.9f }, { "glue", 0.4f } },
          { { "kick", "Cinematic Boom" }, { "snare", "Marching Snare" }, { "clap", "Big Cinematic Clap" }, { "rim", "Wood Tick" },
            { "snap", "Finger Snap (original)" }, { "chat", "Trap Tick" }, { "ohat", "909 Crisp" }, { "perc", "Woodblock" }, { "perc2", "Shaker" },
            { "ltom", "Cinematic Tom" }, { "htom", "Cinematic Tom" }, { "crash", "Festival Crash" }, { "ride", "Sizzle" } } },
        { "Pink Garage Breaks", "Garage & Jungle", "PinkPantheress-style: a tight kick, a rimshot backbeat, quiet swung shakers and chopped breakbeat hits, clipped hard.", {
            { "rim_level", 0.85f }, { "snap_level", 0.45f }, { "chat_level", 0.5f },
            { "room", 0.15f }, { "room_size", 0.4f }, { "glue", 0.45f }, { "crunch", 0.6f } },
          { { "kick", "Break Kick" }, { "snare", "Break Snare" }, { "clap", "Garage Tight" }, { "rim", "Garage Rimshot" },
            { "snap", "Shaker" }, { "chat", "Break Hat" }, { "ohat", "Break Hat" }, { "perc", "Bongo" }, { "perc2", "Tambourine" },
            { "ltom", "Low Conga" }, { "htom", "Low Conga" }, { "crash", "Sizzle" }, { "ride", "Ride" } } },
        { "Dare Electroclash", "Electroclash", "The Dare and bloghouse: a crunchy kick on every beat, a dirty snare and clap, cowbell and fast hats.", {
            { "kick_level", 0.95f }, { "snare_level", 0.85f }, { "clap_level", 0.7f }, { "perc_level", 0.45f },
            { "room", 0.18f }, { "room_size", 0.45f }, { "glue", 0.55f }, { "crunch", 0.45f } },
          { { "kick", "Electroclash Crunch" }, { "snare", "Electroclash Snare" }, { "clap", "808 Clap" }, { "rim", "909 Rim" },
            { "snap", "Tambourine" }, { "chat", "808 Metal" }, { "ohat", "909 Crisp" }, { "perc", "808 Cowbell" }, { "perc2", "Shaker" },
            { "ltom", "909 Tom" }, { "htom", "909 Tom" }, { "crash", "Festival Crash" }, { "ride", "909 Ride" } } },
    };
    return list;
}

// Preview grooves, one per kit type. 32 steps (two bars of 16ths).
struct Hit { int step; int pad; float vel; };
struct Groove { double bpm; float swing; std::vector<Hit> hits; };

std::vector<Hit> everyStep (int pad, int from, int stepBy, float velOn, float velOff, int count = 32)
{
    std::vector<Hit> h;
    for (int st = from; st < count; st += stepBy) h.push_back ({ st, pad, (st % 4 == 0) ? velOn : velOff });
    return h;
}

const Groove& grooveFor (const char* category)
{
    static const Groove house = []
    {
        Groove g { 124.0, 0.58f, {} };
        for (int b = 0; b < 32; b += 4) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 4, 12, 20, 28 }) g.hits.push_back ({ b, Clap, 0.9f });
        for (int b = 2; b < 32; b += 4) g.hits.push_back ({ b, OpenHat, 0.7f });
        for (int b = 0; b < 32; ++b) if (b % 4 != 2) g.hits.push_back ({ b, ClosedHat, b % 2 ? 0.45f : 0.6f });
        for (int b = 0; b < 32; ++b) g.hits.push_back ({ b, Snap, b % 2 ? 0.5f : 0.3f });
        for (int b : { 3, 11, 19, 27, 30 }) g.hits.push_back ({ b, Perc, 0.7f });
        for (int b : { 7, 15, 23 }) g.hits.push_back ({ b, Perc2, 0.6f });
        g.hits.push_back ({ 31, Rim, 0.7f });
        return g;
    }();
    static const Groove edm = []
    {
        Groove g { 128.0, 0.5f, {} };
        for (int b = 0; b < 32; b += 4) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 4, 12, 20, 28 }) { g.hits.push_back ({ b, Snare, 0.95f }); g.hits.push_back ({ b, Clap, 0.85f }); }
        for (int b = 2; b < 32; b += 4) g.hits.push_back ({ b, OpenHat, 0.75f });
        for (int b = 0; b < 32; b += 2) if (b % 4 != 2) g.hits.push_back ({ b, ClosedHat, 0.55f });
        g.hits.push_back ({ 0, Crash, 0.9f });
        for (int b : { 14, 30 }) g.hits.push_back ({ b, Perc, 0.7f });
        for (int b : { 26, 27 }) g.hits.push_back ({ b, Snare, 0.6f });
        g.hits.push_back ({ 23, Perc2, 0.6f });
        return g;
    }();
    static const Groove futureBass = []
    {
        Groove g { 150.0, 0.5f, {} };
        for (int b : { 0, 10, 16, 26, 27 }) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 8, 24 }) { g.hits.push_back ({ b, Snare, 0.95f }); g.hits.push_back ({ b, Clap, 0.7f }); g.hits.push_back ({ b, Snap, 0.6f }); }
        for (int b = 0; b < 32; b += 2) g.hits.push_back ({ b, b == 14 || b == 30 ? OpenHat : ClosedHat, b % 4 ? 0.55f : 0.8f });
        for (int b : { 6, 21 }) g.hits.push_back ({ b, Perc, 0.7f });
        g.hits.push_back ({ 0, Crash, 0.8f });
        g.hits.push_back ({ 31, Rim, 0.6f });
        return g;
    }();
    static const Groove general = []
    {
        Groove g { 96.0, 0.54f, {} };
        for (int b : { 0, 7, 10, 16, 23 }) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 4, 12, 20 }) g.hits.push_back ({ b, Snare, 0.95f });
        for (int b = 0; b < 28; b += 2) g.hits.push_back ({ b, ClosedHat, b % 4 ? 0.5f : 0.75f });
        for (int b : { 6, 22 }) g.hits.push_back ({ b, Perc2, 0.5f });
        g.hits.push_back ({ 15, Rim, 0.6f });
        g.hits.push_back ({ 14, Perc, 0.6f });
        // a short fill on the toms to finish bar two
        for (auto [b, pad] : std::vector<std::pair<int, int>> { { 26, HighTom }, { 27, HighTom }, { 28, LowTom }, { 29, LowTom }, { 30, Snare }, { 31, Snare } })
            g.hits.push_back ({ b, pad, 0.85f });
        g.hits.push_back ({ 0, Ride, 0.6f }); g.hits.push_back ({ 8, Ride, 0.5f }); g.hits.push_back ({ 16, Ride, 0.6f });
        return g;
    }();
    static const Groove popTrap = []
    {
        // pop and trap at 140: knocking kick, backbeat clap and snap, hat rolls at the end of each bar
        Groove g { 140.0, 0.5f, {} };
        for (int b : { 0, 6, 11, 16, 22, 26 }) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 8, 24 }) { g.hits.push_back ({ b, Clap, 0.9f }); g.hits.push_back ({ b, Snap, 0.7f }); g.hits.push_back ({ b, Snare, 0.6f }); }
        for (int b = 0; b < 32; b += 2) if (b != 14 && b != 30) g.hits.push_back ({ b, ClosedHat, b % 4 ? 0.5f : 0.75f });
        for (int b : { 13, 14, 15, 29, 30, 31 }) g.hits.push_back ({ b, ClosedHat, 0.45f });
        g.hits.push_back ({ 20, Perc, 0.6f });
        g.hits.push_back ({ 0, Crash, 0.6f });
        return g;
    }();
    static const Groove disco = []
    {
        // disco and French house at 118: four on the floor, offbeat open hats, 16th hats and claps on 2 and 4
        Groove g { 118.0, 0.54f, {} };
        for (int b = 0; b < 32; b += 4) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 4, 12, 20, 28 }) { g.hits.push_back ({ b, Snare, 0.85f }); g.hits.push_back ({ b, Clap, 0.75f }); }
        for (int b = 2; b < 32; b += 4) g.hits.push_back ({ b, OpenHat, 0.7f });
        for (int b = 0; b < 32; ++b) if (b % 4 != 2) g.hits.push_back ({ b, ClosedHat, b % 2 ? 0.4f : 0.55f });
        for (int b : { 10, 26 }) g.hits.push_back ({ b, Perc, 0.55f });
        for (int b : { 29, 30, 31 }) g.hits.push_back ({ b, b == 31 ? LowTom : HighTom, 0.75f });
        return g;
    }();
    static const Groove cinematic = []
    {
        // cinematic at 100: big half-time kick and clap, marching snare roll and toms into bar three
        Groove g { 100.0, 0.5f, {} };
        for (int b : { 0, 10, 16, 19 }) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 8, 24 }) g.hits.push_back ({ b, Clap, 0.9f });
        for (int b = 0; b < 24; b += 2) g.hits.push_back ({ b, ClosedHat, b % 4 ? 0.4f : 0.6f });
        for (int b : { 6, 14, 22 }) g.hits.push_back ({ b, Perc, 0.55f });
        for (int b = 24; b < 32; ++b) g.hits.push_back ({ b, Snare, 0.4f + 0.07f * (float) (b - 24) });
        for (int b : { 26, 28, 30 }) g.hits.push_back ({ b, b == 30 ? LowTom : HighTom, 0.85f });
        g.hits.push_back ({ 0, Crash, 0.8f });
        return g;
    }();
    static const Groove garage = []
    {
        // garage and jungle at 141: kick on 1 and the "and" of 3, rimshot backbeat, quiet swung shakers and break ghost notes
        Groove g { 141.0, 0.6f, {} };
        for (int b : { 0, 10, 16, 26 }) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 4, 12, 20, 28 }) g.hits.push_back ({ b, Rim, 0.95f });
        for (int b : { 7, 15, 23, 30 }) g.hits.push_back ({ b, Snare, 0.4f });
        g.hits.push_back ({ 31, Snare, 0.85f });
        for (int b = 0; b < 32; b += 2) g.hits.push_back ({ b, Snap, 0.35f });
        for (int b = 1; b < 32; b += 4) g.hits.push_back ({ b, Snap, 0.25f });
        for (int b = 2; b < 32; b += 4) g.hits.push_back ({ b, ClosedHat, 0.5f });
        for (int b : { 14 }) g.hits.push_back ({ b, OpenHat, 0.55f });
        return g;
    }();
    static const Groove electroclash = []
    {
        // electroclash at 125: driving kick on every beat, snare and clap on 2 and 4, 16th hats and cowbell
        Groove g { 125.0, 0.5f, {} };
        for (int b = 0; b < 32; b += 4) g.hits.push_back ({ b, Kick, 1.0f });
        for (int b : { 4, 12, 20, 28 }) { g.hits.push_back ({ b, Snare, 0.9f }); g.hits.push_back ({ b, Clap, 0.7f }); }
        for (int b = 0; b < 32; ++b) g.hits.push_back ({ b, ClosedHat, b % 2 ? 0.35f : 0.6f });
        for (int b : { 6, 14, 22, 30 }) g.hits.push_back ({ b, Perc, 0.55f });
        g.hits.push_back ({ 0, Crash, 0.7f });
        return g;
    }();
    if (std::strcmp (category, "Pop & Trap") == 0) return popTrap;
    if (std::strcmp (category, "Disco & French House") == 0) return disco;
    if (std::strcmp (category, "Cinematic") == 0) return cinematic;
    if (std::strcmp (category, "Garage & Jungle") == 0) return garage;
    if (std::strcmp (category, "Electroclash") == 0) return electroclash;
    if (std::strcmp (category, "UK House") == 0) return house;
    if (std::strcmp (category, "EDM") == 0) return edm;
    if (std::strcmp (category, "General") == 0) return general;
    return futureBass;
}

int drumIndexForId (const juce::String& id)
{
    for (int d = 0; d < kNumDrums; ++d)
        if (id == kDrums[d].id) return d;
    return -1;
}
} // namespace

int modelForChoice (int drum, int choice)
{
    const auto& list = familyModels (kDrums[juce::jlimit (0, kNumDrums - 1, drum)].family);
    return list[(size_t) juce::jlimit (0, (int) list.size() - 1, choice)];
}

int choiceForModelName (int drum, const juce::String& name)
{
    const auto& list = familyModels (kDrums[juce::jlimit (0, kNumDrums - 1, drum)].family);
    for (int i = 0; i < (int) list.size(); ++i)
        if (name == drumModels()[(size_t) list[(size_t) i]].name) return i;
    return -1;
}

const DrumInfo& drumInfo (int index) { return kDrums[juce::jlimit (0, kNumDrums - 1, index)]; }

//==============================================================================
void DrumVoice::trigger (int slot, float velocity, const DrumSettings& s, double sampleRate, Noise& rng, float norm, const Recipe* forced)
{
    const auto& models = drumModels();
    rec = forced != nullptr ? forced : &models[(size_t) juce::jlimit (0, (int) models.size() - 1, s.model)];
    declick = active ? lastOut : 0.0f; // smooth over the jump when a ringing drum is re-hit
    declickCoef = std::exp (-1.0f / (0.003f * (float) sampleRate));
    sr = sampleRate;
    dtSec = (float) (1.0 / sr);
    t = 0.0f;
    vel = velocity;
    tone = s.tone;
    phase1 = phase2 = phaseMod = 0.0f;
    chokeGain = 1.0f;
    quiet = false;
    noise.seed (rng.state ^ (uint32_t) (slot * 7919 + 13));
    for (auto& p : metalPhase) p = rng.uni();
    f1.reset(); f2.reset(); fb.reset(); fc.reset();
    const float fs = (float) sr;
    const Recipe& r = *rec;

    if (r.classic >= 0)
    {
        // The original version 1 sound, unchanged.
        type = (slot == OpenHat && r.classic == ClosedHat) ? (int) OpenHat : r.classic;
        level = s.level * (0.35f + 0.65f * velocity);
        freqScale = semisToRatio (s.tune);
        decayScale = s.decay;
        send = kSends[type];
    switch (type)
    {
        case Kick:      ampTau = 0.28f * decayScale; f1.design (2, 1500.0f, 0.7f, fs); break;
        case Rim:       ampTau = 0.012f * decayScale; f1.design (1, 3800.0f * freqScale, 2.5f, fs); break;
        case Snare:     ampTau = 0.15f * decayScale; f1.design (2, 1400.0f, 0.7f, fs); f2.design (0, 9500.0f, 0.7f, fs); break;
        case Clap:      ampTau = 0.13f * decayScale; f1.design (1, (900.0f + tone * 1600.0f) * freqScale, 1.4f, fs); f2.design (2, 500.0f, 0.7f, fs); break;
        case Snap:      ampTau = 0.03f * decayScale; f1.design (1, (1800.0f + tone * 2200.0f) * freqScale, 3.0f, fs); break;
        case ClosedHat: ampTau = 0.045f * decayScale; f1.design (2, (9500.0f - tone * 3500.0f) * freqScale, 0.8f, fs); f2.design (2, 6000.0f, 0.7f, fs); break;
        case OpenHat:   ampTau = 0.35f * decayScale; f1.design (2, (9000.0f - tone * 3500.0f) * freqScale, 0.8f, fs); f2.design (2, 5500.0f, 0.7f, fs); break;
        case Crash:     ampTau = 1.1f * decayScale; f1.design (2, (7000.0f - tone * 3000.0f) * freqScale, 0.7f, fs); f2.design (0, 15000.0f, 0.7f, fs); break;
        case Perc:      ampTau = 0.35f * decayScale; break;
        default: break;
    }
        active = true;
        return;
    }

    type = slot;
    const float hum = r.humanize;
    const float tuneSemis = s.tune + (hum > 0.0f ? (rng.uni() - 0.5f) * 0.5f * hum : 0.0f);
    const float velVar = hum > 0.0f ? 1.0f + (rng.uni() - 0.5f) * 0.2f * hum : 1.0f;
    level = s.level * (0.35f + 0.65f * velocity) * velVar * r.gain * norm;
    freqScale = semisToRatio (tuneSemis) * (slot == HighTom ? 1.5f : 1.0f);
    decayScale = s.decay * (slot == OpenHat ? 6.0f : 1.0f);
    toneGain = std::exp2 ((tone - 0.5f) * 1.2f);
    send = r.send;

    for (int k = 0; k < r.nModes; ++k)
    {
        mPhase[(size_t) k] = r.family == FCymbal ? rng.uni() : 0.0f;
        mEnv[(size_t) k] = r.mgain[(size_t) k];
        mCoef[(size_t) k] = std::exp (-1.0f / (std::max (0.001f, r.bodyTau * r.tauRel[(size_t) k] * decayScale) * fs));
    }
    p1 = r.pAmt; p2 = r.pAmt2;
    pc1 = std::exp (-1.0f / (std::max (0.0005f, r.pTau) * fs));
    pc2 = std::exp (-1.0f / (std::max (0.0005f, r.pTau2) * fs));
    bodyDrive = r.bodyDrive > 1.0f ? r.bodyDrive * (0.6f + 0.8f * tone) : 1.0f;
    bodyNorm = bodyDrive > 1.0f ? 1.0f / std::tanh (bodyDrive) : 1.0f;

    const float fmul = toneGain * std::sqrt (freqScale);
    if (r.bfType >= 0) fb.design (r.bfType, r.bfFreq * freqScale, r.bfQ, fs);
    if (r.f1Type >= 0) f1.design (r.f1Type, r.f1Freq * fmul, r.f1Q, fs);
    if (r.f2Type >= 0) f2.design (r.f2Type, r.f2Freq * fmul, r.f2Q, fs);
    fc.design (0, r.clickFreq * toneGain, 0.7f, fs);

    noiseTauEff = std::max (0.001f, r.nTau * decayScale);
    const int nb = juce::jlimit (1, 8, r.bursts);
    for (int i = 0; i < nb; ++i)
        burstStart[(size_t) i] = (float) i * r.burstGap * (1.0f + r.jitter * (rng.uni() - 0.5f));
    clickEnv = r.clickGain * (0.5f + tone);
    clickCoef = std::exp (-1.0f / (std::max (0.0003f, r.clickTau) * fs));
    holdLen = r.crushHz > 0.0f ? fs / r.crushHz : 0.0f;
    holdCount = 0.0f; held = 0.0f;
    endTime = r.nDelay + (float) (nb - 1) * r.burstGap * 1.5f + 0.03f;
    active = true;
}

float DrumVoice::next()
{
    if (! active) return 0.0f; // (declick tail is dropped once the voice ends)
    const float out = (rec != nullptr && rec->classic < 0) ? nextRecipe() : nextClassic();
    if (chokeGain < 1.0f) chokeGain *= std::exp (-1.0f / (0.004f * (float) sr));
    t += dtSec;
    if (quiet || chokeGain < 0.0005f)
        active = false;
    const float result = out * level * chokeGain + declick;
    declick *= declickCoef;
    lastOut = result;
    return result;
}

float DrumVoice::nextClassic()
{
    const float fs = (float) sr;
    float out = 0.0f;
    const float amp = std::exp (-t / ampTau);

    switch (type)
    {
        case Kick:
        {
            const float f0 = 47.0f * freqScale;
            const float f = f0 * (1.0f + 5.5f * std::exp (-t / 0.032f) + 0.6f * std::exp (-t / 0.004f));
            phase1 += f / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            float body = std::sin (kTwoPi * phase1);
            const float drive = 1.0f + tone * 4.0f;
            body = std::tanh (body * drive) / std::tanh (drive);
            const float attack = std::min (1.0f, t / 0.0008f);
            const float click = f1.process (noise.next()) * std::exp (-t / 0.0035f) * (0.15f + 0.4f * tone);
            out = body * amp * attack + click;
            break;
        }
        case Rim:
        {
            phase1 += 1700.0f * freqScale / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            phase2 += 520.0f * freqScale / fs;  if (phase2 >= 1.0f) phase2 -= 1.0f;
            const float body = (std::sin (kTwoPi * phase1) * 0.6f + std::sin (kTwoPi * phase2) * 0.4f) * amp;
            const float click = f1.process (noise.next()) * std::exp (-t / 0.004f) * (0.3f + tone);
            out = (body + click) * 0.9f;
            break;
        }
        case Snare:
        {
            const float pitchDrop = 1.0f + 0.4f * std::exp (-t / 0.01f);
            phase1 += 185.0f * freqScale * pitchDrop / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            phase2 += 330.0f * freqScale * pitchDrop / fs; if (phase2 >= 1.0f) phase2 -= 1.0f;
            const float bodyEnv = std::exp (-t / (0.06f * decayScale));
            const float body = (std::sin (kTwoPi * phase1) * 0.65f + std::sin (kTwoPi * phase2) * 0.35f) * bodyEnv;
            const float nz = f2.process (f1.process (noise.next())) * amp;
            out = body * (1.0f - tone * 0.55f) + nz * (0.45f + tone * 0.9f);
            out *= std::min (1.0f, t / 0.0005f);
            break;
        }
        case Clap:
        {
            float env = 0.0f;
            const float bursts[3] = { 0.0f, 0.009f, 0.019f };
            for (float b : bursts)
                if (t >= b) env = std::max (env, std::exp (-(t - b) / 0.0045f));
            if (t >= 0.028f) env = std::max (env, std::exp (-(t - 0.028f) / ampTau));
            out = f2.process (f1.process (noise.next())) * env * 2.2f;
            break;
        }
        case Snap:
        {
            phase1 += 1900.0f * freqScale / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            const float tick = std::sin (kTwoPi * phase1) * std::exp (-t / 0.006f) * 0.4f;
            out = (f1.process (noise.next()) * 2.4f + tick) * amp * std::min (1.0f, t / 0.0006f);
            break;
        }
        case ClosedHat:
        case OpenHat:
        case Crash:
        {
            float metal = 0.0f;
            const float spread = (type == Crash ? 1.45f : 1.0f) * freqScale;
            for (size_t k = 0; k < 6; ++k)
            {
                metalPhase[k] += kMetalRatios[k] * spread / fs;
                if (metalPhase[k] >= 1.0f) metalPhase[k] -= 1.0f;
                metal += metalPhase[k] < 0.5f ? 1.0f : -1.0f;
            }
            const float nzMix = type == Crash ? 0.8f : 0.45f;
            float x = metal * (1.0f / 6.0f) * (1.0f - nzMix) + noise.next() * nzMix;
            x = f2.process (f1.process (x));
            const float attack = std::min (1.0f, t / (type == Crash ? 0.002f : 0.0004f));
            out = x * amp * attack * (type == Crash ? 1.6f : 2.0f);
            break;
        }
        case Perc:
        {
            // Two-operator FM "glass" tone.
            const float fc = 880.0f * freqScale;
            phaseMod += fc * 3.51f / fs; if (phaseMod >= 1.0f) phaseMod -= 1.0f;
            const float index = (0.8f + tone * 4.0f) * std::exp (-t / 0.09f);
            phase1 += fc / fs; if (phase1 >= 1.0f) phase1 -= 1.0f;
            out = std::sin (kTwoPi * phase1 + index * std::sin (kTwoPi * phaseMod)) * amp * 0.7f * std::min (1.0f, t / 0.0005f);
            break;
        }
        default: break;
    }

    quiet = amp < 0.0003f && t + dtSec > 0.03f;
    return out;
}

float DrumVoice::nextRecipe()
{
    const Recipe& r = *rec;
    const float fs = (float) sr;

    float body = 0.0f, envMax = 0.0f;
    if (r.nModes > 0 && r.bodyGain > 0.0f)
    {
        const float fmulP = 1.0f + p1 + p2;
        p1 *= pc1; p2 *= pc2;
        const float base = r.f0 * freqScale * fmulP / fs;
        for (int k = 0; k < r.nModes; ++k)
        {
            float& ph = mPhase[(size_t) k];
            ph += base * r.ratio[(size_t) k];
            if (ph >= 1.0f) ph -= std::floor (ph);
            float w;
            if (r.wave == 1)      w = 4.0f * std::abs (ph - 0.5f) - 1.0f;
            else if (r.wave == 2) w = ph < 0.5f ? 1.0f : -1.0f;
            else                  w = std::sin (kTwoPi * ph);
            body += w * mEnv[(size_t) k];
            envMax = std::max (envMax, mEnv[(size_t) k]);
            mEnv[(size_t) k] *= mCoef[(size_t) k];
        }
        if (bodyDrive > 1.0f) body = std::tanh (body * bodyDrive) * bodyNorm;
        if (r.bfType >= 0) body = fb.process (body);
        body *= r.bodyGain * std::min (1.0f, t / 0.0005f);
        envMax *= r.bodyGain;
    }

    float x = 0.0f, nenv = 0.0f;
    if (r.noiseGain > 0.0f || r.metalGain > 0.0f)
    {
        const float tt = t - r.nDelay;
        if (tt >= 0.0f)
        {
            const int nb = juce::jlimit (1, 8, r.bursts);
            if (nb == 1)
                nenv = std::min (1.0f, tt / std::max (0.00001f, r.nAttack)) * std::exp (-tt / noiseTauEff);
            else
            {
                for (int i = 0; i < nb - 1; ++i)
                    if (tt >= burstStart[(size_t) i]) nenv = std::max (nenv, std::exp (-(tt - burstStart[(size_t) i]) / r.burstTau));
                const float last = burstStart[(size_t) (nb - 1)];
                if (tt >= last) nenv = std::max (nenv, std::exp (-(tt - last) / noiseTauEff));
                nenv *= std::min (1.0f, tt / 0.0003f);
            }
        }
        x = noise.next() * r.noiseGain;
        if (r.metalGain > 0.0f)
        {
            float metal = 0.0f;
            const float spread = r.metalSpread * freqScale;
            for (size_t k = 0; k < 6; ++k)
            {
                metalPhase[k] += kMetalRatios[k] * spread / fs;
                if (metalPhase[k] >= 1.0f) metalPhase[k] -= std::floor (metalPhase[k]);
                metal += metalPhase[k] < 0.5f ? 1.0f : -1.0f;
            }
            x += metal * (1.0f / 6.0f) * r.metalGain;
        }
        if (r.f1Type >= 0) x = f1.process (x);
        if (r.f2Type >= 0) x = f2.process (x);
        x *= nenv;
    }

    float click = 0.0f;
    if (clickEnv > 0.00001f)
    {
        click = fc.process (noise.next()) * clickEnv;
        clickEnv *= clickCoef;
    }

    float out = body + x + click;
    if (holdLen > 0.0f)
    {
        holdCount -= 1.0f;
        if (holdCount <= 0.0f)
        {
            holdCount += holdLen;
            held = out;
            if (r.bits > 0.0f)
            {
                const float q = std::exp2 (r.bits - 1.0f);
                held = std::round (held * q) / q;
            }
        }
        out = held;
    }
    if (r.drive > 1.0f) out = std::tanh (out * r.drive) / std::tanh (r.drive);
    if (! std::isfinite (out)) out = 0.0f;

    quiet = t > endTime && envMax < 0.0003f && nenv < 0.0003f && clickEnv < 0.0003f;
    return out;
}

// Level match: each new sound is played once at default settings and scaled to a target peak for its family.
float modelNorm (int modelIndex)
{
    static const std::vector<float> norms = []
    {
        const float targets[kNumFamilies] = { 0.9f, 0.75f, 0.7f, 0.5f, 0.5f, 0.5f, 0.7f, 0.55f };
        const int slotFor[kNumFamilies] = { Kick, Snare, Clap, Rim, ClosedHat, Crash, LowTom, Perc };
        const auto& all = drumModels();
        std::vector<float> n (all.size(), 1.0f);
        Noise rng; rng.seed (12345);
        for (size_t i = 0; i < all.size(); ++i)
        {
            if (all[i].classic >= 0) continue;
            Recipe plain = all[i]; plain.humanize = 0.0f; plain.gain = 1.0f;
            DrumVoice v;
            DrumSettings st; st.level = 1.0f; st.model = (int) i;
            v.trigger (slotFor[all[i].family], 1.0f, st, 48000.0, rng, 1.0f, &plain);
            float peak = 0.0f;
            for (int k = 0; k < 24000 && v.active; ++k) peak = std::max (peak, std::abs (v.next()));
            n[i] = peak > 0.0001f ? targets[all[i].family] / peak : 1.0f;
        }
        return n;
    }();
    return juce::isPositiveAndBelow (modelIndex, (int) norms.size()) ? norms[(size_t) modelIndex] : 1.0f;
}

//==============================================================================
MarbleDrumsProcessor::MarbleDrumsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MarbleDrums", createLayout())
{
    rng.seed ((uint32_t) juce::Time::getMillisecondCounter() | 1u);
    modelNorm (0); // work out level matching now, not on the first hit
}

juce::AudioProcessorValueTreeState::ParameterLayout MarbleDrumsProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; });
    auto semis = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; });
    auto times = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + "x"; });

    auto addPad = [&] (int d)
    {
        const juce::String id = kDrums[d].id, nm = kDrums[d].name;
        const float defLevel = (d == Clap || d == Rim || d == Snap) ? 0.6f
                             : (d == Crash || d == Ride) ? 0.45f
                             : (d == ClosedHat || d == OpenHat || d == Perc2) ? 0.55f
                             : (d == LowTom || d == HighTom) ? 0.7f : 0.8f;
        juce::NormalisableRange<float> decayRange (0.2f, 3.0f); decayRange.setSkewForCentre (1.0f);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_level", 1 }, nm + " Level", juce::NormalisableRange<float> (0, 1), defLevel, pct));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_tune", 1 }, nm + " Tune", juce::NormalisableRange<float> (-12, 12, 0.1f), 0.0f, semis));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_decay", 1 }, nm + " Length", decayRange, 1.0f, times));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id + "_tone", 1 }, nm + " " + kDrums[d].toneLabel, juce::NormalisableRange<float> (0, 1), 0.5f, pct));
    };
    // Version 1 pads first, in their original order.
    for (int d = 0; d <= Crash; ++d) addPad (d);
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "room", 1 }, "Room Amount", juce::NormalisableRange<float> (0, 1), 0.25f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "room_size", 1 }, "Room Size", juce::NormalisableRange<float> (0, 1), 0.55f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "glue", 1 }, "Glue", juce::NormalisableRange<float> (0, 1), 0.3f, pct));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master_vol", 1 }, "Volume", juce::NormalisableRange<float> (-36, 6), -6.0f,
               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    // Added in version 3: the new pads, then a sound choice for every pad.
    for (int d = Crash + 1; d < kNumDrums; ++d) addPad (d);
    for (int d = 0; d < kNumDrums; ++d)
    {
        juce::StringArray names;
        for (int m : familyModels (kDrums[d].family)) names.add (drumModels()[(size_t) m].name);
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { juce::String (kDrums[d].id) + "_model", 1 },
                                                             juce::String (kDrums[d].name) + " Sound", names,
                                                             std::max (0, choiceForModelName (d, kDrums[d].defaultModel))));
    }
    // Added in version 6: hard-clip crunch on the whole kit (UK garage, jungle and electroclash drums lean on it).
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "crunch", 1 }, "Crunch", juce::NormalisableRange<float> (0, 1), 0.0f, pct));
    return l;
}

int MarbleDrumsProcessor::getNumPrograms() { return (int) kits().size(); }
const juce::String MarbleDrumsProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, getNumPrograms()) ? juce::String (kits()[(size_t) i].name) : juce::String();
}

void MarbleDrumsProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, value] : kits()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
    for (auto& [padId, soundName] : kits()[(size_t) index].models)
    {
        const int d = drumIndexForId (padId);
        const int choice = d >= 0 ? choiceForModelName (d, soundName) : -1;
        jassert (choice >= 0); // a kit names a sound that does not exist for that pad
        if (choice >= 0)
            if (auto* rp = apvts.getParameter (juce::String (padId) + "_model"))
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) choice));
    }
}

juce::String MarbleDrumsProcessor::getKitCategory (int i)
{
    return juce::isPositiveAndBelow (i, (int) kits().size()) ? juce::String (kits()[(size_t) i].category) : juce::String();
}

juce::String MarbleDrumsProcessor::getKitDescription (int i)
{
    return juce::isPositiveAndBelow (i, (int) kits().size()) ? juce::String (kits()[(size_t) i].description) : juce::String();
}

juce::String MarbleDrumsProcessor::getPadSoundName (int d) const
{
    return drumModels()[(size_t) settingsFor (d).model].name;
}

bool MarbleDrumsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && layouts.getMainInputChannelSet().isDisabled();
}

void MarbleDrumsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto& v : voices) v.active = false;
    reverb.prepare ({ sampleRate, (juce::uint32) samplesPerBlock, 2 });
    reverb.reset();
    sendBuf.setSize (2, samplesPerBlock);
}

DrumSettings MarbleDrumsProcessor::settingsFor (int d) const
{
    const juce::String id = kDrums[d].id;
    DrumSettings s;
    s.level = apvts.getRawParameterValue (id + "_level")->load();
    s.tune  = apvts.getRawParameterValue (id + "_tune")->load();
    s.decay = apvts.getRawParameterValue (id + "_decay")->load();
    s.tone  = apvts.getRawParameterValue (id + "_tone")->load();
    s.model = modelForChoice (d, (int) apvts.getRawParameterValue (id + "_model")->load());
    return s;
}

void MarbleDrumsProcessor::trigger (int d, float velocity)
{
    if (d == ClosedHat) voices[OpenHat].choke();
    const auto st = settingsFor (d);
    voices[(size_t) d].trigger (d, velocity, st, sr, rng, modelNorm (st.model));
    recentHits.fetch_or (1u << d);
}

void MarbleDrumsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n == 0) return;
    if (sendBuf.getNumSamples() < n) sendBuf.setSize (2, n, false, false, true);
    sendBuf.clear();

    // When Ableton plays (or notes arrive from the track), the preview groove stops so it never plays over the song.
    bool hostPlays = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            hostPlays = pos->getIsPlaying();
    hostIsPlaying.store (hostPlays);
    bool hostNotes = false;
    for (const auto m : midi) if (m.getMessage().isNoteOn()) { hostNotes = true; break; }
    if ((hostPlays || hostNotes) && grooveRequested.load()) grooveRequested.store (false);

    const bool wantGroove = grooveRequested.load();
    if (wantGroove && ! grooveOn) { grooveStep = 0; grooveCountdown = 1; }
    grooveOn = wantGroove;
    const uint32_t pads = pendingPads.exchange (0);
    for (int d = 0; d < kNumDrums; ++d)
        if (pads & (1u << d)) trigger (d, 0.85f);

    const float room = apvts.getRawParameterValue ("room")->load();
    const float glue = apvts.getRawParameterValue ("glue")->load();
    const float gain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("master_vol")->load(), -36.0f);
    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = 0.3f + 0.65f * apvts.getRawParameterValue ("room_size")->load();
    rp.damping = 0.45f; rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f;
    reverb.setParameters (rp);

    float* L = buffer.getWritePointer (0);
    float* sL = sendBuf.getWritePointer (0);
    auto it = midi.cbegin();
    for (int i = 0; i < n; ++i)
    {
        while (it != midi.cend() && (*it).samplePosition <= i)
        {
            const auto m = (*it).getMessage();
            if (m.isNoteOn())
                for (int d = 0; d < kNumDrums; ++d)
                    if (kDrums[d].note == m.getNoteNumber()
                        || (d == ClosedHat && m.getNoteNumber() == 44)) // pedal hat plays the closed hat
                        trigger (d, m.getFloatVelocity());
            ++it;
        }
        if (grooveOn)
        {
            if (--grooveCountdown <= 0)
            {
                const auto& g = grooveFor (kits()[(size_t) juce::jlimit (0, (int) kits().size() - 1, currentProgram)].category);
                for (const auto& h : g.hits)
                    if (h.step == grooveStep) trigger (h.pad, h.vel);
                const double stepLen = sr * 60.0 / g.bpm / 4.0;
                const double swing = (grooveStep % 2 == 0) ? 2.0 * g.swing : 2.0 - 2.0 * g.swing;
                grooveCountdown = std::max (1, (int) std::lround (stepLen * swing));
                grooveStep = (grooveStep + 1) % 32;
            }
        }
        float dry = 0.0f, wet = 0.0f;
        for (auto& v : voices)
            if (v.active)
            {
                const float s = v.next();
                dry += s;
                wet += s * v.send;
            }
        L[i] = dry;
        sL[i] = wet * room;
    }

    // Room: copy mono send to both channels and run the stereo reverb.
    sendBuf.copyFrom (1, 0, sendBuf, 0, 0, n);
    {
        juce::dsp::AudioBlock<float> block (sendBuf.getArrayOfWritePointers(), 2, (size_t) n);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    const float drive = 1.0f + glue * 3.0f, norm = 1.0f / std::tanh (drive);
    // Crunch: hard-clip the loudest hits on the dry kit (up to about 8 dB off the peaks), with partial make-up,
    // so kicks and snares get dense and loud while quiet hats and ghost notes pass through untouched.
    const float crunch = apvts.getRawParameterValue ("crunch")->load();
    const float clipThr = 1.0f - 0.6f * crunch, clipMakeup = 1.0f / std::sqrt (clipThr);
    const int chans = buffer.getNumChannels();
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* wL = sendBuf.getReadPointer (0);
    const float* wR = sendBuf.getReadPointer (1);
    for (int i = 0; i < n; ++i)
    {
        float d = L[i];
        if (crunch > 0.001f) d = juce::jlimit (-clipThr, clipThr, d) * clipMakeup;
        float l = d + wL[i] * 0.6f, r = d + wR[i] * 0.6f;
        if (glue > 0.001f) { l = std::tanh (l * drive) * norm; r = std::tanh (r * drive) * norm; }
        l *= gain; r *= gain;
        if (! std::isfinite (l)) l = 0; if (! std::isfinite (r)) r = 0;
        if (R != nullptr) { L[i] = juce::jlimit (-4.0f, 4.0f, l); R[i] = juce::jlimit (-4.0f, 4.0f, r); }
        else L[i] = juce::jlimit (-4.0f, 4.0f, 0.5f * (l + r));
    }
}

juce::AudioProcessorEditor* MarbleDrumsProcessor::createEditor() { return new MarbleDrumsEditor (*this); }

void MarbleDrumsProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MarbleDrumsProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
            // Controls that did not exist when the project was saved start at their defaults,
            // so older projects keep the sounds they were made with.
            for (auto* prm : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (! tree.getChildWithProperty ("id", rp->paramID).isValid())
                        rp->setValueNotifyingHost (rp->getDefaultValue());
            apvts.replaceState (tree);
        }
}
} // namespace sg

#ifndef SG_NO_PLUGIN_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new sg::MarbleDrumsProcessor(); }
#endif
