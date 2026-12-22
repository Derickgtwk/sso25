**SSO-25** 0.8.4.9, a free organ plugin that recreates the Lowrey Lincolnwood, the 1960s American home organ
with two keyboards and pedals.

## What's new since 0.8.4

Three new stops and the Golden Harp from a later Lowrey, two Symphonizers, the H25-4's Ensemble chorus, stereo from the organ's two
amplifiers, a new look, sound
refinements taken from the organ's drawings, and fixes. Projects and presets saved with earlier versions open with the settings they were saved with
(the new stops off).

## New: Marimba Repeat

- **A MARIMBA REPEAT tab** at the end of the effect voices, taken from the circuit of a later Lowrey
  (the GAK25H). It is not a plain percussion repeat: two pulse trains take turns, and every other group
  of three notes is on each of them (F F# G and B C C# on one, G# A A# and D D# E on the other), so half
  of a chord strikes on the beat and the other half off it. Each strike is a 47 ms pulse that dies
  away over about 50 ms, as on the organ. It works on the upper keyboard only.
- **REPEAT SPEED**, a new lever on the top rail, sets the speed: 4.3 to 10.6 strikes a second, the
  range of the GAK25H. With **SYNC** on, the lever picks a note value instead (1/4 to 1/32, dotted and
  triplet values included) and the strikes follow the DAW's tempo and bar (the Standalone app runs at
  120 BPM). All of these can be automated and learned with MIDI Learn.

## New: Nazard 2 2/3'

- **A true Nazard 2 2/3' tab** next to Tone Color in the mutations: an octave and a fifth above 8',
  the pitch of the Tibia 2 2/3' of the Lowrey GAK25H (the Festival's Quint and Tone Color sound a fifth
  above 8'). It plays on its own, has the Tone Color's flute filters, and folds back through the
  doubler coils at the top of the keyboard as the 2' does. Solo 5 1/3'-2 2/3' raises it too.

## New: Kinura 8'

- **A Kinura 8' tab** after Oboe in the Swell's 8' group, the thin, buzzy theatre reed of the Lowrey
  GAK25H (no tube Lowrey has it). As on that organ, the 8' collector, with the 2' tied to it, goes
  through one fixed coil that peaks near 4.1 kHz and on into the string preamp: no formant filter, so
  the low notes are thin and the top is bright. Solo 8' raises it too.

## New: Golden Harp

- **A HARP footswitch and a Golden Harp Speed lever**, from the Lowrey GAK25H. Hold a chord on
  the Great and press HARP: the chord's notes sweep up the Swell once, from F2 to E5 (Lowrey names),
  in twelve steps of three semitones, and ring on with Sustain Medium while HARP is held. Letting go
  stops the sweep; press again for another. It plays through the Swell's 8'-4'-2' tabs, as the AOC
  does. HARP sits next to GLIDE and takes MIDI Learn (right-click); the speed lever sits on the Brass
  Symphonizer plate (as on the GAK) and is saved with presets. The sweep times (about 1.1 s Slow, 0.4 s Fast) are estimates: the
  service manual does not print them.

## New: Brass Symphonizer

- **A Brass Symphonizer plate**, after the Lowrey GAK25H's panel, under the hardware strip: lit
  square buttons Cancel Upper, Flugel Horn, Cornet, Krumet Horn, Post Horn and Cancel Preset, and
  levers for Golden Harp Speed, Tremolo Speed, Tremolo Intensity and Brass Volume.
- The four presets play on the Swell keys. Each key has its own brass keyer with the circuit's
  attack and release: the note swells in through a 68K (about 85 ms to full) and stops quickly when
  the key comes up, as the schematic's diode empties the keyer, and each preset is the GAK's own voicing network (worked out from the
  schematic). Presets can be lit together as on the GAK: Shift-click a second one for **Tuba**
  (Flugel + Cornet), **Saxophone** (Flugel + Krumet) or **Trumpet** (Cornet + Post).
- **Cancel Upper** silences the Swell's own voices whenever it is lit (its lamp works the relay, as
  on the GAK), so only the brass, or the Wow Wow, plays.
- The brass joins the organ where the pedal does, before the expression shoe; in Line mode it comes
  out with the Swell. Everything is saved in presets and takes MIDI Learn (right-click).
- With no preset lit the organ sounds exactly as before.

