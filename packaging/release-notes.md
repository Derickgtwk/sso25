**SSO-25** 0.8.4, a free organ plugin that recreates the Lowrey Lincolnwood, the 1960s American home organ
with two keyboards and pedals.

## What's new since 0.8.2

Fixes for problems reported with 0.8.2:

- **Windows: the plugin window no longer closes the DAW on graphics cards without Direct3D 11.1**
  (a likely cause of the crash reported in Ableton Live 12 on Windows 10). The plugin window asked Windows only for a Direct3D 11.1 device and, without one,
  closed the whole DAW. It now uses Direct3D 11.1 or 11.0 on the graphics card, then Windows' own
  software renderer, and if even that is missing it leaves the window empty instead of closing the DAW.
- **Older computers (no AVX2):** each build is now checked instruction by instruction: none of
  SSO-25's code, nor the libraries it is built with, needs AVX, AVX2 or FMA unless it asks the CPU
  first, so it runs on any 64-bit Intel or AMD processor (on the Mac, any Intel Mac with macOS 11 or later).
  Older computers often also have a graphics card without Direct3D 11.1, which closed the DAW when
  the plugin window opened (fixed above). If it still happens, the log below shows why.
- **Windows: a log for crash reports.** SSO-25 now keeps a short log in
  `%LOCALAPPDATA%\SSO-25\SSO-25-log.txt` (paste that into the Explorer address bar): the DAW and
  format that loaded it, the sample rate, the plugin window opening and closing, the graphics card it
  got, and any graphics error. If your DAW closes, please attach this file to your report.
- **CLAP: the plugin window can be resized.** Dragging the DAW's window frame, choosing a size in
  the **SIZE** menu, or dragging the panel's lower right corner made the window jump back to its old
  size (or shrink to almost nothing): after every change the DAW made, the plugin asked straight back
  for an older size. The plugin window now keeps the size it is given, and the DAW's window follows the
  panel's own changes.
- **Linux, VST3 and CLAP:** the panel did not sit at the top left corner of the DAW's plugin window. It
  could be pushed far into it, mostly out of sight, with the resize corner out of reach. It now fills
  the window from its top left corner.
- **Standalone: no stuck note from the computer keyboard.** Notes played on the computer keyboard
  while the audio was stopped could leave one note sounding once the audio came back. They now wait
  in a queue that never overwrites what it has not played yet, and if it ever fills up, the notes
  played from the computer keyboard are released.

## New: Leslie speed with three positions

- **LESLIE TREM is now a three-position rocker: SLOW, STOP, FAST.** Click its top, middle or bottom.
  In the middle (STOP) both motors are off: the rotor coasts down, as it does from fast to slow, and
  comes to rest with its opening facing the grille, so a stopped Leslie always sounds the same (open
  and steady, no chorus). From slow it rests within 0.7 to 3.5 seconds, from fast in about 6 to 9.
  Projects and presets saved with Off/On open exactly as before, and automation recorded with the old
  two positions still means slow and fast; in the DAW the parameter now has three steps (Slow, Stop,
  Fast), and a learned MIDI control sweeps through all three.

## New: a brighter built-in Leslie speaker

- **Leslie Internal now has a new speaker sound**, tuned to the organ of "Lucy in the Sky with
  Diamonds" (1967): the long-term spectrum of the isolated organ track was measured and the plugin's
  8" rotor speaker and 10" stationary speaker were fitted to it, band by band, until the plugin
  playing the record's own line matched the record within about 2 dB from 300 Hz to 10 kHz. The
  speaker now has a strong resonance around 2.5 kHz (about +18 dB), a hollow around 800 Hz and
  little bass (the 8" barely plays below 250 Hz, the 10" is 12 dB quieter), and its treble falls
  steeply above 8 kHz. The rotation (slow, stop, fast, Doppler, tremolo) is unchanged, and so are
  Leslie External and Line, sample for sample.
- **Projects and presets that use Leslie Internal will sound brighter and thinner than before.** The
  level stays about the same on full registrations; single lines can come out about 2 dB quieter, and
  the pedal is much softer through Leslie Internal (use External or Line for full bass).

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
