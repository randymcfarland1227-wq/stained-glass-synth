# Stained Glass Suite

Two instrument plugins for Ableton (VST3 + Audio Unit, Apple Silicon and Intel), made for future bass:

- **Stained Glass**: two supersaw "glass layers" (up to 9 voices each), sub, noise, filter with its own envelope, tempo-synced wobble, drive, warm/icy tilt, chorus, tempo-synced ping-pong echo, reverb and a built-in sidechain pump. 10 factory sounds.
- **Marble Drums**: a fully synthesized drum kit (no samples) on Ableton Drum Rack notes, with room reverb and glue. 4 kits.

See [INSTALL.md](INSTALL.md) for installing and using them.

## Building

The **Build Mac plugins** GitHub Action builds universal binaries, runs a sound test, validates with Apple's `auval` and Tracktion's `pluginval`, and uploads `Stained-Glass-Suite-mac.zip` (with an installer `.pkg`).

Locally: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build`

## Licenses

- Plugin code: built on [JUCE 8](https://github.com/juce-framework/JUCE), used under its open-source AGPLv3 option, so this project is AGPLv3 too (see LICENSE). Fine for personal use and releasing music made with it.
- VST3 SDK (bundled in JUCE): MIT license since VST 3.8.
- No third-party samples: every sound is synthesized in code.