## New: GAK25H envelope

Right-click > **Envelope** chooses how the Swell keys are keyed: **Lincolnwood** (the Festival's neon
keying, crisp, as before and the default) or **GAK25H**, modelled from the Lowrey GAK25H service
manual's diode keying (Schematic 1): every key charges its own 40 MFD capacitor, which opens the
key's diode gates. A note starts in about 5 ms and, even with no sustain, dies away softly in about
a tenth of a second instead of stopping dead; with sustain, each note fades on its own. Attack Slow
opens a chord a little slower than one note. Sustain Medium lasts about 0.7 s and Long about 2 s
(the bias voltages per sustain length are not legible on the drawing, so Long was set by ear near the
Festival's). Saved in presets and projects; anything saved before it plays Lincolnwood.

## New: Wow Wow

The Lowrey GAK25H's Wow Wow, from the same board as its Brass Symphonizer: a band-pass on the brass
that opens with the first key you play, stays open while you hold the phrase and closes after you let
go, once per phrase (play detached to start it on every note). It sounds even with no brass preset lit.

- **Wow Wow** rocker in the Controls: Mute, On, or Full (a sharper, more vocal sweep, and no brass tremolo).
- **Wow Wow Range** rocker: Low, or High (sweeps higher, brighter).
- **Wow Attack** and **Wow Decay** levers on the brass plate; Brass Volume sets it too.

From the GAK's Schematic 11: the response is a nodal analysis of its twin-T and pre-amp, swept by an
LED-lit photocell, and the keying follows its ramp, hold and decay. The photocell's values and the
zener that sets the top of the ramp are estimates. With the rocker on Mute, the sound is exactly as before.

## New: Multi-Channel Chorus

- **A Chorus Off / On rocker** next to AOC, from the Lowrey GAK25H: two lamp-driven phasers on the
  manuals, swinging against each other as from the GAK's two speakers, in the uneven rhythm of its oscillator
  (a multivibrator whose halves two unijunction oscillators stretch and cut short). Stronger with the
  Leslie on Fast. Off, nothing changes. A **CHORUS SPEED** lever (an addition: the GAK has none) at the
  right end of the brass plate sets its pace; the middle is the GAK's own.
- **In stereo** outside the built-in Leslie (Leslie at External or Line): each phaser on its own
  side, the Main phaser on the left and the Leslie phaser on the right, as the GAK's two amplifiers
  have them. With the built-in Leslie the rotor takes the two together, as before.

## New: Ensemble (H25-4 bucket-brigade chorus)

- **An ENSEMBLE rocker** (Off / Ensemble / Celeste) next to the Multi-Channel Chorus, taken from the
  "Flute & String Chorus Modulator" of the Lowrey H25-4 (its Schematic 17): three bucket-brigade delays,
  each clocked by its own voltage-controlled oscillator around 45 kHz (about 5.6 ms), swung by a slow
  0.73 Hz wave with a faster 6.3 Hz one riding on it, the three 120 degrees apart so they never line up.
  The outputs are mixed in pairs as on the organ and heard on its three speakers: the Main in the
  centre, Chorus I on the left and Chorus II on the right, beside the Leslie.
- It takes **every tab** of both keyboards (flutes, strings, reeds) and the **String Symphonizer**, beside
  the dry organ on the Leslie. (The H25-4 fed it only its flutes, through its Flute Chorus tab.) **Celeste** stops the fast wave, as the H25's Chorus Celeste tab does,
  for a slow, wide swing. The delays' stage count and the swing's depth are not printed in the manual
  and were estimated (4.4 to 8 ms). With the rocker on Off the sound is exactly as before.

## New: Choir (after the Lowrey D575 Cotillion)

A third row on the Symphonizer plate: **Upper Choir**, **Lower Choir** and **Solo Voice**, with a Choir
Volume lever and a display of the vowel of the moment. As on the D575, every note held sings through one
bank of three formant filters, and each new key steps to the next of six vowels (AE, AA, OH, UU, EE, AH).
The vowels' filter settings, the filters and their order come from the D575's Schematic 17; the voices are
the organ's own divider tones mixed into a stairstep sawtooth, as the D575's TEK footages are. It sounds
from the Ensemble (switched on for it), works with either Symphonizer model, and the plate's Sustain Length
sets its release.

## New: Symphonizers on/off

A **SYMPH** button on the top strip switches the whole Symphonizer section on or off. Off, its plate
leaves the panel and the window gets shorter, and none of it plays (the organ sounds exactly as without
it). The Golden Harp speed and chorus speed levers live on that plate too, so they leave with it and
keep their settings.

## New: H25-4 Symphonizers (model selector)

A new **Symphonizer Model** parameter chooses between the set the plugin already had (the GAK25H Brass
Symphonizer with its Wow Wow, and the Freeman-style String Symphonizer) and the Lowrey H25-4's own
pair, read from the H25-4 / C500 service manual. The choice is a small **GAK25H / H25-4** switch on
the Symphonizer plate's title line; the plate changes its face with it (the H25-4 face has the 16
Orchestral preset lamps, the octave coupler and To Lower, and the five Symphonic Strings buttons):

