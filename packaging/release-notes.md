**SSO-25** 0.8.5, a free organ plugin: the Lowrey Lincolnwood, a 1960s American tube home organ with two keyboards and pedals, made stronger by the rest of the Lowrey family.

## What's new since 0.8.4.9

- **New sounds**: a Symphonizer synthesizer, a Percussion, a Choir, the Symphonic Strings, and the Ensemble, a chorus on three speakers. The String Symphonizer was redone after the Freeman's own panel.
- **Stereo**: the organ's two amplifiers, Main and Leslie, with four rockers to send each keyboard or family to them.
- **Sound closer to the organ's drawings**: Solo and Accomp levels, one pre-amp per keyboard, the glide, Tone Color.
- **A panel that explains itself**: a help balloon on every control, and tab words that match the tab's position.
- **Many fixes** from two nights of tests on Windows, macOS and Linux, among them the plugin window on Linux, memory that grew while the window was open, factory presets in Logic, and sound devices that come and go.

The new voices start switched off, so older projects and presets open with the tabs and levels they were saved with. Some of them sound a little different: see *What can sound different in older projects*.

## New: Symphonizer synthesizer

A synthesizer on a strip of small faders at the foot of the Symphonizer plate, in place of the Brass Symphonizer and the Wow Wow of 0.8.4.9. It has no preset buttons: the sound is made with the faders. They and the strip's toggle switches wear white vinyl caps, as on the modular synthesizers of the 1970s. It is built from the parts of the Lowrey Symphonizers (the GAK25H's divider squares, keyer and Wow Wow; the H25-4 and D575 Orchestral Symphonizers' stairstep, percussion and brass keying, octave coupler, filter envelope and Repeat; the D575 Solo's pulse and delayed vibrato; the D575's Double Bass on the pedals):

