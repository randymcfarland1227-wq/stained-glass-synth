# Vocal Chain (version 1)

One plugin that cleans up and finishes a vocal: low cut, mud cut, noise cleanup, de-esser, compression, tone, warmth, double, echo and reverb, with a safety limiter at the end.

**Keep level** (on by default) holds the output at the same loudness as the vocal you put in, so presets never jump in volume and the vocal never ends up louder than it went in. The limiter keeps peaks under -1 dB.

## Install

1. Double-click **Install Vocal Chain.pkg**.
2. If macOS says it can't be opened: open **System Settings > Privacy & Security**, scroll down and click **Open Anyway**. Then run it again.
3. Click through and enter your Mac password when it asks.

Or copy by hand: `Vocal Chain.vst3` into `/Library/Audio/Plug-Ins/VST3/` and `Vocal Chain.component` into `/Library/Audio/Plug-Ins/Components/`, then run this once in Terminal:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/"Vocal Chain.vst3" /Library/Audio/Plug-Ins/Components/"Vocal Chain.component"
```

## Use it in Ableton

1. Open Ableton, go to **Settings > Plug-Ins** and click **Rescan**.
2. In the browser, open **Plug-Ins > Randy McFarland > Vocal Chain** and drag it onto a vocal track. Take your old vocal rack off that track first.
3. Put it first on the track. If you use pitch correction, put Vocal Chain right after it.
4. Pick a preset, then set **Echo** and **Reverb** to taste. Turn **Hear before** on and off to compare with the raw vocal at the same level.

## Presets

| Type | Presets |
|---|---|
| General | Clean Lead, Pop Lead, Warm and Close, Just Clean (no effects) |
| Harmonies | Harmony Stack, Wide Harmonies, Airy Backing Pad |
| Acoustic | Acoustic Natural, Acoustic Warm, Acoustic Live Room |
| Creative | Future Bass Vocal, Ad-libs and Throws |

## Controls

- **Clean up:** Low cut, Mud cut, Noise (turns down room noise between lines), De-ess, S pitch (where the harsh S sits).
- **Shape:** Compress, Body, Presence, Air, Warmth.
- **Space:** Double, Echo (synced to your tempo, ducks while you sing), Echo time, Repeats, Reverb, Room size.
- **Output:** Keep level, Output.
- The **Levels** panel shows what goes in and out and how much each stage is turning down.

Point at any control to see what it does. Double-click a knob to reset it.
