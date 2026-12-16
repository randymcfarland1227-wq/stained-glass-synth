# Harmonies for Ableton Live (Mac)

Harmonies listens to the note you sing and adds up to four harmony voices on top of it, in your key, without warping the sample. Pick 3rd, 5th, 9th or any other common interval for each voice.

## Install

1. Double-click **Install Harmonies.pkg**.
2. If macOS says it can't be opened: open **System Settings > Privacy & Security**, scroll down and click **Open Anyway**. Then run it again.
3. Click through and enter your Mac password when it asks.

Or copy by hand: `Harmonies.vst3` into `/Library/Audio/Plug-Ins/VST3/` and `Harmonies.component` into `/Library/Audio/Plug-Ins/Components/`, then run this once in Terminal:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/"Harmonies.vst3" /Library/Audio/Plug-Ins/Components/"Harmonies.component"
```

## Put it in Ableton

1. Open Ableton, go to **Settings > Plug-Ins** and click **Rescan**.
2. In the browser, open **Plug-Ins > Randy McFarland > Harmonies** and drag it onto a vocal track.
3. If you use pitch correction or Vocal Chain, put Harmonies after them, so the harmonies follow the tuned and polished vocal.

## Use it

1. Set **Key** and **Scale** to your song, or press **Find key** and play about 10 seconds of the vocal. It sets the key for you.
2. Pick a preset, or choose an **Interval** for each voice: 3rd, 5th, 9th, octave and more, above or below. Leave a voice on **Off** to mute it.
3. **Level** and **Pan** set each voice's volume and place in the stereo field. **Tone** makes a voice lighter or deeper without changing its note.
4. **Tune** pulls the harmonies onto the exact note. **Humanize** adds a little looseness so stacked voices sound like separate takes. **Breaths and S** sets how much breath and S sound goes into the harmonies. **Low cut** keeps the harmonies from getting muddy. **Ignore background** is for vocals with the track or an echo bleeding in: higher makes the harmonies follow only your clear singing (no rumble or warble from the background) and stay quiet between phrases, lower follows soft, breathy singing more. 50% suits most takes.
5. **Lead** and **Harmonies** in Mix set the balance. Turn **Lead** all the way down to hear only the harmonies, for example on a separate return track.

## Good to know

- It follows one sung note at a time, so use it on a single lead vocal, not on chords or a full mix.
- It adds about 33 milliseconds of delay. Ableton makes up for it automatically, so everything stays in time.
- "No key (fixed)" ignores the key and always moves by a fixed amount, which suits robotic, parallel harmonies.
- Presets: 3rd Above, 3rd Above and Below, 5th Above, 9th Above, 3rd and 5th (triad), 9th Shimmer, and style presets inspired by Ariana Grande, Daft Punk (Instant Crush), Odesza, Flume, PinkPantheress and The Dare.
