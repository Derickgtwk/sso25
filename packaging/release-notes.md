**SSO-25**, a free organ plugin: the Lowrey Lincolnwood, a 1960s American tube home organ with two keyboards and pedals, made stronger by the rest of the Lowrey family.

## What's new since 0.8.5

### New

- **Brass sounds to add together, in the synthesizer.** The new FLUGEL, CORNET, KRUMET and POST HORN sliders bring back what the Lowrey GAK25H's Brass Symphonizer did with its buttons: they add to each other and to the synthesizer's own filter, each at the level you want. FLUGEL with CORNET makes the Tuba, CORNET with POST the Trumpet, FLUGEL with KRUMET the Saxophone. With the four down, the synthesizer sounds as in 0.8.5.
- **The Wow Wow is back**, on its green rockers (Mute / On / Full, Range Low / High): a voice of the Swell with the GAK25H's own filter, which opens once per phrase. Its attack, decay and volume faders stand right beside them.
- **A new Symphonizer plate, after the Lowrey MX-1.** The strings, the Choir and the synthesizer are on one sheet of brushed aluminium, the same with every organ, with one colour for each instrument: yellow strings, violet Choir, green Solo, red Orchestral, blue Custom (the filter and the envelopes). The sliders lie on their side and their oval tips are lights, and the keys light up with their names on them; the white ones cancel. Every control of the old plate is there; the synthesizer's Solo key is now called ONE NOTE.
- **The MX-1's Solo Symphonizer.** A second synthesizer that plays the highest note of its manual over everything else, with its own wave, filter, envelope, tuning, tremolo and vibrato. Before, a solo took the place of the chords.
- **The MX-1's filter, 24 dB an octave**, as a second Low key of the synthesizer, worked out from the values in its service manual: brass opens and closes more plainly, and its resonance never whistles. The 12 dB one stays, and presets and projects keep it.
- **Oboe, Banjo, Strike and Tuning** in the Orchestral Symphonizer, from the MX-1's schematics: two sounds with resonances that stay put, a tick at the start of each note, and a tuning apart from the organ. They stand where the Flugel, Cornet, Krumet and Post Horn faders were; presets and projects that use those still play them. Six factory presets were set again without them.
- **The strings have a volume for each manual**, and a **Double Bass 16'** on the pedals. Presets and projects saved before open with both volumes where the one stood. Automation of the old String Volume now moves the upper manual only.
- **Windows 7 without the shader compiler update.** The panel's shaders now come compiled inside the plugin, so Windows 7 (64-bit, Service Pack 1) no longer needs the KB4019990 update to show the window. Still experimental.
- **macOS 10.14 Mojave and 10.15 Catalina on Intel Macs, experimental.** The plugin used to need macOS 11. It has been tested the way those systems draw it, but not yet on a real one: reports are welcome.
- On large windows, the longest names on the tabs (CLARINET, TRUMPET) stood a little to the left. They are centred again.
- **A new console, in three arrangements.** The LAYOUT button at the top chooses between **Lincolnwood**, with the controls where the real organ has them, and **Performance**, with the stops in columns, each of the Great's under its like on the Swell, so the hand only moves down. In both, the presets are a simple selector on the wood, the Leslie is in the lower left corner, and the lower right one has the organ's expression pedal: drag the shoe for the volume, push the levers beside it for GLIDE and HARP. The faders stand upright, together and with their names, the panel is lower than before, and the Symphonizer plate opens below everything, so nothing moves. The third one, **Average Organist**, is the first with the Swell's nine flutes on drawbars: 16', 5 1/3', 8', 4', 2 2/3', 2', 1 3/5', 1 1/3' and 1', each with a level from 1 to 8 (3 dB a step) that MIDI Learn, the DAW and the presets take too. The levels count only in this arrangement: in the other two every flute tab sounds full. The sound is still a Lowrey's. The plugin remembers your choice.
- **An output of their own for the Symphonizers.** With the Leslie's MODE on LINE, the synthesizer, the strings and the Choir can leave together by a fourth stereo output, **Symphonizer (Line)**, for effects and a level apart from the organ's. It starts switched off: until you turn it on in the DAW (or pick a place for it in the Standalone's Settings) they go out with the keyboard that plays them, as before. In CLAP, where outputs have no switch, they use it as soon as the DAW opens it.
- **Your MIDI channels, your choice.** MIDI channels, in the SPLIT menu, says which channel plays the Swell, the Great and the Pedal (1, 2 and 3 to begin with), for organs that send others.
- **What each controller plays, in the Standalone app.** The MIDI button can give a whole controller to the Swell, the Great or the Pedal, whatever channels it sends. Two plain keyboards make two manuals without touching their settings, and a keyboard in a layered or split mode no longer divides itself between the manuals.
- **Organ outputs turn themselves on.** Picking an output of the audio interface in the Standalone's Settings, under Organ outputs, now also turns it on in the device.
- **The synthesizer in time with the DAW.** With SYNC on, its Repeat (1/4 to 1/32) and its Tremolo (1/2 to 1/16 triplets) follow the tempo and the bar, as the organ's repeats do. The note value shows under each fader. A preset or project of yours that has SYNC on together with the synthesizer's Repeat or Tremolo will now play them at note values.
- **A vowel that stays, for the Choir.** Click one of the six vowels on the plate and the Choir keeps to it; click it again and they take turns, as on the D575. Presets remember it.
- Presets and projects made with the Brass Symphonizer or the Wow Wow up to 0.8.4.9 now open with those circuits again. In 0.8.5 they opened with the synthesizer's nearest settings.
- **Four sets of strings, in a menu.** The Symphonizer plate's MODEL field chooses between the Freeman, the TGS (Symphonic Holiday), the Symphonic strings of the H25-4 and those of the D575 Cotillion. The TGS keeps one tone over the whole keyboard; the Cotillion starts from a sawtooth and is the brightest. Projects and presets keep the strings they had.
- **Three Leslies, by their real names.** The Leslie's new MODE field, in the lower left corner, chooses between three built-in units: the **10L-2S**, the Leslie the plugin already had, modelled from the Heritage's drawings with an 8" speaker; the **17L-2S** of the Lincolnwood SSO-25, with a 10" speaker; and the **14L-2S** of the Lincolnwood Deluxe TSO-25, a Rotosonic, whose speaker turns inside its drum, so each turn swings the volume and the brightness much deeper; the whole sound turns, and only the pedal and the bottom of the bass come from speakers that stand still. How long the last two take to change speed comes from the labels of real units. The 17L-2S's speaker is an impulse response made for it, darker than the 10L-2S's; the 14L-2S has the character of an oval paper cone. The same field has **STEREO**, the new name of External, and **LINE**. The 10L-2S and the 17L-2S now play in a drum computed from the shape of the real foam rotors, so the treble comes and goes with the turn as it does in the room: projects that use the built-in Leslie with its own speaker (Jensen ideal) will sound a little different. Everything else sounds as it did.
- **The Leslie 102/103, with its Multi-Rank Celeste.** A fourth built-in Leslie in the MODE field, made from the owner's manual and the schematics of Electro Music's Multi-Rank Speaker System: two cabinets, three turning drums and the Space Generators, which move copies of the sound a few hertz up so that they beat against the straight one like the celeste rank of a pipe organ. The celeste has its own switch in the MODE menu. With the STEREO rockers, the flutes can play from the 102 and everything else from the 103. How fast the celeste beats is an estimate: the manual does not give it.
- **Percussion and Repeat are rockers.** Two rockers with three positions, Percussion (Off / Short / Long) and Repeat (Off / Marimba / Repeat), replace three tabs. Projects, presets and automation work as before.
- **A third organ, the Lowrey MX-1 of 1980.** The white switch now has three keys: SSO-25, H25R and MX-1, tubes, transistors and integrated circuits. The MX-1 brings its nearly pure flutes, its reeds, its electronic Leslie in stereo (**MX-1** in the Leslie's MODE menu, with any organ: the effect alone, no speaker) and a harmonic percussion close to a Hammond's (right-click on Percussion for 4' or 2 2/3'), and its own Marimba Repeat, where one key alternates with its octave below. It has no Solo tabs, as the real one: in their room it has a Clarinet 16' and a Cornet 16' of its own, and two sliders, for the length of the sustain and the volume of the percussion. Every tab keeps its place and its pitch on the three organs, so a registration stays yours when you switch. The panel turns to brushed aluminium with clear coloured tabs that light up from inside and shine on the panel round them. Tabs the real one did not have play from its tones too.
- **The Wow Wow of the Lowrey H25R, played with the foot.** Click WOW, by the expression pedal, and the pedal (CC 11 too) becomes a wah over the Swell and the Great, as on that organ, while the volume stays where it was; click it again and the pedal is back on the volume, without a jump. If you have a second pedal, MIDI Learn can give it the wah. The green Wow Wow stays as it was.
- **The Lincolnwood's tone dividers, from their circuit.** The waves of the tone generator now come from a simulation of the SSO-25's own dividers: the values in Lowrey's drawings and the data sheets of the tubes it used. In the circuit the tabs do not all hear the same wave, and now they do not here either: the Swell's 8' and 2' get hollower low notes, closer to a clarinet, its 4' has a tone of its own, and the Great, the Swell's 16' and its mutations change less. It replaces the earlier wave, so projects saved before open with the new sound too. The pedals and the H25R keep theirs.
- **The keys on the wood, in order.** One style and four groups: the organ (a white wall switch, SSO-25 for the Lincolnwood, H25R and MX-1), the switches, each with a lamp that is green while it is on, the menus, with an arrow, and the presets.
- **Limiter, from the Lowrey H25R** (the LIMITER key on the wood; off at first). That organ's amplifiers had a lamp shining on a photocell to hold them back when they played too loud. Here it comes before the tubes, on either organ: a full registration no longer breaks them up by itself, and Drive, which comes after it, still does. Saved with the project.
- **Chiff, from the Lowrey H25R.** The little puff of air a pipe makes as it starts to speak, on the Swell from the second F up. An Off / On rocker beside Percussion and Repeat; with a Repeat on, it puffs at every strike.
- **Piano**, a new tab in Special Effects, from the Lowrey H25R: a simple electric piano made from the Swell's reeds and strings. Every key strikes it again, and the notes ring on when you let go.
- **Two new basses for the pedals, from the Lowrey H25R.** **Trombone 16'**, a reed, has a rocker of its own beside the Bourdon, and **Bass Guitar 8'**, plucked, shares one with the String Bass (Off / String / Guitar). Projects, presets and automation work as before.
- **The last tabs of the Lowrey H25R.** **Diapason 8'** on the Swell, **Octave 4'** on the Great, **Xylophone** among the effect voices (turn on Repeat and it rolls), **Great Sustain**, which lets the left hand's chords ring on, and a **Flute 8'** for the pedals, on the Bourdon's rocker (Off / 16' / 16'+8'). They play with either Organ. The panel is one tab wider.
- **High flutes on both manuals and a second organ in the menu, from the Lowrey H25R Theater Console.** New Swell tabs: **Tierce 1 3/5'** and **Fife 1'**, for theatre organ registrations, and a **Larigot 1 1/3'** of the plugin's own to complete the drawbars. New Great tabs: **Nazard 2 2/3'** and **Piccolo 2'**, to brighten the left hand's chords; to make room for them, Manual Sustain and Manual Attack are now rockers, Sustain with Off, Med. and Long on one. And the button beside the plugin's name (or **Organ** in the menu a right-click on the wood opens) chooses between the Lincolnwood's circuits, which stay the default, and the H25R's, an all-transistor Lowrey of the late 1960s: its tones reach a high C where the Lincolnwood's stop at E, so the 4' never folds back and the 2' does so eight keys later, its low notes are hollower, closer to a clarinet, its flute filters are a little darker, most of its strings and reeds have the octaves above mixed in, as in its schematics, and the keys of both manuals start and end more softly, with longer sustain. It takes the place of the **Envelope** choice of 0.8.5: a preset that had the GAK25H's envelope opens with the H25R's, a circuit of the same kind. The choice is saved in presets, and the panel dresses for it: black metal for the Lincolnwood, wood for the H25R, where every flute is lettered **Tibia**, as on that organ. Only the lettering changes: presets, projects and automation do not.
- The level meters of the two manuals now lie on the wood, beside the preset's name.
- **LINE's separate outputs in the Audio Unit.** Swell, Great, pedals and Symphonizers now leave the Audio Unit by four outputs, as in the VST3 and the CLAP. A project saved on LINE in Ableton Live or REAPER with the Audio Unit needs a track for each of them; the README's **In your DAW** says how, DAW by DAW.
- **The version is on the panel.** It stands on the wood beside the plugin's name, and at the top of the menu a right-click on the wood opens.
- **An installer for the Mac.** The macOS zip now has **Install SSO-25.pkg**, which puts the Audio Unit, the VST3, the CLAP and the app in place, without the Terminal. SSO-25 is not signed by Apple, so the installer has to be allowed once: System Settings > Privacy & Security > Open Anyway. The folders to copy by hand are still there.
- **Lighter on the processor.** The built-in Leslies take from half to about a third of the CPU they took, the Leslie 102/103 with its celeste above all, and the organ itself a little less. They sound the same.

### Fixes

- A thin dark line could stay across a rocker after the one beside it was moved.
- **The Choir keeps its vowel through chords and legato.** It skipped vowels when the notes of a chord did not land at the same instant. As the D575's manual says, the Upper and the Lower Choir now change vowel only on the first key after all of a keyboard's keys are up; the Solo Voice still changes with every new key.
- **Presets no longer switch the keyboard split.** A preset saved while the split was on divided the keyboard again each time it was loaded, even after you had switched the split off. The split and its point now change only when you change them; what older presets hold of them is skipped.
- **A split left on by mistake is easy to see.** The SPLIT button stays lit and the split point stands beside the preset's name while the keyboard is split. SPLIT opens a menu with large rows, and the browser version starts every visit with the split off.
- **The synthesizer's Repeat no longer clicks.** At every strike the held notes dropped to a fifth of their level all at once, which made a crackle that ran along with the Repeat, loudest on dark, sustained sounds. They now fall in about 5 milliseconds, and the strikes keep their strength and their speed.
- **The Golden Harp sounds the same whatever the DAW's buffer size.** With some of them it was rougher than it should be.
- **The Leslie is silent when the organ is.** Changing some of its speakers could leave a very faint, very high tone.
- **Tried in the DAWs themselves**: Ableton Live, FL Studio, Bitwig Studio and REAPER, and on Linux also Ardour. What went wrong there is corrected:
  - Bitwig on Windows at 125 or 150 % opened the panel smaller each time.
  - A closed menu left thin lines on the panel at 125, 150 and 175 %.
  - On macOS and Linux, the space bar no longer started the song after a click on the panel.
  - FL Studio on macOS showed the Audio Unit small in a large black window.
  - SIZE could not make the panel smaller in Ardour, and on Linux a click made while the mouse moves on could land on another control.
  - On Windows, opening the panel changed the screen scaling of a DAW that leaves it to Windows.
  - On Windows, opening the panel also made the DAW act, too early, on clicks and commands of its own that were still waiting.
- **VST3 and CLAP closer to their rules**, for Cubase, Nuendo and others: SYNC always gets the DAW's tempo, a MIDI program change finds the presets, a project never opens with the default sound because its state came in pieces, very soft keys sound, and an export keeps the whole tail of the strings.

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
- Pedals with Bourdon, Flute, String Bass, Trombone and Bass Guitar.
- A Marimba Repeat, a Percussion, a true Nazard 2 2/3', a Kinura 8', a Wow Wow, an Opto-Phase (its Multi-Channel Chorus) and the Golden Harp, from a later Lowrey (the GAK25H), and four high flutes (1 3/5' and 1' on the Swell, 2 2/3' and 2' on the Great), a Chiff and a Piano, from the H25R.
- The Ensemble chorus of the H25-4, or that of the MX-1, chosen in a menu beside it, the Symphonic Strings of the H25-4, those of the TGS (the Symphonic Holiday) and of the D575 Cotillion, the strings of the Freeman String Symphonizer, the Choir of the D575 Cotillion, and a synthesizer built from the parts of the Lowrey Symphonizers.
- A built-in Leslie (slow, stop, fast) with a choice of speakers, and a tube amplifier with Drive.
- 96 factory presets, many from the registration books of the era, plus your own presets.
- MIDI Learn with a right click, and a resizable panel.

## System requirements

Windows 10 or 11 (64-bit; Windows 7 SP1 64-bit is experimental); macOS 11 or later (Apple silicon or Intel; macOS 10.14 and 10.15 on Intel are experimental); Linux 64-bit with glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 39 or newer). Graphics: Direct3D 11 on Windows, OpenGL 4.2 on Linux, Metal on the Mac. Details, and what is recommended, in the [README](https://github.com/Derickgtwk/sso25#system-requirements).

## Installation

Copy the format your DAW uses to your system's plugin folder (the list is in the README.txt inside the zip and in the [README](https://github.com/Derickgtwk/sso25#installation)).

**On the Mac**, SSO-25 is not signed by Apple. If macOS says it "is damaged", run this in Terminal after copying:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**MIDI**: channel 1 = upper keyboard (Swell), channel 2 = lower keyboard (Great), channel 3 = pedals.
