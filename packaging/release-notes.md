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
  the window from its top left corner. (This is the "big grey window with the panel in the lower
  right corner" seen on Debian with 0.8.2.)
- **Linux, VST3 and CLAP: clicks land where the mouse is after the DAW window moves.** Once the DAW's
  window (or its plugin window) had been moved, every click, drag and the resize corner hit the panel
  off by as far as the window had moved, and menus opened in the wrong place. The plugin now asks
  the system where its window is each time, as it already did on Windows and macOS.
- **Standalone: no stuck note from the computer keyboard.** Notes played on the computer keyboard
  while the audio was stopped could leave one note sounding once the audio came back. They now wait
  in a queue that never overwrites what it has not played yet, and if it ever fills up, the notes
  played from the computer keyboard are released.
- **Mac, Logic and GarageBand on macOS 26: the panel answers clicks again.** Logic shows Audio Units
  from Apple's hosting service, and on macOS 26 the clicks reached the panel without a position, so
  the panel showed and followed Logic but ignored every click (reported with Logic 12). Clicks now
  land where the mouse is. Checked with a test host that loads SSO-25 the way Logic does, on macOS 15
  and 26.
- **Mac: runs on macOS 11 Big Sur and later.** The 0.8.2 Mac files needed macOS 15, so they would not
  open on older Macs. Every Mac file is now checked to run on macOS 11.
- **Linux: drawing on older graphics drivers.** The panel needed OpenGL 4.5 and stayed black below it;
  it now draws with OpenGL 4.2 or later. Without OpenGL, or without a display, the standalone app says
  so and quits instead of crashing, and the plugin window stays empty instead of closing the DAW. Menus
  and Settings have text on Fedora and other systems whose fonts SSO-25 did not find.
- **Windows: the standalone app keeps its window size.** The window shrank by the width of its
  borders every time the app was opened again.
- **Swell Trem stops with the Glide.** With GLIDE on its Vibrato position, pressing the glide stops the
  vibrato, and now also the Swell Trem, as on the organ (both come from the same oscillator); both come
  back when the glide is released. On the Normal position nothing changes.

## Lighter on the CPU

- **About 30% less CPU, the same sound.** The engine skips work that cannot change what you hear. The
  output is identical, sample for sample, to the previous version.

## New: play it in your browser

- **SSO-25 now has a web version**, with nothing to install: open
  **https://derickgtwk.github.io/sso25/** in Chrome, Edge, Opera or Firefox. It is the same organ and
  panel as the standalone app, with the on-screen keyboard open from the start; a MIDI keyboard works
  through Web MIDI (not in Safari). SAVE downloads the preset file and LOAD opens one from your
  computer. Browsers add some latency, so for playing seriously use the plugin or the standalone app.

## New: audio driver and output routing in the Standalone app

- **Pick the audio driver.** The Standalone's **Settings** now lists every driver of the system:
  **ASIO** (new), Windows Audio (shared, exclusive and low latency) and DirectSound on Windows; Core
  Audio on macOS; **JACK** (new, which also plays through PipeWire with pipewire-jack) and ALSA on
  Linux. JACK is used when it is installed; without it the app runs as before on ALSA.
- **Send each output of the organ to the interface outputs you choose.** The new **Organ outputs**
  card in Settings sends Main / Swell, Great and Pedal each to a pair of outputs (for example 3 + 4),
  to one output in mono, or nowhere. With the Leslie rocker on **LINE** each manual and the pedals
  then leave on their own analog outputs, as in a DAW with separate outputs. Outputs sent to the same
  place are mixed; by default all three go to outputs 1 + 2, so nothing changes until you pick.
  The list shows the outputs the device has turned on (**Active output channels**, just beside it).
  The choice is kept on this computer.
- The Windows Standalone app is built with Steinberg's ASIO SDK under its GPLv3 license, so
  SSO-25.exe is distributed under the GNU GPL version 3 (the text is in the zip, next to it). The
  plugins and the source code are not affected.

## New: Leslie speed with three positions

- **LESLIE TREM is now a three-position rocker: SLOW, STOP, FAST.** Click its top, middle or bottom.
  In the middle (STOP) both motors are off: the rotor coasts down, as it does from fast to slow, and
  comes to rest with its opening facing the grille, so a stopped Leslie always sounds the same (open
  and steady, no chorus). From slow it rests within 0.7 to 3.5 seconds, from fast in about 6 to 9.
  Projects and presets saved with Off/On open exactly as before, and automation recorded with the old
  two positions still means slow and fast; in the DAW the parameter now has three steps (Slow, Stop,
  Fast), and a learned MIDI control sweeps through all three.

## New: a second built-in Leslie speaker, "Lucy"

- **Leslie Internal has a choice of speaker.** Right-click the panel or the wood and open **Leslie
  speaker**: **Jensen legacy** is the built-in speaker as in earlier versions,
  unchanged; **Lucy** is new, tuned to the organ of "Lucy in the Sky with Diamonds" (1967). The
  long-term spectrum of the isolated organ track was measured and the plugin's 8" rotor speaker and
  10" stationary speaker were fitted to it, band by band, until the plugin playing the record's own
  line matched the record within about 2 dB from 300 Hz to 10 kHz: a strong resonance around 2.5 kHz
  (about +18 dB), a hollow around 800 Hz, little bass (the pedal is much softer) and treble that
  falls steeply above 8 kHz. The rotation (slow, stop, fast, Doppler, tremolo) is the same with both,
  and Leslie External and Line do not use either.
- The choice is saved with the project and in presets. Projects and presets saved without it open
  with Jensen legacy, so they sound exactly as before.
- **Jensen ideal is the new default speaker**: new instances, Init and every factory preset use it,
  except "Lucy in the Sky", which keeps Lucy. Choose Jensen legacy in the menu for the old sound.
- **More 8" speakers for the rotor.** Each keeps the built-in drum of Jensen legacy and changes only
  the speaker's own response; Jensen legacy is unchanged:
  - **Jensen ideal**: the Lowrey's own Jensen at its best, played through an impulse response made
    for it (convolution with no added latency). It is more open in the low mids and keeps more
    presence than Jensen legacy, and falls off steeply above about 6 kHz.
  - **Celestion Eight 15**: the British 8" sold as a replacement: firm mids, top ending near 5 kHz.
  - **Radio/PA 50s**: an ideal cheap radio and paging speaker of the 1950s: narrow, nasal, little bass
    or treble ("ideal" means a type of speaker, not a particular product).
  - **JBL LE8T**: JBL's 1960s 8" full-range, from its published specifications: extended top.
  - **Altec 403A**: Altec's alnico 8" paging and background-music speaker, rated "uniform from 70 to
    11,000 Hz": a wider top than the Jensen, no peaks.
  The last four are modelled from published specifications and descriptions, not measured.
- **Factory presets on the built-in speaker, rotor stopped.** "Lucy in the Sky" and the 47 presets
  taken from the Lowrey method books and songbooks (Fun with the Lowrey Organ, Additional Special
  Effects, Sing Along with Mitch, Music of Hawaii, Melody Masterpieces, Famous Song Hits) now play
  through Leslie Internal with **LESLIE TREM on STOP**, so you hear the speaker without the rotation.
  "Lucy in the Sky" is the only preset that uses the Lucy speaker; the book presets use Jensen
  legacy. Projects that used these presets keep the settings they were saved with.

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

## System requirements

Windows 10 or 11 (64-bit); macOS 11 or later (Apple silicon or Intel); Linux 64-bit with glibc 2.35
or later (Ubuntu 22.04, Debian 12, Fedora 39 or newer). Graphics: Direct3D 11 on Windows, OpenGL 4.2
on Linux, Metal on the Mac. Details, and what is recommended, in the
[README](https://github.com/Derickgtwk/sso25#system-requirements).

## Installation

Copy the format your DAW uses to your system's plugin folder (the list is in the README.txt inside the zip and in
the [README](https://github.com/Derickgtwk/sso25#installation)).

**On the Mac**, SSO-25 is not signed by Apple. If macOS says it "is damaged", run this in Terminal after
copying:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**MIDI**: channel 1 = upper keyboard (Swell), channel 2 = lower keyboard (Great), channel 3 = pedals.
