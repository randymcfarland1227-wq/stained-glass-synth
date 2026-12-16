#include "DrumsProcessor.h"

namespace sg
{
namespace
{
// Circular drum-head overtones (ratios of the first mode).
#define HEAD4 { 1.0f, 1.594f, 2.136f, 2.296f }
#define HEAD5 { 1.0f, 1.594f, 2.136f, 2.296f, 2.653f }

std::vector<Recipe> buildModels()
{
    std::vector<Recipe> m;
    // ---------------- Kicks (append only)
    m.push_back (Recipe ("Marble (original)", FKick).original (Kick));
    m.push_back (Recipe ("House 909", FKick).tone (52, 0.32f, 1, 1.8f).pitch (3.0f, 0.022f, 6.0f, 0.0025f).click (0.35f, 0.004f, 4000).mix (1, 0.03f));
    m.push_back (Recipe ("808 Boom", FKick).tone (44, 0.95f, 1, 1.3f).pitch (1.2f, 0.04f, 2.0f, 0.003f).click (0.1f, 0.003f, 2500).mix (1, 0.02f));
    m.push_back (Recipe ("Big Room Distorted", FKick).tone (50, 0.42f, 1, 7.0f).pitch (4.0f, 0.03f, 10.0f, 0.003f)
                     .click (0.5f, 0.006f, 6000).fx (1.5f).mix (1, 0.04f));
    m.push_back (Recipe ("Deep House Round", FKick).tone (46, 0.38f, 1, 1.2f).modes ({ 1.0f, 2.0f }, { 1.0f, 0.12f }, { 1.0f, 0.5f })
                     .pitch (1.8f, 0.03f).click (0.18f, 0.003f, 1800).mix (1, 0.04f));
    m.push_back (Recipe ("Garage Tight", FKick).tone (55, 0.2f, 1, 2.2f).pitch (3.5f, 0.015f, 4.0f, 0.002f).click (0.4f, 0.0025f, 5000).mix (1, 0.03f));
    m.push_back (Recipe ("Acoustic Kick", FKick).tone (58, 0.28f).modes (HEAD4, { 1.0f, 0.35f, 0.22f, 0.15f }, { 1.0f, 0.35f, 0.25f, 0.2f })
                     .pitch (0.35f, 0.03f).noise (0.5f, 0.008f).filt (LP, 2500, 0.7f, HP, 80, 0.7f)
                     .click (0.5f, 0.002f, 3500).mix (1, 0.15f, 0.25f));
    m.push_back (Recipe ("Dusty Lo-Fi", FKick).tone (48, 0.33f, 1, 1.6f).modes ({ 1.0f, 2.0f }, { 1.0f, 0.15f }, { 1.0f, 0.5f })
                     .pitch (2.0f, 0.025f).click (0.25f, 0.004f, 2000).fx (1.3f, 9000, 8).mix (1, 0.08f, 0.15f));
    m.push_back (Recipe ("Pop Punch", FKick).tone (50, 0.25f, 1, 3.0f).pitch (5.0f, 0.012f, 6.0f, 0.0015f).click (0.45f, 0.002f, 7000).mix (1, 0.03f));

    // ---------------- Snares
    m.push_back (Recipe ("Marble (original)", FSnare).original (Snare));
    m.push_back (Recipe ("House 909", FSnare).tone (180, 0.07f, 0.55f).modes ({ 1.0f, 1.83f }, { 1.0f, 0.6f }, { 1.0f, 0.8f })
                     .pitch (0.35f, 0.012f).noise (0.9f, 0.16f).filt (HP, 1800, 0.7f, LP, 11000, 0.7f).click (0.2f, 0.002f, 6000).mix (1, 0.4f));
    m.push_back (Recipe ("808 Snappy", FSnare).tone (238, 0.09f, 0.7f).modes ({ 1.0f, 2.0f }, { 1.0f, 0.4f }, { 1.0f, 0.7f })
                     .noise (0.6f, 0.09f).filt (HP, 3500, 0.7f).mix (1, 0.35f));
    m.push_back (Recipe ("Acoustic Snare", FSnare).tone (185, 0.09f, 0.6f)
                     .modes (HEAD5, { 1.0f, 0.6f, 0.45f, 0.3f, 0.25f }, { 1.0f, 0.7f, 0.5f, 0.4f, 0.3f })
                     .pitch (0.12f, 0.01f).noise (0.85f, 0.22f, 0.003f, 0.002f).filt (BP, 4200, 0.6f, HP, 900, 0.7f)
                     .click (0.5f, 0.0015f, 8000).mix (1, 0.35f, 0.3f));
    m.push_back (Recipe ("Garage Crack", FSnare).tone (330, 0.035f, 0.45f).modes ({ 1.0f, 2.71f }, { 1.0f, 0.5f }, { 1.0f, 0.7f })
                     .noise (1.0f, 0.085f).filt (HP, 2500, 0.7f, LP, 12000, 0.7f).click (0.4f, 0.0015f, 9000).fx (1.6f).mix (1, 0.3f));
    m.push_back (Recipe ("Festival Big", FSnare).tone (200, 0.12f, 0.8f, 3.0f).modes ({ 1.0f, 1.5f }, { 1.0f, 0.5f }, { 1.0f, 0.8f })
                     .pitch (1.0f, 0.03f).noise (1.0f, 0.3f).filt (HP, 1200, 0.7f, LP, 14000, 0.7f).fx (2.5f).mix (1, 0.45f));
    m.push_back (Recipe ("Brush", FSnare).tone (190, 0.05f, 0.15f).noise (1.1f, 0.2f, 0.012f).filt (BP, 3500, 0.5f, LP, 9000, 0.7f)
                     .mix (1, 0.35f, 0.4f));
    m.push_back (Recipe ("Lo-Fi Snare", FSnare).tone (175, 0.07f, 0.55f).modes ({ 1.0f, 1.83f }, { 1.0f, 0.5f }, { 1.0f, 0.8f })
                     .noise (0.8f, 0.14f).filt (HP, 1500, 0.7f, LP, 6000, 0.7f).fx (1.4f, 7000, 7).mix (1, 0.3f, 0.2f));
    m.push_back (Recipe ("Trap Tight", FSnare).tone (210, 0.05f, 0.5f, 2.0f).noise (1.0f, 0.11f).filt (HP, 2200, 0.7f, LP, 15000, 0.7f)
                     .click (0.3f, 0.0015f, 8000).mix (1, 0.25f));

    // ---------------- Claps
    m.push_back (Recipe ("Marble (original)", FClap).original (Clap));
    m.push_back (Recipe ("House 909", FClap).noise (2.4f, 0.12f).claps (4, 0.008f, 0.0035f, 0.2f).filt (BP, 1200, 1.6f, HP, 600, 0.7f).mix (1, 0.55f));
    m.push_back (Recipe ("Garage Tight", FClap).noise (2.2f, 0.06f).claps (2, 0.005f, 0.003f, 0.1f).filt (BP, 1800, 1.2f, HP, 1200, 0.7f).mix (1, 0.4f));
    m.push_back (Recipe ("Festival Stack", FClap).noise (2.2f, 0.28f).claps (6, 0.007f, 0.004f, 0.5f).filt (BP, 1400, 0.9f, HP, 500, 0.7f)
                     .fx (1.5f).mix (1, 0.6f));
    m.push_back (Recipe ("Real Hands", FClap).noise (2.0f, 0.12f).claps (8, 0.006f, 0.004f, 0.8f).filt (BP, 2200, 0.7f, LP, 7000, 0.7f)
                     .mix (1, 0.45f, 0.4f));
    m.push_back (Recipe ("808 Clap", FClap).noise (2.4f, 0.18f).claps (3, 0.011f, 0.004f, 0.1f).filt (BP, 1000, 2.0f, HP, 400, 0.7f).mix (1, 0.5f));

    // ---------------- Rims
    m.push_back (Recipe ("Marble (original)", FRim).original (Rim));
    m.push_back (Recipe ("909 Rim", FRim).tone (455, 0.012f).modes ({ 1.0f, 3.6f }, { 0.6f, 1.0f }, { 1.0f, 0.8f }).click (0.5f, 0.002f, 8000).mix (1, 0.3f));
    m.push_back (Recipe ("Side Stick", FRim).tone (450, 0.03f).modes ({ 1.0f, 2.7f, 4.1f }, { 1.0f, 0.6f, 0.3f }, { 1.0f, 0.6f, 0.4f })
                     .click (0.6f, 0.002f, 6000).mix (1, 0.35f, 0.3f));
    m.push_back (Recipe ("Clave", FRim).tone (2500, 0.05f, 0.9f).click (0.2f, 0.001f, 9000).mix (1, 0.35f));
    m.push_back (Recipe ("Wood Tick", FRim).tone (880, 0.045f).modes ({ 1.0f, 2.76f }, { 1.0f, 0.4f }, { 1.0f, 0.6f }).click (0.3f, 0.002f, 7000).mix (1, 0.3f));

    // ---------------- Hats (the open-hat pad rings about six times longer)
    m.push_back (Recipe ("Marble (original)", FHat).original (ClosedHat));
    m.push_back (Recipe ("909 Crisp", FHat).noise (0.8f, 0.04f).metal (0.35f, 1.15f).filt (HP, 7500, 0.7f, BP, 10500, 0.9f).mix (1, 0.12f));
    m.push_back (Recipe ("808 Metal", FHat).noise (0.1f, 0.05f).metal (1.0f, 1.0f).filt (BP, 10000, 1.2f, HP, 7000, 0.7f).mix (1, 0.1f));
    m.push_back (Recipe ("Acoustic Hat", FHat).noise (0.6f, 0.06f, 0.0008f).metal (0.5f, 1.7f).filt (HP, 5500, 0.7f, LP, 14000, 0.7f)
                     .click (0.4f, 0.003f, 6000).mix (1, 0.2f, 0.35f));
    m.push_back (Recipe ("Dusty Hat", FHat).noise (0.9f, 0.05f).metal (0.2f, 1.3f).filt (BP, 7000, 0.7f, LP, 9000, 0.7f).fx (1, 12000, 8).mix (1, 0.15f, 0.2f));
    m.push_back (Recipe ("Trap Tick", FHat).noise (1.0f, 0.02f).filt (HP, 9000, 0.7f, LP, 16000, 0.7f).mix (1, 0.08f));

    // ---------------- Cymbals (crash and ride pads)
    m.push_back (Recipe ("Marble (original)", FCymbal).original (Crash));
    m.push_back (Recipe ("Festival Crash", FCymbal).noise (1.0f, 1.4f, 0.004f).metal (0.3f, 1.5f).filt (HP, 4000, 0.7f, LP, 16000, 0.7f).mix (1, 0.35f));
    m.push_back (Recipe ("Acoustic Crash", FCymbal).noise (0.5f, 1.6f, 0.006f).metal (0.7f, 2.1f).filt (HP, 3000, 0.7f, BP, 8000, 0.5f).mix (1, 0.35f, 0.3f));
    m.push_back (Recipe ("Ride", FCymbal).tone (780, 0.9f, 0.18f).modes ({ 1.0f, 1.47f, 2.09f, 2.56f, 2.99f, 3.46f }, { 1.0f, 0.7f, 0.6f, 0.5f, 0.4f, 0.3f },
                                                                         { 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f })
                     .noise (0.25f, 1.3f).metal (0.6f, 2.4f).filt (HP, 5000, 0.7f, BP, 9000, 0.6f).click (0.2f, 0.002f, 9000).mix (1, 0.3f, 0.2f));
    m.push_back (Recipe ("Ride Bell", FCymbal).tone (760, 1.0f, 0.6f).modes ({ 1.0f, 1.47f, 2.09f, 2.56f, 2.99f }, { 1.0f, 0.8f, 0.6f, 0.4f, 0.3f },
                                                                              { 1.0f, 0.9f, 0.8f, 0.6f, 0.5f })
                     .noise (0.1f, 0.8f).metal (0.3f, 2.4f).filt (HP, 4000, 0.7f, BP, 8000, 0.6f).mix (1, 0.3f));
    m.push_back (Recipe ("909 Ride", FCymbal).noise (0.2f, 0.9f).metal (1.0f, 2.0f).filt (HP, 6000, 0.7f, BP, 11000, 1.0f).mix (1, 0.25f));
    m.push_back (Recipe ("Sizzle", FCymbal).noise (1.0f, 0.6f, 0.002f).filt (HP, 7000, 0.7f, LP, 15000, 0.7f).mix (1, 0.3f));

    // ---------------- Toms (the high-tom pad plays 1.5x higher)
    m.push_back (Recipe ("808 Tom", FTom).tone (95, 0.35f).pitch (0.6f, 0.08f).noise (0.05f, 0.02f).filt (LP, 3000, 0.7f).mix (1, 0.2f));
    m.push_back (Recipe ("Acoustic Tom", FTom).tone (100, 0.45f).modes (HEAD4, { 1.0f, 0.4f, 0.25f, 0.2f }, { 1.0f, 0.5f, 0.35f, 0.3f })
                     .pitch (0.12f, 0.06f).noise (0.15f, 0.03f).filt (BP, 1500, 0.7f).click (0.4f, 0.002f, 5000).mix (1, 0.3f, 0.3f));
    m.push_back (Recipe ("909 Tom", FTom).tone (110, 0.3f).pitch (0.7f, 0.05f).noise (0.25f, 0.06f).filt (LP, 4000, 0.7f).mix (1, 0.25f));
    m.push_back (Recipe ("Log Drum", FTom).tone (110, 0.5f, 1, 1.6f).modes ({ 1.0f, 2.0f, 3.01f }, { 1.0f, 0.6f, 0.2f }, { 1.0f, 0.5f, 0.3f })
                     .pitch (0.15f, 0.02f).click (0.2f, 0.002f, 3000).mix (1, 0.2f));
    m.push_back (Recipe ("Low Conga", FTom).tone (200, 0.25f).modes (HEAD4, { 1.0f, 0.25f, 0.12f, 0.08f }, { 1.0f, 0.35f, 0.25f, 0.2f })
                     .pitch (0.1f, 0.012f).noise (0.3f, 0.012f).filt (BP, 2000, 0.8f).mix (1, 0.25f, 0.3f));

    // ---------------- Percussion (snap, perc and perc 2 pads)
    m.push_back (Recipe ("Finger Snap (original)", FPerc).original (Snap));
    m.push_back (Recipe ("Glass Perc (original)", FPerc).original (Perc));
    m.push_back (Recipe ("Shaker", FPerc).noise (1.0f, 0.06f, 0.018f).filt (HP, 5500, 0.7f, BP, 8000, 0.8f).mix (1, 0.2f, 0.3f));
    m.push_back (Recipe ("Tambourine", FPerc).noise (0.4f, 0.18f).metal (0.9f, 12.0f).claps (3, 0.012f, 0.008f, 0.5f)
                     .filt (HP, 5000, 0.7f, BP, 9000, 0.7f).mix (1, 0.25f, 0.3f));
    m.push_back (Recipe ("808 Cowbell", FPerc).tone (540, 0.18f, 1, 1, 2).modes ({ 1.0f, 1.481f }, { 1.0f, 1.0f }, { 1.0f, 1.0f })
                     .bodyFilter (BP, 1200, 0.8f).mix (1, 0.25f));
    m.push_back (Recipe ("Conga", FPerc).tone (330, 0.18f).modes (HEAD4, { 1.0f, 0.25f, 0.12f, 0.08f }, { 1.0f, 0.35f, 0.25f, 0.2f })
                     .pitch (0.1f, 0.012f).noise (0.35f, 0.012f).filt (BP, 2500, 0.8f).mix (1, 0.25f, 0.3f));
    m.push_back (Recipe ("Bongo", FPerc).tone (520, 0.11f).modes (HEAD4, { 1.0f, 0.25f, 0.12f, 0.08f }, { 1.0f, 0.35f, 0.25f, 0.2f })
                     .pitch (0.1f, 0.01f).noise (0.3f, 0.01f).filt (BP, 3000, 0.8f).mix (1, 0.25f, 0.3f));
    m.push_back (Recipe ("Clave", FPerc).tone (2500, 0.05f, 0.9f).click (0.2f, 0.001f, 9000).mix (1, 0.35f));
    m.push_back (Recipe ("Woodblock", FPerc).tone (880, 0.05f).modes ({ 1.0f, 2.76f }, { 1.0f, 0.4f }, { 1.0f, 0.6f }).click (0.3f, 0.002f, 7000).mix (1, 0.3f));
    m.push_back (Recipe ("Triangle", FPerc).tone (1350, 1.2f, 0.5f).modes ({ 1.0f, 2.0f, 3.0f, 4.07f }, { 1.0f, 0.5f, 0.35f, 0.25f }, { 1.0f, 0.9f, 0.8f, 0.7f })
                     .click (0.1f, 0.001f, 9000).mix (1, 0.4f));
    m.push_back (Recipe ("Log Drum", FPerc).tone (110, 0.5f, 1, 1.6f).modes ({ 1.0f, 2.0f, 3.01f }, { 1.0f, 0.6f, 0.2f }, { 1.0f, 0.5f, 0.3f })
                     .pitch (0.15f, 0.02f).click (0.2f, 0.002f, 3000).mix (1, 0.2f));
    m.push_back (Recipe ("Laser Zap", FPerc).tone (120, 0.25f, 0.7f, 1, 1).pitch (25.0f, 0.04f).fx (1.5f).mix (1, 0.4f));

    // ======================================================== v6 sounds (append only)
    // Pop and R&B (Ariana), French house (Daft Punk), cinematic (Odesza), wonky (Flume),
    // garage and jungle (PinkPantheress) and electroclash (The Dare).
    m.push_back (Recipe ("Pop Knock", FKick).tone (60, 0.16f, 1, 3.5f).modes ({ 1.0f, 9.5f }, { 1.0f, 0.18f }, { 1.0f, 0.12f })
                     .pitch (4.0f, 0.01f, 5.0f, 0.0015f).click (0.6f, 0.003f, 650).fx (1.6f).mix (1, 0.03f));
    m.push_back (Recipe ("Disco Thump", FKick).tone (56, 0.26f, 1, 1.6f).modes (HEAD4, { 1.0f, 0.2f, 0.1f, 0.06f }, { 1.0f, 0.3f, 0.2f, 0.15f })
                     .pitch (1.6f, 0.02f).noise (0.25f, 0.01f).filt (LP, 1800, 0.7f).click (0.3f, 0.003f, 2500).fx (1.2f, 16000, 12).mix (1, 0.06f, 0.1f));
    m.push_back (Recipe ("Electroclash Crunch", FKick).tone (52, 0.3f, 1, 5.0f).pitch (3.0f, 0.02f, 8.0f, 0.002f)
                     .click (0.55f, 0.004f, 3500).fx (2.4f, 11000, 7).mix (1, 0.04f));
    m.push_back (Recipe ("Cinematic Boom", FKick).tone (40, 1.2f, 1, 1.5f).modes ({ 1.0f, 1.59f }, { 1.0f, 0.2f }, { 1.0f, 0.4f })
                     .pitch (1.5f, 0.06f).noise (0.5f, 0.12f, 0.002f).filt (LP, 900, 0.7f).click (0.25f, 0.004f, 1500).mix (1, 0.25f));
    m.push_back (Recipe ("Break Kick", FKick).tone (62, 0.18f).modes (HEAD4, { 1.0f, 0.4f, 0.25f, 0.15f }, { 1.0f, 0.35f, 0.25f, 0.2f })
                     .pitch (0.5f, 0.02f).noise (0.6f, 0.01f).filt (LP, 3500, 0.7f, HP, 60, 0.7f).click (0.6f, 0.002f, 4000)
                     .fx (1.4f, 14000, 10).mix (1, 0.1f, 0.2f));

    m.push_back (Recipe ("Break Snare", FSnare).tone (195, 0.08f, 0.7f).modes (HEAD5, { 1.0f, 0.6f, 0.45f, 0.3f, 0.25f }, { 1.0f, 0.7f, 0.5f, 0.4f, 0.3f })
                     .noise (1.0f, 0.15f, 0.002f).filt (BP, 3500, 0.6f, HP, 700, 0.7f).click (0.6f, 0.0015f, 7000)
                     .fx (1.6f, 13000, 9).mix (1, 0.3f, 0.25f));
    m.push_back (Recipe ("Disco Snare", FSnare).tone (200, 0.1f, 0.65f).modes (HEAD5, { 1.0f, 0.5f, 0.4f, 0.3f, 0.2f }, { 1.0f, 0.7f, 0.5f, 0.4f, 0.3f })
                     .noise (0.75f, 0.18f, 0.003f).filt (BP, 3000, 0.5f, LP, 9000, 0.7f).click (0.35f, 0.002f, 5000).mix (1, 0.4f, 0.2f));
    m.push_back (Recipe ("Electroclash Snare", FSnare).tone (230, 0.06f, 0.6f, 4.0f).noise (1.2f, 0.12f).filt (HP, 1500, 0.7f, LP, 12000, 0.7f)
                     .click (0.4f, 0.0015f, 7000).fx (2.5f, 10000, 6).mix (1, 0.3f));
    m.push_back (Recipe ("Marching Snare", FSnare).tone (240, 0.07f, 0.5f).modes (HEAD5, { 1.0f, 0.6f, 0.5f, 0.35f, 0.3f }, { 1.0f, 0.7f, 0.5f, 0.4f, 0.3f })
                     .noise (1.1f, 0.12f, 0.001f).filt (BP, 5000, 0.8f, HP, 1200, 0.7f).click (0.7f, 0.001f, 9000).mix (1, 0.45f, 0.35f));

    m.push_back (Recipe ("Layered Pop Clap", FClap).tone (210, 0.04f, 0.3f).noise (2.4f, 0.15f).claps (4, 0.007f, 0.0035f, 0.25f)
                     .filt (BP, 1500, 1.1f, HP, 500, 0.7f).click (0.3f, 0.002f, 6000).fx (1.3f).mix (1, 0.45f));
    m.push_back (Recipe ("Big Cinematic Clap", FClap).noise (2.4f, 0.45f).claps (8, 0.009f, 0.005f, 0.6f).filt (BP, 1100, 0.7f, HP, 300, 0.7f)
                     .mix (1, 0.8f, 0.3f));
    m.push_back (Recipe ("Disco Hand Clap", FClap).noise (2.0f, 0.1f).claps (5, 0.007f, 0.004f, 0.7f).filt (BP, 1700, 0.9f, LP, 8000, 0.7f)
                     .fx (1.1f, 16000, 12).mix (1, 0.5f, 0.4f));

    m.push_back (Recipe ("Garage Rimshot", FRim).tone (520, 0.025f, 0.8f, 1.5f).modes ({ 1.0f, 2.3f, 3.9f }, { 1.0f, 0.6f, 0.4f }, { 1.0f, 0.6f, 0.4f })
                     .noise (0.5f, 0.02f).filt (HP, 900, 0.7f).click (0.6f, 0.0015f, 7000).fx (1.8f).mix (1, 0.3f, 0.2f));

    m.push_back (Recipe ("Disco Open Hat", FHat).noise (0.8f, 0.07f).metal (0.6f, 1.4f).filt (HP, 6500, 0.7f, BP, 9500, 0.7f).mix (1, 0.2f, 0.25f));
    m.push_back (Recipe ("Pop Shimmer Hat", FHat).noise (1.0f, 0.035f).metal (0.2f, 1.1f).filt (HP, 9500, 0.7f, LP, 18000, 0.7f).mix (1, 0.18f, 0.1f));
    m.push_back (Recipe ("Break Hat", FHat).noise (0.7f, 0.045f, 0.0008f).metal (0.45f, 1.8f).filt (HP, 5000, 0.7f, LP, 12000, 0.7f)
                     .click (0.3f, 0.002f, 6000).fx (1.2f, 14000, 10).mix (1, 0.2f, 0.35f));

    m.push_back (Recipe ("Cinematic Tom", FTom).tone (80, 0.7f, 1, 1.3f).modes (HEAD4, { 1.0f, 0.35f, 0.2f, 0.15f }, { 1.0f, 0.5f, 0.35f, 0.3f })
                     .pitch (0.2f, 0.08f).noise (0.3f, 0.05f).filt (LP, 1800, 0.7f).click (0.3f, 0.003f, 3000).mix (1, 0.5f, 0.2f));
    m.push_back (Recipe ("Disco Syndrum", FTom).tone (180, 0.3f, 1, 1.2f).pitch (1.2f, 0.25f).noise (0.15f, 0.04f).filt (LP, 5000, 0.7f).mix (1, 0.35f));

    m.push_back (Recipe ("Trap Snap", FPerc).noise (1.6f, 0.06f).claps (2, 0.004f, 0.002f, 0.1f).filt (BP, 2500, 1.4f, HP, 1500, 0.7f)
                     .click (0.4f, 0.001f, 8000).mix (1, 0.35f));
    return m;
}
} // namespace

const std::vector<Recipe>& drumModels()
{
    static const std::vector<Recipe> list = buildModels();
    return list;
}

const std::vector<int>& familyModels (int family)
{
    static const std::array<std::vector<int>, kNumFamilies> byFamily = []
    {
        std::array<std::vector<int>, kNumFamilies> a;
        const auto& all = drumModels();
        for (int i = 0; i < (int) all.size(); ++i) a[(size_t) all[(size_t) i].family].push_back (i);
        return a;
    }();
    return byFamily[(size_t) juce::jlimit (0, kNumFamilies - 1, family)];
}
} // namespace sg