- **Orchestral Symphonizer**: 16 presets, one at a time (Grand Piano, Honky Tonk, Harpsichord, Clavecin,
  Classic Guitar, Electric Guitar, French Horn, Trombone, Post Horn, Trumpet, Trumpet Mute, Saxophone,
  Krumet Horn, Oboe, Mandolin, Banjo), octave coupler 8' / 16' / 8'+16' and Orchestral to Lower.
  Each key has its own keyer: the brass voices start with the board's wide-to-narrow "breathy" pulse,
  the pianos and guitars strike and die away, the low-voltage voices (Clavecin, Sax, Krumet, Oboe) are
  reedier, and each preset has its own filter network from Schematic 25. The brass voices sound from
  the chorus speakers, as on the H25; the others from the organ, with the board's own bucket-brigade
  chorus (three depths) on the chorus speakers. Mandolin and Banjo repeat with the Repeat tab; the
  glide switch sustains the pianos; the vibrato gives the brass its tremolo.
- **Symphonic Strings**: Cello 16', Viola 8' and Violina 4' on the upper manual, Viola 8' and Violina 4'
  on the lower: the organ's own tones through the H25's half-octave string networks, always through the
  Ensemble (which is how the H25 makes its string section).

The volume, sustain, balance and Cancel controls are shared by both models. With the GAK25H set chosen
(the default) nothing changes.

## New: the strings' own model switch

The String Symphonizer row has its own **FREEMAN | SYMPHONIC** switch on the plate's title line, apart
from the GAK25H / H25-4 / D575 one: the Freeman String Symphonizer or the Symphonic Strings of the H25-4
and D575 (the same circuit), with any brass/orchestral model. Presets and projects saved before keep the
strings their model brought.

## New: D575 Symphonizers (third model)

The Symphonizer plate's model switch now has three positions: **GAK25H**, **H25-4** and **D575**.
The D575 face follows the Lowrey D575 Cotillion's service manual (Schematics 6 to 12):

- **Orchestral Symphonizer**: 19 presets, one at a time (Hawaiian Guitar, Harpsichord, Piano,
  Clavecin, Banjo, Xylophone/Bells, Guitar, Mandolin, Harmonic 2 2/3 and 4, Vibes/Marimba,
  Trombone, Post Horn, Trumpet, Clarinet, Wow, Bassoon, Accordion, French Accordion), eight notes
  shared out one per key, delayed vibrato, brass tremolo, and a four-pole filter with its own
  envelope on Wow, Trumpet, Trombone and Guitar. **Repeat** repeats the plucked and struck presets
  at the organ's Repeat Speed (Xylophone, Mandolin and Vibes alternate), and **Orch. Chorus** also
  sends them through the Ensemble's speakers.
- **Solo Symphonizer**: a fourth row on the plate, a one-voice synthesizer on the highest Swell key
  with 9 presets (Jazz Guitar, Piano, Vibes, Sax, Oboe, Jazz Flute, Clarinet, Trombone, Trumpet),
  its own tuning, a delayed tremolo, and the reeds' pulse width following the breath.
- **Double Bass** on the pedals, through the Ensemble.
- The D575 uses the same Symphonic Strings as the H25-4. The plate (and the window) grow by one row
  only while the D575 is chosen.

The voicing corners, filter envelopes, percussion decays and levels are estimates where the
scanned manual gives no value. With the GAK25H or the H25-4 chosen, the sound is exactly as before.

## New: Magic Genie (after the D575, no drums)

