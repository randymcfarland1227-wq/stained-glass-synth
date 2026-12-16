# Vocal Align for Ableton Live (Mac)

Vocal Align lines up a double, harmony or ad-lib with your lead vocal, so the words start and stop together. It moves the timing only: the pitch and the sound of the voice stay exactly as recorded.

## Install

1. Double-click **Install Vocal Align.pkg**.
2. If macOS says it can't be opened: open **System Settings > Privacy & Security**, scroll down and click **Open Anyway**. Then run it again.
3. Click through and enter your Mac password when it asks.

Or copy by hand: `Vocal Align.vst3` into `/Library/Audio/Plug-Ins/VST3/` and `Vocal Align.component` into `/Library/Audio/Plug-Ins/Components/`, then run this once in Terminal:

```
sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/"Vocal Align.vst3" /Library/Audio/Plug-Ins/Components/"Vocal Align.component"
```

## Put it in Ableton

1. Open Ableton, go to **Settings > Plug-Ins** and click **Rescan**.
2. In the browser, open **Plug-Ins > VST3 > Randy McFarland > Vocal Align** and drag it onto the track with the part you want to tighten (the double, harmony or ad-lib). Use the VST3 version: Ableton's sidechain works with it on every Live version from 10.1.
3. On the plugin's device in Ableton, click the small triangle to open its options and turn on **Sidechain**.
4. Under **Audio From**, pick your lead vocal track. Set the menu below it to **Post FX** if your lead has effects you want to ignore, or **Pre FX** to use the raw lead (usually best).

## Use it

1. Press **Capture**.
2. Press play in Ableton a little before the part starts and let it play through. You'll see both voices come in.
3. Stop playback (or press **Stop and align**). A few seconds later it says **Aligned**, with how far off the timing was before and after.
4. Press play. Your part now plays back lined up, right on the same track. Switch **Hear** to **Original** to compare.

## Settings

- **Tightness**: how much of the timing gap to remove. 100% lines it up fully. Around 60 to 80% keeps a bit of natural looseness, which suits stacked backing vocals.
- **Max move**: the furthest any word may move. 200 ms covers almost everything. Raise it for a very loose take.
- **Match word ends**: also fades your part where the lead stops, so endings and breaths cut off together.
- Changing any setting re-aligns by itself in a second or two.

## Turn it into a normal audio clip (optional)

Drag the **Drag to a track** tile onto an empty audio track. Drop it at the very start of the song (bar 1) and turn **Warp** off on the clip. It then sits exactly in time, and you can remove the plugin. The file starts at bar 1 on purpose so it can't land in the wrong place.

## Good to know

- It works on one part at a time. For several doubles, put Vocal Align on each one, with the lead as the sidechain for all of them.
- If you edit or re-record the part, press **Capture** again. It doesn't notice changes by itself.
- Takes are kept in your **Music > Vocal Align > Takes** folder, so they come back when you reopen the song. **Show files** opens it.
- It adds no delay, and it works at any sample rate. If you change the song's sample rate, capture again.
- Harmonies a 3rd, 5th or octave away line up fine: it follows the words, not the notes.
