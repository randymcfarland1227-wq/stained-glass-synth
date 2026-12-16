# Vocal Chain (version 2.1)

One plugin with a full pop vocal chain, built the way pop engineers stack it: clean-up, a fast compressor into a smooth leveler, parallel thickening, tone and sheen, saturation, doubles, echo and reverb, plus a robot vocoder and tempo pump for creative sounds, with a safety limiter at the end.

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
| General | Polished Pop Lead, Big Chorus Lead, Warm and Close, Just Clean (no effects) |
| Inspired by | Ari Silk Lead, Ari Cloud Stack, Ari Whisper Ad-libs, Instant Crush Robot, Full Robot, Odesza Wash, Flume Pump, Pink Bedroom, Dare Electroclash |
| Harmonies | Harmony Stack, Wide Harmonies, Airy Backing Pad |
| Acoustic | Acoustic Natural, Acoustic Warm, Acoustic Live Room |
| Creative | Future Bass Vocal, Ad-libs and Throws, Phone Call |

The robot presets follow the notes you sing. They work best on one voice singing clear notes; put them after any pitch correction.

## Controls

- **Clean up:** Low cut, Mud cut, Noise (turns down room noise between lines), De-ess, S pitch (where the harsh S sits).
- **Dynamics:** Compress (fast peak compressor into a smooth leveler), Thick (parallel compression), Smooth (tames harsh notes around 3 kHz).
- **Tone:** Body, Presence, Air, Sheen (polished top-end sparkle).
- **Character:** Saturation type (Tape, Tube, Drive, Radio, Lo-fi) and Amount.
- **Robot and pump:** Robot (vocoder blend), Robot notes (Unison, Octaves, Power, Major, Minor), Pump (ducks the space on every beat, locked to your tempo).
- **Space:** Double, Echo (ducks while you sing), Echo style (Ping-pong, Slap, Tape), Echo time, Repeats, Reverb, Reverb type (Room, Plate, Hall, Wash), Size.
- **Output:** Keep level, Output.
- The **Levels** panel shows what goes in and out and how much each stage is turning down.

Point at any control to see what it does. Double-click a knob to reset it.
