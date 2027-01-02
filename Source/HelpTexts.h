#pragma once
// The help balloon of every control on the panel (owner, 2026-12-23: "every tab has one, short where the
// tab is simple, well explained where it is not"). One table, looked up by parameter ID; the ui_ entries are
// the buttons that drive no parameter, and controls whose meaning changes with another one's position.
//
// Rules: a plain voice gets one short sentence. A control that needs explaining says what you hear, how to
// play it, and what else it depends on. What came from another Lowrey says which. "Right-click: MIDI Learn"
// is never written here: the balloon prints it in small letters at its foot.
// The static_asserts at the end stop the build if a tab, rocker or synthesizer fader has no text.

#include "TabDefs.h"

namespace lowrey
{
struct HelpText { const char* id; const char* title; const char* body; };

inline constexpr HelpText kHelpTexts[] = {
    // ---------------------------------------------------------------- Swell
    { "sw_solo16",     "Solo 16'",      "Makes the Swell's 16' tabs louder (+8.5 dB). No sound of its own." },
    { "sw_flute16",    "Flute 16'",     "Deep, round flute, an octave below the keys." },
    { "sw_trombone16", "Trombone 16'",  "Dark brass, an octave below the keys." },
    { "sw_cello16",    "Cello 16'",     "Low bowed string, an octave below the keys." },
    { "sw_solo8",      "Solo 8'",       "Makes the Swell's 8' tabs louder (+5 dB). No sound of its own." },
    { "sw_flute8",     "Flute 8'",      "The basic organ flute, at the pitch of the keys." },
    { "sw_string8",    "String 8'",     "Bright string, with its octave mixed in." },
    { "sw_clarinet8",  "Clarinet 8'",   "Woody reed, at the pitch of the keys." },
    { "sw_trumpet8",   "Trumpet 8'",    "Bright brass." },
    { "sw_sax8",       "Saxophone 8'",  "Warm, full reed." },
    { "sw_oboe8",      "Oboe 8'",       "Thin, nasal reed." },
    { kParamKinura,    "Kinura 8'",     "Buzzy theatre organ reed, very thin. From the Lowrey GAK25H." },
    { "sw_solo4",      "Solo 4'",       "Makes the Swell's 4' tabs louder (+9 dB). No sound of its own." },
    { "sw_flute4",     "Flute 4'",      "Clear flute, an octave above the keys." },
    { "sw_string4",    "String 4'",     "Bright string, an octave above the keys." },
    { "sw_solo2",      "Solo 2'",       "Makes the Swell's 2' and 1' tabs louder (+4 dB). No sound of its own." },
    { "sw_piccolo2",   "Piccolo 2'",    "High flute, two octaves above the keys." },
    { "sw_solo513",    "Solo 5 1/3'-2 2/3'", "Makes Tone Color and the Swell's 5 1/3', 2 2/3', 1 3/5' and 1 1/3' tabs louder (+8.5 dB). No sound of its own." },
    { "sw_quint513",   "Quint 5 1/3'",  "A flute a fifth above the keys. Meant to be mixed with the other flutes, not played alone." },
    { "sw_tonecolor",  "Tone Color 5 1/3'-2 2/3'",
      "Works only while Quint 5 1/3' is down, and makes it brighter. From A#5 up it sounds an octave higher, a true 2 2/3'." },
    { kParamNazard,    "Nazard 2 2/3'",
      "A flute an octave and a fifth above the keys, the bright edge of a jazz registration. Unlike Tone Color, it sounds "
      "on its own. From the Lowrey GAK25H." },
    { kParamTibia135,  "Tierce 1 3/5'",
      "A high flute two octaves and a third above the keys. A little of it gives a theatre organ its colour: mix it with lower flutes. "
      "From the Lowrey H25R, where its top four keys are silent: so they are with Organ on H25R (right-click the wood)." },
    { kParamTibia1,    "Fife 1'",
      "The highest flute, three octaves above the keys: a silvery top for the other flutes. In the high keys it drops back an octave, "
      "as organs do; with Organ on H25R (right-click the wood) that starts higher up. From the Lowrey H25R." },

    { kParamTibia113,  "Larigot 1 1/3'",
      "A high flute two octaves and a fifth above the keys: a bright, whistling edge over the 8' and 4' flutes. The plugin's own, made as "
      "the high flutes beside it. In the high keys it drops back an octave, as organs do." },

    // ---------------------------------------------------------------- the drawbars (the Average Organist's panel)
    { "bar_16",  "Drawbar 16'",    "Flute 16', an octave below the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off. Each step is 3 dB." },
    { "bar_513", "Drawbar 5 1/3'", "Quint 5 1/3', a fifth above the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off. Tone Color needs it out." },
    { "bar_8",   "Drawbar 8'",     "Flute 8', at the pitch of the keys: the ground the others stand on. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },
    { "bar_4",   "Drawbar 4'",     "Flute 4', an octave above the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },
    { "bar_223", "Drawbar 2 2/3'", "Nazard 2 2/3', an octave and a fifth above the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },
    { "bar_2",   "Drawbar 2'",     "Piccolo 2', two octaves above the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },
    { "bar_135", "Drawbar 1 3/5'", "Tierce 1 3/5', two octaves and a third above the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },
    { "bar_113", "Drawbar 1 1/3'", "Larigot 1 1/3', two octaves and a fifth above the keys. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },
    { "bar_1",   "Drawbar 1'",     "Fife 1', three octaves above the keys, the highest. Pull it towards you to make it louder, from 1 to 8; pushed in it is off." },

    // ---------------------------------------------------------------- Special Effects
    { "fx_sust_long",   "Manual Sustain: Med. / Long",
      "How long the notes ring on: Med. about 0.7 seconds, Long about 2.4. It is the Sustain rocker's Med. and Long." },
    { "fx_sust_on",     "Manual Sustain: Off / Med. / Long",
      "The Swell's 8', 4' and 2' tabs ring on after you let go of the key, like a struck bell: Med. about 0.7 seconds, Long about 2.4." },
    { "fx_attack_slow", "Manual Attack: Normal / Slow", "Slow: the Swell's 8', 4' and 2' tabs start softly instead of at once." },
    { "fx_accordion",   "Accordion",    "Reedy accordion. Its notes start softly: it sets Manual Attack to Slow while it is down." },
    { "fx_harpsichord", "Harpsichord",  "Bright and wiry. Its notes ring on: it switches on the medium sustain while it is down." },
    { kParamPiano,      "Piano",
      "A simple electric piano made from the Swell's reeds and strings. Every key you press strikes the whole chord again, and it dies "
      "away in under three seconds. It switches on the long sustain while it is down. From the Lowrey H25R." },
    { "fx_vibraharp",   "Vibra-Harp",   "Mellow, like a vibraphone. While it is down it also switches on the long sustain and a slow, heavy vibrato." },
    { "fx_guitar",      "Guitar",       "Hawaiian guitar. While it is down it also switches on the long sustain and a slow, heavy vibrato." },
    { "fx_musicbox",    "Music Box",    "Small, high and tinkling. It switches on the long sustain while it is down." },
    { "fx_chimes",      "Chimes",
      "Church bells. From the fourth C to the top F each key also sounds three lower tones, which make the bell, so play one "
      "note at a time. It switches on the long sustain while it is down." },
    { kParamMarimbaRepeat, "Repeat: Off / Marimba / Repeat",
      "The notes you hold on the Swell strike again and again. Marimba: a chord splits in two halves that take turns, as on the "
      "Lowrey GAK25H; on the MX-1 the octave below joins in, so one key alternates with it. Repeat: all together, from each "
      "key press. Speed: the REPEAT fader under SPEED, or the DAW's tempo with SYNC." },
    { kParamPercussion, "Percussion: Off / Short / Long",
      "Each key you strike on the Swell rings and dies away, over a soft bass that stays, quickly on Short, slowly on Long. "
      "The rocker beside it can repeat the strikes. From the Lowrey GAK25H." },
    { kParamChiff, "Chiff: Off / On",
      "The little puff of air a pipe makes as it starts to speak, on every Swell note from the second F up. Best with flutes. "
      "With a Repeat on, it puffs at every strike. From the Lowrey H25R." },

    // ---------------------------------------------------------------- Great
    { kParamAccompLevel, "Accomp 8': Soft / Med.",
      "How loud the Great's 8' tabs are: up is Soft, down is Med. It has no sound of its own, and Solo 8' overrides it." },
    { "gr_solo8",        "Solo 8'",         "Makes the Great's 8' tabs louder, 4 dB above Accomp Med. No sound of its own." },
    { "gr_melodia8",     "Melodia 8'",      "Soft, round flute, at the pitch of the keys." },
    { "gr_diapason8",    "Diapason 8'",     "Full, solid church organ tone." },
    { "gr_viola8",       "Viola 8'",        "Bright string, with its octave mixed in." },
    { "gr_clarinet8",    "Clarinet 8'",     "Woody reed, at the pitch of the keys." },
    { "gr_cornet8",      "Cornet 8'",       "Bright, light brass." },
    { "gr_trombone8",    "Trombone 8'",     "Broad, dark brass." },
    { "gr_frenchhorn8",  "French Horn 8'",  "Soft, mellow brass." },
    { "gr_englishhorn8", "English Horn 8'", "Thin, nasal reed." },
    { "gr_voxhumana8",   "Vox Humana 8'",   "Soft reed that suggests a human voice. Try it with the vibrato." },
    { "gr_solo4",        "Solo 4'",         "Makes the Great's 4' tabs louder (+8 dB). No sound of its own." },
    { "gr_flute4",       "Flute 4'",        "Clear flute, an octave above the keys." },
    { "gr_string4",      "String 4'",       "Bright string, an octave above the keys." },
    { kParamGreatTibia223, "Nazard 2 2/3'",
      "A flute an octave and a fifth above the keys: it adds colour to the left hand's chords. Mix it with the 8' and 4' flutes. "
      "From the Lowrey H25R." },
    { kParamGreatTibia2, "Piccolo 2'",
      "A high, clear flute, two octaves above the keys. In the high keys it drops back an octave, as organs do. From the Lowrey H25R." },

    { kParamOctave,      "Octave 4'",
      "A fuller and brighter sound an octave above the keys, to crown the Diapason. From the Lowrey H25R." },
    { kParamClarinet16, "Clarinet 16'", "Hollow and woody, an octave below the keys. The Lowrey MX-1's own: it is there with the Organ on MX-1." },
    { kParamCornet16, "Cornet 16'", "Bright brass, an octave below the keys, with the two octaves above in it. The Lowrey MX-1's own: it is there with the Organ on MX-1." },
    { kParamSwellDiapason, "Diapason 8'", "The solid, plain sound of a church organ, now for the melody. From the Lowrey H25R." },
    { kParamXylophone,   "Xylophone",
      "Two flutes together, at the pitch of the keys and an octave above. Turn on Repeat, and each key you hold rolls like a xylophone. "
      "From the Lowrey H25R." },
    { kParamAccompSust,  "Great Sustain: Off / On",
      "The Great's tabs ring on after you let go of the keys, so the left hand's chords run into each other. From the Lowrey H25R." },

    // ---------------------------------------------------------------- Vibrato, chorus, ensemble
    { "vib_fast", "Tremolo and Vibrato speed", "Slow or Fast, for the Vibrato and for Swell Trem together." },
    { "vib_on",   "Vibrato: Off / Light / Heavy", "The pitch wavers, like a singer's. The rocker on its left sets the speed." },
    { kParamChorus, "Opto-Phase",
      "Two phasers swing at random against each other on both manuals, as if from two speakers. It is stronger with Leslie Trem on "
      "Fast. Its speed is the PHASE fader under SPEED. Moved by lamps and photocells; the Lowrey GAK25H calls it Multi-Channel Chorus." },
    { kParamEnsemble, "Ensemble: Off / Ensemble / Celeste",
      "Makes the organ wide and thick: three moving copies of the sound, at the left, centre and right, beside the dry organ. "
      "With the built-in Leslie they play speakers that stand still. "
      "Celeste keeps only the slow movement. The two rockers on its right choose which tabs go through it. From the Lowrey H25-4." },
    { kParamEnsembleCircuit, "Ensemble: whose circuit",
      "H25-4 is the chorus of that organ, with the deeper swing. MX-1 is the three-channel chorus of the Lowrey MX-1: calmer, and its flutes also go "
      "through a second, slow chorus that spreads them between left and right. It works with any organ, and Off / Ensemble / Celeste with either." },
    { kParamEnsTibia, "Ensemble on the flutes", "Sends the flutes of both manuals through the Ensemble. Does nothing while the Ensemble rocker is Off." },
    { kParamEnsReed,  "Ensemble on the reeds and strings",
      "Sends the reeds, strings and diapasons of both manuals through the Ensemble. Does nothing while the Ensemble rocker is Off." },

    // ---------------------------------------------------------------- Glide and AOC
    { "glide_vibrato", "Glide: Normal / Vibrato",
      "What the GLIDE button does. Normal: it bends the pitch down. Vibrato: the pitch stays where it is, and the vibrato and the "
      "Swell Trem stop while you hold it." },
    { "glide_auto", "Glide: Cont. / Auto",
      "How the pitch comes back. Cont. (continuous): it stays down until you let go of GLIDE. Auto: it comes back by itself in about a "
      "third of a second, even if you keep holding." },
    { kParamGlideWhole, "Glide Depth: Half / Whole",
      "How far GLIDE bends. Half: a semitone, as Lowrey made it. Whole: two semitones, the change Garth Hudson of The Band had made "
      "to his. Each note bends by a slightly different amount, as on the organ." },
    { "aoc_on", "Automatic Orchestra Control (AOC)",
      "Hold a chord on the Great and play a melody on the Swell: every melody key also sounds the notes of the chord just below it, so one "
      "finger plays full harmony. Needs an 8', 4' or 2' tab on the Swell. Soft or Full: how loud the added notes are." },
    { kParamAocOpen, "AOC: Harmony",
      "Which notes the AOC adds. Close: the chord right under the melody. Open: the notes within five keys of it go an octave lower, for a wider "
      "chord. The menu also says who plays them: the tabs, the Symphonizer or both. From the Lowrey MX-1." },

    // ---------------------------------------------------------------- Leslie and stereo
    { kParamLeslieTrem, "Leslie speed: Slow / Stop / Fast",
      "The motor of the built-in rotating speaker. Slow: a gentle chorus. Stop: the rotor coasts to a halt. Fast: tremolo." },
    { kParamLeslieExt, "Leslie: Mode",
      "Built-in Leslies, by their real names: 10L-2S (Heritage, 8\" speaker), 17L-2S (Lincolnwood, 10\"), 14L-2S (Lincolnwood Deluxe, "
      "the speaker itself turns) and 102/103 (two cabinets and a celeste). MX-1: its electronic one, no speaker. Stereo: no Leslie. Line: no Leslie, no "
      "Drive; in the DAW each part can have its own output." },
    { kParamLeslieCeleste, "Multi-Rank Celeste",
      "Adds a turning pair of speakers fed a slightly sharp copy of the sound, like the celeste rank of a pipe organ. Leslie 102/103 only." },
    { kParamMX1Trem, "MX-1 Electronic Tremolo",
      "MX-1 in the Leslie's MODE menu: the flutes of any organ turn in its electronic rotor, in stereo, as from its line out, with no speaker. The other tabs stay still. The Leslie's speed rocker sets it. Acts with the Leslie on Stereo." },
    { kParamPercHarmonic, "MX-1 Percussion Harmonic",
      "With the Organ on MX-1: which flute the Percussion strikes, the 4' or the 2 2/3'." },
    { kParamMX1Sustain, "MX-1 Sustain Length",
      "With the Organ on MX-1: how long the Swell rings with the Sustain rocker on Slider, from nothing at the bottom to a little over two seconds at the top. On Max it stands at the top." },
    { kParamMX1Percuss, "MX-1 Percussion Volume", "With the Organ on MX-1: how loud the Percussion is beside the tabs." },
    { "ui_mx1_sustain", "Sustain: Off / Slider / Max",
      "The Swell's tabs ring on after you let go of the key, all but the mutations. Slider: as long as the SUSTAIN slider says. Max: as with the slider at its top, wherever it is." },
    { "ui_mx1_percussion", "Percussion: Off / Short / Long",
      "One flute, 4' or 2 2/3' (right-click), struck by each new key, near a Hammond's. Long dies away more slowly. Its volume: the PERCUSS slider." },
    { "ui_trem_102", "Leslie speed: Slow / Stop / Fast",
      "Slow: the straight sound stands still and the celeste turns slowly around it. Stop: the celeste's drum stops too. Fast: the "
      "tremolo drums play at once, and the celeste's takes about 15 seconds to catch up. Celeste on or off: in the MODE menu." },
    { "ui_stereo_102", "103 / Both / 102",
      "Which cabinet of the Leslie 102/103 plays it. 102: made for the flutes, no celeste. 103: for everything else, with the celeste. "
      "Both: the two together. For the theatre organ setup, put the flutes on 102 and the reeds on 103. With another Leslie: Main and Leslie." },
    { kParamStereoSwell, "Swell: Main / Both / Leslie",
      "Which speakers play the Swell. Main: the ones that stand still. Leslie: the rotating one. Both: all of them." },
    { kParamStereoGreat, "Great: Main / Both / Leslie",
      "Which speakers play the Great. Main: the ones that stand still. Leslie: the rotating one. Both: all of them." },
    { kParamStereoTibia, "Flutes: Main / Both / Leslie",
      "Which speakers play the flutes of both manuals. Main: the ones that stand still. Leslie: the rotating one. On Both, the Swell and "
      "Great rockers decide. From the Lowrey GAK25H." },
    { kParamStereoReed, "Reeds and strings: Main / Both / Leslie",
      "Which speakers play the reeds, strings and diapasons of both manuals. Main: the ones that stand still. Leslie: the rotating one. "
      "On Both, the Swell and Great rockers decide. From the Lowrey GAK25H." },
    { kParamPanSwell, "Swell: Left / Centre / Right",
      "Where the Swell and its strings, Choir and synthesizer sit between your speakers. Left or Right keeps that side of the Opto-Phase and "
      "the Ensemble. With a Leslie as MODE, this one chooses Main or Leslie instead." },
    { kParamPanGreat, "Great: Left / Centre / Right",
      "Where the Great and its strings, Choir and synthesizer sit between your speakers. Left or Right keeps that side of the Opto-Phase and "
      "the Ensemble. With a Leslie as MODE, this one chooses Main or Leslie instead." },
    { kParamPanTibia, "Flutes: Left / Centre / Right",
      "Where the flutes of both manuals sit between your speakers. At Centre, the Swell and Great rockers decide. With a Leslie as MODE, "
      "this one chooses Main or Leslie instead." },
    { kParamPanReed, "Reeds and strings: Left / Centre / Right",
      "Where all that is not a flute sits between your speakers, the Choir and synthesizer included. At Centre, the "
      "Swell and Great rockers decide. With a Leslie as MODE, this one chooses Main or Leslie instead." },
    { "ui_stereo_mx1", "Flutes", "Does nothing while the Leslie's MODE is MX-1: its electronic Leslie spreads the flutes over both sides by itself. The Swell, Great and "
      "Reeds rockers still place the other tabs." },
    { "ui_stereo_line", "Stereo", "Does nothing while the Leslie's MODE is Line, where each manual has an output of its own." },

    // ---------------------------------------------------------------- Swell to Great, trem, cancel, volumes, pedal
    { "s2g_on", "Swell to Great: Off / Soft / Full",
      "The keys of the Great also play the Swell's 8', 4' and 2' tabs, softly or at full level." },
    { "swell_trem", "Swell Trem", "The volume of the Swell's 8', 4' and 2' tabs pulses. The Trem. Vibrato rocker sets the speed." },
    { "swell_cancel", "Swell Cancel",
      "Silences the Swell's 8', 4' and 2' tabs on its own keys only. With Swell to Great they still play from the Great, so you can set "
      "up tabs there that the Swell does not sound. AOC and Chimes still play too." },
    { "swell_vol_full",  "Swell Volume: Soft / Full",   "Soft lowers the whole Swell by about 4 dB." },
    { "great_vol_full",  "Great Volume: Soft / Full",   "Soft lowers the whole Great by about 4 dB." },
    { "organ_vol_solo",  "Organ Volume: Normal / Solo", "Normal lowers both manuals by 3 dB and leaves the pedal as it is. Solo is full volume." },
    { "brilliance_full", "Brilliance: Normal / Full",   "Full lets all the treble through. Normal rounds it off." },
    { "ped_bourdon16",   "Pedal Bourdon: Off / 16' / 16'+8'",
      "Deep, round bass. The pedal plays one note at a time, the lowest. 16'+8' adds the Lowrey H25R's Flute 8', which makes the note clearer." },
    { kParamPedFlute,    "Pedal Flute 8'",             "A soft flute an octave above the Bourdon, which it needs to sound. From the Lowrey H25R." },
    { "ped_stringbass8", "Pedal String Bass 8'",        "Brighter bass, an octave above the Bourdon." },
    { kParamPedTrombone, "Pedal Trombone 16'",         "A reed for the bass, the pitch of the Bourdon with its 8' and 4' on top. From the Lowrey H25R." },
    { kParamPedGuitar,   "Pedal Bass Guitar 8'",       "A plucked bass: each pedal strikes it and it dies away at once, held or not. One at a time with the String Bass. From the Lowrey H25R." },
    { "ped_sust_on",     "Pedal Sustain: Off / Med. / Long", "The bass note rings on after you let go of the pedal." },
    { kParamPedLevel,    "Pedal Volume: Soft / Med. / Full", "How loud the pedal is." },

    // ---------------------------------------------------------------- top strip
    { kParamGlide, "GLIDE",
      "The switch at the left of the pedals: hold it to bend the pitch, let go and it comes back. The sustain pedal of a MIDI keyboard (CC 64) does the same. The three Glide "
      "rockers choose how it bends." },
    { kParamHarp, "HARP (Golden Harp)",
      "Hold a chord on the Great, then hold this button: the chord sweeps up the Swell like a harp, once for each press. Needs an 8', "
      "4' or 2' tab on the Swell. Its speed is the HARP fader under SPEED. It is the switch at the right of the pedals. From the Lowrey GAK25H." },
    { "ui_split", "SPLIT",
      "For playing with a single MIDI keyboard: its menu splits it into pedal, Great and Swell, and sets where the "
      "Swell starts. The button stays lit while the split is on." },
    { kParamSymphOn, "SYMPH",
      "Opens the plate with the strings, the choir and the synthesizer. While it is closed none of them plays. Opened here, it "
      "stays open until you close it; a preset that uses one of them opens it for itself." },
    { "ui_organ",        "Organ",
      "Whose circuits play: SSO-25, the Lincolnwood's tubes; H25R, a transistor Lowrey, mellower and softer; MX-1 (1980), integrated circuits, "
      "with nearly sine flutes, their own tremolo and a percussion near a Hammond's. Tabs the real one lacked play from its tones too. Presets keep the choice." },
    { "ui_limiter",      "LIMITER",
      "Keeps a full registration from breaking up the tubes, as the lamp and photocell in the Lowrey H25R's amplifiers did: loud chords are held back and a little quieter. DRIVE comes after it and still dirties. "
      "Off on LINE. Saved with the project, not in presets." },
    { "ui_layout",       "LAYOUT",     "Where the controls stand. Lincolnwood: as on the real organ. Performance: what is used while playing nearest to the keys. Average Organist: the Swell's flutes on nine drawbars, whose levels count only there: in the other two every flute tab sounds full." },
    { "ui_size",         "SIZE",       "The size of the panel. You can also drag the window's lower right corner, or press Ctrl or Cmd with + and -." },
    { kParamExpression,  "Expression", "The organ's volume pedal, for swelling and fading as you play. Drag it up or down; drag on sideways and the foot pushes the GLIDE or the HARP switch. MIDI CC 11 moves it too, unless WOW is on." },
    { kParamPedalWow,    "WOW: Off / On",
      "Turns the expression pedal, and CC 11, into a wah over the Swell and the Great. The volume stays where it was; MASTER still sets the level. "
      "From the Lowrey H25R; the green Wow Wow is another one, with a voice of its own." },
    { kParamPedalWowFoot, "Wow Wow pedal",
      "The expression pedal playing the wah: up is bright, down is dark. Click WOW beside it to go back to the volume. CC 11 moves it. If you have a second pedal, right-click for MIDI Learn: CC 11 then stays with the volume." },
    { kParamDrive,       "Drive",
      "How hard the tube amplifier is pushed: 0 dB is the organ as it is, +24 dB is heavy distortion. It rests while the Leslie's MODE is "
      "Line, which has no amplifier." },
    { kParamMaster,      "Master",     "The plugin's overall volume." },
    { kParamRepeatSpeed, "Repeat Speed",
      "The speed of Percuss. Repeat and Marimba Repeat. With SYNC on, the fader picks a note value instead, from 1/4 to 1/32." },
    { kParamRepeatSync,  "SYNC",       "The two repeats, and the synthesizer's Repeat and Tremolo, follow the tempo and the bar of the DAW. In the standalone app: 120 BPM." },
    { "ui_vu_upper", "Upper manual level", "How loud the Swell is after every volume control. Red: the tube amplifier is pushed hard." },
    { "ui_vu_lower", "Lower manual level", "How loud the Great is after every volume control. Red: the tube amplifier is pushed hard." },
    { "ui_prev",   "Previous preset", "The left arrow key does the same." },
    { "ui_next",   "Next preset",     "The right arrow key does the same." },
    { "ui_save",   "SAVE",            "Saves everything on the panel as a preset (.fxp). You choose the folder and the name." },
    { "ui_load",   "LOAD",            "Opens a preset file (.fxp) from any folder." },

    // ---------------------------------------------------------------- strings
    { kParamStringsModel, "Strings: Model",
      "Freeman: one keyboard, with its own ensemble and reverb. TGS: the same tone over the whole keyboard. Symphonic: deep in the bass, lighter "
      "in the treble. Cotillion: a sawtooth, the brightest." },
    { kParamStringCancel, "Cancel Organ",
      "Only the strings play: the organ's own tabs on the strings' manual go silent while Low or High is lit." },
    { kParamStringLow,      "Strings Low",      "The strings at the pitch of the keys (8')." },
    { kParamStringHigh,     "Strings High",     "The strings an octave above the keys (4'). As on the Freeman, the top octave has none." },
    { kParamStringChorus,   "Strings Ensemble", "One straight and two moving copies together: the width of a string section." },
    { kParamStringTouchVib, "Touch Vibrato",    "Each new key starts still, and the movement comes back in a moment later, as a violinist's vibrato does." },
    { "ui_str_off",         "Cancel Preset",    "Puts out Low and High." },
    { "ui_str_cancel_symphonic", "Cancel Lower", "Only the strings play: the Great's own tabs go silent while a lower string is lit." },
    { kParamH25StringIds[0], "Cello 16'",          "Low strings on the Swell's keys, an octave below them." },
    { kParamH25StringIds[1], "Viola 8' (upper)",   "Strings on the Swell's keys, at their pitch." },
    { kParamH25StringIds[2], "Violina 4' (upper)", "High strings on the Swell's keys, an octave above them." },
    { kParamH25StringIds[3], "Viola 8' (lower)",   "Strings on the Great's keys, at their pitch." },
    { kParamH25StringIds[4], "Violina 4' (lower)", "High strings on the Great's keys, an octave above them." },
    { kParamStringManual,  "Strings keyboard: Lower / Upper", "Which manual plays the strings: the Great (Lower) or the Swell (Upper)." },
    { kParamStringBass,    "Strings Bass",    "More or less bass in the Freeman strings. The middle is flat." },
    { kParamStringTreble,  "Strings Treble",  "More or less treble in the Freeman strings. The middle is flat." },
    { kParamStringSustain, "Strings Sustain", "How long the strings and the choir ring on after you let go of the key." },
    { kParamStringVolume,  "Strings: Upper Volume", "How loud the strings are on the Swell." },
    { kParamStringVolumeLower, "Strings: Lower Volume", "How loud the strings are on the Great." },
    { kParamStringsPedalVolume, "Strings: Pedal Volume", "How loud the Double Bass is. Nothing else of the strings is on the pedals." },
    { kParamStringsBass,   "Double Bass 16'", "A bowed bass on the pedals, one note at a time, as on the MX-1. It always goes through the Ensemble." },
    { kParamStringAnim,    "Animation",       "How far the pitch of the Freeman strings moves. With Ensemble lit it makes them wider, without it it is a vibrato." },
    { kParamStringReverb,  "Reverberation",   "The Freeman's own spring reverb, on its strings only." },
    { kParamStringBalance, "Keyboard Balance", "Up favours the high half of the keyboard, down the low half. In the middle both are at full level." },
    { "ui_str_balance_symphonic", "Strings Balance", "Up favours the upper manual's strings, down the lower manual's. In the middle both are at full level." },
    { kParamHarpSpeed,     "Golden Harp Speed", "How fast the HARP button sweeps the chord up the Swell." },
    { kParamChorusSpeed,   "Opto-Phase Speed",  "The speed of the Opto-Phase rocker's movement. The middle is the GAK25H's own." },

    // ---------------------------------------------------------------- choir
    { kParamChoirIds[0], "Upper Choir",
      "The Swell's keys sing. The next vowel comes when you play again after letting go of all the keys, so a chord or a legato line keeps its own. The lit name shows which. The strings' SUSTAIN fader sets how long they ring. "
      "From the Lowrey D575." },
    { kParamChoirIds[1], "Lower Choir", "The Great's keys sing, with a new vowel each time you play again after letting go of all of them. From the Lowrey D575." },
    { kParamChoirIds[2], "Solo Voice",  "One singer, on the highest key you hold on the Swell, with a new vowel on each new key. From the Lowrey D575." },
    { kParamChoirVolume, "Choir Volume", "How loud the choir and the solo voice are." },
    { kParamChoirVowel, "Choir Vowel", "Click a vowel to hold it, click it again to let the vowels take turns, as on the Lowrey D575. The lit one is what sings now." },

    // ---------------------------------------------------------------- Wow Wow
    { "wow_on", "Wow Wow: Mute / On / Full",
      "A voice of the Swell with a filter that opens and closes once per phrase: play all the notes of a chord and let go to hear it again. "
      "Full opens it further. The three faders beside it set its speed and volume. From the Lowrey GAK25H." },
    { kParamWowHigh,   "Wow Wow Range: Low / High", "How high the Wow Wow's filter sweeps: Low is round, High brighter and thinner." },
    { kParamWowAttack, "Wow Wow Attack", "How slowly the Wow Wow's filter opens after the first key." },
    { kParamWowDecay,  "Wow Wow Decay",  "How slowly the Wow Wow's filter closes again." },
    { kParamBrassVolume, "Wow Wow Volume", "How loud the Wow Wow is against the other tabs." },

    // ---------------------------------------------------------------- synthesizer
    { "ui_wave_square", "Square wave", "Hollow and full. It comes from the Symphonizer's own generator, apart from the organ's, as on the Lowrey MX-1." },
    { "ui_wave_saw",    "Saw wave",    "Bright, for brass and strings. It comes from the Symphonizer's own generator, apart from the organ's, as on the Lowrey MX-1." },
    { "ui_wave_pulse",  "Pulse wave",  "From hollow to thin and nasal: PULSE WIDTH, WIDTH SWEEP and BREATH shape it." },
    { "ui_synth_ens",   "Ensemble (synthesizer)", "Sends the synthesizer through the Ensemble too." },
    { kParamSynthFilter, "Filter: Low / Band / High",
      "Low keeps what is below FILTER TUNE: round and dark. Band keeps only a narrow part around it: the Wow Wow sound. High keeps what is above "
      "it: thin." },
    { kParamSynthFourPole, "Low Pass 24 dB",
      "The MX-1's filter: a Low that cuts twice as steeply, so that brass opens and closes more plainly. RESONANCE goes high and never whistles." },
    { kParamSynthMode,   "One Note", "Off, the synthesizer plays up to eight keys at once. Lit, only the highest one (on the pedals, the lowest)." },
    { kParamSoloOn,      "Solo Symphonizer", "A second synthesizer, as on the MX-1: it plays the highest note of its manual over everything else." },
    { kParamSoloWave,    "Solo: Wave", "Square is hollow, Saw is bright, Pulse is thin and nasal." },
    { kParamSoloManual,  "Solo: Lower / Upper", "The Solo plays from the Great (Lower) or from the Swell (Upper)." },
    { "solo_16",         "Solo 16'", "An octave below the keys." },
    { "solo_8",          "Solo 8'", "At the pitch of the keys." },
    { "solo_4",          "Solo 4'", "An octave above the keys." },
    { "solo_tuning",     "Solo Tuning", "Up to a semitone lower or higher than the organ. The middle is in tune; a little off it, the Solo stands out." },
    { "solo_cutoff",     "Solo Filter Tune", "How bright the Solo is before its envelope opens the filter." },
    { "solo_res",        "Solo Resonance", "Brings out the part of the sound where the filter cuts." },
    { "solo_env",        "Solo Filter Range", "How far the envelope opens the filter at each new note." },
    { "solo_kbd",        "Solo Filter Follow", "How much brighter the filter gets towards the high keys." },
    { "solo_attack",     "Solo Attack", "How fast the note and its brightness come in." },
    { "solo_decay",      "Solo Decay", "How fast they fall from their peak to the Sustain level." },
    { "solo_sustain",    "Solo Sustain", "How much stays while the key is held." },
    { "solo_release",    "Solo Release", "How long the note rings after the key is let go." },
    { "solo_trem_depth", "Solo Tremolo Depth", "How much the Solo's loudness goes up and down." },
    { "solo_trem_speed", "Solo Tremolo Speed", "How fast it does." },
    { "solo_vibrato",    "Solo Vibrato", "How far the Solo's pitch swings. It comes in a moment after the note." },
    { "solo_volume",     "Solo Volume", "How loud the Solo is." },
    { kParamSynthManual, "Where it plays: Lower / Upper / Pedals",
      "The synthesizer plays from the Great (Lower), from the Swell (Upper), or from the pedals, where it takes only the lowest note." },
    { kParamSynthCancel, "Organ: On / Cancel", "Cancel: while the synthesizer sounds, the organ's own tabs on the same manual go silent." },
    { "synth_16", "16' level", "The oscillator an octave below the keys." },
    { "synth_8",  "8' level",  "The oscillator at the pitch of the keys." },
    { "synth_4",  "4' level",  "The oscillator an octave above the keys." },
    { "synth_pw",  "Pulse Width", "Thin and nasal at the bottom, hollow at the top. Only for the Pulse wave." },
    { "synth_pwm", "Pulse Width Modulation", "Keeps the pulse width moving slowly, which thickens the sound. Only for the Pulse wave." },
    { "synth_cutoff", "Filter Cutoff",    "Where the filter cuts: darker at the bottom, brighter at the top (with the filter on Low)." },
    { "synth_res",    "Filter Resonance", "Stresses the tones around FILTER TUNE: the higher, the more it whistles." },
    { "synth_env",    "Filter Envelope Amount", "How far each key opens the filter. High up, every note says wow. The FILTER ENVELOPE faders shape it." },
    { "synth_mix_filter", "Filter level", "How much of the synthesizer's own filter is in the sum. At the bottom only OBOE, BANJO and STRIKE beside it sound." },
    { "synth_mix_flugel", "Flugel level", "Adds the Lowrey GAK25H's Flugel Horn filter: mellow. Add faders to sum the sounds. Flugel with Cornet makes the Tuba." },
    { "synth_mix_cornet", "Cornet level", "Adds the Lowrey GAK25H's Cornet filter: clear. Cornet with Post makes the Trumpet." },
    { "synth_mix_krumet", "Krumet level", "Adds the Lowrey GAK25H's Krumet Horn: the bare tone, reedy. With the Flugel it makes the Saxophone." },
    { "synth_mix_post",   "Post level",   "Adds the Lowrey GAK25H's Post Horn filter: bright and thin." },
    { "synth_breath", "Breath", "Each note of the Pulse wave starts wide and closes to PULSE WIDTH in about a tenth of a second, as the breath before a trumpet or an oboe speaks. Only for the Pulse wave." },
    { "synth_oboe",   "Oboe level",   "Adds the Lowrey MX-1's Oboe: two resonances that stay put on every note, as in a real instrument's body. Best with Pulse." },
    { "synth_banjo",  "Banjo level",  "Adds the Lowrey MX-1's Banjo: two bright, ringing resonances that stay put. Best with Saw and a VOLUME SUSTAIN at the bottom." },
    { "synth_strike", "Strike level", "Adds a short, bright tick at the start of each note, as a hammer or a pick. For piano, harpsichord and mandolin." },
    { "synth_tuning", "Tuning",       "Tunes this synthesizer apart from the organ, up to a semitone down or up. In the middle it is in tune." },
    { "synth_kbd",    "Keyboard Tracking", "Makes the higher keys brighter, so the sound does not get dull going up." },
    { "synth_fa", "Filter Attack",  "How long the filter takes to open after you press a key." },
    { "synth_fd", "Filter Decay",   "How long it takes to close again, down to the SUSTAIN level." },
    { "synth_fs", "Filter Sustain", "How far open the filter stays while you hold the key. At the bottom it closes completely." },
    { "synth_fr", "Filter Release", "How long the filter takes to close after you let go." },
    { "synth_aa", "Volume Attack",  "How long a note takes to reach full volume." },
    { "synth_ad", "Volume Decay",   "How long it takes to fall to the SUSTAIN level." },
    { "synth_as", "Volume Sustain", "How loud a held note stays. At the bottom it dies away, like a piano or a guitar." },
    { "synth_ar", "Volume Release", "How long a note rings on after you let go." },
    { "synth_trem_speed", "Tremolo Speed", "How fast the volume pulses. With SYNC on it picks a note value instead, from 1/2 to 1/16T." },
    { "synth_trem_depth", "Tremolo Depth", "How much the volume pulses. At the bottom it is off." },
    { "synth_repeat",     "Repeat", "Strikes the held notes again and again, like a mandolin or a banjo. Faster going up, off at the bottom. With SYNC on it picks a note value, from 1/4 to 1/32." },
    { "synth_vib_delay",  "Vibrato Delay", "How long after the key the vibrato comes in, up to 2 seconds." },
    { "synth_vib_depth",  "Vibrato Depth", "How far the pitch wavers. At the bottom it is off." },
    { "synth_volume",     "Synthesizer Volume", "At the bottom the synthesizer is off. Start here if you hear nothing." },
    { "synth_ensemble",   "Ensemble Amount", "How much of the synthesizer goes through the Ensemble's three speakers." },
};

constexpr const HelpText* helpText (const char* id) noexcept
{
    for (const auto& h : kHelpTexts) if (sameId (h.id, id)) return &h;
    return nullptr;
}

// ---------------------------------------------------------------- no control without a text
constexpr int textLength (const char* s) noexcept { int n = 0; while (s[n] != 0) ++n; return n; }

constexpr bool helpTextsFit() noexcept
{
    for (const auto& h : kHelpTexts)
    {
        const int n = textLength (h.body);
        if (h.title[0] == 0 || n == 0 || n > 340) return false;   // a longer one is not read
    }
    return true;
}

template <typename Def, int N>
constexpr bool allHaveHelp (const Def (&defs)[N], int from = 0) noexcept
{
    for (int i = from; i < N; ++i) if (helpText (defs[i].id) == nullptr) return false;
    return true;
}

template <typename... Defs>
constexpr bool haveHelp (const Defs&... d) noexcept { return ((helpText (d.id) != nullptr) && ...); }
template <typename... Combos>
constexpr bool combosHaveHelp (const Combos&... c) noexcept { return ((helpText (c.onId) != nullptr) && ...); }

static_assert (helpTextsFit(), "a help text is empty or too long");
static_assert (allHaveHelp (kSwellTabs), "every Swell tab needs a help text");
static_assert (allHaveHelp (kEffectTabs), "every Special Effects tab needs a help text");
static_assert (allHaveHelp (kGreatTabs, 1), "every Great tab needs a help text (the first one is not on the panel)");
static_assert (allHaveHelp (kLeslieTabs), "every Leslie rocker needs a help text");
static_assert (allHaveHelp (kSynthFaders), "every synthesizer fader needs a help text");
static_assert (allHaveHelp (kSoloFaders), "every fader of the Solo needs a help text");
static_assert (helpText (kParamSynthFourPole) != nullptr && helpText (kParamSoloOn) != nullptr && helpText (kParamSoloWave) != nullptr && helpText (kParamSoloManual) != nullptr && helpText (kParamStringVolumeLower) != nullptr && helpText (kParamStringsBass) != nullptr && helpText (kParamStringsPedalVolume) != nullptr, "the MX-1's Symphonizers need their help texts");
static_assert (helpText (kSynthBreathFader.id) != nullptr, "the Breath fader needs a help text");
static_assert (allHaveHelp (kSynthExtraFaders), "every fader of the MX-1's sounds needs a help text");
static_assert (allHaveHelp (kSynthMixFaders), "every fader of the synthesizer's mixer needs a help text");
static_assert (allHaveHelp (kDrawbars), "every drawbar needs a help text");
static_assert (haveHelp (kClarinet16Tab, kCornet16Tab, kSwellDiapasonTab, kOctaveTab, kXylophoneTab, kAccompSustTab, kPedFluteTab, kPedTromboneTab, kPedGuitarTab, kTibia113Tab, kWowRangeTab, kNazardTab, kKinuraTab, kTibia135Tab, kTibia1Tab, kGreatTibia223Tab, kGreatTibia2Tab, kPianoTab, kChiffTab, kAccompTab, kGlideDepthTab,
                         kChorusTab, kEnsTibiaTab, kEnsReedTab, kRockerTabs[0], kRockerTabs[3], kRockerTabs[4], kRockerTabs[9],
                         kRockerTabs[10], kRockerTabs[11], kRockerTabs[12], kRockerTabs[13], kRockerTabs[14], kRockerTabs[15],
                         kRockerTabs[16]), "every rocker on the panel needs a help text");
static_assert (combosHaveHelp (kComboManualSust, kComboVibrato, kComboEnsemble, kComboAoc, kComboS2g, kComboPedFlute, kComboPedBass, kComboPedSust, kComboPedLevel, kComboStereoSwell,
                               kComboStereoGreat, kComboStereoTibia, kComboStereoReed, kComboWow, kComboPercussion, kComboRepeat), "every three-position rocker needs a help text");
static_assert (helpText (kParamPedalWow) != nullptr && helpText (kParamPedalWowFoot) != nullptr, "the Wow Wow pedal needs its help texts");
} // namespace lowrey
