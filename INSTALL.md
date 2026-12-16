# Installing Synths and Drums on your Mac (version 6)

Inside this folder:

- **Install Synths and Drums.pkg**: the easy way. Installs both plugins (VST3 and Audio Unit) plus standalone apps.
- **VST3**, **Audio Units**, **Standalone Apps**: the same files, if you'd rather copy them by hand.

These plugins are built just for you and aren't notarized by Apple, so macOS asks you to confirm once.

**What's new in version 6:**

- **Full keyboard is back.** The sound picker now sits in a strip above the keyboard, with **<** and **>** arrows, the sound menu and the type buttons.
- **Picking sounds while Ableton plays:** the demo phrase stays quiet and the sound just switches, so you hear it with your own MIDI straight away. Press **Hear it** when you do want the demo. In Drums, **Play groove** stops by itself as soon as Ableton starts playing.
- **14 new basses**, each with its own job (silky glide, knocking 808, acid squelch, disco octave, garage organ, jungle sub, Flume warble and more), checked so no two sound alike.
- **19 new synth sounds** and **6 new drum kits** built after Ariana Grande, Daft Punk, Odesza, Flume, PinkPantheress and The Dare.
- New in Synths: an **Accent** knob (harder notes open the filter more) and a **Low pass 24 (acid)** filter. New in Drums: a **Crunch** knob that hard-clips the loudest hits, the way garage, jungle and electroclash drums are made.

**Where to start for each of your references:**

| Sound like | Synths | Drums kit |
|---|---|---|
| Ariana Grande | Silk Glide Bass, Knock 808, Bubble R&B Bass, Sweetener Bells, R&B Silk Pad, Pop Synth Brass | Sweetener Pop |
| Daft Punk | Disco Octave Bass, Filter House Bass, Robot Talk Bass, Robot Vocoder Lead, Funk Talkbox Lead, Disco Strings, French Filter Chords | Robot Disco |
| Odesza | Muffled Saw Bass, Bounce Saw Bass, Odesza Bounce Chords, Cinematic Glow Pad, Vocal Chop Pluck, Glass Marimba | Cinematic Glow |
| Flume | Flume Warble Bass, Flume Warp Chords, Vocal Chop Pluck | Wonky Crunch |
| PinkPantheress | 2-Step Organ Bass, Jungle Sub, Y2K Jupiter Chords, Ringtone Lead, Baroque Sparkle, Dreamy Garage Pad | Pink Garage Breaks |
| The Dare | Acid Squelch Bass, Electroclash Roar, Indie Sleaze Pulse, Acid Squelch Lead, Electroclash Stab, Bloghouse Siren | Dare Electroclash |

**Updating from an earlier version:** quit Ableton, run the new installer, open Ableton and press **Rescan**. The new version replaces the old one, and projects you saved before still open with the same sounds. In Ableton the plugins now show as **Synths** and **Drums** (the files on disk keep their old names, Stained Glass and Marble Drums, so the update lands on top of the old ones).

## Option A: the installer (recommended)

1. Double-click **Install Synths and Drums.pkg**.
2. If macOS says it can't be opened: open **System Settings > Privacy & Security**, scroll down, and click **Open Anyway** next to the installer's name. Then run it again.
3. Click through the installer and enter your Mac password when it asks.

## Option B: copy by hand