- **Oscillator**: 16', 8' and 4' levels; Square, Saw or Pulse. Square and Saw are the organ's own divider tones, as every Lowrey Symphonizer took them from its organ (Saw is the dividers' stairstep: each footage plus the octaves above at half, a quarter and an eighth), so they share the generator's tuning, tone, vibrato and glide. Pulse is the synthesizer's own oscillator, with Width, a slow PWM sweep and the strip's delayed vibrato (which only bends the Pulse).
- **Filter**: low pass, band pass or high pass, with Cutoff, Resonance, Envelope amount and Keyboard tracking.
- **Filter envelope (Wow)** and **Volume envelope**: Attack, Decay, Sustain, Release each.
- **Tremolo** (speed, depth), **Repeat** (the held notes struck again and again, as the Orchestral Symphonizers' Mandolin and Banjo) and **Vibrato** (delay, depth).
- **Output**: Volume, a share through the Ensemble's three speakers, Poly (eight keys) or Solo (the highest key), where it plays (the lower or upper manual, or the pedals: the lowest pedal key), and **Cancel**, which silences the organ's own voices on its manual while it sounds. On Line it comes out with the keyboard that plays it.

It comes in where the pedal does, before the expression shoe. Every fader is saved in presets and takes MIDI Learn (right-click). With its Volume at the bottom (the default) the organ sounds exactly as without it. Presets and projects saved with the brass buttons or the Wow Wow of 0.8.4.9 open with the faders set near that sound.

## New: Percussion

- **A PERCUSSION group** after the effect voices, from the circuit of the Lowrey GAK25H. Every key you press strikes the Swell, which rings and dies away, while a soft bass stays under the low notes for as long as you hold them, as on the organ. The tab has two levels: half way down **Short** (0.7 seconds), all the way **Long** (2.75 seconds, inside the 2.5 to 3 the service manual asks for).
- **PERCUSS. REPEAT** strikes every held note together, again and again, with no alternating rhythm, starting from each key press. It works with the Percussion on or off, follows the REPEAT SPEED lever and SYNC, and takes turns with the Marimba Repeat: switching one on raises the other.

## New: Choir (after the Lowrey D575 Cotillion)

A row on the Symphonizer plate: **Upper Choir**, **Lower Choir** and **Solo Voice**, with a Choir Volume lever and a display of the vowel of the moment. As on the D575, every note held sings through one bank of three formant filters, and each new key steps to the next of six vowels (AE, AA, OH, UU, EE, AH). The vowels' filter settings, the filters and their order come from the D575's Schematic 17; the voices are the organ's own divider tones mixed into a stairstep sawtooth, as the D575's TEK footages are. It sounds from the Ensemble (switched on for it), and the plate's Sustain Length sets its release.

## New: Symphonic Strings (H25-4 and D575)

The Symphonic Strings of the Lowrey H25-4 (read from its H25-4 / C500 service manual) and D575 (the same circuit): Cello 16', Viola 8' and Violina 4' on the upper manual, Viola 8' and Violina 4' on the lower, the organ's own tones through the H25's half-octave string networks, always through the Ensemble (which is how the H25 makes its string section). They share the volume, sustain, balance and Cancel controls with the Freeman strings. With no voice lit the organ sounds exactly as before. A **FREEMAN | SYMPHONIC** switch on the plate's title line chooses which of the two plays; presets and projects saved before keep the strings they had.

## Changed: String Symphonizer

- **One keyboard, the Freeman's own controls.** The row was redone after the Freeman's panel: the strings play one manual at a time, chosen with the **Strings on Lower / Upper** switch on the plate's title line. The lit buttons are the Freeman's String Effect Selectors: **Low** (8', every key), **High** (an octave up, keys up to C5 as on the Freeman's keying chart), **Ensemble** (a straight channel and two animated channels, each with its own slow and vibrato-rate pitch movement, so the strings sound like a section) and **Touch Vibrato** (each new key stops the animation for a moment; it comes back in from 0.3 to 0.8 s later). **Cancel Organ** leaves only the strings on their manual while a string voice is lit, and **Cancel Preset** puts out Low and High.
- **Levers:** Bass, Treble, Sustainer, String Volume, Animation (how deep the strings' pitch moves; it acts with the Ensemble off too, as a vibrato), **Reverberation** (new: the Freeman's own spring reverb, an estimate: the tank is not described in the manual) and **Keyboard Balance** (the keyboard's low half, up to B3, against its high half). In Line mode the strings go out with their manual. Off, nothing changes. Presets and projects saved with the earlier Viola / Violin buttons load with the matching Low / High and keyboard.

## New: Ensemble (H25-4 bucket-brigade chorus)

- **An ENSEMBLE rocker** (Off / Ensemble / Celeste) next to the Multi-Channel Chorus, taken from the "Flute & String Chorus Modulator" of the Lowrey H25-4 (its Schematic 17): three bucket-brigade delays, each clocked by its own voltage-controlled oscillator around 45 kHz (about 5.6 ms), swung by a slow 0.73 Hz wave with a faster 6.3 Hz one riding on it, the three 120 degrees apart so they never line up. The outputs are mixed in pairs as on the organ and heard on its three speakers: the Main in the centre, Chorus I on the left and Chorus II on the right, beside the Leslie. With the built-in Leslie they go through the console's stationary speakers, a set at each side, as nothing leaves the organ but by a speaker. At External they come out as they are, and a source panned Left or Right keeps that side of them. On Line each keyboard's goes to its own output.
- It takes **every tab** of both keyboards (flutes, strings, reeds) and the **String Symphonizer**, beside the dry organ on the Leslie. (The H25-4 fed it only its flutes, through its Flute Chorus tab.) **Celeste** stops the fast wave, as the H25's Chorus Celeste tab does, for a slow, wide swing. The delays' stage count and the swing's depth are not printed in the manual and were estimated (4.4 to 8 ms). With the rocker on Off the sound is exactly as before.
- Two tabs beside it choose which **family** goes through the Ensemble, as the GAK25H's stereo rockers split them: **Tibia** (the flutes, in white) and **Reed String Diap'n** (reeds, strings and diapasons, in golden yellow). Both are on by default. The pedal never goes through it. The VIBRATO - CHORUS - ENSEMBLE group keeps the controls that move the sound together; the AOC now sits with the glide.

## New: stereo, the organ's two amplifiers

The Lincolnwood has two amplifiers, Main and Leslie, fed by two separate tone chassis "for the stereo features". Until now everything went through one. A new **STEREO** group in the controls row:

- **Swell** and **Great** rockers (the Lincolnwood's Main/Leslie Swell and Main/Leslie Great): each manual through the **Main** amplifier, the **Leslie** amplifier, or **Both** (the Lincolnwood's Add Main to Leslie, here one per manual). With the Main in use the pedal goes through both amplifiers, as on the organ.
- **Tibia** and **Reeds** rockers, from the Lowrey GAK25H: the flutes, or the reeds, strings and diapasons, of both manuals through the Main, the Leslie or both. A rocker in the middle (Both, Centre) leaves the choice to the others, so one rocker moved alone moves only what it names; a manual rocker and a family rocker that disagree send their notes to both.
- With the built-in Leslie and the Main amplifier in use, the Symphonizers and the synthesizer play through it, and the String Symphonizer's Ensemble splits: its Channel 1 through the Main, Channel 2 through the Leslie (an addition: the Freeman unit sums them).
- **Where they sound**: with the built-in Leslie, the Leslie amplifier plays the Leslie and the Main amplifier the stationary 12" and 8" speakers, in the middle. The stationary speakers are an impulse response made to sound like the console's fixed speakers with a microphone in front of them, bass included, lined up in time with the Leslie, so that with the rotor stopped the two add up without hollow, phasey notches. At External the same four rockers become pans, Left / Centre / Right (like the GAK25H's stereo headphone jack), per manual or per family. They mean the same for every sound: Left or Right keeps that side of a stereo effect (the Multi-Channel Chorus, the Ensemble), the strings, Choir and synthesizer go with the keyboard that plays them (and with the reeds), and the pedal always stays in the centre. Each mode keeps its own setting: switching the Leslie rocker swaps them in place, and switching back finds the other set as you left it. Line has no amplifiers: the rockers do nothing there.
- **On LINE** (no amplifiers, no Leslie) the controls that do nothing there are drawn faded, as the Drive fader already was: the four STEREO rockers, and in the right-click menu the amp oversampling, the pre-amp tube and the Leslie speaker.
- Every rocker at Both (the middle, the default, and every project and preset saved before) sounds exactly as before: both amplifiers hear the same. The method-book presets play on the Main (the 1950s Lowreys had no Leslie); the Band, Soft Machine and Beatles presets on the Leslie. Each amplifier has its own pre-amps and 7591 power stage, all set by the Drive.

## New: GAK25H envelope

Right-click > **Envelope** chooses how the Swell keys are keyed: **Lincolnwood** (the Festival's neon keying, crisp, as before and the default) or **GAK25H**, modelled from the Lowrey GAK25H service manual's diode keying (Schematic 1): every key charges its own 40 MFD capacitor, which opens the key's diode gates. A note starts in about 5 ms and, even with no sustain, dies away softly in about a tenth of a second instead of stopping dead; with sustain, each note fades on its own. Attack Slow opens a chord a little slower than one note. Sustain Medium lasts about 0.7 s and Long about 2 s (the bias voltages per sustain length are not legible on the drawing, so Long was set by ear near the Festival's). Saved in presets and projects; anything saved before it plays Lincolnwood.

## Changed: Multi-Channel Chorus

- **In stereo** outside the built-in Leslie (Leslie at External or Line): each phaser on its own side, the Main phaser on the left and the Leslie phaser on the right, as the GAK's two amplifiers have them. With the built-in Leslie the rotor takes the two together, as before.
- **The GAK25H's own uneven rhythm**, from a closer reading of its oscillator (a multivibrator whose halves two unijunction oscillators stretch and cut short), instead of a random swing. The CHORUS SPEED lever is now at the right end of the Choir's row.

## The panel

- **A SYMPH button** on the top strip switches the whole Symphonizer section on or off. Off, its plate leaves the panel and the window gets shorter, and none of it plays. It starts off, and a preset turns it on only when it uses one of the Symphonizers. Turned on with the button, it stays on from preset to preset until you turn it off. The Golden Harp speed and chorus speed levers live on that plate too, so they leave with it and keep their settings.
- **Every control explains itself**: rest the pointer on any tab, rocker, lever, fader or button and a balloon says what it does. A plain voice gets one short line; AOC, Swell Cancel, the Glide modes, the Leslie and the others that need it get a real explanation. The balloons come sooner, and leave when you click. On a phone or tablet, hold a tab and choose *What it does*.
- **The words on a tab stand where the tab does**: at the top what it does when up, at the bottom what it does all the way down. Swell Cancel and the two pedal voices, which had no words, read Off / On.
- **GLIDE and HARP are large red buttons** at the left end of the top strip, easy to find while playing. SPLIT and SYMPH sit beside the EXPRESSION lever.
- **Stop tabs shaped after the Lincolnwood's**: they come out from under a black rail at their upper end and end in a thin, well-rounded tip, with a clear shadow on the metal below; the rockers keep their slot, about half as wide.
- **The Symphonizer plate looks like the GAK25H's**: bright polished aluminium, larger lettering, slide levers with a flared metal head, and lit buttons with domed, ribbed translucent caps that glow white-hot at the centre when on.

## Sound

- **Each Solo tab has its own gain**, solved from the organ's drawings (the mutations' is a choice) instead of +8 dB for all: Swell 16' +8.5, 8' +5, 4' +9, 2' +4, mutations +8.5; Great 8' +4, 4' +8. Sounds that use Solo 8' or Solo 2' are 3 to 4 dB softer on those tabs.
- **Accomp 8' works as on the organ**: it is not a voice but the level of the Great's 8' voices, up **Soft**, down **Med.**, and Solo 8' is the loudest, over both. It used to add a sound of its own that the organ does not have. Older projects and presets sound as they did: the old voice stays in them until you click the tab. Ten factory presets that used it now use the real tab.
- **One pre-amp per keyboard**, as in the organ, before the volume tabs: with the Drive up, chords on one keyboard no longer squash or dirty the other, and a volume tab at Soft lowers the sound without cleaning it.
- **Fewer tubes to choose from**: the right-click menu keeps the two pre-amp tubes that behave differently, the organ's 12AX7 (dirties early and bit by bit) and the 300B (clean for longer, then breaks up all at once, warmer). The 12AT7 and 6SN7 are gone, and so is the power tube menu: the organ's own pair of 7591s is always in. Projects and presets saved with a 12AT7 or 6SN7 open with the 300B, and those with 6L6GCs or KT88s open with the 7591s, so they can sound a little different with the Drive up. No factory preset used any of them.
- **Each note glides by a slightly different amount**, up to 14 cents around the semitone and up to 8 around the whole tone, as the capacitors of the organ's oscillators make it. Chords spread slightly while the glide is held and come back in tune.
- **Tone Color** now uses the doubler coils at the top, as the Festival's drawing 5A wires it: from A#5 up it sounds a true 2 2/3', an octave above the Quint, instead of doubling the Quint's own pitch. Below A#5 nothing changes.
- **Vox Humana 8'** no longer sounds exactly like the English Horn. The Festival's chart lists the two alike; the Lowrey Heritage's lower-manual drawing (Dwg. 5C) shows the difference: both reach the 1700 filter, the English Horn through 100 pF, the Vox Humana through 4.7M with 50 pF. The Vox is now about half as loud in the treble and keeps more of the fundamental below about 680 Hz. Where that low rise stops is not printed and was estimated (at most +7 dB on the lowest notes).

## What can sound different in older projects

Everything opens with the settings it was saved with, but these parts of the sound changed:

- Solo 8' (on both keyboards) and Solo 2' are 3 to 4 dB softer; the other Solo tabs change by 1 dB at most.
- The Vox Humana 8', and the Tone Color from A#5 up, sound as described above.
- With the Drive up, the two keyboards no longer distort each other.
- A 12AT7 or 6SN7 pre-amp tube opens as the 300B, and 6L6GC or KT88 power tubes as the 7591s.
- The Brass Symphonizer and the Wow Wow open as the synthesizer, with its faders set near their sound.
- The String Symphonizer and the Multi-Channel Chorus were redone, so sounds that use them change.
- Glided chords spread by a few cents while the glide is held.

## Fixes

### All systems

- **No more memory growing without end while the plugin window is open.** Every new line the display printed (each registration, each preset browsed, each tab moved by automation or MIDI) was kept in memory, and a long line once more for every letter cut off (several MB each time): with tabs automated, the DAW grew by up to 25 MB a second until it slowed down, froze or closed. Already so in 0.8.4. The plugin now keeps a bounded set of lines, and its memory stays flat.
- **No more stray clicks from the power amplifier on a full organ.** With many tabs on and full chords, the amplifier model now and then gave a few wrong samples. The Full Organ factory preset had them.
- **DAWs that change the sound settings while the organ plays.** A DAW that changed the sample rate or the block size before its sound had really stopped could make the plugin read memory it had just given back, and crash. The plugin is now silent for that moment.
- **The DAW's reset lets go of every key.** A DAW can stop a plugin without a note off for the keys still down (REAPER's "flush FX on stop", for one), and those notes went on when it started again. In VST3, CLAP and AU.
- **Automation of the plugin's Bypass control keeps working from one version to the next.** Its number in the DAW changed with every version that added a control, so a project's Bypass automation did nothing after an update. It now keeps the number it had in 0.8.4.9, and in the VST3 its place in the list, which Ardour's projects go by.
- **Less work for the computer while the window is open and nothing plays.** The blinking cursor redrew the whole green display twice a second. It now redraws only itself: without a graphics card (virtual machines, remote desktops) the idle window goes from about 40% of a core to about 13%. The display's text is also compared with the preset 15 times a second instead of 60.
- **Linked folders among your presets are read once.** A link that led back to its own folder froze the plugin when it loaded.

