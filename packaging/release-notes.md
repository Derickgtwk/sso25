**SSO-25** 0.8.1, a free organ plugin that recreates the Lowrey Lincolnwood, the 1960s American home organ
with two keyboards and pedals.

## What's new since 0.8.0

- **LESLIE now has three positions: Internal / External / Line.** Click the top, middle or bottom third
  of the tab. **Line** is the organ's dry line output (no Leslie, no Drive), with each part on its own
  stereo output in the DAW: **output 1 = Swell**, **output 2 = Great**, **output 3 = pedals**. If the DAW
  doesn't connect the 2nd or 3rd output, that sound falls back to the outputs that are connected. Internal
  and External work as before: everything comes out of the main output.
- **No more CLEAN.** The fader is now just **DRIVE**: it starts at the amplifier as it is (0 dB) and
  distorts more and more as you move it right, in the keyboards' pre-amplifier, as in the organ. For the
  clean sound, use **Line**. Old projects that used CLEAN open normally.
- **Smoother saturation.** Drive no longer "cracks" all of a sudden: the tubes come in gradually, and the
  7591's clipping follows its datasheet.
- **Frequency response of the console amplifier**, taken from the schematics: a slight bass cut at the
  keyboards' input (the pedals are unchanged), **Brilliance** in Normal gets brighter as the expression
  pedal closes, and the power amplifier with its feedback loop.
- **Tubes (right click > Sound).** Pre-amp: 12AX7 (default), 12AT7, 6SN7 and 300B, all saturating at the
  same point of the Drive. Power: 7591 (default), 6L6GC and KT88, the ones with more headroom than the
  7591. Projects and presets with a tube that was removed open with the closest one.
- **Presets store the tubes and the keyboard layout (split).** Factory and older presets load 12AX7/7591
  and leave the layout alone.
- **Oversampling** (right click > Sound > Amp oversampling) is now a setting of your computer, the same in
  every project, and starts Off.
- **Accomp 8'** goes down in two steps, like the other Great tabs: half way = Soft, all the way = Med. Each
  click goes down one step; after Med. it goes back to Off.
- **SAVE always asks where to save**, with the window in front of the plugin, on every system. Before, on
  the Mac, a preset could end up in the DAW's autosave folder.
- **Menus**: the click that closes a menu no longer presses the tab or fader underneath it.
- **New presets: the "Harry Stoneham" bank** in BROWSE, with 11 registrations (Fly me to the Moon, Hey
  Jude, Norwegian Wood and more). Factory presets go from 64 to 75, and no existing preset changes number.
- **The ◄ ► arrows** follow the BROWSE order (before, they skipped Lucy in the Sky until the end).
- **New download**: a single zip, with one folder per system and per format, now including
  **Standalone** (Windows, macOS and Linux), **AU** on the Mac, and the source code.

## Downloads

Download **`SSO-25-….zip`** from **Assets**, just below. It is one file for every system; when you open it:

```
SSO-25-…/
  LEIA-ME.txt
  Windows/   VST3, CLAP, Standalone
  macOS/     VST3, CLAP, AU, Standalone   (Apple Silicon and Intel)
  Linux/     VST3, CLAP, Standalone
  Codigo-fonte/   the source code of this version, zipped
```

Each format is in its own folder, and each system has a LEIA-ME (read-me) file saying where to copy it.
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

Copy the format your DAW uses to your system's plugin folder (the list is in each system's LEIA-ME and in
the [README](https://github.com/Derickgtwk/sso25#installation)).

**On the Mac**, SSO-25 is not signed by Apple. If macOS says it "is damaged", run this in Terminal after
copying:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**MIDI**: channel 1 = upper keyboard (Swell), channel 2 = lower keyboard (Great), channel 3 = pedals.
