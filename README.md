# SSO-25

**A 1960s American home organ, with two keyboards and pedals, inside your DAW.**

SSO-25 is a free organ plugin, in VST3, CLAP and AU (Mac), plus a standalone app, for Windows,
macOS and Linux. It recreates the
Lowrey Lincolnwood, a tube electronic organ found in countless American living rooms at the time.
The sound was built from the original service manual and checked against recordings of real
organs.

[![The SSO-25 panel: click to play it in your browser](docs/sso-25.png)](https://derickgtwk.github.io/sso25/)

**[Download the latest version](https://github.com/Derickgtwk/sso25/releases/latest)** ·
**[Try it in your browser](https://derickgtwk.github.io/sso25/)**

## Try it in your browser

**[Open SSO-25 in your browser](https://derickgtwk.github.io/sso25/)**: nothing to install. Click
the organ once to turn on the sound, then play the on-screen keyboard with the mouse, or plug in a
MIDI keyboard (Chrome, Edge, Opera and Firefox; Safari has no Web MIDI) and allow MIDI when the
browser asks. SAVE downloads your preset as an .fxp file, which LOAD opens again here or in the
plugin.

It is the Standalone app built for the web (WebAssembly), with the same sound. The browser adds
some delay between key and sound, so for playing and recording use the plugin or the Standalone
app. It needs a recent desktop browser; the page is rebuilt from the main branch, so it can be
ahead of the latest release.

## What it has

- **The full Lincolnwood panel**: the tabs of the upper (Swell) and lower (Great) keyboards, with
  flutes, strings, reeds and brass, plus the special effects: Chimes, Vibra-Harp, Guitar,
  Music Box, Accordion and Harpsichord.
- **A real organ inside**: as in the original, every note is always sounding, and the tabs only
  choose and filter what you hear. That is why there is no note limit: you can hold down both
  keyboards end to end with everything on.
- **The Lowrey way of playing**: sustain that lets notes die away after you release the key,
  slow attack, vibrato and the Glide, the note that slides down and comes back, the trademark of
  these organs.
- **AOC (Automatic Orchestra Control)**: you play the melody on top and the chord below, and the
  organ fills in the harmony under each melody note, like a small orchestra.
- **Pedalboard** with Bourdon and String Bass, for the low end.
- **The Lincolnwood's built-in Leslie**: the LESLIE tab chooses between the organ's own rotating
  speaker (Internal) and the output without it (External), so you can use your own Leslie, plugin
  or real. LESLIE TREM has three positions: SLOW (chorus), STOP (the rotor coasts to a halt) and
  FAST (tremolo). DRIVE pushes the amplifier into distortion, before the Leslie.
- **75 factory presets**, many of them taken from the registration books of the era, plus your
  own presets, which can be organized in folders.
- **MIDI Learn** on any tab or control, with a right click.
- **Resizable panel**, from 75% to 250%.

## System requirements

SSO-25 ships as **VST3**, **CLAP** and **Standalone** on all three systems, plus **AU** on macOS.
It needs a 64-bit system and a DAW that loads one of these formats (the Standalone needs no DAW).

### Minimum

| | Windows | macOS | Linux |
|---|---|---|---|
| System | Windows 10 or 11, 64-bit (Windows 7 cannot load it) | macOS 11 Big Sur or newer | glibc 2.35 or newer: Ubuntu 22.04+, Linux Mint 21+, Debian 12+, Fedora 39+, Arch, openSUSE Leap 15.6 / Tumbleweed |
| Processor | Any 64-bit x86 CPU (SSE2; AVX/AVX2 not needed). Windows on ARM runs the x64 build through emulation | Apple Silicon or Intel (universal binary) | Any 64-bit x86 CPU (SSE2; AVX/AVX2 not needed) |
| Graphics | Direct3D 11. Without a Direct3D 11.1 GPU the panel falls back to software drawing (WARP), which works but is slower | Metal (every Mac that runs macOS 11) | OpenGL 4.2 |

Older Linux systems (Ubuntu 20.04, Debian 11, RHEL/Rocky/Alma 8 and 9, CentOS 7) and musl-based
distributions such as Alpine are not supported by the release builds; you can try building from
source there. On Linux the Standalone uses ALSA for audio.

### Recommended

- A GPU with Direct3D 11.1 (Windows) or OpenGL 4.5 (Linux) and up-to-date drivers, so the panel
  is drawn on the graphics card.
- A recent multi-core processor: every note of the organ is always sounding, as in the original,
  so CPU use does not grow with the number of notes you play, but high Amp oversampling (8x, 16x)
  costs more CPU.

## Installation

Download the zip for your system from the [releases page](https://github.com/Derickgtwk/sso25/releases/latest):
`SSO-25-<version>-Windows.zip`, `SSO-25-<version>-macOS.zip` or `SSO-25-<version>-Linux.zip`, and
unzip it. Inside, every format has its own folder: **VST3**, **CLAP**, **AU** (Mac only, for Logic
and GarageBand) and **Standalone** (the organ as an app, no DAW needed). The README in the zip says
where to copy things, and the **Source-code** folder has the source code of that version, zipped.

Copy the plugin to the folder below, then ask your DAW to scan for new plugins.

| System | VST3 | CLAP | AU |
|---|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` | |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` | `~/Library/Audio/Plug-Ins/Components` |
| Linux | `~/.vst3` | `~/.clap` | |

**On a Mac**, SSO-25 is not signed by Apple, so macOS may say it "is damaged". After copying,
open Terminal and run:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**On Windows**, SmartScreen may warn you the first time. Just confirm.

## How to play

- **Three MIDI channels**: channel 1 plays the upper keyboard (Swell), channel 2 the lower one
  (Great) and channel 3 the pedals. If you have a single keyboard, change the "MIDI Layout"
  parameter to split it: pedal at the bottom, Great in the middle and Swell on top.
- **Expression pedal**: CC 11. **Glide**: CC 64, the sustain pedal of your MIDI keyboard, or the
  GLIDE button on the panel.
- **Presets**: the arrows step through presets, BROWSE opens the list, and SAVE and LOAD store and
  open your own. SAVE always opens your system's save window, so you choose the folder and name
  yourself; it starts in `Documents/Lowrey Festival/Presets`, the folder the preset list reads (the
  folder name is kept from earlier versions so your saved presets keep working). After saving, the
  full path of the file is shown under the display.
- **MIDI Learn**: right-click a tab or control, choose "MIDI Learn" and move the knob or press the
  key you want to use.
- **DRIVE**: at the far left is the organ's own tube amplifier as it is; to the right it distorts
  more and more. There is no clean setting on Internal/External (the amp always drives a speaker);
  the Leslie rocker's LINE position is the clean signal, and there DRIVE is off.
- **Amp oversampling**: right-click the panel (outside the tabs) > Sound > Amp oversampling. Off
  (default), 2x, 4x, 8x or 16x: higher is smoother in the highs when Drive distorts, and uses more
  CPU. Saved with the project, not in presets.

## For those who want the details

How each part of the organ was modelled, what came from the manual and what is interpretation, and
the full list of presets and where they came from: [technical notes](docs/TECHNICAL.md).

To build (CMake 3.31 or newer):

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target sso25_vst3_plugin sso25_clap_plugin sso25_standalone_plugin
```

CMake downloads [YUP](https://github.com/kunitoki/yup) and what it needs by itself. On Linux you need
the packages listed in the technical notes.

## License and credits

By derickgtwk. The code in this repository is in the public domain ([Unlicense](LICENSE)).

The built plugins also include [YUP](https://github.com/kunitoki/yup) (ISC license), with the
[Rive](https://rive.app) renderer (MIT) and SDL (zlib), Steinberg's VST3 SDK, the CLAP SDK
(MIT) and the Liberation fonts (OFL license).

SSO-25 is an independent project, not affiliated with Lowrey. The names Lowrey and Lincolnwood
belong to their owners and appear here only to say which organ the plugin recreates.
