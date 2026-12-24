**SSO-25** 0.8.4.9, a free organ plugin: the Lowrey Lincolnwood, a 1960s American tube home organ with two keyboards
and pedals, made stronger by the rest of the Lowrey family.

## What's new since 0.8.4

Three new stops, a Percussion and the Golden Harp from a later Lowrey, two Symphonizers, the H25-4's Ensemble chorus, stereo from the organ's two
amplifiers, a new look, sound
refinements taken from the organ's drawings, and fixes. Projects and presets saved with earlier versions open with the settings they were saved with
(the new stops off; only a tube that is no longer offered changes, see Sound).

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

## New: Percussion

- **A PERCUSSION group** after the effect voices, from the circuit of the same later Lowrey (the GAK25H).
  Every key you press strikes the Swell, which rings and dies away, while a soft bass stays under the
  low notes for as long as you hold them, as on the organ. The tab has two levels: half way down
  **Short** (0.7 seconds), all the way **Long** (2.75 seconds, inside the 2.5 to 3 the service manual asks for).
- **PERCUSS. REPEAT** strikes every held note together, again and again, with no alternating rhythm,
  starting from each key press. It works with the Percussion on or off, follows the REPEAT SPEED lever and
  SYNC, and takes turns with the Marimba Repeat: switching one on raises the other.

## New: Nazard 2 2/3'

- **A true Nazard 2 2/3' tab** next to Tone Color in the mutations: an octave and a fifth above 8',
  the pitch of the Tibia 2 2/3' of the Lowrey GAK25H (the Festival's Quint and Tone Color sound a fifth
  above 8'). It plays on its own, has the Tone Color's flute filters, and folds back through the
  doubler coils at the top of the keyboard as the 2' does. Solo 5 1/3'-2 2/3' raises it too.
- **Tone Color** now uses the doubler coils at the top, as the Festival's drawing 5A wires it: from A#5
  up it sounds a true 2 2/3', an octave above the Quint, instead of doubling the Quint's own pitch.
  Below A#5 nothing changes.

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
  does. HARP sits next to GLIDE and takes MIDI Learn (right-click); the speed lever sits on the
  Symphonizer plate (as on the GAK) and is saved with presets. The sweep times (about 1.1 s Slow, 0.4 s Fast) are estimates: the
  service manual does not print them.

## New: Symphonizer synthesizer

