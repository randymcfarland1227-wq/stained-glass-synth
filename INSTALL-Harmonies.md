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
2. Click the preset button to open the presets. They're grouped by the job the voices do:
   - **Lead:** makes your lead fuller without anyone hearing a second voice (Thicker Lead, Lead with Octave Glow, Lead with Low Shadow, Whisper Double).
   - **Doubles:** your own note sung again as separate takes (Tight Double, Loose Double, Wide Doubles, Quad Doubles, Double + Octave Up).
   - **Harmonies:** one or two backing singers on other notes (3rd Above, 3rd Below, 5th Above, 6th Below, 3rds Above and Below, 9th Shimmer).
   - **Stacks:** a whole backing section (Pop Stack, R&B Stack, Gospel Choir, Choir Wash, Low Warm Stack).
   - **Effects:** the obviously processed sound, on purpose (Robot Chord, Future Bass Octaves, Pitched-Down Chop, Chipmunk Octave).
3. Or choose an **Interval** for each voice: 3rd, 5th, 9th, octave and more, above or below. Leave a voice on **Off** to mute it. **Level** and **Pan** set each voice's volume and place in the stereo field. **Tone** makes a voice lighter or deeper without changing its note.
4. **Feel:** **Tune** pulls the harmonies onto the exact note. **Humanize** turns each voice into its own singer: it comes in a little late (by a different amount each phrase), drifts in time and tuning, scoops into notes, and has its own vibrato and tone. **Breaths and S** sets how much breath and S sound goes into the harmonies. **Ignore background** is for vocals with the track or an echo bleeding in: higher follows only your clear singing, lower follows soft, breathy singing more. 50% suits most takes.
5. **Sound:** **Smooth** takes the buzzy, machine-like edge off. **Air** lays your own breathy top over the harmonies. **Glide** is how long a harmony takes to slide to its next note (Jump is the hard, robotic step). **Vibrato** is how much of your vibrato the harmonies copy; with Humanize up, each voice sings its own vibrato for the rest. **Low cut** keeps the harmonies from getting muddy.
6. **Mix:** **Lead** and **Harmonies** set the balance; turn Lead all the way down to hear only the harmonies, for example on a separate return track. **Width** spreads the voices. **Blend** helps the harmonies sit behind your lead: it softens the range where your words are, evens out their loud moments and puts them in a small room. 0% leaves them as they are.

For the old, obviously pitched sound: Humanize and Blend down, Vibrato up, or pick an Effects preset.

## Good to know

- It follows one sung note at a time, so use it on a single lead vocal, not on chords or a full mix.
- It adds about 33 milliseconds of delay. Ableton makes up for it automatically, so everything stays in time.
- "No key (fixed)" ignores the key and always moves by a fixed amount, which suits robotic, parallel harmonies.
- Songs saved with an older version open with the same voices and knobs. The new Blend knob starts at 60% in them, so they'll sit a little further back than before; turn Blend to 0% for the old mix.
