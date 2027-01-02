# SSO-25: technical notes

How the plugin models the Lowrey Festival organ (SSO-25 / FLO / CHO), following the architecture of
the service manual, and where it is interpretation. To install and play, see the [README](../README.md).

Up to the version called "Lowrey Festival" the file was `Lowrey Festival.vst3`: delete the old one
when installing the new one. The plugin's IDs did not change, so projects saved with the old name
open with the new one.

## Architecture (what is faithful to the organ)

- **Tone generator**: 12 master oscillators (V1, Hartley) and a chain of flip-flop dividers
  (Eccles-Jordan). The C to E families have 6 stages and F to B have 5, as in the organ, so the bank
  has **65 raw tones** (C2 65.4 Hz to E7 2637 Hz), **always sounding**. The V1s (F6..E7) give a
  rounded pulse, with more even harmonics than the dividers. The 6KM8 is a triple-plate tetrode with
  a diode, wired as an electron-coupled class C oscillator, so the plate current is a 155° "cosine
  cap" per cycle (generator schematic, Drawing 2A). The 155° angle is an estimate: the drawing does
  not give the operating point. The V1 has the same level (RMS) as the dividers and only changes the
  waveform. The dividers are an imperfect Eccles-Jordan flip-flop: a fast fall, a stretch at the
  bottom, then a slow, rounded rise (a quarter sine) up to the flat top. That rise gives them even
  harmonics, with the 3rd harmonic always ahead of the 2nd and the 4th. The asymmetry does not
  shrink along the chain: oscilloscope captures of a Lowrey DSO (Heritage), sent by the owner on
  2026-12-06 (A family), give at the 1st divider (880 Hz) 2nd at -17 dB, 3rd at -13, 4th at -20, and
  at the 3rd divider (220 Hz, two captures) 2nd at -18, 3rd at -10, 4th at -19, with nearly straight
  edges. Shape of each stage fitted to those numbers: 1st divider with a slow rise (starts at 38% of
  the cycle, lasts 22%), from the 3rd down an early, nearly straight rise (45.5%, 2%), the 2nd in
  between. The 4th and 5th were not measured and use the shape of the 3rd. (Until 2026-12-06 half of
  the asymmetry was inherited and halved at each stage, with the 2nd harmonic at -30 dB at C2.)
  PolyBLEP/BLAMP anti-aliasing.
  Each divider is one bit of a counter and falls together with the stage that drives it, so all
  octaves stay locked to the master.
- **Keys and tabs only do keying and filtering**. Nothing is allocated per note or per tab, so
  polyphony is unlimited: the 61 keys of both manuals with every tab on cost the same.