A synthesizer on a strip of small faders at the foot of the Symphonizer plate, with no preset buttons:
the sound is made with the faders. They and the strip's toggle switches wear white vinyl caps, as on the
modular synthesizers of the 1970s. It is built from the parts of the Lowrey Symphonizers (the GAK25H's
divider squares, keyer and Wow Wow; the H25-4 and D575 Orchestral Symphonizers' stairstep, percussion and
brass keying, octave coupler, filter envelope and Repeat; the D575 Solo's pulse and delayed vibrato; the
D575's Double Bass on the pedals):

- **Oscillator**: 16', 8' and 4' levels; Square, Saw or Pulse. Square and Saw are the organ's own
  divider tones, as every Lowrey Symphonizer took them from its organ (Saw is the dividers' stairstep:
  each footage plus the octaves above at half, a quarter and an eighth), so they share the generator's
  tuning, tone, vibrato and glide. Pulse is the synthesizer's own oscillator, with Width, a slow PWM
  sweep and the strip's delayed vibrato (which only bends the Pulse).
- **Filter**: low pass, band pass or high pass, with Cutoff, Resonance, Envelope amount and Keyboard
  tracking.
- **Filter envelope (Wow)** and **Volume envelope**: Attack, Decay, Sustain, Release each.
- **Tremolo** (speed, depth), **Repeat** (the held notes struck again and again, as the Orchestral
  Symphonizers' Mandolin and Banjo) and **Vibrato** (delay, depth).
- **Output**: Volume, a share through the Ensemble's three speakers, Poly (eight keys) or Solo (the
  highest key), where it plays (the lower or upper manual, or the pedals: the lowest pedal key), and
  **Cancel**, which silences the organ's own voices on its manual while it sounds. On Line it comes out
  with the keyboard that plays it.

It comes in where the pedal does, before the expression shoe. Every fader is saved in presets and takes
MIDI Learn (right-click). With its Volume at the bottom (the default) the organ sounds exactly as without
it. Presets and projects saved with the earlier brass buttons, Wow Wow, or an H25-4 or D575 Orchestral,
Solo or Double Bass preset open with the faders set near that sound.

## New: GAK25H envelope

Right-click > **Envelope** chooses how the Swell keys are keyed: **Lincolnwood** (the Festival's neon
keying, crisp, as before and the default) or **GAK25H**, modelled from the Lowrey GAK25H service
manual's diode keying (Schematic 1): every key charges its own 40 MFD capacitor, which opens the
key's diode gates. A note starts in about 5 ms and, even with no sustain, dies away softly in about
a tenth of a second instead of stopping dead; with sustain, each note fades on its own. Attack Slow
opens a chord a little slower than one note. Sustain Medium lasts about 0.7 s and Long about 2 s
(the bias voltages per sustain length are not legible on the drawing, so Long was set by ear near the
Festival's). Saved in presets and projects; anything saved before it plays Lincolnwood.

## New: Multi-Channel Chorus

- **A Chorus Off / On rocker** next to AOC, from the Lowrey GAK25H: two lamp-driven phasers on the
  manuals, swinging against each other as from the GAK's two speakers, in the uneven rhythm of its oscillator
  (a multivibrator whose halves two unijunction oscillators stretch and cut short). Stronger with the
  Leslie on Fast. Off, nothing changes. A **CHORUS SPEED** lever (an addition: the GAK has none) at the
  right end of the Choir's row of the Symphonizer plate sets its pace; the middle is the GAK's own.
- **In stereo** outside the built-in Leslie (Leslie at External or Line): each phaser on its own
  side, the Main phaser on the left and the Leslie phaser on the right, as the GAK's two amplifiers
  have them. With the built-in Leslie the rotor takes the two together, as before.

## New: Ensemble (H25-4 bucket-brigade chorus)

- **An ENSEMBLE rocker** (Off / Ensemble / Celeste) next to the Multi-Channel Chorus, taken from the
  "Flute & String Chorus Modulator" of the Lowrey H25-4 (its Schematic 17): three bucket-brigade delays,
  each clocked by its own voltage-controlled oscillator around 45 kHz (about 5.6 ms), swung by a slow
  0.73 Hz wave with a faster 6.3 Hz one riding on it, the three 120 degrees apart so they never line up.
  The outputs are mixed in pairs as on the organ and heard on its three speakers: the Main in the
  centre, Chorus I on the left and Chorus II on the right, beside the Leslie. With the built-in Leslie
  they go through the console's stationary speakers, a set at each side, as nothing leaves the organ but by a
  speaker. At External they come out as they are, and a source panned Left or Right keeps that side of
  them. On Line each keyboard's goes to its own output.
- It takes **every tab** of both keyboards (flutes, strings, reeds) and the **String Symphonizer**, beside
  the dry organ on the Leslie. (The H25-4 fed it only its flutes, through its Flute Chorus tab.) **Celeste** stops the fast wave, as the H25's Chorus Celeste tab does,
  for a slow, wide swing. The delays' stage count and the swing's depth are not printed in the manual
  and were estimated (4.4 to 8 ms). With the rocker on Off the sound is exactly as before.
- Two tabs beside it choose which **family** goes through the Ensemble, as the GAK25H's stereo rockers
  split them: **Tibia** (the flutes, in white) and **Reed String Diap'n** (reeds, strings and diapasons, in
  golden yellow). Both are on by default. The pedal never goes through it. The VIBRATO - CHORUS - ENSEMBLE
  group keeps the controls that move the sound together; the AOC now sits with the glide.
- The STEREO group's **Reeds** rocker is golden yellow too, the family's colour.
- **Vox Humana 8'** no longer sounds exactly like the English Horn. The Festival's chart lists the two
  alike; the Lowrey Heritage's lower-manual drawing (Dwg. 5C) shows the difference: both reach the 1700
  filter, the English Horn through 100 pF, the Vox Humana through 4.7M with 50 pF. The Vox is now about
  half as loud in the treble and keeps more of the fundamental below about 680 Hz. Where that low rise
  stops is not printed and was estimated (at most +7 dB on the lowest notes).

## New: Choir (after the Lowrey D575 Cotillion)

A row on the Symphonizer plate: **Upper Choir**, **Lower Choir** and **Solo Voice**, with a Choir
Volume lever and a display of the vowel of the moment. As on the D575, every note held sings through one
bank of three formant filters, and each new key steps to the next of six vowels (AE, AA, OH, UU, EE, AH).
The vowels' filter settings, the filters and their order come from the D575's Schematic 17; the voices are
the organ's own divider tones mixed into a stairstep sawtooth, as the D575's TEK footages are. It sounds
from the Ensemble (switched on for it), and the plate's Sustain Length
sets its release.

## New: Symphonizers on/off

A **SYMPH** button on the top strip switches the whole Symphonizer section on or off. Off, its plate
leaves the panel and the window gets shorter, and none of it plays (the organ sounds exactly as without
it). It starts off, and a preset turns it on only when it uses one of the Symphonizers. Turned on with the
button, it stays on from preset to preset until you turn it off. The Golden Harp speed and chorus speed
levers live on that plate too, so they leave with it and keep their settings.

## New: Symphonic Strings (H25-4 and D575)

The Symphonic Strings of the Lowrey H25-4 (read from its H25-4 / C500 service manual) and D575 (the same
circuit): Cello 16', Viola 8' and Violina 4' on the upper manual, Viola 8' and Violina 4' on the lower,
the organ's own tones through the H25's half-octave string networks, always through the Ensemble (which
is how the H25 makes its string section). They share the volume, sustain, balance and Cancel controls
with the Freeman strings. With no voice lit the organ sounds exactly as before.

## New: the strings' own model switch

The String Symphonizer row has a **FREEMAN | SYMPHONIC** switch on the plate's title line: the Freeman
String Symphonizer or the Symphonic Strings of the H25-4 and D575. Presets and projects saved before keep
the strings they had.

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
- With the built-in Leslie and the Main amplifier in use, the Symphonizers and the synthesizer play through it (on the GAK25H
  the brass goes to the Main pre-amps), and the String Symphonizer's Ensemble splits: its Channel 1
  through the Main, Channel 2 through the Leslie (an addition: the Freeman unit sums them).
- **Where they sound**: with the built-in Leslie, the Leslie amplifier plays the Leslie and the Main
  amplifier the stationary 12" and 8" speakers, in the middle. The stationary speakers are an impulse
  response made to sound like the console's fixed speakers with a microphone in front of them, bass
  included, and they are lined up in time with the Leslie: with the rotor stopped the two add up
  without the comb (hollow, phasey notches) they had before. At External the same four rockers
  become pans, Left / Centre / Right (like the GAK25H's stereo headphone jack), per manual or per
  family. They mean the same for every sound: Left or Right keeps that side of a stereo effect (the
  Multi-Channel Chorus, the Ensemble), the strings, Choir and synthesizer go with the keyboard that
  plays them (and with the reeds), and the pedal always stays in the centre. Each mode keeps its own setting: switching the Leslie rocker swaps them in place, and
  switching back finds the other set as you left it. Line has no amplifiers: the rockers do nothing
  there.
- **On LINE** (no amplifiers, no Leslie) the controls that do nothing there are drawn faded, as the
  Drive fader already was: the four STEREO rockers, and in the right-click menu
  the amp oversampling, the pre-amp tube and the Leslie speaker.
- Every rocker at Both (the middle, the default, and every project and preset saved before) sounds
  exactly as before: both amplifiers hear the same. The method-book presets play on the Main (the
  1950s Lowreys had no Leslie); the Band, Soft Machine and Beatles presets on the Leslie. Each amplifier has its own pre-amps and 7591 power stage, all set by the Drive.
- **One pre-amp per keyboard**, as in the organ, before the volume tabs: with the Drive up, chords on one keyboard no longer squash or dirty the other, and a volume tab at Soft lowers the sound without cleaning it.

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

- **A Glide Depth rocker** in the GLIDE group: Half is the stock Lowrey glide;
  Whole is the mod Garth Hudson of The Band had on his Lowreys, which bends a whole tone down. The
  timing stays the same. Saved with presets.
- **Each note now glides by a slightly different amount**, up to 14 cents around the semitone and up to 8 around
  the whole tone, as the capacitors of the organ's oscillators make it. Chords spread slightly while the glide is held and
  come back in tune.

## New: keyboard split on the display

- **A SPLIT button** left of the EXPRESSION lever opens a KEYBOARD SPLIT page on the display: click the SPL line to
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
  Great and press HARP), the synthesizer (as brass and Wow Wow), the String Symphonizer, the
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
- **The words on a tab stand where the tab does**: at the top what it does when up, at the bottom what it
  does all the way down. Swell Cancel and the two pedal voices, which had no words, read Off / On.
- **Every control explains itself**: rest the pointer on any tab, rocker, lever, fader or button and a balloon
  says what it does. A plain voice gets one short line; AOC, Swell Cancel, the Glide modes, the Leslie and the
  others that need it get a real explanation. The balloons come sooner, and leave when you click. On a
  phone or tablet, hold a tab and choose *What it does*.
- **Larger lettering on every tab and rocker**, easier to read when the window is small: bigger
  names, footages and effect keying, footages printed as on the console (5⅓', 2⅔'), and the rocker
  words that are not engaged less faded.
- **The Tone Color tab reads 5⅓'-2⅔'**, as on the Festival's own tab (it sounds at the Quint's pitch
  through the 2⅔' filters). Only the name changed: it sounds as before. Hosts show its parameter as
  *Tone Color 5 1/3'-2 2/3'*.

## Sound

- **Each Solo tab has its own gain**, solved from the organ's drawings (the mutations' is a choice) instead of +8 dB
  for all: Swell 16' +8.5, 8' +5, 4' +9, 2' +4, mutations +8.5; Great 8' +4, 4' +8. Sounds that use Solo 8' or
  Solo 2' are 3 to 4 dB softer on those tabs.
