# Installing Synths and Drums on your Mac (version 3)

Inside this folder:

- **Install Synths and Drums.pkg**: the easy way. Installs both plugins (VST3 and Audio Unit) plus standalone apps.
- **VST3**, **Audio Units**, **Standalone Apps**: the same files, if you'd rather copy them by hand.

These plugins are built just for you and aren't notarized by Apple, so macOS asks you to confirm once.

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

- **Picking sounds:** the **Sounds** box sits right next to the keyboard. Click a type (Bass, Lead, Pluck, Pad, Chords, Keys, Shimmer & FX), then click a sound or use **Previous / Next**. With **Play when chosen** on, each sound plays a short phrase as soon as you pick it.
- **Simple** shows the 16 controls that change the most. **All controls** shows everything, grouped by what it changes.
- Point at any control and the line above the keyboard tells you what it does. Double-click a knob to reset it.
- Wobble, Echo and Pump lock to your Ableton tempo.
- Ableton program changes (MIDI program 0, 1, 2...) also switch sounds, in list order.

Sounds by type:

| Type | Sounds |
|---|---|
| Bass | Velvet Sub Bass, Titan Growl, Riddim Wobble, Hold On Reese, Sojourn Buzz Bass, Marble Growl Bass |
| Lead | Sojourn Lead, Flume Vox Lead, Nocturne Lead, Glide Saw Lead |
| Pluck | Icy Pluck, Flume Pitch Pluck, Kawaii Pluck |
| Pad | Angel Pad, Flume Shimmer Pad, Tape Haze Pad |
| Chords | Stained Glass Chords, Wobble Chords, Wonky Chords, Chrome Supersaw |
| Keys | Dusty Keys, Tape Keys, Glass Bell |
| Shimmer & FX | Glitter Shimmer, Vowel Chops, Riser Sweep |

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
- **Play groove:** loops a short beat in the kit's style. Leave it on and step through kits to compare them.
- **Sound menu on each pad:** every kit picks a sound for each pad (for example a 909 clap, a conga or a tambourine). You can swap any pad to any sound of its kind.
- **Play** on a pad plays just that drum.

| Type | Kits |
|---|---|
| Future Bass | Marble Club, Glass Garage, Velvet Night, Future Bounce |
| UK House | Southbank Garage (two-step garage), Peckham Warehouse (punchy 909 house), Night Bus Deep (deep, dusty house) |
| EDM | Mainstage (big room), Drop Zone (heavy bass drops), Neon Festival (progressive and electro) |
| General | Live Room (acoustic kit), 808 Classic, Lo-Fi Tape, Pop Clean |