### Standalone app

- **The computer keys play again.** A W S E D F T G Y H U J K made no sound and Ctrl with + or - did not change the size, on every system. They now work from the moment the app opens; before, even the arrow keys had to wait for a click on the panel.
- **Sound devices that come and go.** With the only sound device unplugged and put back, or plugged in after the app was opened, the app stayed silent until it was opened again. Opened once with a MIDI keyboard and no sound device, it was silent every time after that, until a device was chosen in Settings. It now plays as soon as there is a device, and with none chosen it follows the one the system uses. It also plays on by itself when the system's sound service restarts, or when another program takes the sound device for a while and gives it back.
- **The window keeps its size.** Below 100 % it lost a little every time the on-screen keyboard was opened or closed, and on slow computers also with the Symphonizer plate, until the organ was too small to read.
- **Windows: the title bar stays on the screen.** On small screens (1366 x 768, or 1920 x 1080 at 150%) the window opened with its title bar above the top of the screen, where the mouse could not move or close it. It now fits the screen, and a window saved out of reach opens in the middle again.
- **Mac: no more question about the microphone.** With an audio interface that also has inputs, macOS asked for the microphone, and the app showed no window until you answered. The organ never listens to anything.
- **Linux: sound at the first start where JACK owns the sound card.** The app tried ALSA only and started silent. While no driver has been chosen in Settings, it now uses JACK when ALSA cannot open.