- **Accomp 8' works as on the organ**: it is not a voice but the level of the Great's 8' voices, up **Soft**,
  down **Med.**, and Solo 8' is the loudest, over both. It used to add a sound of its own that the organ does not
  have. Older projects and presets sound as they did: the old voice stays in them until you click the tab. Ten
  factory presets that used it now use the real tab.
- **Fewer tubes to choose from**: the right-click menu keeps the two pre-amp tubes that behave differently, the
  organ's 12AX7 (dirties early and bit by bit) and the 300B (clean for longer, then breaks up all at once, warmer).
  The 12AT7 and 6SN7 are gone, and so is the power tube menu: the organ's own pair of 7591s is always in. Projects
  and presets saved with a 12AT7 or 6SN7 open with the 300B, and those with 6L6GCs or KT88s open with the 7591s, so
  they can sound a little different with the Drive up. No factory preset used any of them.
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

- **No more stray clicks from the power amplifier on a full organ.** With many tabs on and full chords, the amplifier
  model now and then gave a few wrong samples. The Full Organ factory preset had them.
- **Windows, Standalone app: the title bar stays on the screen.** On small screens (1366 x 768, or 1920 x 1080 at 150%)
  the window opened with its title bar above the top of the screen, where the mouse could not move or close it. It now
  fits the screen, and a window saved out of reach opens in the middle again.
