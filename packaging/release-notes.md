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

And from a robustness check of every way a DAW can hand audio to SSO-25 (thousands of unusual cases:
output layouts, block sizes, sample rates, MIDI, damaged projects), two more crashes fixed and one
risk removed:

- A DAW that starts the plugin before telling it the sample rate (or gives it 0) crashed; SSO-25 now
  stays silent until it gets a real sample rate.
- A MIDI System Exclusive message without data, sent to the VST3, crashed the DAW.
- A DAW announcing an absurdly large block size made SSO-25 try to reserve memory for all of it; it
  now works in pieces of a fixed size, whatever the DAW announces.

And from test hosts made to behave like DAWs do when things happen at the same time (playing while
projects load and save, many instances, the plugin window opened and closed, plugins removed in every
order), three more fixes:

- **VST3:** a DAW that lets go of the plugin window after the plugin itself could freeze. The window now
  lets go of the plugin first.
- **Linux, VST3 and CLAP:** a DAW that closes its own window before telling SSO-25 to close its panel
  closed altogether. SSO-25 now survives its window disappearing.
- **Linux, CLAP:** with two or more SSO-25 in a project, removing the first one froze the others (the panel
  stopped redrawing; program changes, MIDI learn and presets stopped working). Fixed.

**Line** mode (Leslie rocker down):

- **The Great and pedal outputs now start switched off** in the VST3, as on most multi-output
  instruments: the DAW shows one stereo output, and the other two when you switch them on (in Cubase,
  *Activate Outputs*; in Ableton, choose them as the input of an audio track). Until then Line plays the
  whole organ, dry, on the main output, so nothing goes silent for lack of routing. Projects that already
  used outputs 2 and 3 may need them switched on again.

- Where only the main output is there (Audio Unit, Standalone, or a DAW that does not hand over outputs
  2 and 3), Line plays the whole organ on the main output, and the pedal was 3 dB too loud there. It now
  sits at its normal level.
- The **Standalone** app always plays Line on its main output: with a two-channel sound card, the Great and
  the pedals went to channels that do not exist and could not be heard.

Sound:

- **Pedal String Bass 8'** now plays only the 8' pedal pitch, as in the organ's pedal keyboard drawing
  (service manual, Dwg. 8/8A). Before, it also added half of a 4' on top. On its own it is about 1 dB
  softer and a little darker; with Bourdon and a manual playing, the difference is about 0.2 dB.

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