1. Copy the two `.vst3` files into `/Library/Audio/Plug-Ins/VST3/`
2. Copy the two `.component` files into `/Library/Audio/Plug-Ins/Components/`
3. Open **Terminal** and run this once so macOS lets them load:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/"Stained Glass.vst3" /Library/Audio/Plug-Ins/VST3/"Marble Drums.vst3" /Library/Audio/Plug-Ins/Components/"Stained Glass.component" /Library/Audio/Plug-Ins/Components/"Marble Drums.component"
```

## Turn them on in Ableton

1. Ableton **Settings > Plug-Ins**: turn on **Use Audio Units v2** and **Use VST3 Plug-In System Folders**.
2. Click **Rescan** (hold Option while clicking for a full rescan).
3. In the browser, open **Plug-Ins**. You'll find them under **Randy McFarland**: **Synths** and **Drums**.
4. Drag one onto a MIDI track and play.

## Quick guide: Synths

- **Picking sounds:** the **Sounds** strip sits just above the keyboard. Click a type (Bass, Lead, Pluck, Guitar, Pad, Chords, Keys, Arp, Shimmer & FX), then pick from the menu or step with **<** and **>**. With **Play when chosen** on, a sound plays a short phrase when you pick it, but only while Ableton is stopped. **Hear it** plays the phrase any time, and the phrase stops as soon as your own notes come in.
- **Accent** (All controls, filter row): notes you play harder open the filter further, like the accent on a 303. Pair it with the **Low pass 24 (acid)** filter for squelch.
- **Simple** shows the 16 controls that change the most. **All controls** shows everything, grouped by what it changes. **Strings & arp** holds the new guitar, strum, arpeggiator and shimmer controls.
- Point at any control and the line above the keyboard tells you what it does. Double-click a knob to reset it.
- Wobble, Echo, Pump and the arpeggiator lock to your Ableton tempo.
- **Fit in the mix** (All controls page): **Connect** joins notes that are close together so a bass line slides instead of stopping and starting. **Low Cut** removes low rumble so a synth sits above the bass. **Mono Lows** keeps the low end centered. **Glue** evens out the level so notes land at the same volume.
- Ableton program changes (MIDI program 0, 1, 2...) also switch sounds, in list order.

**Strings & arp page:**

- **Plucked string:** a real plucked-string model (the guitar sounds use it). **Brightness** is pick vs. fingers, **Ring time** is how long notes sustain, **Pick position** moves from a round neck tone to a thin bridge tone.
- **Strum:** play a chord and the notes come in one after another, low to high, like a guitar strum. Turn it up for a slower strum.
- **Amp:** choose **Guitar amp** (crunch) or **Fuzz pedal**, then set **Drive**.
- **Arpeggiator:** hold a chord and it plays the notes in turn. Pick a **Pattern** (Up, Down, Up and down, Random, As played), a **Rate** (1/4 to 1/32, with triplets), how many **Octaves** it climbs and **Note length**. Set Pattern to Off to play normally.
- **Shimmer:** an octave-up reverb that builds a glittering halo above what you play.

Sounds by type (new in version 6 are marked *):

| Type | Sounds |
|---|---|
| Bass | Velvet Sub Bass, Titan Growl, Riddim Wobble, Hold On Reese, Sojourn Buzz Bass, Marble Growl Bass, Festival Reese, Future Saw Bass, Big Room Donk, Electro Fuzz Bass, 808 Glide, Yoi Talk Bass, Smooth Analog Bass, Soft Round Bass, Punchy Pluck Bass, Silk Glide Bass*, Knock 808*, Bubble R&B Bass*, Disco Octave Bass*, Filter House Bass*, Robot Talk Bass*, Acid Squelch Bass*, Electroclash Roar*, Indie Sleaze Pulse*, 2-Step Organ Bass*, Jungle Sub*, Muffled Saw Bass*, Bounce Saw Bass*, Flume Warble Bass* |
| Lead | Sojourn Lead, Flume Vox Lead, Nocturne Lead, Glide Saw Lead, Euphoric Trance Lead, Anthem Supersaw Lead, Kawaii Chip Lead, Whistle Lead, Hyperpop Lead, Shimmer Vox Lead, Robot Vocoder Lead*, Funk Talkbox Lead*, Acid Squelch Lead*, Ringtone Lead*, Baroque Sparkle* |
| Pluck | Icy Pluck, Flume Pitch Pluck, Kawaii Pluck, Glass Harp Pluck, Koto Pluck, Soft Mallet, Trance Pluck, Saw Stab Pluck, Music Box, Bubble Pluck, Vocal Chop Pluck*, Glass Marimba* |
| Guitar | Clean Electric, Crunch Rhythm, Power Chord Distortion, Screaming Lead Guitar, Nylon Acoustic, Steel Acoustic Strum, Ambient Shimmer Guitar, Finger Bass Guitar |
| Pad | Angel Pad, Flume Shimmer Pad, Tape Haze Pad, Euphoria Pad, Glitter Pad, Heaven Shimmer Pad, Warm Analog Pad, Choir Vowel Pad, R&B Silk Pad*, Disco Strings*, Cinematic Glow Pad*, Dreamy Garage Pad* |
| Chords | Stained Glass Chords, Wobble Chords, Wonky Chords, Chrome Supersaw, Euphoric Supersaw Chords, Festival Stab Chords, Scoop Chords, House Organ Stab, Garage Chord Stab, Sparkle Chords, Pop Synth Brass*, French Filter Chords*, Odesza Bounce Chords*, Y2K Jupiter Chords*, Electroclash Stab*, Flume Warp Chords* |
| Keys | Dusty Keys, Tape Keys, Glass Bell, Rhodes Keys, House Piano, Felt Piano, Glass Celeste, Sweetener Bells* |
| Arp | Euphoric Trance Arp, Glitter Arp, Night Drive Arp, Harp Cascade, Bubble Arp, House Stab Arp (hold a chord) |
| Shimmer & FX | Glitter Shimmer, Vowel Chops, Riser Sweep, Shimmer Swell, Sparkle Bells, Laser Zap, Euphoric Build, Bloghouse Siren* |

## Quick guide: Drums

Drums follows Ableton's Drum Rack notes:

| Note | Pad |
|---|---|
| C1 | Kick |
| C#1 | Rim |
| D1 | Snare |
| D#1 | Clap |
| E1 | Snap |
| F1 | Low Tom |
| F#1 (and G#1) | Closed Hat |
| G1 | High Tom |
| A1 | Perc |
| A#1 | Open Hat (the closed hat cuts it off) |
| B1 | Perc 2 |
| C#2 | Crash |
| D#2 | Ride |

- **Kits:** pick one from the **Kit** menu, or step through with the **<** and **>** buttons. Kits are grouped by type.
- **Play groove:** loops a short beat in the kit's style. Leave it on and step through kits to compare them. It stops by itself when Ableton starts playing, so it never plays over your track.
- **Crunch** (Kit Master): hard-clips the loudest hits so the kit gets denser and punchier while quiet hats and ghost notes stay clean.
- **Sound menu on each pad:** every kit picks a sound for each pad (for example a 909 clap, a conga or a tambourine). You can swap any pad to any sound of its kind.
- **Play** on a pad plays just that drum.

| Type | Kits |
|---|---|
| Future Bass | Marble Club, Glass Garage, Velvet Night, Future Bounce |
| UK House | Southbank Garage (two-step garage), Peckham Warehouse (punchy 909 house), Night Bus Deep (deep, dusty house) |
| EDM | Mainstage (big room), Drop Zone (heavy bass drops), Neon Festival (progressive and electro) |
| General | Live Room (acoustic kit), 808 Classic, Lo-Fi Tape, Pop Clean |
| Pop & Trap (new) | Sweetener Pop (Ariana-style knock kick, layered clap, hat rolls), Wonky Crunch (Flume-style, crunchy and squashed) |
| Disco & French House (new) | Robot Disco (Daft Punk-style four on the floor, open hats, syndrum) |
| Cinematic (new) | Cinematic Glow (Odesza-style boom, huge clap, marching rolls and toms) |
| Garage & Jungle (new) | Pink Garage Breaks (PinkPantheress-style rimshot backbeat, swung shakers, chopped breaks, clipped hard) |
| Electroclash (new) | Dare Electroclash (The Dare-style crunchy kick, dirty snare, cowbell, fast hats) |