- **Web version: no more black screen on Android phones.** In Chrome on Android the organ could play with nothing on the
  screen. Phones and tablets now draw with WebGL2 instead of WebGPU.
- **Web version: opens in GNOME Web** and other Linux browsers built on WebKit, where it stopped with "Runtime error".
- **Web version: a browser that can't run the organ says why.** Tor, Mullvad Browser and LibreWolf come with WebGL2 turned
  off, and the page now says so and names browsers that work, instead of a technical message.
- **Web version: asks for MIDI once.** With MIDI refused, the page asked the browser again twice a second for as long as
  it was open. If you allow MIDI later in the browser's settings for the page, your keyboard appears without a reload.
- **Web version: the links open in a tab of their own,** so a stray tap below the keyboard no longer closes the organ.
- **Web version: the whole organ on a laptop.** In a browser window shorter than the organ, the on-screen keyboard was
  cut off at the bottom. The organ now takes the full window there.
- **A project opens with the synthesizer and the strings it was saved with.** When a project also held one of the old brass,
  Wow Wow or string controls (an automation lane from an earlier version still moving it, for one), opening it
  set the synthesizer or the strings again as if the project came from that version.
- **Automation of the plugin's Bypass control keeps working from one version to the next.** Its number in the DAW changed
  with every version that added a control, so a project's Bypass automation did nothing after an update. It now
  keeps the number it had in 0.8.4.9, and in the VST3 its place in the list, which Ardour's projects go by.
- **Linked folders among your presets are read once.** A link that led back to its own folder froze the plugin when it
  loaded.
- **Windows:** the log keeps whole lines when the program is in a folder named in Russian, Japanese or another
  script with letters of its own.
- **Windows 7 (experimental):** the plugin and the Standalone no longer ask Windows for anything Windows 7 (64-bit, SP1)
  does not have, which kept them from loading there. The window needs Microsoft's free update KB4019990. It has not been
  confirmed on a real Windows 7 yet: reports are welcome.
- **Linux: the plugin window opens inside the DAW's window.** On systems as installed (Debian, Fedora, Ubuntu, Linux
  Mint, openSUSE), the DAW showed an empty window and the organ opened in a second one, in VST3 and CLAP, in every
  version up to 0.8.4.9. It only worked where the developer package of libX11 was installed, or on Arch.
- **Linux: the VST3 window opens in DAWs that use SDL themselves.** The plugin's window code could be swapped for the
  DAW's own copy of the same library: no window opened, and the DAW hung.