### Mac

- **AU: the 108 factory presets are in the DAW's own preset list.** Logic, GarageBand and the other hosts of the Audio Unit asked for the list and got an error, so it never showed up. Picking a preset there again undoes the changes you made to it.
- **Logic and GarageBand: a right click opens the tab's menu.** There it moved the tab, as a left click does.
- **Ctrl with a click opens the right-click menu,** as the instructions said.
- **AU: a broken MIDI message no longer closes the DAW.** A note or controller number above 127, which MIDI does not have, could crash the plugin.
- **AU: a damaged project opens.** A project file cut short made the plugin read memory that is not its own.

### Windows

- **Windows 7 (experimental):** the plugin and the Standalone no longer ask Windows for anything Windows 7 (64-bit, SP1) does not have, which kept them from loading there. The window needs Microsoft's free update KB4019990. It has not been confirmed on a real Windows 7 yet: reports are welcome.
- The log keeps whole lines when the program is in a folder named in Russian, Japanese or another script with letters of its own.

### Linux

- **The plugin window opens inside the DAW's window.** On systems as installed (Debian, Fedora, Ubuntu, Linux Mint, openSUSE), the DAW showed an empty window and the organ opened in a second one, in VST3 and CLAP, in every version up to 0.8.4.9. It only worked where the developer package of libX11 was installed, or on Arch.
- **The VST3 window opens in DAWs that use SDL themselves.** The plugin's window code could be swapped for the DAW's own copy of the same library: no window opened, and the DAW hung.
- **Ardour no longer freezes when the plugin window opens.** The plugin waited for its window to be shown, and Ardour was waiting for the plugin. Other DAWs that hold plugins in a GTK window could freeze the same way.
- **A quick tap on a touchpad counts once.** A tap shorter than the window manager's own click handling reached the plugin twice: a tab went down and up again, or a menu opened and closed.