- **Footages**: key k plays tone `k + offset` of the bank (16' = -12, 4' = +12, 2' = +24,
  5 1/3' = +7). Tone Color (the 5 1/3'-2 2/3' tab) has the same pitch as the Quint, +7, and the 2 2/3'
  flute filters; from A#5 up it goes through the doubler coils and sounds an octave higher. **8' never folds back** (C2..C7 fits in the bank).
- **No voice has a waveform of its own**: every component takes the raw tone (the divider's square
  or the V1's pulse at the top). The timbre of each tab comes only from the footages it takes and the
  filters they go through.
  - 16': the lowest octave (C2..B2) repeats an octave up.
  - 4' and 2' above E7: **foldback from F with the doubler coils (DBLR)**. The tone comes from the
    V1 of the same note an octave down, and the 3400 or 4800 Hz coil cuts the fundamental so the
    2nd harmonic sounds. 4': F6..C7 on the 3400 coil. 2': F5..A#5 on the 3400, B5..E6 on the 4800,
    and F6..C7 repeats F5..C6 (two repeats from F), all on the 3400. This follows the manual (Lowrey
    names F4/F5..C6). What comes out of the coil is a tone like any other: it goes through the flute
    group and the tab's filters, with no separate path.
  - Mutations above E7: the top keys (A#6..C7) repeat an octave down.
  - Tone Color from A#5 up: the V1 masters through the doubler coils, a true 2 2/3' (drawing 5A).
    A#5..D#6 on the 3400, E6..A6 on the 4800, A#6..C7 repeat A#5..C6 on the 3400.
- **The Lincolnwood's dividers from their circuit** (owner, 2027-01-01; `Source/dsp/TubeDividers.h`). Until then every key read one wave per divider,
  the one above, fitted to scope captures of a Heritage; the owner had it taken out, so older projects open with the new waves too. Only
  the pedals still play it.
  - Tubes (SSO/25 Dwg. 2A to 2C): 6FH8 in the 1st and 2nd dividers, and in the 3rd of C to E; 6X8 below.
  - The tetrode's plates feed the neons of the upper 8', 4' and 2'; its screen grid, through .01, feeds the key contacts: the upper 16' and
    mutations, and the whole lower manual.
  - The values inside the divider networks (P-8647) are in Dwg. 8 of the older Lincolnwood SS-25; the SSO/25 tells which network
    each stage has: A1, 2, 3, 3, 3 on C to E; A1, 2, 3, 3 on B; A1, 1, 2, 3 on F to A#. Simulated in ngspice with the curves of the
    tubes' data sheets (RCA 6FH8; GE, RCA and Tung-Sol 6X8); every family of notes was run.
  - The firing pacs put a capacitor on the 4' plates only: 30 pF on the 1st divider (P-8699-1), 60 on the 2nd, 120 on those below (P-7719).
    A 6FH8 feeds the 4' from plate 3, which takes 2 % of the current: both edges slow, a mellow tone. A 6X8 feeds it from the main plate:
    only the rise is slow, with more even harmonics.
  - Second harmonic, 1st to 5th divider of C: 8' and 2' -22, -32, -36, -38, -38 dB, because a plate rises in the same 22 us at any pitch;
    4' -20, -36, -33, -20; contacts -13, -20, -19, -25, -29. The Heritage's captures (-17 at the 1st, -17 and -19 at the 3rd) agree with the contacts.
  - A demonstration of a Festival, a sister model, with each tab alone: the Swell's Clarinet 8' has its second harmonic at -40 dB on C3 and C4.
    Its Flute 4' has more than this on its lowest notes, which the circuit does not explain.
  - A stage switches on the rise of the one above it, so the octaves stand in another phase than before.
  - Each tone keeps the level (RMS) it had. The twelve masters, the coils and the pedals do not change: the
    pedals have dividers of their own, which were not simulated.
  - Estimated: the oscillator's drive, the strays (12 pF on a plate), which of a tube's plates feeds the 8' and which the 2' (taken as the main
    one), and the current the 6X8's suppressor takes as a plate, which no data sheet gives: between 5 and 30 % of it the wave stays the same.
- **A second organ's circuits, the H25R's** (owner, 2026-12-30 and 31): the button beside the plugin's name, or Organ in the right-click menu, sets its tone generator
  (`Settings::generator`) and its keying (`Settings::diodeKeying`, below) together. They are saved apart, by name, in presets
  and projects (`generator`, `keying`), because they were two choices at first and a preset may mix them. From the service manual of the Lowrey H25R Theater Console (Dwg. 4, 5, 6 and the diode charts;
  Lowrey's key names here): only the generator's waves, how far the tones reach, the foldback and the flute groups change.
  - 73 tones for the manuals, up to C8 (the Lincolnwood's 65 end at E7). The top is deduced from the keys where the drawings go
    over to the coils. The flute filters' shape stays the Lincolnwood's.
  - The waves are its own (owner, 2026-12-31): simulated in ngspice from the printed values, Dwg. 1 and 2. What the H25R's sheet
    leaves out comes from two organs with the same circuit: the 1st divider's trigger capacitor from the Lowrey T2 and the Gibson
    G101 (it equals the tuning capacitor C1), the oscillator transistor's number, P-8393, from both and the T1. They are read
    behind the diode gate of a held key (39K, two diodes, 22K): the gate passes the low part of the tone and cuts its top at about
    7 V, below every collector's swing, so all the tones reach the filters with the same swing.
    - Dividers: transistor flip-flops. They fall at once, stay low for half the cycle and rise as the .0058 coupling capacitor
      charges, cut by the gate after 51 us (1st divider), 31 us (the others) or 17 us (the last of a chain, which drives no other).
      The time is the same at any pitch, so the 2nd harmonic goes from -19 dB at C7 to -52 dB at C2, where the Lincolnwood's stays
      at -18; the 3rd is about -10 dB on both.
    - Masters: one-transistor Hartley oscillators and a buffer: a pulse high for 28.5 % of the cycle, with a fall of 3.6 %; 2nd to
      6th harmonics at -4, -15, -18, -12 and -16 dB. Same swing as the dividers, so about 1 dB less RMS.
    - Not modelled: as a released key's capacitor empties, the gate cuts lower and the wave gets squarer. The coil's Q and tap and
      the transistors' gain are assumed; within their usual range they move the masters' duty from 28 to 31 %. No recording of a
      real H25R was measured.
  - 8' and 4' never fold back; 16' repeats on the lowest octave, as before; 2' goes through the coils from C#5 at its own pitch.
    The coils are 4800 and 6800 Hz here, six keys each.
  - The flute ladder starts at 150 Hz (8' and 16') and changes filter about two keys higher. A tab that names some of the
    Lincolnwood's groups takes the ones on the same figures (`groupsOn` in `TabPaths.h`). The Quint and Tone Color, which
    the H25R has not, keep the Lincolnwood's groups; Tone Color's top keys play the tones themselves.
  - Changing it fades every tone out and in over 4 ms each. With the Lincolnwood's chosen, the output is bit for bit as before.
- **Names of the flutes** (owner, 2026-12-31): the lettering follows the Organ, the parameters do not. On the Lincolnwood they are Flute, and by the pipe organ's names
  Quint, Nazard, Piccolo, Tierce (1 3/5'), Larigot (1 1/3') and Fife (1'); on the H25R all are Tibia. `fluteNameOn` in `TabDefs.h`, `withFluteNames` in `PluginProcessor.h`.
- **The third organ, the Lowrey MX-1 (D-600, 1980)** (owner, 2027-01-02), from its service manual: integrated circuits. Saved as `MX-1` in the same two names.
  - Generator (Dwg. 1): one 4 MHz oscillator, a top octave chip and dividers up to C9: square waves, glide and vibrato alike on every note, no doubler
    coils; only the 1' repeats, on its last octave.
  - Flutes (Dwg. 4, `FiltersMX1.h`): eight three pole filters a footage, from the printed values; the 8' third harmonic is some 33 dB down. The plugin's 1 3/5' and
    1 1/3', which the organ had not, use the filter of the nearest pitch.
  - Reeds and strings (Dwg. 7, `kMX1Comps`): square waves of one, two or three octaves, one filter a tab. Real stops: Trombone 16', Clarinet 16', Cornet 16' and
    Kinura 8' on the Swell, Diapason and Vox Humana on the Great. The organ has no Solo tab, so with it those of this plugin leave the panel and do nothing, and Clarinet 16' and Cornet 16'
    (`sw_clarinet16`, `sw_cornet16`, silent on the other organs) stand in the room of the Solo 16' and the Solo 8'. The Clarinet and Cornet 8' tabs have the same filters an octave up: no tab changes its pitch, its place or its
    name from one organ to another, the flutes' names apart, so a registration stays what it was (owner, 2027-01-02). Levels are matched by ear's measure, not printed.
  - The reeds and strings that it has not as tabs (owner, 2027-01-02; `VoicesMX1.h`): its own sounds under other buttons first. Cello 16', String 8', Viola 8' and String 4' are its Symphonic
    Strings (Dwg. 6 and 9); Accordion, Guitar and Piano are Dwg. 7's; the Saxophone is the Solo Symphonizer's (Dwg. 27), Oboe, Harpsichord and French Horn the Orchestral's (Dwg. 25). Then what
    can be adapted: the English Horn has the Solo Symphonizer's Oboe filter, the Trombone 8' the Trombone 16's. Last, another Lowrey: the Trumpet's filters are the H25-4's (Schematic 4), for
    the MX-1's moves with each note. The Symphonizers' pulse and sawtooth are the organ's squares with their octaves here. The keying of each tab is the plugin's, as before.
  - Keys (Dwg. 3 and 9, `kMX1Swell`, `kMX1Great`). Swell: 47 uF through 82 ohm, released through 470; the sustain's length is its slider's
    (`mx1_sustain`, `controlMX1`; where it stands at first is this plugin's choice), and the rocker's last place, Long (Max on the panel), is that slider at its top. Great: 22 uF through 180 ohm, released through 1180, its sustain at a fixed voltage. The mutations have no sustain. The organ had
    no slow attack for its tabs (Attack is this plugin's) and one vibrato speed, 6.3 a second, between the two here. Not imitated: the small capacitors on the 4' gates.
  - Marimba Repeat (Dwg. 13, `tickRepeatMX1`): every held note is doubled an octave down, and of that row, from the top, the odd and the even ones sound by turns; one key
    alternates with its octave. A turn lasts as long as the speed's period (the organ's .08 to .25 s), twice the GAK25H's. The plain repeat with the Percussion on strikes the Percussion.
  - Percussion (`HarmonicPercussionMX1.h`): with this organ the Percussion rocker plays one flute, 4' or 2 2/3' (`perc_harmonic`, its right-click menu), through one
    amplifier for all notes, so a new key strikes the held ones again. Its volume is its slider's (`mx1_percuss`), whose level against the tabs is an estimate.
  - Electronic tremolo (`StereophazeMX1.h`): one of the Leslie's MODE choices, MX-1, with any of the three organs (owner, 2027-01-02). It is `leslie_ext` on Stereo with `mx1_trem` on. Two bucket
    brigade lines swung in opposite directions, flutes only, in stereo, at the Leslie rocker's speeds (6.25 and 0.72 turns a second; the slow one is computed from the parts). No speaker is
    imitated: on the organ a stereo line out is taken from the amplifiers, before the speakers (Dwg. 31). The lows had one bass amplifier for both sides, so here what the sides
    have of their own goes through that drawing's high-pass (140 Hz) and the lows stay in the middle. The flutes skip the plugin's tube amplifier; the other tabs go through it, as on Stereo.
    The Flutes rocker of STEREO rests meanwhile (as at Centre, drawn faded); the other three still place the reeds and strings.
  - Its two sliders are on the panel with this organ alone, in the room between two groups, so nothing else moves.
  - Look: black gloss and brushed aluminium, and tabs of clear coloured plastic with a lamp inside (`TabButton::paintGlass`), after the owner's photographs.
- **Tibia 1 3/5' and Tibia 1'** (`sw_tibia135`, `sw_tibia1`), the H25R's: the first keyed directly like the Nazard, the second with the 2'.
- **Tibia 1 1/3'** (`sw_tibia113`), the plugin's own (owner, 2026-12-31): none of the Lowreys read here has the stop but the later H25-4. Its
  tones are the generator's, those the 2 2/3' plays an octave higher up, so it is one more set of contacts and no new sound source. On the
  Lincolnwood's generator its groups are the Nazard's a step-pair up and it repeats through the 3400 and 4800 coils by turns; on the H25R's it
  has the figures of the other Tibias for the same tones. Its level is an estimate, between the 1 3/5' and the 1'.
- **Drawbars** (`bar_16` ... `bar_1`, `kDrawbars` in `Source/TabDefs.h`): a level from 1 to 8 for each of the Swell's nine flutes, 3 dB a step, 8 being
  the level the tab always had. Pushed in (0) is the tab Off, so tab and bar are one stop in every layout and older projects sound the same. A
  learned MIDI controller on a bar takes all nine places. They are seen in the **Average Organist** layout only, and
  the levels count only there (owner, 2027-01-01): in the other two a flute tab that is on sounds full, and the bars keep their places for the way
  back. The project saves which it is (`bars` in the state, `barsCount` in the processor; absent = they count). A project left with lowered bars opens
  its window with the flutes as they sound, whatever the computer's own layout (`arrangementHeard`).
  - On the H25R's generator: 1 3/5' through the coils from A4 and silent on the top four keys, which have no contacts there; 1'
    through the coils from C#4 and an octave down from C#5.
  - On the Lincolnwood's they fold back as its tones allow: 1 3/5' through the coils from C#4, an octave down from C#5; 1' through the
    coils from F3, an octave down from F4 and two from F5. Every repetition takes the 3400 and the 4800 coil by turns.
  - Their filter groups on the Lincolnwood's generator follow its own logic, not the H25R's drawing: the 1' has the 2's key ranges
    one octave of the ladder up (1700, 2400, then the coils), the 1 3/5' the figure the 2' has for the same sounding pitch (850,
    1200, 1700, 2400, then the coils).
  - Levels from the feed resistors: 82K for the 1 3/5' (as for the 2 2/3'), 120K for the 1'. Not printed: the coils' Q
    and exact tuning, which are the ones used for the others.
- **The Great's Tibia 2 2/3' and Tibia 2'** (`gr_tibia223`, `gr_tibia2`), the H25R's (Dwg. 4). They use the Nazard's and the
  Piccolo's footages, so their foldback and groups follow the generator chosen; on the H25R's, the lowest group of the 2 2/3' is on
  425 Hz here, not 300, and on its top keys, past the one coil it has, the lower octave shows. Every group feeds its filter through 120K, as the Tibia 8' there: they come in as loud as Melodia 8'.
  No Solo tab raises them.
- **Piano** (`fx_piano`, `Source/dsp/Piano.h`), the H25R's (Dwg. 2 and 6): an effect voice without a sound source of its own. The
  Swell's 8', 4' and 2' reed and string collectors (1 : .82 : .37, from the mixing preamps) go through one keyer for all the notes,
  the same circuit as the GAK25H's Percussion, and three LC filters side by side, solved as drawn. Any upper key strikes it
  again; it dies in 2.75 s, and holds Sustain Long meanwhile. Assumed: the FET, the coils' resistance, the impedances at the
  filters' ends, and its level (a struck chord as loud as the Harpsichord). It goes with the reeds and strings, past the Percussion.
- **Two keying systems**, as in the organ:
  - direct contacts: Swell 16', 5 1/3', 2 2/3' and Great 8', 4';
  - neon and capacitor "firing": Swell 8'-4'-2'. This is what gives Sustain (Med./Long), slow
    Attack, Swell Trem and Swell Cancel. Swell to Great, Chimes and AOC fire those same points from
    other keys, with their own supplies (330/430 V), so Swell Cancel and Swell Trem do not affect
    them. The model (Dwg. 6, text of pp. 311/315):
    - key buss: B+ 330 V through the 22K with 2 MFD (plate of the cancel/trem tube), .02 on the buss
      and two bars (C1..E2 and F2..C6), each through 10K. Each key has its sustain capacitor
      (.22 MFD) behind the contact: when played, it shares charge with the bar and draws a little
      current, so held notes dip slightly when another key comes in;
    - Attack Slow (Heritage DSO circuit, Dwg. 6A, from serial 381200; the Festival and the early
      Heritage use 330K and the grid at ~-4 V): the new key's pulse (pin 9 of the pac) goes through
      the diode to the grid of V55B (.022 µF and 5.6M, 123 ms), which rests at -7.3 V (1M/390K
      divider from the -26 V bias, cathode grounded). The tube conducts and pulls the whole buss
      down through the 82K, which rises again as the grid discharges (~85 ms rise, as in the
      Heritage recording). This applies to all held keys, as the manual says;
    - each point: key line, 270K/.01 µF pac (2.7 ms) and neons. The tone only passes above the
      voltage at which the neon stops passing tone (7% of the line, measured on recordings of a real
      organ), which gives the soft rise of Attack Normal and the end of Sustain: the tone falls with
      the voltage and only drops fast in the last dB, when the neon goes out;
    - released note: the line discharges on its own into the sustain capacitor and is not affected
      by the buss, so new keys do not cut the sustain of others. The manual gives no times; from the
      owner's recordings, the note dies about 0.65 s (Med.) and 2.4 s (Long) after the key is
      released.
- **The H25R's keying** (`DiodeKeyer` in `LowreyEngine.h`; service manual Dwg. 2), instead of both systems above with Organ on
  H25R. Each key has a capacitor whose voltage opens diode gates, one per footage, so every note starts and dies on its own.
  - Swell: 56 ohm, 99 MFD, seven gates. 13 ms to 90%; released, 65 ms through 1.2K to -27 V. Sustain Med. stops that path at a
    zener, Long opens it and takes the bias line from -27 to -7 V: 0.85 and 1.5 s to -20 dB. Attack Slow: 180 ohm in each of
    the four feeds, shared by the closed keys on it.
  - Great: 100 ohm, 40 MFD, four gates, 1K to ground: 9 ms to 90%, 150 ms to -40 dB.
  - Not printed: the zener's voltage (10 V assumed). Left out, for want of tabs: its Sustain Short, Accomp. Sustain and Staccato.
  - Up to 0.8.5 the menu had the GAK25H's circuit here, on the Swell only (50 ohm, 40 MFD, four gates, 820 ohm). Its name in a
    preset or project (`keying="GAK25H"`) is read as the H25R's.
- **Chiff** (`chiff`, `Source/dsp/Chiff.h`), from the H25R (service manual Dwg. 1, 2, 5 and 8): a puff of 20 to 30 ms at the
  start of each Swell note from the second F up, two octaves and a fifth over the key, through the high Tibias' filters and coils.
  - Each key's keying circuit is solved with the printed parts. It hangs on the keying line, so both repeats strike it again;
    on the H25R that is its Repeat (the GAK's Marimba Repeat), with the plain repeat it is this plugin's choice.
  - Not on the paper: the level (chosen by ear) and the coils' Q. The printed +6 V bias would never let the pulse through, so
    2 V is assumed. The limits of the key groups are partly blurred in the drawing.
  - A key's circuit sleeps 0.3 s after its last event, and the filters with the last one.
- **Pedal Wow Wow** (`pedal_wow`, `pedal_wow_foot`, `Source/dsp/PedalWow.h`), from the H25R (service manual Dwg. 9): a wah
  (500 mH coil, .012 MFD made larger by the amplifier, as in the well known pedals) over both manuals' tabs, before their volume tabs.
  - On the H25R its switch turned the one pedal from the volume to the wah, on the Main channel, and the bass had its own
    amplifier. Here too: while it is on, the shoe on the panel and CC 11 play the wah, the volume holds, and the pedals stay
    out of it. Switched off, CC 11 is ignored until it reaches the volume it left (`pedalMoved` in `PluginProcessor.cpp`).
    With another control learned on `pedal_wow_foot`, CC 11 stays with the volume all the time.
  - All its parts are printed. Not printed: the photocell the foot lights. Assumed: a peak from 330 to 1900 Hz in even steps of
    pitch, and 20 ms. The filter solves the circuit by the trapezoidal rule, retuned every 8 samples while the foot moves.
  - The position is played, so presets leave it alone, like the expression pedal's; the switch they keep.
- **Percussion** (`Source/dsp/Percussion.h`), from the GAK25H (service manual Dwg. 5), not on the
  Festival. It works on the Swell after the tabs' filters (all of it; the GAK has one modulator and a tab
  that sends it either the flutes or the reeds and strings): an FET modulator for all notes (a high-pass path), struck by every key press,
  plus a bass bypass (a low-pass path) that sounds while the key is held. The length comes from .47 MFD
  (Short) or 1.87 MFD (Long), with VR6 set for the manual's 2.5 to 3 s. The other Lowreys checked: the
  T2 (Dwg. 4B) has the same idea with a neon lamp and photocells; the H25-4 keys separate percussion
  voices digitally. On the GAK the lower manual's voices share the filters and are struck too; here the
  percussion is the Swell's alone.
- **Repeat** (`Engine::tickRepeat`), one rocker, Off / Marimba / Repeat (plain), at the REPEAT SPEED lever's speed
  or once per note value with SYNC. Marimba is the GAK25H's (Dwg. 1): two pulse trains in turn, each
  keying every other group of three notes, free running. Plain keys every note together and starts again
  with each key press (with the DAW's clock running, the key sounds at once and the clock stays put).
  The later Lowreys have both behind one Repeat button, by voice: H25-4 (Schematic 11) and D575
  (Schematics 6 and 7) repeat the Harmonic, Banjo or Guitar voices together and alternate the Marimba
  and Mandolin. With the Percussion on, Plain is the Percussion's own repeat (the GAK's Percuss. Repeat),
  and the Marimba's pulses strike it. Parameters: `marimba_repeat` (as in 0.8.4.9) and `plain_repeat`,
  which wins if both are on.
- **Flutes by key group** (`Source/dsp/FluteGroups.h`): each footage has its collector groups
  (16': 5 groups; 8'/4'/2': 7; 5 1/3' and 2 2/3': 9, the 9th only on the 2 2/3'), and each group
  feeds one filter of the manual's flute ladder (212 to 4800 Hz) at its own gain. The gains keep the
  volume each group had with the earlier 4-pole filters. The 4' sits one ladder octave above the 8',
  the 2' one above the 4' and the 2 2/3' one above the 5 1/3' (the top group of the 2' and the 9th of
  the 2 2/3' go back to 3400 by design). The editable "Flute Groups" table generates the table in that
  file.
- **Quality control chassis** (one per manual): a ladder of tone filters for the flutes, one for the
  reeds and diapasons, and the "string doubler" amplifier. The tone filters are 2-pole RC low-passes with
  no resonance; only the DBLR coils are tuned. Each tab only defines routing gains into this network
  (`Source/dsp/Voicing.h`), and tabs that share a connection share its path (`Source/dsp/TabPaths.h`).
  The next section reads it beside the real organs.
- **Solo tabs** have no sound of their own: each one raises the tab family of its group: Swell
  16' +8.5 dB, 8' +5, 4' +9, 2' +4, mutations +8.5; Great 8' +4 (over Accomp Med.), 4' +8. The gains come from
  solving the tab networks of drawings 5 to 5C with the generator's series resistors (drawing 2A), on the flutes.
  The mutations' network gives +15 to +19, not backed by any recording, so they take the 16' value. Until
  Dec. 23, 2026 every Solo was +8 dB, from one video. **Tone Color** only sounds with Quint 5 1/3' on.
- **Special Effects**: each effect tab switches on its routing and also the circuit printed on the
  tab (Accordion: slow attack; Harpsichord: medium sustain; Vibra-Harp and Guitar: slow, heavy
  vibrato with long sustain; Music Box and Chimes: long sustain). Accordion and Harpsichord have the
  same routing as String 8' (8' and 4' collectors into the string amp); what changes is that keying.
- **Pedal**: 25 pedals, monophonic with lowest-note priority, its own dividers (V81..V83) from the
  generator, 150 Hz filter, Bourdon 16' and String Bass 8'.
- **Strings and reeds with the Organ on H25R** (`kH25RComps` in `Source/dsp/Voicing.h`), from the R-1's Dwg. 4, 6 and 8: Trombone 16',
  Cello 16', String 8' (its Salicional), Clarinet 8', Trumpet 8', Oboe 8' and String 4' (Violina) of the Swell; Diapason 8', Viola 8'
  (Dulciana), Cornet 8', French Horn 8', Vox Humana 8' and String 4' of the Great. The Lincolnwood's wiring does not change.
  - The preamps chain the collectors, so an 8' tab has the 4', the 2' and, on the Swell, a little 1' in it. The Clarinet has 8' alone.
  - Cello, Clarinet, Oboe and Vox Humana each have a small network before their filter (`h25rNet`).
  - The ratios within a tab are the drawings'; its level as a whole is the one its Lincolnwood wiring has on average. The filters keep
    the shape they have for the Lincolnwood (two poles, no resonance).
  - Doubtful in the drawings: the Great Diapason's third group is on 1700 between 425 and 600, here the groups go up in order, as on
    the Swell's Diapason; the Trumpet's resistor to 1200 has no value, 680K assumed.
  - As on the Lincolnwood, for want of a stop or of values: Saxophone, Kinura, the Great's Clarinet, Trombone and English Horn, the effect voices.
- **Pedal Trombone 16' and Bass Guitar 8'** (`ped_trombone16`, `ped_bassguitar8`, `Source/dsp/PedalH25R.h`), from the H25R
  (service manual Dwg. 7, the R-2's sheet). They work with either Organ, off the plugin's pedal dividers and keying.
  - Trombone: 16', 8' and 4' at 1 : .53 : .30, a 1.4 kHz low-pass, then the 150 and 850 filters. Its level is set by the network's,
    about 1 dB under the Bourdon.
  - Bass Guitar: a charge given by the pedal's switch, chopped into a ramp by the 8' tone, through the 850 filter. It falls 20 dB
    in about .15 s, held or not. The rocker plays it or the String Bass; a host can have both.
  - The filters are the nodal solution of the twin-T network, as poles and zeros. Not printed: the resistor that tunes each one, the
    transistors' gain, the length of the switch's pulse (12 ms assumed).
- **The H25R's last tabs** (`sw_diapason8`, `gr_octave4`, `fx_xylophone`, `accomp_sust`, `ped_flute8`). Each works with either Organ, and
  where the Lincolnwood has a circuit of the same kind it uses that one when chosen.
  - Swell Diapason 8': the Great Diapason's wiring, on the Lincolnwood its own (chart, Dwg. 1), on the H25R Dwg. 5 (100K, 270K and 330K for
    8', 4' and 2', each group on its filter from 300 to 2400).
  - Great Octave 4' (the H25R's list says 8', its Dwg. 4 has the 4' collectors): into 1200 and 1700, equally; on the H25R with the 2' mixed in.
    The level is the plugin's.
  - Xylophone (Dwg. 5): the 8' and the 4' through the flutes' filters, at equal gain. The drawing has no striking of its own; the Repeat does it.
  - Great Sustain (the H25R's Accomp. Sustain, Dwg. 2): the tab opens the 1K that empties each key's 40 MFD, and the note falls 20 dB in
    0.87 s. The Lincolnwood's Great has no such circuit: it takes the curve of its Swell's Sustain Med. (0.44 s).
  - Pedal Flute 8' (Dwg. 7): with the Bourdon, on its rocker, 180/270 of its level, through the Bourdon's filter an octave up. The H25R's
    filters by note (90 to 212) are not modelled, for the Bourdon either.
  - Left out: the pedals' Tibia 16' and 8', the same tones through the same filters as the Bourdon and the Flute, a little louder.
- **Vibrato and Glide** modulate only the master oscillators; everything derived from them follows.
- Glide follows drawing 6: the switch pulls the vibrato line. In CONT mode the pitch returns with a
  0.25 s time constant if vibrato is on (the vibrato's 10 µF capacitor stays on the line) and almost
  instantly if it is off. In AUTO mode the return starts right away, with the glide's 10 µF
  capacitor charging (0.35 s), even with the switch held. Glide always starts smoothly, with no
  step: the pitch follows the line with an extra 12 ms lag (by ear, owner's request). Without
  vibrato it is 90% of the way down in about 32 ms. The depth is a semitone on Half and a whole
  tone on Whole (`kGlideDepth`), and each master lands a little off it (`kGlideSpread`). The capacitors
  that set which notes go further are printed in the corner of drawing 2B (C1 and C2); the tap of the
  coil, which sets how far they all go, is not. By the printed values alone, with the tap fitted to a
  recorded Lincolnwood, Half would be 62 to 91 cents; the manual's text says "approximately a semi tone".
  - Half, up to 14 cents off: one organ that capacitors of 10 % can give, picked by ear for its size and
    so that a note and its fifth (the Quint, the Tone Color) stay together.
  - Whole, up to 8 cents off: the parts of Garth Hudson's mod were never published. The hypothesis is one
    more capacitor in parallel with each C2, of the standard value that comes nearest to a whole tone on
    that note (.0022 to .0082 µF).
- Output: volume tabs, Brilliance, expression pedal with the bass boost, soft saturation of the tube
  amplifier. There is no CLEAN any more (owner, 2026-12-09): in Internal and External the signal
  leaves the Power amp for a speaker, so the tubes are always in the sound; the clean signal is the
  LINE position of the Leslie rocker. The DRIVE fader starts at the amplifier as it is (0 dB). The
  "clean" parameter is still registered, with no effect, so old projects and automation open
  without errors.
- DAW outputs (LINE): three stereo outputs, like a drum plugin. The main one carries the Swell, the
  second ("Great (Line)") the Great and the third ("Pedal (Line)", owner, 2026-12-10) only the
  pedals, at the same level they have in the whole organ, with Brilliance, expression and master
  like the others. If the DAW doesn't connect the third, the pedal goes back to the first two at
  -3 dB each; if it doesn't connect the second, the Great is added to the main one. In Internal and
  External only the main output plays: pedal and manuals go together through the amplifier and the
  Leslie. Rule (owner, 2026-12-23): in LINE everything a keyboard plays leaves by that keyboard's
  output: the organ, its chorus and Ensemble, the strings, the Choir, the Wow Wow, and the synthesizer
  wherever it is played. (Until then the Ensemble of both manuals, the lower Symphonic Strings and Choir and the
  synthesizer all came out of the Swell's.) What the three outputs add up to is the same as one
  output with all of it. EngineTest plays each keyboard alone with each of them and checks the other outputs.
  The Audio Unit has the same outputs (`cmake/sso25_au_outputs.cmake`; YUP gives an instrument only one).
  Its host does not say which ones it wants: a division leaves by its own output from the first time the host asks for that
  one, and until then it is on the main one.
- Pan (EXTERNAL). Rule (owner, 2026-12-24): Left, Centre and Right mean the same for every sound. The
  organ is mono and goes to the side the rocker names; a stereo effect keeps that side of it. The
  Opto-Phase (the GAK25H's Multi-Channel Chorus; renamed by the owner, 2027-01-02) did this already (its two phasers are the two sides). The Ensemble now does
  too: what goes left and what goes right pass through it apart, with one modulation, and each side
  takes its own; with everything at the centre the two are the same and only one runs. The Freeman's
  strings (mono, as in the instrument), the Symphonic Strings, the Choir and the synthesizer go where
  the rockers put the reeds of the keyboard that plays them. The pedal has no rocker and stays at the
  centre. (Until then the Ensemble, the Symphonic Strings and the Choir ignored the rockers; the Freeman's strings
  and the pedal went to the right with everything at Right but stayed on both sides with everything
  at Left.) The routes of INTERNAL are the organ's and did not change: there the rockers choose between
  the Main and the Leslie amplifier.
- Amplifier input (DSO Dwg. 7A, Festival p. 319): the manuals enter the switching pre-amp through
  .01 µF + 470K + 22K, with 680K + .02 in its feedback: a bass shelf (-0.8 dB at 65 Hz, -2.4 dB at
  33 Hz; the pedals enter directly through their 470K). Brilliance Normal is 270K in series with the
  shoe (variable capacitor) in a capacitive divider: the cutoff rises as the shoe closes (3 kHz
  open; with the shoe at 0.05 of the gain, 60 kHz): playing soft sounds brighter.
- The Power amp is a feedback loop with a frequency response (2026-12-09): a 150 pF + 12K step at
  the voltage amplifier's plate (5.1 kHz / 88 kHz), .047 µF coupling at 20 Hz, output transformer at
  20 Hz (inductance not printed: my estimate). Flat at small signal, but deep bass and treble
  distort before the mids (the feedback is weaker there). Solved exactly at each sample: the
  push-pull pair is a table with straight lines between its points, so the line that holds the
  answer is found and the answer read off it. Until Dec. 23, 2026 it was Newton's method, stopped
  after 12 steps, which left a few wrong samples (clicks) when a full organ drove the amplifier
  hard, as in the Full Organ preset.

## Reading the filters beside a real Lowrey

Every Lowrey filters its flutes with a ladder of low-passes, and each organ arranges the ladder in
its own way. Four questions are enough to read any of them, on a drawing or in this code:

1. **Which figures are on the ladder?** On paper, the numbers on the filters ("600~"). Here,
   `kToneFilterHz` in `Voicing.h`.
2. **What sends a note to a figure?** On the tube models and the GAK25H, the key's collector group
   of that footage. On the later ones, the pitch that sounds, or the octave within the footage.
   Here, the rows of `kFluteGroups` in `FluteGroups.h`.
3. **How many copies of a figure are there?** One per organ, per manual or per footage. Here,
   `ToneFilters` in `LowreyEngine.h`: one per manual and family.
4. **Who shares a copy?** Flutes only, or flutes and reeds. Here, the `Dest` of each line of a tab
   in `kVoices` (`Voicing.h`): `Flute` for the flutes' ladder, `Form212` to `Form2400` for the
   reeds'.

| | Flute figures | Copies of a figure | Shared by | What picks the figure |
|---|---|---|---|---|
| **Lincolnwood** (Dwg. 5A to 5C) | 8, 212 to 2400 | one per manual | every footage, and the reeds too | key group of the footage |
| **GAK25H** (Dwg. 5) | 8, 150 to 1700 | one for both manuals | every footage; the reeds and diapasons have 5 filters of their own, 425 to 1700 | key group, two semitones higher than the Lincolnwood's |
| **H25-4** (Schematic 16) | 14, half an octave each | one for both manuals | every footage | the pitch that sounds |
| **D575** (Schematic 5) | 4 per footage, an octave each | one per footage | nothing | the octave within the footage |
| **SSO-25** | 10, 212 to 4800 | one per manual | every footage; the reeds and diapasons have a ladder of their own, with the same figures | key group, the Lincolnwood's |

The Heritage and the DSA use the Lincolnwood's filter packs (P-5789).

So the plugin has the Lincolnwood's figures and key groups, kept per manual as there, with the
flutes and the reeds apart as on the GAK25H.

**Following one note.** Flute 4', key C5 (an octave lower in Lowrey's names), on the Swell:

- on the Lincolnwood: the 4' collector of keys B4 to E5, a tab resistor, and the 1200 filter of the
  upper manual;
- here: the line `F4, Flute` of the tab in `kVoices`, the 4th group of the 4' row in `kFluteGroups`
  (keys 71 to 76, 1200 Hz, gain .54), and the 1200 filter of the Swell's flute ladder.

C6 on Flute 8' and C4 on Flute 2' sound the same pitch, 1046 Hz, and meet that same filter. That is
what the ladder is for: over most of the keyboard, a pitch gets the same filter from any footage.

**Where the plugin differs from the paper, and why:**

- **Two ladders per manual instead of one.** The Ensemble and the stereo rockers treat the flutes
  and the reeds separately, so the two families have to leave the filters apart. The filters are
  linear and equal, so with both families going the same way the sum is what a single ladder would
  give.
- **No loading between tabs.** In the organ the tabs meet at the filter's input through resistors
  (mostly 470K to 1.5M on the flutes), which keep one tab from pulling another down, though not
  completely. Here they add up exactly. The separate "GRID" inputs of some reeds are not modelled
  either.
- **3400 and 4800 are low-passes only here.** The organ has just the doubler coils at those figures,
  and they go straight to the string and doubler amplifier. Here a coil's output is a tone like any
  other and goes through its key group's filter (owner's rule).
- **No resonance.** The pack P-5789 is a twin-T network around a tube (drawn for the DSA in Dwg. 6),
  which by calculation peaks at its figure. The plugin keeps a plain 2-pole RC slope, the owner's
  choice after listening to both.

**Until Dec. 23, 2026** each key group of each footage had a filter of its own: 57 low-passes in use
on the Swell and 19 on the Great, for ten figures. With the shared ladders they are 15 and 13. The sound is the same: the difference is rounding, more than 80 dB below the music in every
factory preset.

**Making a change.** A figure changes for every footage at once in `kToneFilterHz`. To send some
keys to another figure, change their row in `kFluteGroups`. To change what a tab is made of, change
its lines in `kVoices`. A key group whose figure is not on the ladder stops the build.

## One of each: what the engines share, and what they keep apart

The ladder's rule holds for the rest of the sound engines too. When two copies of a circuit are
equal and linear, and their outputs meet, one is enough: add the signals first and process the sum.
It is the same sound, with one place to change and none to forget. Since Dec. 23, 2026:

- **The tabs' paths** (`TabPaths.h`). The voice table makes 167 connections between the key
  collectors and the filters, but only 104 different ones. The gains of the tabs on the same
  connection are added, and the audio loop goes through each connection once. The gains are worked
  out only while a tab, a Solo or Accomp moves.
- **Symphonic Strings.** One set of 13 group networks for both manuals, which leave by the same wire
  to the Ensemble. Each manual keeps its keyers and its side of the balance. LINE is the exception:
  there the lower manual leaves by its own output, so it goes through a second set, as the Choir's lower
  half goes through a second filter board. The same goes for EXTERNAL while a rocker is off the centre,
  so that each manual can have its own place. When the manuals join again, what the second set holds is
  added to the first (they are linear and alike), so nothing is cut off.
- **Freeman strings.** One chain (filters, spring, delay) for both manuals, as in the instrument,
  which has one keyboard. In LINE its output follows the manual that plays it.
- **The way out** (`OutputChain` in `LowreyEngine.h`). Coupling, Brilliance, expression shoe and DC
  block are one block, and each output has its own. Written out by hand for each output, they had
  drifted: with the built-in Leslie the Main amplifier's copy had no coefficients, so it played
  without the shoe's bass boost.
- **The Leslie's ways out.** The five paths to the two microphones differ by fixed angles, so they are
  worked out from one sine and one cosine of the rotor, not ten cosines.
- **One 2-pole filter** (`StateVariable` in `Filters.h`) for the ladder, the Choir and the synthesizer.
- **The synthesizer's mixer** (`BrassNetworks` in `SynthSymphonizer.h`, Dec. 24, 2026). The GAK25H's Brass Symphonizer
  had one keyer per key, all into one line, and four fixed networks side by side on it: Flugel, Cornet, Krumet and
  Post. Its buttons only chose which of them were added (Tuba = Flugel + Cornet, Trumpet = Cornet + Post, Saxophone =
  Flugel + Krumet). So a sum of sounds needs no second synthesizer: the voices are added once after their volume
  envelopes and go through the four networks, each with a fader, beside the synthesizer's own filters. The networks
  measure within 0.01 dB of the old Brass Symphonizer's. With their faders down the synthesizer is bit for bit
  what it was. What layers cannot do here: they share one wave and one volume envelope.
  Since Jan. 2, 2027 the four have no faders on the panel: alone, each is within about 2 dB of what the synthesizer's own Low Pass does.
  Their parameters (`synth_mix_flugel` and so on) stay, hidden, for the presets and projects that hold them.
- **The Orchestral's OBOE, BANJO, STRIKE and TUNING** (Jan. 2, 2027) took their places, from the MX-1's schematics 22 and 25. *Oboe* and *Banjo* are
  two pairs of fixed resonances with the printed values (1143 and 3467 Hz; 718 and 4493 Hz), beside the filter as the brass networks were. *Strike*: in the organ
  a diode takes the top of each key's own pulse, the first moment of the note, and the Mandolin's 22K and .0015 uF let its edges through; here its
  fall is a time of its own (18 ms, an estimate), so that it is there under a slow attack too. *Tuning*: up to a semitone either way.
- **The Symphonizers' generator** (Jan. 2, 2027, owner; `SymphonizerGenerator.h`). Square and Saw came from the organ's dividers until then; now every wave is from a
  generator apart from the organ's: twelve notes and dividers, as the MX-1's Orchestral has (22). The synthesizer and the Freeman's strings share it. The synthesizer's tuning and
  vibrato reach all three waves and move only itself, and both sound the same on the three organs. The generator follows the organ's glide and vibrato line. The twelve notes
  run on under the music, and a new note comes in where they stand, so octaves are locked to each other. The Solo has an oscillator of its own, as on the MX-1. The
  other strings, the Choir and the Double Bass stay on the organ's generators, as in those organs. Presets and projects with Square or Saw keep their level; the Saw gains the
  harmonics 16, 32.. that the old stairstep of four squares lacked. The Freeman itself has three generators to a note (its Dwg. 1); its other two are here still made by swept delays. The MX-1's detuning pulse (23: .033 uF on the first key of a
  phrase, some 3 ms) is left out.
- **Breath** (`synth_breath`, Jan. 2, 2027): the Pulse starts at up to 92 % of the cycle and closes to its width. On the D575's Solo brass and reeds a 1 uF capacitor does that
  after the key (IC5A, "the breathiness of these presets"); the times here are the H25-4's brass keyers', 330K into .33, .27 and .22 uF (109, 89, 73 ms). The widest point is an estimate.
- **The MX-1's Symphonizers** (Jan. 2, 2027, from its service manual, D-600). *LOW 24 dB* (`synth_24db`, a switch of its own so that automation of
  the filter's type keeps its meaning) is its voltage-controlled filter: four equal transconductance stages of 750 pF and an inverting feedback. The
  resistors give a feedback of 0.13 to 3.06, short of the 4 at which such a loop oscillates. Two things differ from the circuit:
  there is a filter for each note, where the organ has one for the whole chord, and the lows that the feedback takes are given back. The *Solo*
  (`solo_*`) is a second `SynthSymphonizer` on the highest note, always through that filter, with oscillators of its own for
  every wave so that it can be tuned apart (the organ's dividers cannot). One envelope opens its filter and its volume. Its 11 preset sounds, most with a fixed
  filter each, are not modelled. The *Double Bass 16'* is a third one on the pedals, through the Ensemble, set by ear. With all of it off every output is bit for bit what it was.
- **The Wow Wow** (`WowWow.h`) was the fifth of those networks, with a light-driven filter that opens once per
  phrase. It left with the Brass Symphonizer on Dec. 22, 2026 and came back two days later as a voice of the Swell, with its
  own keyers, rockers and levers, the same circuit as before (difference: -105 dB). On Range High a held low chord is almost
  silent once the filter has opened, since the filter then stands at 6 to 7 kHz.

What stays in copies, because the sum would not be the same:

- the pre-amps of the two manuals and the Leslie and Main amplifiers: tubes distort, so mixing
  before them would make one manual or family distort the other;
- the synthesizer's filters, one per voice: each follows its own envelope;
- the Ensemble's three delay lines and the two phasers of the Multi-Channel Chorus: each moves
  differently (in LINE the three keyboards, and in EXTERNAL the two sides while something is panned,
  share the Ensemble's modulation and delay times, and each keeps its own samples);
- the organ, the tube amplifier and the Leslie (`dsp/`, `tube/`, `leslie/`) as code: they share
  nothing on purpose, not even the small filters, so that any of them can be used alone.

### The same rule around the engines

The controls, the presets, the panel and what talks to the computer follow it too (Dec. 23, 2026):

- **A control is declared once.** Its line in `TabDefs.h` (or in the parameter list of
  `PluginProcessor.cpp`) is enough for it to be in presets, projects, MIDI Learn and what the DAW is
  told. Only the exceptions are listed: `inPreset()` names what a preset never touches (Glide, HARP,
  Expression, Master, Tune) and what an older preset without it leaves as it stands (Drive, the split). Before, presets had their own list of 173 names,
  and MIDI Learn a limit of 128 controls: with 182 of them, a learned synthesizer fader or Percussion
  moved without the DAW's display and automation following (never in a release).
- **Tubes, Leslie speaker and keying** are saved by name through one table (`choices()`), the same in
  projects, `.fxp` files and the preset being edited.
- **On the panel** every piston, switch and fader is a `Control` (`PluginEditor.h`) that carries its
  parameter, its right-click menu and its balloon. One list of them (`panelControls`) repaints what changed
  and answers the DAW's "which control is under the mouse"; hidden ones never answer.
- **Files on this computer** (`settings.xml`, `midi-inputs.xml`, `outputs.xml`) are read and written
  by `cmake/sso25_xml_file.h`: a damaged file counts as none, and the old one stays whole until the new
  one is complete.
- **Windows:** the folder `%LOCALAPPDATA%\SSO-25` and the `SSO25_D3D` setting of the graphics tests come
  from `cmake/sso25_diag_log.h`. **File windows** open in the folder that
  `cmake/sso25_file_chooser_dir.inl` picks, on Windows and the Mac.
- **The plugin's window:** the X11 error handling and the "cannot draw its window" message are plain C++ in
  `cmake/sso25_window_helpers.inl`.
- **The host tests** `Vst3Zoo` and `ClapZoo` share `tests/zoo_common.h`, and every test host's window, mouse
  and pictures come from `tests/host_window.h`, on the three systems (Cocoa in `tests/host_window_mac.mm`).

What stays apart: opening a file window (Windows, macOS and Linux each have their own way), the graphics
of each system, and the VST3, CLAP and AU wrappers, which speak different languages to the DAW.

## Where it is my interpretation

- Three separate DSPs (owner, 2026-12-08): the organ (`Source/dsp/`), the tube distortion
  (`Source/tube/`: `TubeAmp.h` with Drive and oversampling, `TubeStages.h` with the 12AX7 pre-amp
  and the 7591s, `TubeFilters.h` with its own filters) and the Leslie (`Source/leslie/`). `tube/`
  and `leslie/` use nothing from `dsp/` nor from each other. The processor has one of each. As in
  the organ the pre-amp sits inside the console (before Brilliance and the shoe) and the amplifier
  at the end, the organ calls the TubeAmp at three points per sample: `manuals()`, `pedal()` and
  `power()`. Order and sound are the same as before the split (36 hashed renders, bit for bit
  identical). The pre-amp receives a `TriodeModel`.
- **Limiter** (owner, 2027-01-01; `Source/dsp/LampLimiter.h`, `Settings::limiter`, off at first; the LIMITER key on the wood and the right-click menu, Sound; saved with the project, not in presets).
  From the H25R-1's manual, Dwg. 9: a lamp across the output of the Main and the Leslie amplifier shines on a photocell across its input. Not on LINE.
  - Moved in front of the pre-amps, so that Drive comes after it; it hears the organ before the expression shoe, and one gain holds everything.
  - Not printed, so estimated: the lamp's 25 ms, the cell's 0.1 and 0.6 s, the curve and the level.
  - What the tubes add, as a part of the sound, held chords on the Lincolnwood with the limiter off and on: flutes 8' and 4' 4 and 1 %, flutes and three more tabs
    20 and 4 %, every tab at Full 50 and 11 %; the last at Drive 24: 92 and 50 %. A single note is not touched.
- Pre-amp tube choice (owner, 2026-12-08; two tubes since 2026-12-24), in the panel's right-click menu
  (Sound), saved by name in the project (preampTube; an old project opens with the organ's own) and in
  presets (since 0.8.1): 12AX7 (default, a tanh with a small offset) and 300B (Western Electric data
  sheet). Drive keeps its travel; the tube only changes the character (level compensated). Switching
  with audio running crossfades in 10 ms. The 300B is a common-cathode stage solved by the 3/2 law with
  the data sheet's µ and operating point, 5K load, 400 V. Same headroom as the 12AX7 (owner's request,
  2026-12-08): its grid is scaled so that a sine reaches 10% THD (-20 dB) at the same level as through
  the 12AX7 (1.554), computed from the tube's own curve when the table is built; driven by the same
  volts it saturated about 23 dB later, outside the Drive's travel. Check: the model gives H2 -25/H3 -32
  dB at 300 V/-61 V/2400 Ω, the data sheet -26/-37.
- What the two tubes do, measured with a sine around that common 10% point, through the whole amplifier
  at Drive 12 (2026-12-24): 3 dB below it the 12AX7 has 6.5% distortion and the 300B 2%; 3 dB above it,
  16% and 20%, the 300B with 12 dB more second harmonic. The 12AX7 dirties early and bit by bit, the 300B
  stays clean and then breaks at once. Drive split (owner, 2026-12-08): the pre-amp gets the whole Drive
  and its output already drops half of it (in dB), so the power tubes get only half. At Drive 0 the
  7591s break first and hide the pre-amp tube; from Drive 12 up the difference is the pre-amp's own.
- Tubes tried and removed. Pre-amp: 5751, 12AY7, 12AU7 (owner, 2026-12-09), 12AT7 and 6SN7 (owner,
  2026-12-24): they too stay clean and then break, nearer to the 300B than to the 12AX7, so projects and
  presets that name one of them open with the 300B. Power: EL34, 6V6GT, KT66 (2026-12-09), 6L6GC and
  KT88 (2026-12-24): over whole registrations they came to little more than a small move of the Drive
  (6L6GC about -2 dB, KT88 about -5 dB). The power amplifier is the organ's own pair of 7591s, and a
  saved power tube is ignored. The 12AX7 and the 300B, with the 7591s, were compared before and after
  the removal: 24 of 24 renders bit for bit identical.
- CPU, 2026-12-31 (no change in the sound was wanted). `Source/Vectors.h` works out floats four at a time. The organ's tone
  filters and doubler coils go through it (`SVFBank`), and only the dividers in use are visited: bit for bit the same output. The
  Leslie's cones (`LeslieConvolver.h`) and turning drums (`Rotosonic.h`) go through small FFTs (`LeslieFft.h`); a drum's sound
  reaches the microphones over 30 samples late, so a step of 16 samples is worked out as it begins, with nothing delayed. The rotor drawn
  by ear works out its geometry every sixth of a millisecond and glides in between. Against the version before, on chords
  with noise, changing speed and unit on the way: at 48 and 96 kHz the difference is 95 to 110 dB under the sound (82 to 90
  for the rotor by ear), at 44.1 kHz 78 to 94, because a step there is now 16 samples and was 15. One core at 48 kHz, 2.6 GHz
  Xeon, the Leslie alone, before and after, on Fast: 10L-2S Festival 1.6 and 0.9 %, Jensen ideal 2.9 and 1.1, 14L-2S 1.8 and
  0.9, 17L-2S 2.9 and 1.1, 102/103 with the celeste 6.4 and 2.3. The organ: 5.3 and 4.8 % with flutes, 6.4 and 5.5 with every tab.
- Built-in Leslie (Leslie Trem and Leslie Int./Ext.). It is an engine separate from the organ, in
  the `Source/leslie/` folder (owner's request): `LeslieEngine.h` (rotor, console, microphones),
  `LeslieSpeakers.h` (C8R, stationary 10", crossover) and `LeslieFilters.h` (its own filters). It
  reads the organ's mono output and writes left/right; it uses nothing from `Source/dsp` and the
  organ uses nothing from it (both use `Source/AtRest.h` and `Source/Vectors.h`, tools with no sound in them). In External the output is the organ's, bit for bit. From the service
  manual (pp. 318-324, Dwg. 7/7A/7B) and the owner's manual: the Leslie amplifier feeds a stationary
  speaker and a rotating mid speaker through a crossover. The Festival manual nearly always says
  12" stationary + 10" Leslie, but the Heritage (DSO, Dwg. 7B and the text), one passage of the
  Festival manual itself and the units seen (Jensen C8R) give 10" stationary + 8" Leslie: the plugin
  follows these; two motors, slow (chorus) and fast (Leslie Trem On); Leslie Int./Ext. in External
  sends the Leslie signal to the external cabinet socket. Interpretation: the plugin only has those
  two tabs (owner's request, 2026-12-05), so the whole organ goes to the Leslie (there is no
  Main/Leslie Swell and Great nor Add Main to Leslie), and Leslie Trem Off is the slow motor (in the
  organ the slow one only turns with Main Chorus Reverb on). External = the output without the
  speaker, the same as the version without Leslie. Chosen by ear, in the manner of a Leslie 16 (a
  single rotor for mids and treble, no horn, stationary bass): crossover from the Heritage Dwg. 7B:
  in series, 50 µF across the 10" (5 Ω) and the P-8721 coil across the 8", 1st order at ~640 Hz
  (the coil has no printed value; 2 mH, the value that gives the same 640 Hz with the 8 Ω 8" of the
  main 12" + 8" pair, which uses the same parts). Until 2026-12-06 it was an LR4 at 200 Hz, my
  guess. Speeds and start-up from the Leslie 16 / Fender Vibratone (no data on the 10L-2S, the
  Festival's unit): ~40 and ~340 rpm, which the owner, after testing the plugin, raised to 360 rpm
  (6 Hz) for fast and ~42 rpm for slow, in the same proportion; braking from fast to slow takes 6-8 s
  as on the Leslie 16 (2.5 s time constant), and acceleration from slow to fast settles in ~1.5 s
  (0.5 s time constant, owner's request). STOP (owner's request, 2026-12-11): Leslie Trem became a
  three-position rocker, SLOW / STOP / FAST, the middle one with both motors off. The drum coasts
  as from fast to slow (2.5 s time constant) until it turns no faster than the slow motor, then runs
  out its last turn (at least a quarter of one) at an even deceleration that leaves the window
  facing the grille, the brightest and fullest place (my choice: a drum stopping wherever it happens
  to be would give each stop another tone). From slow it rests in 0.7-3.5 s, from fast in about
  6-9 s; speed and angle never jump. Values: 0 Slow and 1 Fast as before, Stop added as 2, so old
  projects and presets open as they were; the host sees them in the rocker's order (normalized 0,
  0.5, 1), so automation recorded with Off/On still means slow/fast. Radius 16 cm (Doppler of about ±30 cents on fast);
  microphones 75 cm from the axis, in the near field: level and Doppler follow the real distance to
  the window (like setBfree's whirl, after Smith et al., DAFx-02), so each pass by the grille is a
  short swell and the way round the back a long dip; directivity (-1.9 dB and a low-pass from 6 kHz
  to 1.2 kHz as the rotor's mouth turns away; the owner found -6 dB weak and -18 dB overdone, as it
  hid the Doppler); the console as a box with a single outlet, the side grille: besides the direct
  sound, four paths off walls (back, front panel, inner partition, floor/top), each from another
  direction, with its own Doppler, delay (0.7-2.9 ms) and darker the farther it is, which gives the
  moving comb/chorus (the owner found the Leslie "lifeless" with a single reflection); imperfect
  motors: the drum turns ±1.5% faster on one side of the turn (imbalance) and the speed wobbles
  ±1.2% a few times per second (always the same sequence, so the result is repeatable); and two
  microphones at almost the same angle (±10°), both at the slatted grille on the side of the
  console, the only place where the rotor can be heard (owner's photo): the rotation is mostly a
  pulsing of volume and timbre, with little stereo movement.
- Four built-in Leslies (owner, 2026-12-28 and 30), named by the labels of the real units (`Speakers::Unit`). The one above is the
  10L-2S and keeps its choice of cones. The panel's MODE field sets two things: `leslie_ext` (Internal, Stereo, Line; Stereo was
  called External, and still is in places here) and, on Internal, the unit, which the saved speaker's name holds, so there is
  no new parameter and old projects open as they were.
  - 17L-2S, the Lincolnwood SSO-25's: the same rotor. Its label (owner's photo) speaks of a rotor held at the front and the back and
    of the belt bringing it "up to full speed in about 5 seconds": time constant 5/3 s. Slowing down is not on the label: the
    10L-2S's. The 10" speaker is what the owner found in it; its maker is unknown. The cone is the
    owner's own impulse response, made for this unit ("10j.wav", 2026-12-30; `Lincolnwood10IR.h`), in its own drum. Against
    the Jensen ideal, rotor stopped: +2.8 dB at 60 Hz and -8.1 dB at 4 kHz. The stationary speaker is a 12", as the
    Festival's manuals pair with a 10" Leslie (Jensen P12Q: 90 Hz, Q 1.5, estimated in an open back). Crossover as the 10L-2S's.
  - 14L-2S, the Lincolnwood Deluxe TSO-25's: `Rotosonic.h`. Its label gives about 7 s from fast to slow or slow to fast: time
    constant 7/3 s both ways (it was an estimate, 1.3 and 3.5 s). Since 2027-01-01 the whole sound turns (owner). Until then it
    had the 10L-2S's crossover, which left most of the sound below 640 Hz on a speaker that stood still, with a hole of 12 dB
    near 280 Hz with the drum stopped. The TSO-25's own drawings were not found; the H25R-1, an organ of the same years with a turning
    6x9", sends its Leslie amplifier straight to it (Dwg. 10), and its two 12" have an amplifier of their own with the pedal and the
    bottom of the manuals, through 47K - .056 - 47K - .056 - 47K (Dwg. 8; about 40 Hz, 18 dB down at 200 Hz). The pedal plays those
    still speakers only, through a third amplifier (`LowreyEngine::setStillPedal`). The 12"'s gain, polarity and resonance (60 Hz)
    are estimates.
  - The foam rotor of the 10L-2S (with its own speaker, Jensen ideal) and of the 17L-2S is computed from its shape since
    2026-12-30 (`FoamRotor.h`). Sources: the Leslie 16, same kind and 10" speaker, has a 15" drum; US patent 3,315,760 (1967) shows
    such a drum "in true scale" and gives the material, moulded polystyrene. From them: a mouth 0.466 of the diameter wide,
    0.4 tall, 0.65 of it from speaker to mouth; the 8" unit's drum is taken as 12". The turn is the sum of `Rotosonic.h` (a strip in a
    rigid cylinder) with these sizes, plus the little that goes through the foam (mass law, 22 kg/m3). The channel is a pipe
    that loads the cone (moving masses estimated, 10 and 17 g) and resonates at about 425 Hz (12") and 345 Hz (15"), +9 dB; it is folded into the
    impulse responses. Facing away the drum alone loses 7 to 9 dB at 250 Hz and over 30 dB at 3 kHz; the console's walls fill in
    part of it. No measurement of such a drum was found to check against. The 10L-2S's other cones keep the drum drawn by ear described
    below, bit for bit, because their curves were matched to it.
  - 102/103, Electro Music's Multi-Rank Speaker System: `MultiRank.h`, from its owner's manual, which has both schematics. The
    heart is the Space Generator (V1 to V4, C15 to C29). A 12AU7 splitter gives the signal and its opposite; four RC branches of
    166K, 1M and 500K take both, with 600, 100 and 200 pF or 2700, 450 and 900 pF. Solved from the printed values, each branch is an
    all-pass of gain 1/3 and the two kinds stay 90 +- 5 degrees apart from 200 Hz to 3 kHz (65 degrees at 80 Hz, 78 at 5 kHz). A
    turning capacitor picks the four up in a circle: a single-sideband frequency shift by its turns per second, not a vibrato. In
    the tests 440 Hz comes out as one line, the opposite side 34 dB down. The filters are second-order sections made
    from the circuit; everything is linear, so there is no oversampling. The 12AU7s' distortion is left out.
    - Which speakers sound with the tremolo and the celeste on or off follows the manual's table, and the upper drum takes
      the 15 s of its belt adjustment. The other drums never stop: relays switch them.
    - Estimated: the capacitors' speeds, 0.89 and 0.62 of the lower drum's, from the pulleys in the parts drawing (which may not
      be to scale), with +-20% for the eccentric one; that the shift goes up; the shape of the moving plate; the cones, drums and
      microphones; the balance between the channels, which the manual leaves to the volume controls.
    - The 102 hears the Leslie amplifier and the 103 the Main; with all STEREO rockers on Both the two get the same sound, at half each.
      Left out: the 102's own Space Generator (pedal and piano) and the 103's separate C and C# halves.
    - New parameter `leslie_celeste` (On by default), after every other one; it does nothing on the other units, which are bit for
      bit as before.
- The speakers of the 10L-2S (Internal only). Rotor: Jensen C8R 8" (published on-axis
  data, IEC baffle: fs 125 Hz, Qts 1.86, range 80 Hz to 8 kHz). The cone fires into the rotating
  drum (as in a Leslie 16) and the slanted deflector turns the beam from the axis to the window; so
  what rotates is the beam, and the microphone never hears the cone head-on: resonant cut at
  125 Hz, the cone's presence does not reach the microphone: the drum's foam absorbs it (-3 dB near
  2.8 kHz) and the treble falls from ~4 kHz (2 poles at 4.2 kHz, plus one at 5.5 kHz; the owner
  found the 8" too open for a speaker inside a rotor), drum cavity at ~700 Hz, the cone loaded by
  the closed drum (+1.5 dB near 420 Hz, a little "boxy"), and with the window turned away only the
  cone's side radiation (an 8" cone is already directional above ~660 Hz), dark (1.2 kHz).
  Stationary 10" speaker (P-6807, 5 Ω; the drawing does not give the maker; it used to be a 12"
  Jensen P12Q), in the open-back console: 2-pole resonant cut at ~100 Hz with Q 1.2 (my estimate;
  the low C of the pedals, 32.7 Hz, comes out about 19 dB lower, and the pedal bass is heard through
  its harmonics) and the cone's limit at 4 kHz. These are my curves from that data, not measurements
  of a Festival.
- The Ensemble's circuit (owner, 2027-01-02; `ensemble_circuit`, a field beside its rockers, with any organ): the H25-4's by default, or the MX-1's three-channel chorus,
  whose parts and clock range its service manual prints (Dwg. 11 and 30; `EnsembleBBD.h`): 2.7 to 4.7 ms. With it the flutes go through the MX-1's two-channel chorus as well,
  at its slow speed, as its Flute Chorus tab does (`StereophazeMX1::copies`); how loud that one is beside the other is set by ear (`kFlutePair`). Celeste stops the fast clock of
  the first and slows the second from 0.72 to 0.46 Hz. The H25-4's is bit for bit what it was. A change while it sounds fades the one out before the other comes in.
- The Ensemble's speakers (Internal only; owner, 2026-12-23: with the built-in Leslie a sound can only
  leave by the Leslie or by the stationary speakers). The H25-4 plays its three outputs through the Main
  amplifier's speakers and two 6x9" ones of the chorus amplifiers. No response of the 6x9" is
  published, so here each side has the Main's stationary speakers (`CtsStationaryIR.h`), at the same
  level and delay as the Main amplifier's. Before, the copies were added after the Leslie as they
  were, brighter than the organ: with a String 8' the part above 4 kHz rose 8 dB with the Ensemble
  on, against 4 dB now. The stationary speakers also forget what was ringing in them when the rocker
  leaves Internal: a trace of it used to come back on returning.
- Power amplifier and external output: per the service manual (pp. 321-322, items II.A and III.B),
  the Leslie signal goes through the Leslie amplifier (12AX7 + a push-pull pair of 7591s) and only
  then, already at the transformer output, reaches Sw. 6, which chooses between the built-in speaker
  and pin 6 of socket 18 of the external cabinet. So the amplifier's saturation also applies in
  External, as in the plugin. DRIVE (0 to +24 dB, global parameter, not in presets) pushes this
  amplifier: the input rises with Drive and drops half of it right after the pre-amp (the power
  tubes get half), so the clean sound gets louder and the peaks flatten.
- The power amplifier (`Source/tube/TubeStages.h`, formerly `Source/dsp/PowerAmp.h`, since 0.8.0;
  before that a generic tanh): push-pull pair of 7591s, -19 V bias (manual) and cutoff near -33 V
  (7591 with ~390 V on the plate), each tube's current as the 3/2 power of the grid, the grid does
  not go above 0 V (that is where it saturates), ~20 dB of negative feedback from the transformer
  secondary (the amount is not printed; computed from the Heritage Dwg. 7A: 18K with 82 pF from the
  secondary straight to the unbypassed cathode of the 12AX7, 220K plate, cathodyne, 7591s driven to
  full power with roughly the bias voltage: loop gain ~10. Until 2026-12-06 it was 12 dB, my guess)
  solved exactly in a table, and sag of the voltage doubler's B+ (up to 8%, falls in 10 ms and
  recovers in 200 ms). Gain 1 for small signals and the same ceiling as the old tanh. Difference
  from the previous version: soft registrations almost the same (difference at -45 dB); full
  registrations stay cleaner up to near the ceiling and about 1 dB louder, and the clipping at the
  ceiling is harder.
- Smoother, more faithful saturation (2026-12-08, the owner found the Drive harsh: "it quickly
  picks up those high harmonics that crack the sound"). Causes, measured with a sine: (1) with
  20 dB of feedback and the grid current knee at 80% of the bias, the amplifier stayed clean up to
  the ceiling and then went flat, a hard clip (from Drive +3 to +6 dB the 9th harmonic jumped from
  -89 to -40 dB); (2) without oversampling, harmonics above 24 kHz folded back as tones that are not
  harmonics of the note (Drive +24 on a 2 kHz note: -20 dB of the signal was aliasing). Now:
  - grid current starts loading the cathodyne at 30% of the bias and clamps gradually (high output
    impedance of the cathodyne, grid through a capacitor and grid resistor);
  - 7591 cutoff at ~-24 V (it was -33 V, a guess without a datasheet): from the datasheet (class A1:
    screen 300 V, grid -10 V, 60 mA, 10 mA/V, mu 16.8) and the 3/2 law, the cutoff is 9 V below
    -10 V with 300 V on the screen, ~-24 V with the Lowrey's ~390-415 V. With -19 V of bias it is
    class AB close to B: a little crossover distortion, which the feedback nearly erases (THD -57 dB
    at 0.2);
  - Drive is gain at the grid of the manuals' pre-amps (V72A/V77A, ½ 12AX7 each, 100K plate, no
    local feedback: Festival p. 318, type in the Heritage Dwg. 7A, V53A/V59A). They are the only
    stages between the generator and the amplifier that can saturate: the V68 switching pre-amp has
    680K from plate to grid against 470K at the input (gain ~1.4, linear). One per manual, before the
    volume switches, as in the organ (since 2026-12-23; before, a single one on the sum of the
    manuals, after the switches): at high Drive a chord on one manual no longer dirties or squashes
    the other (chord + solo, 888, intermodulation: -23 to -31 dB at +12 dB, -17 to -33 dB at +24),
    and a volume switch at Soft lowers the sound without cleaning it. With both amplifiers in use,
    each has its own pair. The pedals do not go through them (they enter the switching pre-amp), but rise with the Drive to keep the balance.
    Curve: tanh with a small offset (the grid current side harder: a little 2nd harmonic) and the
    coupling capacitor;
  - both nonlinear parts can run oversampled (default Off; 4x at 44.1/48 kHz = 2x at 88.2/96 kHz,
    order 10 Chebyshev). With 4x the aliasing drops to ~-80 dB.
  CPU (whole engine, full registration, 48 kHz): 6.3-6.5% of one core before, ~7.5% now.
  Full registrations already pass the ceiling at Drive 0 (the test chord is ~5 dB above), so with
  high Drive the wave stays almost square.
- The Leslie parameters come after all the others and the Leslie starts in External: earlier
  projects and presets open with the same sound (a parameter missing from the saved state goes back
  to its default).

- Voice chart of the manual (Dwg. 1, Fig. B): Trumpet, Oboe, Sax, Trombone 16', Cello, Strings,
  Clarinet and the Swell flutes follow the chart. On the Great, Melodia, Diapason, Viola, Cornet,
  Trombone, French Horn, Flute 4' and String 4' follow it (some tabs only switch certain key groups,
  like Trombone 8': groups 1–5 with the 8' at 850 and the 4' at 600, groups 6–7 only with the 8' at
  1200), and so do Clarinet (8' at 1200), English Horn and Vox Humana. Those two have the same row in
  the chart (4' and 8' at 1700), so they sound the same. All gains are still
  by ear. Editable table: "Lowrey Tab Voicing".
- "Vib S-H" on the effect tabs was read as vibrato Slow + Heavy. When the panel's sustain and an
  effect's sustain are on together, the longer one wins.
- The bank now has 65 tones, like the real generator, so the foldback lands on F.
- The Quint's foldback in the treble is a simple repeat (A#6..C7 play A#5..C6), as in the manual's
  notes. For the same three keys on Tone Color the manual disagrees with itself: the chart (drawing 1)
  prints 3400, while drawings 3 and 5A leave them on the collector of the 4800 coil. The chart is used.
- AOC follows drawing 4 of the manual (Automatic Orchestra) and the text of the DSO/DSL manual: the
  Great keys C1..C4 form the chord; each held Swell key between C3 and C6 gets the chord notes that
  lie 3 to 11 semitones below it (points F2..A5), through the 8'-4'-2' system. The same note and the
  two just below the melody are left out. Soft 330 V, Full 430 V. (Manual's note names.)
  - The field beside the rocker brings the MX-1's other two AOC tabs to every organ (owner, 2027-01-02; `aoc_open`, `aoc_plays`). Open (its Open Harmony: circuit text
    "AOC data" and the checkout chart on p. 93): the chord notes 6 to 11 and 13 to 17 semitones below, so each sounds once and those within five of the melody go an
    octave lower. Played by the tabs, by the Symphonizers that are on the Swell (its AOC Symphonic), or by both; with the SYMPH key off, the tabs.
  - The MX-1 has no contact bars, so with that organ the melody may be anywhere on the Swell. On the other two, Open also reaches under F2, where they have no bar.
- Accomp 8' is the level of the Great's 8' voices (`gr_accomp_level`, Soft / Med., default Med.), not a voice.
  On the Lincolnwood / Festival (Dwg. 5B) it loads each 8' group of the lower manual to ground, with 47K up
  (SOFT) or 150K down (MED.); Solo 8' takes the load off, so with it down Accomp does nothing. It has no row in
  the voice chart. The Heritage (Dwg. 5C), DSA (Dwg. 5) and T2 (Dwg. 4B) print SOFT / FULL; the GAK25H has two
  tabs, Med and Full; the T1 has none. Med. is the level the voices always had here; Soft is 4 dB below:
  with the generator's 1M per key (drawing 2A) the network gives 3.5 to 4.9 dB on the flutes. Until Dec. 23, 2026 it
  was a voice made by ear, with Off / Soft / Med.: that parameter (`gr_accomp8`) stays, off the panel, so older
  projects and presets sound as they did, until the tab is clicked.
- Pedal Soft/Med./Full is a three-position selector.
- The Festival has no registration memories: neither the manual nor the photos show any preset
  piston. The preset selector on the wood is an addition of the plugin and follows the model of most plugins:
  - It shows the current preset's name, with `*` when a tab changed after loading or saving, and the
    split point while the keyboard is split.
  - ◄ and ► go to the previous or next preset (also the keyboard arrows), in the same order as
    the list: factory presets without a submenu (the first 8 and Lucy in the Sky), then each submenu in
    menu order, then the user presets. The list wraps around. (Until 2026-12-10 the arrows followed
    the preset number, and Lucy in the Sky only came after the last book.) The preset number for the
    host and Program Change did not change.
  - The plugin opens on Init: on the Swell Flute 16', Flute 8', Piccolo 2', Quint 5 1/3' and Tone
    Color; on the Great Melodia 8' and Flute 4'; Swell Volume and Great Volume Full, Organ Volume
    Solo and Brilliance Full. Everything else is off.
  - A click on the name opens the list: Init, the factory presets (the book ones and
    the extras in submenus), the user presets (each subfolder becomes a submenu),
    Delete (moves to the trash) and Open Presets Folder. SAVE and LOAD stand beside it on the wood.
  - SAVE never chooses where to save on its own: it always opens the system's save dialog, in front
    of the plugin window, starting in the folder of the current user preset (with its name) or in
    the presets folder (with the preset's name). It only saves where the user confirms there, and
    shows the full path in a balloon under the name. The presets folder is only created when the
    user saves (if they cancel and it was left empty, it is deleted) or asks for Open Presets
    Folder. Reason: in Cubase 15 (macOS) the save dialog opened behind the plugin and in Cubase's
    Auto Saves folder, because YUP gave the panel no folder when the suggested file did not exist
    yet. `cmake/sso25_file_chooser.cmake` fixes YUP's FileChooser (Mac, Windows and Linux): it opens
    in the requested folder, with the name filled in, above the host's windows (Mac: modal panel
    level; Windows: owner = active window, default .fxp extension for the overwrite warning).
    LOAD opens a file from any folder.
  - The files are .fxp (VST 2 program, type `FPCh`), in the `Documents/Lowrey Festival/Presets`
    folder (the folder kept the plugin's old name so presets already saved are not lost). The data
    chunk is readable XML with one `PARAM` per tab. The plugin also reads .fxp of type `FxCk` (one
    value per parameter) and refuses presets from other plugins and banks (.fxb).
  - A preset stores the registration: every tab, rocker and the pedal volume, plus the tubes and
    the MIDI layout (since 0.8.1). Glide, expression, master, Drive, tuning and MIDI Learn are left
    out (they belong to the project).
  - The factory presets are the DAW's program list. The DAW project stores which preset is in use
    and whether it was changed.
  - The first 8 (Flutes to Chimes) are my suggestions, they do not come from Lowrey.
  - There are 108, and 12 of my own suggestions are left out of the menu and the arrows, because they repeated
    another preset or imitated a synthesizer with the organ's tabs (Full Solo, Guitar, Chimes, Ukulele Strum, Hawaiian
    Vibes, Moonlight Reeds, Chorus Flutes, Full Orchestra, Eighth Gate Saw, Chime Ostinato, Ambient String Wash and
    Square Lead). They keep their numbers and still load: projects, the DAW's program list and Program Changes
    count on them.
  - The next 29 come from the book "Fun with the Lowrey Organ" (Barron Smith, Pointer System, around
    1960):
    - submenu "Fun with the Lowrey Organ": the book's 23 featured voices (Clarinet, Flute, String,
      Trombone, Trumpet, Cello, Diapason, Saxophone, Oboe, French Horn, Music Box, Guitar,
      Harpsichord, Accordion, Chimes, Celesta, Banjo, Orchestra Bells, Singing Strings, Harp,
      Theatre Organ, Oriental, Calliope);
    - submenu "Additional Special Effects": Steel Guitar, Gypsy Cymbalum, Marimba, Oriental Bells,
      Piano Effect and Echo Chamber.
  - The book gives each registration for three older models (Holiday, Heritage, Lincolnwood). I used
    the Lincolnwood column, the Festival's predecessor, with almost the same tabs; the Heritage one
    only where the Lincolnwood asks for a tab the Festival doesn't have (Diapason and Orchestra
    Bells). Substitutions: lower-manual Geigen 8' becomes Diapason 8' (the Heritage uses Diapason in
    the same places), lower String 8' becomes Viola 8', Pedal 16'/8' becomes Bourdon 16'/String
    Bass 8', Organ Volume Full becomes Solo, 8'-4' Upper to Lower becomes Swell to Great. Staccato
    (on Calliope) does not exist on the Festival and was left out. The book also asks for a way of
    playing: Calliope with GLIDE held the whole song, Music Box and Chimes an octave up, Diapason and
    French Horn with both hands on the lower manual.
  - David Carr Glover's course (Book One) only has beginner combinations (Solo 8' with Clarinet,
    Trumpet or Flute; Melodia, Trombone or French Horn below), which the book above already covers,
    so none became a preset.
  - The next 8 are mine again, in the spirit of the songbooks of the era (Mark Laub's, including the
    Hawaiian one, are not on the internet, so nothing here comes from them). Each one uses a Festival
    feature the book presets don't use:
    - submenu "Hawaiian": Hawaiian Steel (Glide Auto: press GLIDE as the note starts and it slides up
      to pitch), Ukulele Strum (fast Swell Trem, no pitch vibrato, like strumming) and Hawaiian Vibes
      (Vibra-Harp with Flute 4');
    - submenu "Home Organ Styles": Moonlight Reeds (AOC: clarinet ahead of the saxes, with the
      left-hand chord), Musette (Accordion with fast, light vibrato), Flute, Delayed Vibrato (Glide
      Vibrato + Auto: press GLIDE with the note, it starts straight and the vibrato comes after),
      Bagpipes (hold an A and E drone below and on the pedals) and Full Organ (everything full, with
      the volume tabs at maximum).
    - GLIDE is the panel button or CC 64 (the MIDI keyboard's sustain pedal).
  - The next 8 come from "Sing Along with Mitch at the Lowrey Organ" (Remick Music, 1961; arrangements
    by Jimmy Carroll, registrations by Mark Laub), submenu "Sing Along with Mitch". Each song has a
    FESTIVAL-CORONATION column, so these are Laub's own registrations for this organ, tab by tab:
    Carolina in the Morning, Till We Meet Again, Pretty Baby, If You Were the Only Girl, Don't Fence
    Me In, Sweet Adeline, My Buddy and When Irish Eyes Are Smiling.
    - The column also mentions three tabs only the Coronation has (Geigen 8' on the Swell, Twelfth
      2-2/3' and Swell to Pedal); Festival owners skip those, and so do the presets.
    - The pedal's "Sustain on Medium/Long" is the Festival's own Pedal Sust. rocker; My Buddy's
      "Sustain on Full" was read as Long.
    - Of the 12 songs, 4 repeat another registration, the same or nearly, and were left out: Let the
      Rest of the World Go By (same as Till We Meet Again), By the Light of the Silvery Moon and
      There's a Long, Long Trail (nearly If You Were the Only Girl), She Wore a Yellow Ribbon (nearly
      Sweet Adeline).
  - The next 4 come from "Music of Hawaii for Lowrey Organs" (Boston Music Co., 1961), submenu
    "Music of Hawaii", also from the Lincolnwood-Festival-Coronation column: Hawaiian Guitar (the
    basic registration the book gives for every song: Guitar on the Swell, Swell Volume Full) and the
    three other Hawaiian combinations on page V (Hawaiian Guitar & Strings, Hawaiian Flutes,
    Hawaiian Guitar 4').
  - The next 6 come from two books with Holiday, Heritage and Lincolnwood columns (photos of pages),
    read from the Lincolnwood column with the same substitutions as "Fun with the Lowrey Organ":
    - submenu "Melody Masterpieces" (arrangements by Mark Laub, Elkan-Vogel, 1959): Melodie
      (Tchaikovsky), Polonaise (Chopin) and Clair de Lune (Debussy);
    - submenu "Famous Song Hits" (Famous Song Hits for the Lowrey Organ, Album One): Cocktails for
      Two, To Each His Own and Out of Nowhere.
    - Of the 16 pages, 10 repeat a preset that already exists, the same or nearly, and were left out:
      Theme from Unfinished Symphony (strings, like Singing Strings), Polovetzian Dances (Flute 16'
      and 4', like Out of Nowhere), Blue Hawaii (Guitar, like Guitar (Aloha Oe) and Hawaiian Guitar),
      June in January (Solo 8' and Flute 8' on top, like Clair de Lune), Penthouse Serenade (nearly
      Cocktails for Two), I Wish I Didn't Love You So (Trombone 16', like Trombone), One Dozen Roses
      (like Orchestra Bells), Tangerine (nearly Trumpet), Beyond the Blue Horizon (To Each His Own
      without the lower manual) and Twilight on the Trail (the same Swell as Banjo).
  - All presets that come from books (Fun with the Lowrey Organ, Additional Special Effects, Sing
    Along with Mitch, Music of Hawaii, Melody Masterpieces, Famous Song Hits) play through the
    built-in Leslie on slow (Leslie Int., Leslie Trem Off), owner's request (2026-12-05). The first 8
    and mine (Hawaiian, Home Organ Styles) stay as they were.
  - The next one, "Lucy in the Sky", sits with the first 8 in BROWSE (owner's request, 2026-12-05);
    it goes at the end of the list so the others keep their numbers. The intro was played by Paul
    McCartney on a Lowrey DSO Heritage Deluxe; according to Andy Babiuk (Beatles Gear), with the
    harpsichord, vibraharp, guitar and "music box" voices together (Mal Evans and Neil Aspinall
    speak of a sound "like a celeste"). Owner's registration (2026-12-06): of the effects only
    Harpsichord and Music Box, plus Piccolo 2' and fast, light vibrato; on the lower manual Viola 8',
    Trombone 8', English Horn 8' and Accomp on Med. (the default). A soft Bourdon 16' on the pedals is my choice;
    the Leslie is off (External), owner's request.
  - The last 11 (submenu "Harry Stoneham", owner's request, 2026-12-10) are presets a friend of the
    owner made in SSO-25, in the style of the English organist Harry Stoneham, and saved as .fxp:
    Call me, Fly me to the Moon, Hangover Square, Here, there & everywhere, Hey Jude, Hold Fire,
    Lonesome Road, Michaels Theme, Move In, Norwegian Wood and What Now, My love, all with " HS" in
    the name. Copied tab by tab from the files; since they store neither tubes nor MIDI layout, they
    play with 12AX7/7591 and leave the layout alone.

## MIDI

- Default layout: channel 1 = Swell, channel 2 = Great, channel 3 = Pedal. Notes 36..96 = the 61
  keys; pedal: note 36 = low C (sounds 32.7 Hz at 16').
- Alternative layout ("MIDI Layout" parameter): one channel, below C2 goes to the pedal, C2..B3 to
  the Great, from C4 up to the Swell.
- CC 11 = expression, CC 64 = Glide switch, CC 121 resets both, CC 120/123 release all notes.
  Program Change n = preset n of the list (0..74 = factory, 75 and up = user presets).
- **MIDI Learn**: right click on a tab, a rocker, GLIDE, DRIVE, EXPRESSION or MASTER, then
  "MIDI Learn" and move a control or press a key. Any CC (0..119) or note works, on any channel; the
  display shows what was linked. A learned control takes over from the default use (a learned CC 11
  stops being expression; a learned note stops playing).
  - Switch mode (default for CCs): 64 and up turns on, below turns off; on selectors and volumes the
    CC picks the value. Toggle mode (default for notes, good for pedals and pads): each hit flips the
    tab or moves to the next position. Each control's mode changes in the same menu.
  - A learned control tells the DAW (as if the on-screen control had been moved): it shows the new
    value and can record it as automation. While it moves, and for 300 ms after, the DAW does not send
    its own value over it. (On Linux this only happens with the plugin window open: without it YUP
    does not run the message thread in CLAP; the same goes for Program Change.)
  - Learned controls are saved in the DAW project. Right click on the panel (outside the tabs) lists
    them all, forgets one or all, and switches the channel layout.
  - In the same menu, Sound > Amp oversampling (owner, 2026-12-08): Off (default since 2026-12-08),
    2x, 4x, 8x, 16x for both tube stages (manuals' pre-amp and 7591), at 44.1/48 kHz (at 96 kHz
    half, never less than 1x). It is not a parameter and is not in presets: since 0.8.1 it is a
    setting of the computer, the same in every project. Switching with audio running crossfades the
    two versions in 10 ms (no click, no allocation). CPU of the stages alone, 48 kHz, one core:
    Off ~0.2%, 2x ~0.7%, 4x ~1.3%, 8x ~2.2%, 16x ~4.5%. Aliasing below 16 kHz on a 3.5 kHz note with
    high Drive: -34, -45, -65, -92, -100 dB.
- VST3: DAWs (FL Studio, Cubase, Live...) do not send CCs to a VST3 plugin, only to parameters it
  points out (IMidiMapping). Since 1.1.x each CC of each channel has a hidden parameter, as JUCE did
  in 1.0.0 (same IDs), which turns back into MIDI in the plugin (cmake/sso25_vst3_midi_cc.inl,
  applied to YUP's wrapper by CMakeLists.txt). In CLAP, MIDI arrives directly.
- DAW bypass: the organ goes silent but keeps reading MIDI, so a key released during bypass does not
  get stuck when bypass is turned off. The `Vst3Host <module> midi` test checks all of this.
- In the DAW: parameters come in groups (Swell, Special Effects, Great, Vibrato - Glide, Controls,
  Pedal, Global), and the rockers show their own names as values (Light/Heavy, Slow/Stop/Fast...). In
  VST3 DAWs that offer it (Cubase, Studio One, Reaper and others), right click also shows the DAW's
  own menu for the parameter (automation etc.), and the DAW knows which parameter is under the mouse.
- What the DAW is told, beyond YUP's own wrappers: that the organ wants the tempo and the position (VST3); how
  long it goes on sounding, 5 s for the organ and up to 45 s with the longest string sustain (a DAW may stop
  calling a plugin after that); that the project changed when a menu, a learned controller or a saved preset
  changed it; which program list a Program Change means. Keys the panel does not use, the space bar first, go
  to the DAW. Each has a host in `Vst3Zoo` or `ClapZoo` (`list` names them all) that failed before.

## Panel (live use)

- Tabs respond on click (not on release). Click a tab and drag over its neighbours: they all take
  the same position as the first (switches several on or off at once).
- Keyboard, with the plugin window focused: the left and right arrows change preset, Ctrl/Cmd + and
  - change the size. Some DAWs keep the keyboard for themselves.
  In the Standalone app the panel has the keyboard from the start, and the letters A W S E D... play the
  Swell; `tests/standalone_keys_sound.sh` checks both.
- The Standalone app's sound device: none is saved until one is chosen in Settings, and until then the app follows
  the system's. Without a device it waits for one, and a device that stops by itself (the system's sound service
  restarted, the device taken by another program) is opened again within a few seconds
  (`cmake/sso25_standalone_sound.cmake`).
- The Standalone app's window has the shape of what is in it: the panel, plus a top bar and an on-screen keyboard whose
  heights do not change with the size. `tests/standalone_window_size.sh` opens and closes them and checks that the size
  stays. On the Mac `tests/mac_standalone_sound.sh` checks both of these, the keys and the sound devices.
- Size: drag the bottom right corner, or use the SIZE button (75% to 250%, or "Fit to screen"). The
  aspect ratio is fixed and the size is saved in the project.
- Double click on EXPRESSION goes back to maximum; on MASTER, to the default.
- DRIVE: from the amplifier as it is (0 dB, on the left) to heavy distortion (+24 dB). Double click
  goes back to 0 dB. Off in LINE.
- Right click (Ctrl-click on the Mac) on a tab or control opens MIDI Learn and the DAW menu, without
  moving the tab.
- Look: wood generated from noise (straight teak grain, pores) with wax: the top trim reflects the
  light and two windows, the edges and the bevel around the panels also catch shine and the pores
  stay matte. The black metal panels have a satin finish: the window becomes a wide, even
  blue-grey sheen, dark at the left end and fainter on the right, showing the paint's fine texture;
  and screws. Plastic tabs that tilt when on, lettering in Liberation Sans, cut to the alphabets it uses (OFL licence,
  `Resources/fonts/OFL.txt`). The rocker tabs (Vibrato - Glide and Controls, with LESLIE on the
  left, like the console's STEREO row) are the same thin, glossy tablet as the tabs, only shorter
  and hinged in the middle: one end is always pressed in, narrower and in shadow, and the other sticks
  out and shows the plastic's edge.

## Building

Since 1.1.0 the plugin uses [YUP](https://github.com/kunitoki/yup) (before it was JUCE 8). The
interface is drawn by the GPU (Direct3D on Windows, Metal on the Mac, OpenGL on Linux).

```
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release   # clones YUP at the commit pinned in CMakeLists.txt
# or: cmake -B build -DYUP_DIR=/path/to/yup
cmake --build build --target sso25_vst3_plugin sso25_clap_plugin
```
There are also `sso25_standalone_plugin` and `sso25_au_plugin` (Mac), which go in the release
package, and `sso25_lv2_plugin` (Linux), which doesn't. On Linux you need: ninja-build
libasound2-dev libjack-jackd2-dev libcurl4-openssl-dev libfreetype6-dev libx11-dev libxcomposite-dev
libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev libxfixes-dev
libxss-dev libxtst-dev libxkbcommon-dev libglu1-mesa-dev libegl1-mesa-dev mesa-common-dev; and
`-DSDL_KMSDRM=OFF` when configuring.

CMake changes the downloaded YUP code in a few places, all from `cmake/sso25_yup_patches.cmake`
(each patch checks the exact code it replaces and stops the configure if YUP changed). Among them:
- the VST3 class IDs become those of 1.0.0 (JUCE, manufacturer Lwry, plugin Lfst), and the parameter
  numbers are the ones JUCE gave (hash of the ID). State saved by 1.0.0 is read. So a project made
  with 1.0.0 opens with this version, with automation on the same controls. The CLAP id is still
  `com.derickgtwk.sso25`.
- the numbers of the DAW's Bypass and (VST3) Program controls are fixed at 107 and 108, as in 0.8.4.9. YUP
  numbers them after the plugin's own parameters, so they moved with every parameter added. In the VST3
  they also keep their places in the list (after the first 107 parameters), which is what Ardour's
  projects hold.
- on Windows, compiled Direct3D shaders are cached (`cmake/rive_d3d_shader_cache.inl`, in
  `%LOCALAPPDATA%\SSO-25\ShaderCache`), so they are not compiled again every time the DAW loads the
  plugin.
- on Windows 7, the plugin window draws without DXGI 1.2 (`cmake/sso25_d3d_swapchain.inl`), and the shader
  compiler is loaded only when a window opens. Microsoft's C++ library asks for one function newer than
  Windows 7, `CreateFile2`; `Source/Windows7.cpp` stands in for it. `tests/windows7_imports_check.py`
  fails the build when a file asks for anything else Windows 7 lacks.

Tests:
- `EngineTest` (offline, no framework): tuning, octave locking, foldback and cost at full polyphony,
  and it renders demo WAVs: `cmake --build build --target EngineTest && ./build/EngineTest .`
- `Vst3Host` and `ClapHost`: load the packaged plugin like a DAW and run one mode at a time (`params`,
  `load`, `play`, `state`, `stress`, `hostfuzz` and others); on Windows `Vst3Host` also opens and closes the
  window 12 times with held notes (`editor`), measures the shaders and tests the Size menu (`resize`).
- `Vst3Zoo`, `ClapZoo` and, on the Mac, `AuZoo`: generated DAWs that overlap their calls, threads and windows
  as real ones do, some of them wrongly on purpose; each prints PASS or FAIL.
- `tests/mac_hosts.sh` runs them all on the Mac, with the projects of older releases: in every pull request
  on Intel, and in the Mac environment test (`mac-env.yml`) on every macOS, natively and under Rosetta.

## Files

- `Source/dsp/ToneGenerator.h`: master oscillators (V1) and dividers, 65 tones.
- `Source/dsp/LowreyEngine.h`: foldback/DBLR map, keying, collectors, chassis, pedal, vibrato/glide,
  output.
- `Source/dsp/Voicing.h`: what each tab connects to what.
- `Source/dsp/FluteGroups.h`: key groups and flute filters, per footage.
- `Source/dsp/TabPaths.h`: the voice table turned into paths, each connection once.
- `Source/TabDefs.h`: every tab on the panel (parameter ids).
- `Source/PluginProcessor.*`: parameters, MIDI, presets (list, .fxp files).
- `Source/FxpFile.h`: reading and writing .fxp (VST 2 program).
- `Source/UserSettings.h`: what is kept per computer (the amplifier's oversampling), not in the project.
- `Source/PluginEditor.*`: GUI from sketch B v3 (tabs, presets, layout, size, shortcuts).
- The keys on the wooden rail (owner, 2027-01-01; `Piston::paintRail`): one black insert for each group, and what a key does shows on it: a lamp for a switch, an arrow for a menu, the
  name alone for an action. The organ is a white wall switch (`paintWall`), SSO-25, H25R or MX-1; presets and projects still say Lincolnwood. A new one takes its place in the `insert` list of the layout code.
- `Source/FactoryPresets.cpp`: the factory presets.
- `Source/Skin.*`: embedded fonts, waxed wood texture, satin metal, panels, screws, control drawing.