- **Linux: Ardour no longer freezes when the plugin window opens.** The plugin waited for its window to be shown, and
  Ardour was waiting for the plugin. Other DAWs that hold plugins in a GTK window could freeze the same way.
- **Linux: a quick tap on a touchpad counts once.** A tap shorter than the window manager's own click handling reached the
  plugin twice: a tab went down and up again, or a menu opened and closed.
- **Standalone app: the computer keys play again.** A W S E D F T G Y H U J K made no sound and Ctrl with + or - did not
  change the size, on every system. They now work from the moment the app opens; before, even the arrow keys had to wait
  for a click on the panel.
- **Standalone app: sound devices that come and go.** With the only sound device unplugged and put back, or plugged in
  after the app was opened, the app stayed silent until it was opened again. Opened once with a MIDI keyboard and no
  sound device, it was silent every time after that, until a device was chosen in Settings. It now plays as soon as
  there is a device, and with none chosen it follows the one the system uses.
  It also plays on by itself when the system's sound service restarts, or when another program takes the sound device
  for a while and gives it back.
- **DAWs that change the sound settings while the organ plays.** A DAW that changed the sample rate or the block size
  before its sound had really stopped could make the plugin read memory it had just given back, and crash. The plugin
  is now silent for that moment.
- **Standalone app: the window keeps its size.** Below 100 % it lost a little every time the on-screen keyboard was opened
  or closed, and on slow computers also with the Symphonizer plate, until the organ was too small to read.
- **Mac, Standalone app: no more question about the microphone.** With an audio interface that also has inputs, macOS asked
  for the microphone, and the app showed no window until you answered. The organ never listens to anything.
- **Mac: Ctrl with a click opens the right-click menu,** as the instructions said.
- **Mac, Logic and GarageBand: a right click opens the tab's menu.** There it moved the tab, as a left click does.
- **Linux Standalone: sound at the first start where JACK owns the sound card.** The app tried ALSA only and started
  silent. While no driver has been chosen in Settings, it now uses JACK when ALSA cannot open.
- **Less work for the computer while the window is open and nothing plays.** The blinking cursor redrew the whole green
  display twice a second. It now redraws only itself: without a graphics card (virtual machines, remote desktops) the
  idle window goes from about 40% of a core to about 13%. The display's text is also compared with the
  preset 15 times a second instead of 60.
- **Web version: the SIZE button changes the size of the organ only.** In a small browser window it made the panel soft
  and the on-screen keyboard huge. It now offers the sizes that fit the page, drawn sharp.
- **Web version: the on-screen keyboard is no longer cut off** when the browser window is made smaller.
- **Web version: the first click always turns the sound on**, also when it comes while the page is still loading (seen in
  Firefox).
- **No more memory growing without end while the plugin window is open.** Every new line the display
  printed (each registration, each preset browsed, each tab moved by automation or MIDI) was kept in
  memory, and a long line once more for every letter cut off (several MB each time): with tabs automated,
  the DAW grew by up to 25 MB a second until it slowed down, froze or closed. Already so in 0.8.4. The
  plugin now keeps a bounded set of lines, and its memory stays flat.
- **The DAW's reset lets go of every key.** A DAW can stop a plugin without a note off for the keys still down (REAPER's
  "flush FX on stop", for one), and those notes went on when it started again. In VST3, CLAP and AU.
- **Mac, AU: the 108 factory presets are in the DAW's own preset list.** Logic, GarageBand and the other
  hosts of the Audio Unit asked for the list and got an error, so it never showed up. Picking a preset
  there again undoes the changes you made to it.
- **Mac, AU: a broken MIDI message no longer closes the DAW.** A note or controller number above 127, which
  MIDI does not have, could crash the plugin.
- **Mac, AU: a damaged project opens.** A project file cut short made the plugin read memory that is not its own.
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
- A Marimba Repeat, a Percussion, a true Nazard 2 2/3', a Kinura 8', a Multi-Channel Chorus and the Golden Harp, from a later Lowrey (the GAK25H).
- The Ensemble chorus and the Symphonic Strings of the H25-4, the strings of the Freeman String Symphonizer, the
  Choir of the D575 Cotillion, and a synthesizer built from the parts of the Lowrey Symphonizers.
- A built-in Leslie (slow, stop, fast) with a choice of speakers, and a tube amplifier with Drive.
- 108 factory presets, many from the registration books of the era, plus your own presets.
- MIDI Learn with a right click, and a resizable panel.

## System requirements

Windows 10 or 11 (64-bit; Windows 7 SP1 64-bit is experimental); macOS 11 or later (Apple silicon or Intel); Linux 64-bit with glibc 2.35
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
