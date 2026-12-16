# Synths and Drums

Two instrument plugins for Ableton (VST3 + Audio Unit, Apple Silicon and Intel), made for future bass:

- **Synths** (bundle "Stained Glass"): two supersaw oscillators (up to 9 voices each), FM growl, sub, noise, filter with low/band/high pass, notch and a talking vowel mode, 24 dB acid filter with accent, pitch drop envelope, tempo-synced wobble, a plucked-string model for guitars, strum, a tempo-synced arpeggiator, six drive styles including guitar amp and fuzz, tape wobble, warm/icy tilt, chorus, tempo-synced ping-pong echo, reverb, shimmer reverb, a built-in sidechain pump and a "Fit in the mix" row (note connect for smooth bass lines, low cut, mono lows, glue). 114 factory sounds in 9 types, a Simple view, hover help and a sound picker above a full keyboard that stays quiet while Ableton plays.
- **Drums** (bundle "Marble Drums"): a fully synthesized drum machine (no samples) on Ableton Drum Rack notes: 13 pads, 73 drum sounds, 20 kits (future bass, UK house, EDM, pop and trap, disco, cinematic, garage and jungle, electroclash, acoustic and more), a preview groove that stops when Ableton plays, room reverb, glue and crunch.

- **Vocal Chain**: an audio effect for vocals. Low cut, mud cut, noise cleanup, de-esser, level-aware compression, body/presence/air EQ, warmth, double, tempo-synced echo and reverb, with Keep level (output stays as loud as the input) and a -1 dB limiter. 12 presets for leads, harmonies, acoustic and creative use. See [INSTALL-Vocal.md](INSTALL-Vocal.md). Built by its own **Build Vocal Chain** workflow (release tags `vocal-v1.0.N`).

Bundle file names and plugin codes are unchanged from v1 so updates install over v1 and saved projects still load.

See [INSTALL.md](INSTALL.md) for installing and using them.

## Building

The **Build Mac plugins** GitHub Action builds universal binaries, runs a sound test, validates with Apple's `auval` and Tracktion's `pluginval`, and uploads `Synths-and-Drums-mac.zip` (with an installer `.pkg`).

Locally: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build`

## Licenses

- Plugin code: built on [JUCE 8](https://github.com/juce-framework/JUCE), used under its open-source AGPLv3 option, so this project is AGPLv3 too (see LICENSE). Fine for personal use and releasing music made with it.
- VST3 SDK (bundled in JUCE): MIT license since VST 3.8.
- No third-party samples: every sound is synthesized in code.
