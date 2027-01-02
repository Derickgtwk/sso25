# SSO-25

**A 1960s tube Lowrey, made stronger by its whole family, in one free plugin.**

At the heart of SSO-25 is one organ: the Lowrey Lincolnwood, a tube home organ with two keyboards and
pedals, recreated from its tone generators to its built-in Leslie. The rest of the family makes it stronger.
Other Lowreys lend it their best ideas: the Golden Harp, the Percussion and the Marimba Repeat, the
Ensemble chorus, the strings, the Choir, and a synthesizer made from the parts of their Symphonizers.
No single Lowrey ever had all of this.

It was built from the organs' own service manuals and checked against recordings of real ones. VST3, CLAP
and AU (Mac), plus a standalone app, for Windows, macOS and Linux.

[![The SSO-25 panel: click to play it in your browser](docs/sso-25-panel.png)](https://derickgtwk.github.io/sso25/)

**[Download the latest version](https://github.com/Derickgtwk/sso25/releases/latest)** ·
**[Try it in your browser](https://derickgtwk.github.io/sso25/)**

## One organ, a family behind it

**The Lincolnwood is the organ you play.** Both keyboards and the pedals with their tabs, the tone
generators, the sustain and slow attack, the AOC, the glide, the tube amplifiers and the built-in Leslie
are all its own. The others make it stronger:

| From the family | What it adds to the Lincolnwood |
|---|---|
| **Heritage** (tubes) | The Vox Humana's own voice, and the drawings that complete the Lincolnwood's |
| **GAK25H** (transistors) | Percussion, Marimba Repeat, Golden Harp, Nazard 2 2/3', Kinura 8', Opto-Phase (its Multi-Channel Chorus), the Wow Wow, and flutes and reeds placed apart in stereo |
| **H25R Theater Console** (transistors) | Its high Tibias (theatre organ flutes), 1 3/5' and 1' on the Swell, 2 2/3' and 2' on the Great, the Swell's Diapason 8', the Great's Octave 4' and its own Sustain, its Piano and Xylophone, the Trombone 16', Bass Guitar 8' and Flute 8' of its pedals, its Chiff, the puff of air at the start of a pipe's note, its Wow Wow played with the foot (**WOW**, beside the expression pedal, hands it the pedal), and, if you like, its tone generator, which goes higher and has mellower flutes, with its softer keys |
| **MX-1 / D-600** (1980, integrated circuits) | A third organ: its generator, nearly pure flutes, its own reeds and strings, electronic tremolo, harmonic percussion, Marimba Repeat and sliders for the sustain and the percussion |
| **H25-4** (integrated circuits) | The Ensemble, a chorus on three speakers, with its slow Celeste, and the Symphonic Strings |
| **TGS Symphonic Holiday** (integrated circuits) | A second set of Symphonic Strings, with one filter per voice: the same tone and level from the lowest key to the highest |
| **D575 Cotillion** (integrated circuits) | A third set of Symphonic Strings, from a sawtooth, and the Choir, which sings a new vowel each time you play again, and keeps it through a chord or a legato line, or holds the one vowel you click |
| **Freeman String Symphonizer** | A string section that moves, with its own bass, treble, sustain and reverb |
| **The Symphonizers together** | A synthesizer played from faders: oscillator, filter, the MX-1's Oboe, Banjo and Strike to add to it, a tuning of its own, two envelopes, tremolo, repeat and vibrato, and over it a Solo on the highest note, as on the MX-1 |
| **Garth Hudson's Lowreys** (The Band) | The deeper glide, a whole tone, next to the stock semitone |

SSO-25 does not copy each of these organs tab by tab: the panel stays the Lincolnwood's, with the others'
voices added where they fit. Leave them off and you have the Lincolnwood alone. What came from each
manual, and what had to be estimated, is in the [technical notes](docs/TECHNICAL.md).

## Playing it

- **No note limit**: as in the original, every note is always sounding, and the keys and tabs only
  choose and filter what you hear. Hold down both keyboards end to end with everything on.
- **The Lowrey way of playing**: notes that die away after you release the key, slow attack, vibrato and
  the Glide, the note that slides down and comes back, the trademark of these organs.
- **AOC (Automatic Orchestra Control)**: you play the melody on top and the chord below, and the
  organ fills in the harmony under each melody note, like a small orchestra.
- **Golden Harp**: hold a chord on the lower keyboard, press HARP, and it sweeps up the upper one.
- **Repeats in time with your song**: the Marimba Repeat (half of a chord on the beat, half off it) and
  the Percussion's repeat run free or follow the DAW's tempo.
- **From clean to roaring**: DRIVE pushes the tube amplifiers into distortion before the Leslie, with a
  choice of pre-amp tube and speaker. The LESLIE rocker picks the organ's own rotating speaker, the output
  without it for your own Leslie, or a clean output for each keyboard.
- **96 factory presets**: many from the registration books of the era, plus rock classics, the new voices
  and modern synth layers. Save your own, in folders.
- **MIDI Learn** on any tab or control, with a right click, and a **panel you can resize** from 75% to 250%.

## Try it in your browser

**[Open SSO-25 in your browser](https://derickgtwk.github.io/sso25/)**: nothing to install. Click
the organ once to turn on the sound, then play the on-screen keyboard with the mouse, or plug in a
MIDI keyboard (Chrome, Edge, Opera and Firefox; Safari has no Web MIDI) and allow MIDI when the
browser asks. SAVE downloads your preset as an .fxp file, which LOAD opens again here or in the
plugin.

On a phone or tablet, hold it sideways and tap the organ to turn on the sound. The on-screen
keyboard takes several fingers at once (its arrows change the octave). Pinch to zoom into the
console and move it with two fingers, double-tap the wood to zoom in or back out, and hold a tab
for its menu (what a right-click opens on a computer). On Android, Full screen hides the browser's
bars, and a USB MIDI keyboard plays in Chrome; the iPhone and iPad have no Web MIDI.

It is the Standalone app built for the web (WebAssembly), with the same sound. The browser adds
some delay between key and sound, so for playing and recording use the plugin or the Standalone
app. It runs in recent versions of Firefox, Chrome, Edge, Safari and GNOME Web, but not in Tor,
Mullvad Browser or LibreWolf, which come with WebGL2 turned off for privacy. The page is rebuilt from
the main branch, so it can be ahead of the latest release.

## System requirements

SSO-25 ships as **VST3**, **CLAP** and **Standalone** on all three systems, plus **AU** on macOS.
It needs a 64-bit system and a DAW that loads one of these formats (the Standalone needs no DAW).

### Minimum

| | Windows | macOS | Linux |
|---|---|---|---|
| System | Windows 10 or 11, 64-bit. Windows 7 SP1 64-bit: experimental, see below | macOS 11 Big Sur or newer. macOS 10.14 Mojave and 10.15 Catalina: experimental, see below | glibc 2.35 or newer: Ubuntu 22.04+, Linux Mint 21+, Debian 12+, Fedora 39+, Arch, openSUSE Leap 15.6 / Tumbleweed |
| Processor | Any 64-bit x86 CPU (SSE2; AVX/AVX2 not needed). Windows on ARM runs the x64 build through emulation | Apple Silicon or Intel (universal binary) | Any 64-bit x86 CPU (SSE2; AVX/AVX2 not needed) |
| Graphics | Direct3D 11. Without a Direct3D 11.1 GPU the panel falls back to software drawing (WARP), which works but is slower | Metal (every Mac that runs macOS 11, and Macs from 2012 on with macOS 10.14 or 10.15) | OpenGL 4.2 |

Older Linux systems (Ubuntu 20.04, Debian 11, RHEL/Rocky/Alma 8 and 9, CentOS 7) and musl-based
distributions such as Alpine are not supported by the release builds; you can try building from
source there. The Standalone plays through WASAPI, DirectSound or ASIO on Windows, Core Audio on
macOS, and ALSA or JACK on Linux (JACK also covers PipeWire, through pipewire-jack).

**Windows 7** (64-bit, Service Pack 1) is experimental: the files no longer ask for anything it does
not have, but nobody has confirmed it on a real Windows 7 yet. No extra update is needed: the panel's
shaders are inside the plugin. The free
[platform update](https://learn.microsoft.com/en-us/windows/win32/direct3darticles/platform-update-for-windows-7)
(KB2670838) is still recommended. Reports are welcome. Windows Vista and XP cannot load it.

**macOS 10.14 Mojave and 10.15 Catalina** (Intel) are experimental too: the plugin no longer asks for
anything they do not have, and the panel is tested the way they draw it, but on newer Macs only.
Nobody has confirmed it on a real one yet, and reports are welcome. Older versions of macOS cannot load it.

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

**On a Mac**, the zip also has an installer, **Install SSO-25.pkg**, which puts everything in these folders (the app in
the Applications folder of your home folder). SSO-25 is not signed by Apple, so macOS stops the installer the first time:
open **System Settings > Privacy & Security**, choose **Open Anyway** next to its name, and open it again. Then open your
DAW again. If **Logic Pro** does not list SSO-25, or says it failed, choose **Logic Pro > Settings > Plug-in Manager**,
select SSO-25 and press **Reset & Rescan Selection**.

Copied by hand instead, the plugin is blocked by macOS (it may say it "is damaged") until you open Terminal and run:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**On Windows**, SmartScreen may warn you the first time. Just confirm.
If your DAW does not find SSO-25, or Windows 11 says *Bad Image*, see whether **Smart App Control** is on (Windows
Security > App & browser control): it blocks plugins that are not signed, as SSO-25 is not, in every DAW, and
[makes no exception for a single one](https://support.microsoft.com/windows/smart-app-control-faq-285ea03d-fa88-4d56-882e-6698afdb7003).

## How to use it

### Playing: MIDI channels

SSO-25 has three divisions, each answering its own MIDI channel:

| MIDI channel | Plays | Range |
|---|---|---|
| 1 | Upper keyboard (**Swell**) | C2 to C7 (notes 36–96) |
| 2 | Lower keyboard (**Great**) | C2 to C7 (notes 36–96) |
| 3 | **Pedals** | from C2 (note 36) up |

The organ opens with flutes on both keyboards and nothing on the pedals: they are silent until you press one of their
rockers: **PEDAL BOURDON 16'**, **PEDAL TROMBONE 16'** or **BASS 8'** (String or Guitar).

Notes on other channels are ignored. If your organ or keyboard sends other channels, choose the one that plays
each division in the **SPLIT** menu > **MIDI channels** (or in the right-click menu > **Keyboard layout**). Divisions given the same
channel play together, like a coupler. With **one keyboard**, press **SPLIT** (at the top, beside SYMPH): its
menu switches the split on and off, and moves the point where the Swell starts, from C3 to C6 (C4 by default).
Below C2 plays the pedals, from C2 up to the split the Great, and from the split up the Swell, all
on any channel. The button stays lit, and the split point stands beside the preset's name,
for as long as the split is on. The browser version starts every visit with the split off. The same choice is in the right-click menu >
**Keyboard layout**. Presets never change the layout or the split point: only you do.

Built-in controllers, on any channel:

| Message | Does |
|---|---|
| CC 11 | Expression (swell shoe), or the wah while **WOW** is on |
| CC 64 (sustain pedal) | Glide, like the toe switch or the GLIDE button |
| Program Change | 0 to 107 load the factory presets by their fixed numbers (the order of your DAW's program list, which keeps 12 presets the menu no longer shows), 108 to 127 your own, in the menu's order |
| CC 120 / 123 | All sound off / all notes off |
| CC 121 | Resets expression to full and releases Glide |

### The hidden menus (right-click)

Some settings are only reached with a **right-click** (on a Mac, Control-click works too):

- **Right-click the wood or the panel**, outside the tabs (the preset's name too): the global menu, with the
  version at the top (it is also on the wood, beside the plugin's name).
  - *MIDI*: **Keyboard layout** (three channels or one split keyboard), the list of **learned
    controls** (click one to forget it) and **Forget all learned controls**.
  - *Sound*: **Amp oversampling** (Off to 16x: smoother highs when Drive distorts, more CPU; a
    setting for this computer, not saved in presets), **Pre-amp tube** (12AX7, the organ's,
    which dirties early and bit by bit; or 300B, clean for longer, then breaks up all at once), **Limiter** (the H25R's lamp
    and photocell: a full registration no longer breaks up the tubes, while Drive still does; saved with the project, not in presets), **Organ** (whose tone
    generator, flute filters and key envelopes play: the Lincolnwood's; the H25R's, whose low notes are hollower, whose notes
    start and end more softly, whose 4' never folds back and whose 2' does so later; or the MX-1's, with nearly sine flutes) and the **10L-2S speaker**, a choice of cones for that Leslie. All but the
    oversampling and the limiter are saved in presets.
- **Rest the pointer on any control**: a balloon says what it does. On a phone or tablet, hold a tab and choose
  *What it does*.
- **Right-click a tab, a rocker, a lever, a lit key of the plate, GLIDE or HARP**: **MIDI Learn** for that control, then move a
  knob or press a key or pad. Each learned control gets a submenu: *Switch/Follow* (on while held,
  or the knob follows) or *Toggle* (every press flips it), and *Forget this control*. Rockers and
  faders also have **Reset to default**, and in a DAW **DAW menu for this parameter...** opens the
  host's own menu (automation and so on).

![The panel's right-click menu](docs/menu-right-click.png)

Other shortcuts: the **left/right arrow keys** step through presets, **Ctrl/Cmd +** and **-**
change the size (or use **SIZE**), and **double-click a fader** to put it back. In the Standalone app,
the computer keys **A W S E D F T G Y H U J K** play the Swell from C4.

### Tabs, rockers and the plate

- **The keys on the wood**, in four groups: the organ, the switches, the menus and the presets. A small lamp is a switch, green while it is on;
  an arrow opens a menu.
- **SSO-25 / H25R / MX-1**, the white switch beside the plugin's name, chooses which organ's circuits play, the Lincolnwood's, the H25R's or the MX-1's
  (the same choice as **Organ** in the right-click menu). With the H25R the panel is of wood, with its names on small ivory plates, as on that organ.
  With the MX-1 it is of brushed aluminium, with clear coloured tabs lit from inside; a Clarinet 16' and a Cornet 16' stand where the others have Solo tabs; its electronic Leslie is in the **MODE** menu, for every organ, and a
  right-click on **Percussion** chooses the 4' or the 2 2/3'. Its own stops are the flutes from 16' to 1' (but the 1 3/5' and 1 1/3'), Trombone 16', Clarinet 16',
  Cornet 16', Kinura, Diapason and Vox Humana; the other tabs are this plugin's, played from its tones.
- **LIMITER**, at the top, keeps a full registration from breaking up the tubes (the same as **Limiter** in the right-click menu).
- **LAYOUT**, at the top, chooses where the controls stand. **Lincolnwood** (the default) places them as on the real
  organ; **Performance** has the stops in columns, each of the Great's under its like on the Swell, so the hand only moves down; **Average Organist** has the Swell's nine
  flutes on nine drawbars, in the proportions of a 1970s portable's and the colours of the tabs, from 16' to 1': pull one towards you to make it louder,
  from 1 to 8, push it in to turn it off. A MIDI controller learned on a drawbar moves it over its whole travel. The Leslie is always in the lower left
  corner and the expression pedal in the lower right one. The levels of the drawbars count only in
  Average Organist: in the other two a flute tab that is on sounds full. Nothing else in the sound changes, and the plugin remembers your choice.
- **Tabs** tip down when on. The words on a tab stand where it does: at the top
  what it does when up, at the bottom when down. The Great's Accomp 8' has no sound of its own: it sets the level of
  the Great's 8' voices, up Soft, down Medium.
- **Rockers** have two or three positions: click the top, middle or bottom. The three-position
  ones are Vibrato (Off / Light / Heavy), AOC (Off / Soft / Full), Swell to Great (Off / Soft /
  Full), Pedal Sustain (Off / Medium / Long), Pedal volume (Soft / Medium / Full), LESLIE TREM,
  Pedal Bass 8' (Off / String / Guitar), Percussion (Off / Short / Long) and Repeat (Off / Marimba / Repeat).
- **HARMONY**, beside the AOC, opens a menu: Close adds the chord right under the melody, Open spreads it, with the nearest notes
  an octave lower, as on the Lowrey MX-1. The same menu says who plays the added notes: the tabs, the Symphonizer or both.
- **ENSEMBLE**, beside its rockers, opens a menu with two circuits: the H25-4's, with the deeper swing, or the Lowrey MX-1's,
  calmer and with the flutes wider in stereo. Off, Ensemble and Celeste work with both, on any organ.
- **The Symphonizer plate** opens with the **SYMPH** button at the top (closed at first; opened there it stays open
  until you close it, and a preset that uses it opens it for itself), below everything else, so nothing moves. It is a sheet of
  brushed aluminium after the Lowrey MX-1, the same with the three organs, with one colour for each instrument: **Symphonic Strings**
  (yellow), **Choir** (violet), **Solo Symphonizer** (green), **Orchestral Symphonizer** (red) and **Custom Symphonizer** (blue), which is the
  Orchestral's filter and envelopes. In each block the keys are at the left and light up when on; the sliders move sideways, and a
  double-click gives back their default. White keys cancel.
  - **Strings:** the **MODEL** field opens a menu: Freeman, TGS, Symphonic (the H25-4) or Cotillion; the Freeman's tone sliders and its
    LOWER and UPPER keys rest with the other three. Each manual has its own volume. DOUBLE BASS plays a bowed 16' on the pedals.
    CANCEL ORGAN leaves only the strings on their keyboard; CANCEL PRESET puts Low and High out.
  - **Orchestral:** it sounds once its VOLUME is up. FLUGEL with CORNET makes a Tuba, CORNET with POST HORN a Trumpet, FLUGEL with KRUMET
    a Saxophone, and FILTERED is the sound through the Custom block's filter. ONE NOTE plays only the highest key. CANCEL ORGAN leaves
    only the synthesizer on its manual (and the Wow Wow, on the Swell).
  - **Custom:** LOW 12 dB is the synthesizer's own filter, LOW 24 dB the MX-1's, which cuts twice as steeply.
  - **Solo:** with SOLO ON lit, a second synthesizer plays the highest note of its manual over everything else, with its own tuning, tremolo and
    vibrato.
- **WOW WOW**, the green rockers, is a voice of the Swell with a filter that opens once per phrase. It needs no
  SYMPH; its attack, decay and volume faders stand beside the rockers.
- **The expression pedal** works as on the organ: drag the shoe up or down for the volume, and on to one side to push
  a lever, **GLIDE** on the left or **HARP** on the right. You can also click the levers.
  **WOW**, beside it, turns the same pedal into the H25R's wah, on the screen and on CC 11. The volume stays where it was, and
  back on the volume the pedal takes over when it passes that place, so nothing jumps. A pad or a footswitch can learn
  WOW. If you have a second pedal, learn it on the wah (right-click the shoe while WOW is on): CC 11 then stays with the volume.
- **The black faders** are the organ's: under SPEED the PHASE (the Opto-Phase's), the HARP and the REPEAT, under OUTPUT the DRIVE and the
  MASTER. Every fader moves with a drag or the mouse wheel;
  on a drawbar the wheel only changes the level of a flute that is on, one step at a time.
- **REPEAT** speed with **SYNC** on picks a note value (1/4 to 1/32) and follows the DAW's tempo.
  SYNC also puts the synthesizer's REPEAT and tremolo SPEED in time: their faders then pick note values, shown under them.

### Outputs

The **MODE** field of the LESLIE (bottom left) decides where the sound goes. Four of its choices are built-in Leslies, in
stereo, after the tube amplifier, called by the names on the real units, and a fifth is an electronic one:

- **10L-2S**: the one modelled from the Heritage's drawings: an 8" speaker plays into a turning drum.
- **17L-2S**: the Lincolnwood SSO-25's, the same kind with a 10" speaker. It sounds darker, reaches a little lower, and
  takes about 5 seconds to reach full speed, as its label says.
- **14L-2S**: the Lincolnwood Deluxe TSO-25's, a Rotosonic: the speaker itself turns inside its drum, so each turn swings the
  volume and the brightness much deeper. The whole sound turns; the pedal plays from big speakers that stand still. About 7
  seconds from one speed to the other.
- **102/103**: the Multi-Rank system, two cabinets an organ could be plugged into. Its speciality is the **Multi-Rank Celeste**, which
  you switch in the same menu: a turning pair of speakers plays copies of the sound moved a few hertz up, and against the straight
  sound they beat like the celeste rank of a pipe organ. On SLOW the straight sound stands still and the celeste turns slowly; on
  FAST the tremolo drums sound at once and the celeste's takes about 15 seconds to reach full speed. The STEREO rockers read
  103, Both and 102 here and feed the two cabinets: the 102 is made for the flutes and has no celeste. For the theatre organ
  setup, put the flutes on 102 and the **Reeds** on 103.

- **MX-1**: the electronic Leslie of the Lowrey MX-1, for the flutes of any of the three organs, in stereo. Only the effect, with no
  speaker, like that organ's line out to a mixing desk: the low notes stay in the middle, and the other tabs do not turn.

The other two have no Leslie:

- **STEREO** (default; EXTERNAL up to 0.8.5): the tube amplifier without the rotor, for your own Leslie (plugin or real).
- **LINE**: the clean signal, with no amplifier, no Drive and no Leslie, and **each division on its
  own output**, with its Ensemble, strings, Choir and synthesizer.

The **STEREO** rockers are the organ's two amplifiers, Main and Leslie. **Swell** and
**Great** (the Lincolnwood's) send each manual to the Main, the Leslie or Both; **Flutes** and
**Reeds** (from the Lowrey GAK25H) do the same for the flutes and for the reeds, strings and
diapasons. (With the H25R chosen every flute is lettered Tibia, this rocker too; in the DAW the names stay the same.) With a built-in Leslie, the Leslie amplifier plays the rotor and the Main the stationary speakers; on
STEREO the same rockers pan: Left, Centre or Right (LINE has no amplifiers, so they do nothing
there). Left or Right keeps that side of the Opto-Phase and the Ensemble, the strings,
Choir and synthesizer follow the keyboard that plays them, and the pedal stays in the centre. Each mode keeps its own setting, swapped in place when you change the MODE. All in
the middle (Both / Centre, the default): the two amplifiers hear the same, as before. A rocker in the
middle leaves its notes to the other rockers, so moving one alone (say Swell to Left) moves only
what it names; a manual rocker and a family rocker that disagree send their notes to both.

In a DAW SSO-25 has four stereo outputs: **Main / Swell**, **Great (Line)**, **Pedal (Line)** and
**Symphonizer (Line)**. On the Leslies and on STEREO everything comes out of Main and the others are silent. On LINE, Main
carries the Swell, and the Great and the pedals go to their own outputs, but only once you switch
the extra outputs on in your DAW (they start off, so a DAW opens SSO-25 as a plain stereo plugin);
while they are off, LINE mixes everything on Main.
**Symphonizer (Line)** takes the synthesizer, the strings and the Choir away from the keyboards that play
them, so that they can have effects and a level of their own; while it is off, they go out with their
keyboard. (A CLAP host has no such switch: if it opens the fourth output, they are there. Nor has an Audio Unit host: in
Logic you choose the **multi-output** version of SSO-25 for the four, and the stereo one mixes everything on Main.)
In the Standalone app the **Settings** button (top right) chooses the audio driver and
device, and its **Organ outputs** card sends Main / Swell, Great, Pedal and Symphonizer each to a pair of outputs
of your audio interface, to one output in mono, or nowhere, and turns that output on in the device (outputs sent to the same place are
mixed; by default they all go to outputs 1 + 2, the Symphonizer with the keyboard that plays it). **Keyboard** shows an on-screen keyboard.

The Standalone app plays from **every MIDI controller** plugged in, also one plugged in later, until
you choose: the **MIDI** button on the top bar lists the controllers found (its light blinks when one
plays). Click one to play only from it, click others to add them, click a ticked one to leave it out,
or go back to *Every controller*. The choice is kept on this computer, and a chosen controller plays
again when it is plugged back in.

The same menu says **what each controller plays**. *By channel*, the default, suits organs and controllers with
two manuals. *All of it on the Swell*, *the Great* or *the Pedal* ignores its channels: two plain keyboards play a
manual each without changing their settings, and a keyboard that layers or splits its own sounds over several
channels plays one manual, whole. Choosing one of them turns **SPLIT** off. If you use a program that joins controllers into a virtual port, play only from
that port, or each key arrives twice.

### In your DAW

SSO-25 is one instrument with three keyboards, so the DAW must send it **MIDI channels 1, 2 and 3**, and on **LINE** it can
give each division its own mixer channel. Every DAW has its own way of doing both:

| DAW | Upper, lower and pedals (channels 1, 2, 3) | The separate outputs of LINE |
|---|---|---|
| **Ableton Live** | One MIDI track more for each other division: in **MIDI To** choose SSO-25's track, and the channel in the box below it | An audio track: in **Audio From** choose SSO-25's track, and the output in the box below it |
| **Bitwig Studio** | Each note has a **Channel** in the Inspector: one clip can play the whole organ | The double arrow on the plugin's panel adds the **multi-out chains**, which then stand in the Mixer |
| **Cubase, Nuendo** | One MIDI track for each division, sent to SSO-25's instrument track with its channel (or one track set to **Any**) | **Activate Outputs**, in the instrument track or the VST Instruments rack |
| **FL Studio** | The **color** of a note in the Piano roll is its channel: colors 1, 2 and 3 | The wrapper's settings (the gear), **Processing**, **Auto map outputs** |
| **Logic Pro** | With the track's MIDI channel on **All** each note keeps its own channel | Choose SSO-25's **multi-output** version in the Instrument slot, then press **+** on its channel strip in the Mixer, [once for each output](https://support.apple.com/guide/logicpro/use-multi-output-instruments-lgcp8e887f45/mac) |
| **REAPER** | Each note, item or send has its channel, and SSO-25 gets them all | A track that receives from SSO-25's track, with the pair of channels (3/4, 5/6 or 7/8) as its audio |
| **Studio One** | One more instrument track for each division, on the same instrument, with its **CH** | In the Mixer, open the arrow beside the instrument (**Expand**) and tick the outputs |
| **Reason, MuseScore Studio** | They play every plugin on channel 1. Press **SPLIT**, or use one SSO-25 for each division, and give that division channel 1 in **SPLIT** > **MIDI channels** | |

To play two keyboards and pedals **live**, on their own MIDI channels, the track has to take MIDI from **all** channels. Two
of the DAWs tried make every channel channel 1 unless you say otherwise:

- **FL Studio**: right-click SSO-25's button in the Channel rack and switch on
  [**MIDI channel through**](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/channelrack.htm).
- **Ableton Live**: give each division its own MIDI track, with the controller and its channel in **MIDI From**, **In** under
  Monitor, and SSO-25's track and the channel in **MIDI To**.

SSO-25 was opened, played, resized, copied, saved and closed in the real programs, on the systems named: Ableton Live 12.4
(Windows, macOS), Bitwig Studio 6.1 (Windows, macOS, Linux), FL Studio 2026 (Windows, macOS), REAPER 7.86 (Windows, macOS,
Linux), Ardour 9.11 and Carla 2.5 (Linux), MuseScore Studio 4.7 (Windows, Linux) and Renoise 3.5 (Windows). Logic Pro, Cubase and Studio One were not:
if something goes wrong there, please [open an issue](https://github.com/Derickgtwk/sso25/issues). Pro Tools takes only
AAX plugins, which SSO-25 is not.

### A complete MIDI setup

To control every part of the organ from hardware, a suggestion:

1. **Two 61-note keyboards**, upper on channel 1 and lower on channel 2, and a **pedalboard** on
   channel 3, transposed so its lowest C sends C2 (note 36). With only one keyboard, use the split
   layout above.
2. An **expression pedal** sending CC 11 and a **sustain pedal** for Glide (CC 64), on any
   channel.
3. **Mod wheel** (CC 1) learned on the **LESLIE TREM** rocker: down is Slow, the middle Stop, up
   Fast. A spare knob or fader for **MASTER** and one for **DRIVE**.
4. **Buttons or pads** learned on the tabs you change while playing (sustain, vibrato, Swell to
   Great, solo voices). A pad note toggles the tab by default; a CC button can be set to Toggle in
   its submenu.
5. **Program Changes** for whole registrations: 0 to 107 are the factory presets, in the order of your
   DAW's program list, and your saved presets come from 108 on.

Learn your controls on channels or CC numbers the organ does not use for itself (avoid CC 11 and
64, and keys that play notes): a learned control is taken by its tab and no longer reaches the
organ. Learned controls are saved with your DAW project.

### Presets and DRIVE

- **Presets**: the arrows step through presets, a click on the name opens the list, and SAVE and LOAD store and
  open your own. SAVE always opens your system's save window, so you choose the folder and name
  yourself; it starts in `Documents/Lowrey Festival/Presets`, the folder the preset list reads (the
  folder name is kept from earlier versions so your saved presets keep working). After saving, the
  full path of the file is shown under the name.
- **DRIVE**: at the bottom is the organ's own tube amplifier as it is; upwards it distorts
  more and more. Presets save it (factory presets and Init set it, to 0 dB unless the preset needs
  more), so the next preset never keeps the last one's distortion; a preset saved before 0.8.4.9
  leaves it where it is. There is no clean setting on the Leslies or STEREO (the amp always drives a speaker);
  the Leslie's LINE mode is the clean signal, and there DRIVE is off.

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
(MIT) and the letters of the Liberation fonts (OFL license), in `Resources/fonts`.

The Windows Standalone app (SSO-25.exe) is built with Steinberg's ASIO SDK under its GPLv3 license,
so that program is distributed under the [GNU GPL version 3](packaging/licenses/GPL-3.0.txt); the
plugins and the source code here are not affected. ASIO is a trademark of Steinberg Media Technologies GmbH.

SSO-25 is an independent project, not affiliated with Lowrey. The Lowrey name
and the names of its organs belong to their owners and appear here only to say which instruments the plugin
is modelled on. The same goes for Leslie, Freeman and the musicians mentioned.
