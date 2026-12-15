# Installing Stained Glass + Marble Drums on your Mac

Inside this folder:

- **Install Stained Glass Suite.pkg**: the easy way. Installs both plugins (VST3 and Audio Unit) plus standalone apps.
- **VST3**, **Audio Units**, **Standalone Apps**: the same files, if you'd rather copy them by hand.

These plugins are built just for you and aren't notarized by Apple, so macOS asks you to confirm once.

## Option A: the installer (recommended)

1. Double-click **Install Stained Glass Suite.pkg**.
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
3. In the browser, open **Plug-Ins**. You'll find them under **Randy McFarland**:
   **Stained Glass** (synth) and **Marble Drums** (drum kit).
4. Drag one onto a MIDI track and play.

## Quick guide

**Stained Glass**: pick a sound from the **Sound** menu (Stained Glass Chords, Wobble Chords, Angel Pad, Icy Pluck, Glass Bell, Velvet Sub Bass, Marble Growl Bass, Nocturne Lead, Chrome Supersaw, Dusty Keys). Wobble, Echo and Pump all lock to your Ableton tempo. Hover over any knob for a plain-English tip. Double-click a knob to reset it.

**Marble Drums** follows Ableton's Drum Rack notes:

| Note | Drum |
|---|---|
| C1 | Kick |
| C#1 | Rim |
| D1 | Snare |
| D#1 | Clap |
| E1 | Finger Snap |
| F#1 (and G#1) | Closed Hat |
| A1 | Glass Perc |
| A#1 | Open Hat (the closed hat cuts it off) |
| C#2 | Crash |

Pick a kit from the **Kit** menu: Marble Club, Glass Garage, Velvet Night, Future Bounce. Press **Play** on any drum to hear it.
