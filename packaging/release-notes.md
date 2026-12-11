**SSO-25** 0.8.2, a free organ plugin that recreates the Lowrey Lincolnwood, the 1960s American home organ
with two keyboards and pedals.

## What's new since 0.8.1

Fixes for two problems reported with 0.8.1:

- **CLAP: the plugin window is back.** In 0.8.1 the CLAP version opened an empty window (the panel was
  there, but 0 pixels wide). It now opens at its full size, as the VST3 does.
- **No more crashes when the DAW leaves the extra outputs unused** (reported in Ableton Live on
  Windows, where the whole DAW closed). The likely cause: some DAWs hand over the Great and pedal outputs (outputs 2
  and 3) without any audio buffers when nothing is routed from them, and SSO-25 crashed on them. It now
  plays on the outputs that are there, in VST3 and CLAP.

## Downloads

Download the zip for your system from **Assets**, just below:

- **`SSO-25-…-Windows.zip`**: VST3, CLAP, Standalone
- **`SSO-25-…-macOS.zip`**: VST3, CLAP, AU, Standalone (Apple Silicon and Intel)
- **`SSO-25-…-Linux.zip`**: VST3, CLAP, Standalone

Each zip has one folder per format, a README.txt saying where to copy each one, and a **Source-code**
folder with the source code of this version, zipped.
**AU** is for Logic Pro and GarageBand; **Standalone** is the organ as an app, without a DAW (choose the
audio output and MIDI keyboard in Settings).

## What's inside

- The full Lincolnwood panel: flutes, strings, reeds and brass on both keyboards, and the Chimes,
  Vibra-Harp, Guitar, Music Box, Accordion and Harpsichord effects.
- Unlimited polyphony: as in the real organ, every note is always sounding and the tabs only choose
  what you hear.
- Sustain, slow attack, vibrato and the Glide, the note that slides down and comes back.
- AOC (Automatic Orchestra Control), which fills in the harmony under the melody from the left-hand
  chord.
- Pedals with Bourdon and String Bass.
- 75 factory presets, many from the registration books of the era, plus your own presets.
- MIDI Learn with a right click, and a resizable panel.

## Installation

Copy the format your DAW uses to your system's plugin folder (the list is in the README.txt inside the zip and in
the [README](https://github.com/Derickgtwk/sso25#installation)).

**On the Mac**, SSO-25 is not signed by Apple. If macOS says it "is damaged", run this in Terminal after
copying:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**MIDI**: channel 1 = upper keyboard (Swell), channel 2 = lower keyboard (Great), channel 3 = pedals.
