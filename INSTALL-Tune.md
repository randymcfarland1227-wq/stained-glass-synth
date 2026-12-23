# Vocal Tune (version 1.1)

**New in 1.1: smoother on a real voice.** Held notes get a steady correction, so your own wobble and vibrato ride on top as you sang them instead of being chased a moment late. Small wobbles no longer restart the note (that made the pitch dip and come back), notes you let fade stay tuned to the end, and each cycle of your voice blends into the next, so the tuned voice is smoother. Your settings and presets carry over.

Your own pitch correction, made to be simple: tell it the key, pick how natural or robotic you want it, and sing. The pitch picture shows the note you sang and the note that comes out, so you can see what it is doing.

## Install

1. Double-click **Install Vocal Tune.pkg**.
2. If macOS says it can't be opened: open **System Settings > Privacy & Security**, scroll down and click **Open Anyway**. Then run it again.
3. Click through and enter your Mac password when it asks.

Or copy by hand: `Vocal Tune.vst3` into `/Library/Audio/Plug-Ins/VST3/` and `Vocal Tune.component` into `/Library/Audio/Plug-Ins/Components/`, then run this once in Terminal:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/"Vocal Tune.vst3" /Library/Audio/Plug-Ins/Components/"Vocal Tune.component"
```

## Use it in Ableton

1. Open Ableton, go to **Settings > Plug-Ins** and click **Rescan**.
2. In the browser, open **Plug-Ins > Randy McFarland > Vocal Tune** and drag it onto your vocal track.
3. Put it **first** on the track, before Vocal Chain and any other effects. Pitch correction works best on the plain voice.
4. Leave Ableton's Auto Shift off on this track, so two tuners don't fight.

## Three steps

1. **Set the key.** Pick it in **Key** and **Scale**, or press **Find key** and play the song (or sing over it) for about 10 seconds. It sets the key for you and tells you what it found. If you only know the notes, click them on the little keyboard to make your own scale.
2. **Pick a preset.** Natural Polish for most vocals, Ari Pop Polish for glossy pop, Hard Tune for the robotic effect. Turn **Hear original** on and off to compare.
3. **Turn Speed** if you want more or less. Left is natural, right is robotic. The text under the knob tells you how fast it is.

If it ever sounds wrong, it is almost always the key. Set the key again, or choose **Chromatic (every note)** as the scale.

## The knobs

- **Speed:** how fast a note gets pulled in tune. Slow sounds natural, fastest is the hard-tuned robot sound.
- **Humanize:** on long held notes, leaves your natural slow drift alone and only fixes the overall pitch. Lower lands long notes more exactly.
- **Keep slides:** lets scoops into notes and slides between notes through, so they don't sound stepped.
- **Vibrato:** how much of your own vibrato stays. 100% keeps it, 0% irons it flat.
- **Ignore background:** for vocals with the track or an echo bleeding in. Higher leaves the echo, the track and quiet tails untuned, so they pass through as recorded instead of warbling. Lower tunes soft, breathy singing more. 50% suits most takes.
- **Character:** changes the tone of the voice (darker or brighter, bigger or smaller) without changing the notes.
- **Shift:** moves the whole vocal up or down in semitones, keeping your tone (12 is an octave).
- **Robot:** blends in a synth voice that sings your words at the tuned pitch (the Daft Punk sound).
- **Mix:** how much of the tuned vocal you hear against the original.
- **Voice:** High, Mid or Low. Pick the one closest to your voice. High has the least delay (about 11 ms), Low the most (about 21 ms). Ableton makes up for the delay on playback.

## Find key from the beat (optional)

Find key listens to your voice. To let it listen to the beat too, open the plugin's **Sidechain** section in Ableton's device view and set **Audio From** to your beat or master. Then press Find key and play the song.

## Presets

| Type | Presets |
|---|---|
| Natural | Natural Polish, Live Tracking |
| Pop | Ari Pop Polish, Tight Stacks |
| Hard tune | Hard Tune, The Dare Deadpan |
| Artist inspired | Instant Crush Robot, Flume Glitch Tune, Odesza Glow, PinkPantheress Sped-Up |
| Creative | Full Robot, Octave Up Chop, Octave Down Layer |

Point at any control to see what it does. Double-click a knob to reset it.