A **GENIE** button in the top bar adds a Magic Genie plate under the Symphonizers (the window grows
with it). It brings the Lowrey D575 Cotillion's easy-play accompaniment, with no drum machine:

- **18 rhythms** (Ballad to Latin Rock, plus Metronome). Each plays the accompaniment and the bass
  exactly as printed in the D575's rhythm pattern charts: which beats carry the chord, which are
  accented or held, and where the bass plays root or fifth.
- **Piano**, **Guitar** and **Banjo** play the lower keyboard's chord in the rhythm; two or three on
  take turns. **Genie Bass** plays root and fifth; a pedal played takes over.
- **Music Chord System**: a chord from one lower key (major), with the minor third (minor), the key
  two below (seventh), the diminished fifth (diminished) or third and raised fifth (augmented), as in
  the D575's chord recognition chart. F1 = Minor, F#1 = No Chord.
- **Start**, **Follow DAW** (the rhythm takes the DAW's tempo and beats and runs while it plays),
  **Tempo** (40 to 240, when not following the DAW), **Genie Volume**, **Bass Volume**.

The voices' tone and envelopes are estimates; the patterns and the chord rules are from the manual.
With the Genie off, or on but not started, the sound is exactly as before.

## New: stereo, the organ's two amplifiers

The Lincolnwood has two amplifiers, Main and Leslie, fed by two separate tone chassis "for the
stereo features". Until now everything went through one. A new **STEREO** group in the controls row:

- **Swell** and **Great** rockers (the Lincolnwood's Main/Leslie Swell and Main/Leslie Great): each
  manual through the **Main** amplifier, the **Leslie** amplifier, or **Both** (the Lincolnwood's
  Add Main to Leslie, here one per manual). With the Main in use the pedal goes through both amplifiers,
  as on the organ.
- **Tibia** and **Reeds** rockers, from the Lowrey GAK25H: the flutes, or the reeds, strings and
  diapasons, of both manuals through the Main, the Leslie or both. A rocker in the middle (Both,
  Centre) leaves the choice to the others, so one rocker moved alone moves only what it names; a
  manual rocker and a family rocker that disagree send their notes to both.
- With the Main amplifier in use, the brass of the Brass Symphonizer plays through it (on the GAK25H
  its output goes to the Main pre-amps), and the String Symphonizer's Ensemble splits: its Channel 1
  through the Main, Channel 2 through the Leslie (an addition: the Freeman unit sums them).
- **Where they sound**: with the built-in Leslie, the Leslie amplifier plays the Leslie and the Main
  amplifier the stationary 12" and 8" speakers, in the middle. The stationary speakers are an impulse
  response made to sound like the console's fixed speakers with a microphone in front of them, bass
  included, and they are lined up in time with the Leslie: with the rotor stopped the two add up
  without the comb (hollow, phasey notches) they had before. At External the same four rockers
  become pans, Left / Centre / Right (like the GAK25H's stereo headphone jack), per manual or per
  family. Each mode keeps its own setting: switching the Leslie rocker swaps them in place, and
  switching back finds the other set as you left it. Line has no amplifiers: the rockers do nothing
  there.
- **On LINE** (no amplifiers, no Leslie) the controls that do nothing there are drawn faded, as the
  Drive fader already was: the four STEREO rockers, and in the right-click menu
  the amp oversampling, the tubes and the Leslie speaker.
- Every rocker at Both (the middle, the default, and every project and preset saved before) sounds
  exactly as before: both amplifiers hear the same. The method-book presets play on the Main (the
  1950s Lowreys had no Leslie); the Band, Soft Machine and Beatles presets on the Leslie. Each amplifier has its own pre-amp and 7591 power stage, both set by the Drive.

## New: String Symphonizer

- **A String Symphonizer row** on the plate, above the brass, laid out like the Lowrey "Brass and String
  Symphonizer" panel. It plays the organ's own tones through the string keying and voicing of the
  Freeman String Symphonizer service manual: bright filtered tones, a soft attack, a sustain and a
  bridged-T voicing.
- **One keyboard, the Freeman's own controls.** The strings play one manual at a time, chosen with the
  **Strings on Lower / Upper** switch on the plate's title line. The lit buttons are the Freeman's String
  Effect Selectors: **Low** (8', every key), **High** (an octave up, keys up to C5 as on the Freeman's
  keying chart), **Ensemble** (a straight channel and two animated channels, each with its own slow and
  vibrato-rate pitch movement, so the strings sound like a section) and **Touch Vibrato** (each new key
  stops the animation for a moment; it comes back in from 0.3 to 0.8 s later). **Cancel Organ** leaves
  only the strings on their manual while a string voice is lit, and **Cancel Preset** puts out Low and
  High.
- **Levers:** Bass, Treble, Sustainer, String Volume, Animation (how deep the strings' pitch moves; it
  acts with the Ensemble off too, as a vibrato), **Reverberation** (the Freeman's own spring reverb, an
  estimate: the tank is not described in the manual) and **Keyboard Balance** (the keyboard's low half,
  up to B3, against its high half). In Line mode the strings go out with their manual. Off, nothing
  changes. Presets and projects saved with the earlier Viola / Violin buttons load with the matching
  Low / High and keyboard.

## New: Glide Depth (Half / Whole)

- **A Glide Depth rocker** in the GLIDE group: Half is the stock Lowrey glide (a half step down);
  Whole is the mod Garth Hudson of The Band had on his Lowreys, which bends a whole tone down. The
  timing stays the same. Saved with presets.

## New: keyboard split on the display

- **A SPLIT button** next to HARP opens a KEYBOARD SPLIT page on the display: click the SPL line to
  switch the one-channel split on or off, and the AT line (left half down, right half up, or the
  mouse wheel) to choose where the Swell starts, from C3 to C6 (C4 as before). Press SPLIT again,
  or click the title bar, to go back. The split point is saved with the keyboard layout in presets
  (a preset saved before it splits at C4), and notes held while it moves are released.

## 33 new factory presets

Three new folders in BROWSE, after the existing ones (no older preset changes its number, so
projects and MIDI Program Change still pick the same sounds):

- **Rock Classics** (8): records known to have a Lowrey on them, all the author's own registrations:
  "Baba O'Riley" (with the Marimba Repeat), "Pure And Easy", "Chest Fever" and "The Shape I'm In"
  (Garth Hudson's whole-tone glide), "Before the Flood Strings", "Mr. Kite Fairground", "Why Can't We
  Live Together" and "Moon In June". The names point to a sound; the registrations are readings of it
  on the SSO-25's tabs, not documented settings.
- **New Voices** (13): one preset per new feature: Kinura, Nazard, Golden Harp (hold a chord on the
  Great and press HARP), the Brass Symphonizer presets, Wow Wow, the String Symphonizer, the
  Multi-Channel Chorus, the Marimba Repeat and the three-position rockers.
- **Modern Synth Layers** (12): pads, pulses, sweeps and two leads for playing behind a band. The
  pulsing ones use the Marimba Repeat with SYNC on, so they follow the DAW's tempo.

## Presets keep the Drive

- **Presets now save and load the DRIVE fader.** Every factory preset and Init set it (to 0 dB, the
  amplifier as it is, unless the preset gives its own), so going from one preset to the next never
  keeps the last one's distortion. A preset saved before 0.8.4.9 has no Drive and leaves it where it is.
- Saving a preset whose name has a dot in it ("Mr. Kite") no longer cuts the name at the dot.
- BROWSE showed "Rock Classics" twice (the last preset of the folder came after the other new
  folders); it is one submenu again.

## Menus and Standalone windows in the console's colours

- **The right-click, BROWSE and SIZE menus** are now warm black with ivory letters, the item under
  the mouse in bordeaux, brass section headings with a hairline, and small notes in a dimmer type.
- **The Standalone app's bar, Settings window and Organ outputs card** use the same colours: raised
  buttons with a brass edge, sunken choice boxes, and the outputs card as tall as the settings
  beside it.

## Fewer, three-position rockers

- **Five pairs of tabs are now one rocker each, with three positions** (click its top, middle or
  bottom), as the Leslie speed rocker already was: Vibrato Off / Light / Heavy, AOC Off / Soft /
  Full, Swell to Great Off / Soft / Full, Pedal Sustain Off / Medium / Long and Pedal volume Soft /
  Medium / Full. AOC moves next to Vibrato and Glide. The rockers set the same parameters as the
  old tabs, so projects, presets, automation and MIDI Learn work as before.

## A new look

- **Tabs and rockers** in new, clean ivory plastic, with darker metal and centred lettering.
- **The Symphonizer plate looks like the GAK25H's**: bright polished aluminium, larger lettering and buttons, slide levers with a
  flared metal head on a polished stem (as on the organ; the levers of the top strip too), and lit
  buttons with domed, ribbed translucent caps that glow white-hot at the centre when on.
- **The Wow Wow rockers are green**, pearlescent marbled plastic with pale gold lettering, as on the organ.
- **Stop tabs shaped after the Lincolnwood's**: they come out from under a black rail at their upper
  end and end in a thin, well-rounded tip,
  with a clear shadow on the metal below; the rockers keep their slot, about half as wide.
- **The display is a green phosphor computer screen** of the 1970s in a beige case: the preset name in
  inverse video, a blinking cursor, soft glass.
- **LED level meters** for the upper and lower keyboards next to the preset buttons: what you hear of
  each keyboard after its volume tab, the expression pedal and the master (red: the tube amplifier is
  pushed hard).
- **The top rail is a metal strip with T-handle slide levers** for EXPRESSION, DRIVE, MASTER and REPEAT
  SPEED, each with its name and the ends of its travel printed on the metal.
- The maker's name and emblem on the Great's title line.
- **Larger lettering on every tab and rocker**, easier to read when the window is small: bigger
  names, footages and effect keying, footages printed as on the console (5⅓', 2⅔'), and the rocker
  words that are not engaged less faded.
- **The Tone Color tab reads 5⅓'-2⅔'**, as on the Festival's own tab (it sounds at the Quint's pitch
  through the 2⅔' filters). Only the name changed: it sounds as before. Hosts show its parameter as
  *Tone Color 5 1/3'-2 2/3'*.

## Sound

- **The firing system of the upper 8'-4'-2' tabs follows the organ's keying drawing more closely**:
  every key has its own 10K feed and sustain capacitor (.33 MFD, .22 on the top 8 keys), and Swell to
  Great and AOC charge the keys through their own resistors. Notes with sustain take a little longer
  to build up (37 ms instead of 15 to reach 90 %), and a held note dips less when another key goes
  down; the top 8 keys sustain a little shorter, as on the organ.
- **The vibrato fades with the glide** the way the circuit takes it away (74 ms in the Normal position,
  26 ms in the Vibrato position) instead of being cut in 4 ms.
- **The doubler coils** (the top of the 4' and 2', the foldback of the Nazard) are modelled as the
  double-tuned transformers they are, with a flatter top over the notes each coil serves.

## Fixes

- **No more memory growing without end while the plugin window is open.** Every new line the display
  printed (each registration, each preset browsed, each tab moved by automation or MIDI) was kept in
  memory, and a long line once more for every letter cut off (several MB each time): with tabs automated,
  the DAW grew by up to 25 MB a second until it slowed down, froze or closed. Already so in 0.8.4. The
  plugin now keeps a bounded set of lines, and its memory stays flat.
- **Mac, Logic and GarageBand: the panel changes on screen when you click it.** In Logic the tabs
  changed the sound but the panel kept its old picture (reported with 0.8.4). The panel is now drawn
  into the view Logic shows from Apple's hosting service.
- **Menus close when you click outside the plugin window** (the DAW, another app, a title bar). Before,
  a right-click menu stayed open until an item was chosen.
- **The mouse wheel moves the knobs and levers after a click.** Once anything in the panel had been
  clicked, the wheel no longer moved EXPRESSION, DRIVE, MASTER or REPEAT SPEED. With SYNC on, each
  notch now moves the repeat one note value.
- **Lighter on the CPU after notes are released**, mostly in the web version: released keys, the
  vibrato and the glide now come to rest exactly, so they stop costing work. The sound is identical.

## Standalone app: easier MIDI controller choice

- **Every MIDI controller plays at first**, also one plugged in later. The new **MIDI** button on the
  top bar lists the controllers found, with a light that blinks when one plays: click one to play
  only from it, click others to add them, or go back to *Every controller*. The choice is kept, and a
  chosen controller plays again when it is plugged back in.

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
- A Marimba Repeat, a true Nazard 2 2/3', a Kinura 8' and the Golden Harp, from a later Lowrey (the GAK25H).
- A built-in Leslie (slow, stop, fast) with a choice of speakers, and a tube amplifier with Drive.
- 108 factory presets, many from the registration books of the era, plus your own presets.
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