## The version in your browser

[SSO-25 in your browser](https://derickgtwk.github.io/sso25/) has all of the above, and:

- **It plays on phones and tablets**: the first tap turns the sound on, the on-screen keyboard has wider keys and takes several fingers, and you can pinch to zoom, or hold a tab for its menu.
- **No more black screen on Android phones.** In Chrome on Android the organ could play with nothing on the screen. Phones and tablets now draw with WebGL2 instead of WebGPU.
- **Opens in GNOME Web** and other Linux browsers built on WebKit, where it stopped with "Runtime error".
- **A browser that can't run the organ says why.** Tor, Mullvad Browser and LibreWolf come with WebGL2 turned off, and the page now says so and names browsers that work, instead of a technical message.
- **The first click always turns the sound on**, also when it comes while the page is still loading (seen in Firefox).
- **Asks for MIDI once.** With MIDI refused, the page asked the browser again twice a second for as long as it was open. If you allow MIDI later in the browser's settings for the page, your keyboard appears without a reload.
- **The SIZE button changes the size of the organ only.** In a small browser window it made the panel soft and the on-screen keyboard huge. It now offers the sizes that fit the page, drawn sharp.
- **The whole organ on a laptop.** In a browser window shorter than the organ, the on-screen keyboard was cut off at the bottom. The organ now takes the full window there.
- **The on-screen keyboard is no longer cut off** when the browser window is made smaller.
- **The links open in a tab of their own,** so a stray tap below the keyboard no longer closes the organ.

## Downloads

Download the zip for your system from **Assets**, just below:

- **`SSO-25-…-Windows.zip`**: VST3, CLAP, Standalone
- **`SSO-25-…-macOS.zip`**: VST3, CLAP, AU, Standalone (Apple Silicon and Intel)
- **`SSO-25-…-Linux.zip`**: VST3, CLAP, Standalone

Each zip has one folder per format, a README.txt saying where to copy each one, and a **Source-code** folder with the source code of this version, zipped. **AU** is for Logic Pro and GarageBand; **Standalone** is the organ as an app, without a DAW (choose the audio output and MIDI keyboard in Settings).

## What's inside

- The full Lincolnwood panel: flutes, strings, reeds and brass on both keyboards, and the Chimes, Vibra-Harp, Guitar, Music Box, Accordion and Harpsichord effects.
- Unlimited polyphony: as in the real organ, every note is always sounding and the tabs only choose what you hear.
- Sustain, slow attack, vibrato and the Glide, the note that slides down and comes back.
- AOC (Automatic Orchestra Control), which fills in the harmony under the melody from the left-hand chord.
- Pedals with Bourdon and String Bass.
- A Marimba Repeat, a Percussion, a true Nazard 2 2/3', a Kinura 8', a Multi-Channel Chorus and the Golden Harp, from a later Lowrey (the GAK25H).
- The Ensemble chorus and the Symphonic Strings of the H25-4, the strings of the Freeman String Symphonizer, the Choir of the D575 Cotillion, and a synthesizer built from the parts of the Lowrey Symphonizers.
- A built-in Leslie (slow, stop, fast) with a choice of speakers, and a tube amplifier with Drive.
- 108 factory presets, many from the registration books of the era, plus your own presets.
- MIDI Learn with a right click, and a resizable panel.

## System requirements

Windows 10 or 11 (64-bit; Windows 7 SP1 64-bit is experimental); macOS 11 or later (Apple silicon or Intel); Linux 64-bit with glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 39 or newer). Graphics: Direct3D 11 on Windows, OpenGL 4.2 on Linux, Metal on the Mac. Details, and what is recommended, in the [README](https://github.com/Derickgtwk/sso25#system-requirements).

## Installation

Copy the format your DAW uses to your system's plugin folder (the list is in the README.txt inside the zip and in the [README](https://github.com/Derickgtwk/sso25#installation)).

**On the Mac**, SSO-25 is not signed by Apple. If macOS says it "is damaged", run this in Terminal after copying:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**MIDI**: channel 1 = upper keyboard (Swell), channel 2 = lower keyboard (Great), channel 3 = pedals.
