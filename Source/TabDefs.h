#pragma once
// Shared definition of every stop tab and rocker tab on the panel.
// The order of the voice tabs here is the order of the voice table in the engine
// (see dsp/Voicing.h): voiceTabId() at the end of this file ties the two together, and the
// static_asserts below it stop the build if they drift apart.

#include "dsp/Voicing.h"

namespace lowrey
{
enum class TabColour { Ivory, Bordo, Black, Slate, Green, Gold };   // Green: marbled, the Wow Wow tab (owner's photo); Gold: plain golden yellow (owner, 2026-12-22: the Ensemble)

struct TabDef
{
    const char* id;     // parameter ID
    const char* name;   // printed name (a '-' marks a hyphenation point)
    const char* foot;   // footage line, may be ""
    const char* up;     // upper label of a two-label tab ("" for a plain tab)
    const char* dn;     // lower label (shown when the tab is down / on)
    TabColour colour;
    const char* sub;    // small hint printed at the bottom (effect voices), may be ""
};

using C = TabColour;

// ---------------------------------------------------------------- Swell (upper manual), 19 tabs
inline constexpr TabDef kSwellTabs[] = {
    { "sw_solo16",      "Solo",      "16'",       "", "", C::Black, "" },
    { "sw_flute16",     "Flute",     "16'",       "", "", C::Ivory, "" },
    { "sw_trombone16",  "Trom-bone", "16'",       "", "", C::Ivory, "" },
    { "sw_cello16",     "Cello",     "16'",       "", "", C::Ivory, "" },
    { "sw_solo8",       "Solo",      "8'",        "", "", C::Bordo, "" },
    { "sw_flute8",      "Flute",     "8'",        "", "", C::Ivory, "" },
    { "sw_string8",     "String",    "8'",        "", "", C::Ivory, "" },
    { "sw_clarinet8",   "Clari-net", "8'",        "", "", C::Ivory, "" },
    { "sw_trumpet8",    "Trum-pet",  "8'",        "", "", C::Ivory, "" },
    { "sw_sax8",        "Saxo-phone","8'",        "", "", C::Ivory, "" },
    { "sw_oboe8",       "Oboe",      "8'",        "", "", C::Ivory, "" },
    { "sw_solo4",       "Solo",      "4'",        "", "", C::Bordo, "" },
    { "sw_flute4",      "Flute",     "4'",        "", "", C::Ivory, "" },
    { "sw_string4",     "String",    "4'",        "", "", C::Ivory, "" },
    { "sw_solo2",       "Solo",      "2'",        "", "", C::Bordo, "" },
    { "sw_piccolo2",    "Piccolo",   "2'",        "", "", C::Ivory, "" },
    { "sw_solo513",     "Solo",      "5 1/3'-2 2/3'", "", "", C::Black, "" },
    { "sw_quint513",    "Quint",     "5 1/3'",    "", "", C::Ivory, "" },
    { "sw_tonecolor",   "Tone Color","5 1/3'-2 2/3'", "", "", C::Black, "" },   // as printed on the Festival's tab
};

// ---------------------------------------------------------------- Special Effects, 9 tabs
// The first three are switches for the sustain/attack circuits, the other six are voices.
inline constexpr int kNumEffectSwitches = 3;
inline constexpr TabDef kEffectTabs[] = {
    { "fx_sust_long",   "Manual Sust.",  "", "Med.",   "Long", C::Bordo, "" },
    { "fx_sust_on",     "Manual Sust.",  "", "Off",    "On",   C::Bordo, "" },
    { "fx_attack_slow", "Manual Attack", "", "Normal", "Slow", C::Bordo, "" },
    { "fx_accordion",   "Accor-dion",    "", "", "", C::Ivory, "Attack S." },
    { "fx_harpsichord", "Harpsi-chord",  "", "", "", C::Ivory, "Sust. M" },
    { "fx_vibraharp",   "Vibra-Harp",    "", "", "", C::Ivory, "Vib S-H Sust. L" },
    { "fx_guitar",      "Guitar",        "", "", "", C::Ivory, "Vib S-H Sust. L" },
    { "fx_musicbox",    "Music Box",     "", "", "", C::Ivory, "Sust. L" },
    { "fx_chimes",      "Chimes",        "", "", "", C::Ivory, "C Effects Sust. L" },
};

// Marimba Repeat (owner, 2026-12-17): not on the Festival; the Lowrey GAK25H's (service manual Dwg. 1:
// two alternating keying pulses, note names on and off the beat; see Engine::tickRepeat). An Off/On
// stop tab at the end of the effect voices, as on the GAK; its speed is a fader (the GAK's Repeat
// Speed Control), free or in time with the DAW. Its parameters come after every other one, so saved
// projects and presets open as they were (with it Off).
inline constexpr const char* kParamMarimbaRepeat = "marimba_repeat";
inline constexpr const char* kParamRepeatSpeed   = "repeat_speed";    // strikes a second per bus, free
inline constexpr const char* kParamRepeatSync    = "repeat_sync";     // Off / On: the DAW's tempo
inline constexpr const char* kParamRepeatNote    = "repeat_note";     // with sync: note value between strikes
inline constexpr TabDef kMarimbaRepeatTab = { kParamMarimbaRepeat, "Marimba Repeat", "", "", "", C::Ivory, "" };
// Note values for tempo sync: the time from one strike to the next (Pulse #1 to Pulse #2), in quarter
// notes; each bus strikes every two of them.
inline constexpr const char* kRepeatNoteNames[] = { "1/4", "1/8.", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
inline constexpr double kRepeatNoteQuarters[] = { 1.0, 0.75, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
inline constexpr int kNumRepeatNotes = 7;
inline constexpr int kRepeatNoteDefault = 4;   // 1/16, as in "Baba O'Riley"

// Percussion (owner, 2026-12-23): not on the Festival; the Lowrey GAK25H's (service manual Dwg. 5, see
// dsp/Percussion.h). It and the repeat are two three-position rockers next to the effect voices (owner,
// 2026-12-23: fewer tabs; kComboPercussion, kComboRepeat): one repeat for everything, as on the H25-4 and
// D575. What the Percussion strikes (the GAK's Tibia / Reed String tab) is in its right-click menu, All by
// default. Parameters after every other one.
inline constexpr const char* kParamPercussion     = "percussion";       // Off / Short / Long
inline constexpr const char* kParamPercVoice      = "perc_voice";       // All / Flutes / Reeds and strings
inline constexpr const char* kPercVoiceNames[]    = { "All", "Flutes", "Reeds and strings" };
inline constexpr const char* kParamRepeatTogether = "repeat_together";  // with marimba_repeat on: two groups in turn / every note at once

// Nazard 2 2/3' (owner, 2026-12-18): the true 2 2/3', which the Festival does not have; the Lowrey
// GAK25H's Tibia 2 2/3' (see FNazard in dsp/Voicing.h). An ivory tab next to Tone Color in the
// MUTATIONS group. Engine voice kVoiceNazard; its parameter comes after every other one, so saved
// projects and presets open as they were (with it Off).
inline constexpr const char* kParamNazard = "sw_nazard223";
inline constexpr TabDef kNazardTab = { kParamNazard, "Nazard", "2 2/3'", "", "", C::Ivory, "" };

// Kinura 8' (owner, 2026-12-19): not on the Festival nor on any tube Lowrey; the Lowrey GAK25H's (service
// manual Dwg. 2: the upper 8' collector through one coil, L2, into the string preamp; see KinuraCoil in
// dsp/Voicing.h). An ivory tab after Oboe in the Swell's 8' group. Engine voice kVoiceKinura; its
// parameter comes after every other one, so saved projects and presets open as they were (with it Off).
inline constexpr const char* kParamKinura = "sw_kinura8";
inline constexpr TabDef kKinuraTab = { kParamKinura, "Kinura", "8'", "", "", C::Ivory, "" };

// Golden Harp (owner, 2026-12-19), from the Lowrey GAK25H (service manual Dwg. 10): a footswitch that
// sweeps the chord held on the lower manual up the Swell, and its speed (Slow .. Fast lever on the
// brass plate, as on the GAK's panel). Both parameters come after every other one. The footswitch is momentary, like Glide:
// a HARP piston on the hardware strip, MIDI-learnable, not part of a registration.
inline constexpr const char* kParamHarp     = "golden_harp";
inline constexpr const char* kParamHarpSpeed = "harp_speed";
// Glide depth (owner, 2026-12-19): Half (the stock Lowrey) or Whole, the mod Garth Hudson of The Band had on
// his Lowreys (the glide bends a whole tone down). A rocker in the GLIDE group; parameter after every other one.
inline constexpr const char* kParamGlideWhole = "glide_whole";
inline constexpr TabDef kGlideDepthTab = { kParamGlideWhole, "Glide Depth", "", "Half", "Whole", C::Ivory, "" };
// Multi-Channel Chorus (owner, 2026-12-19), from the Lowrey GAK25H (Schematic 6): Off / On rocker next to AOC
inline constexpr const char* kParamChorus = "multi_chorus";
inline constexpr const char* kParamChorusSpeed = "chorus_speed";   // CHORUS SPEED lever (an addition: the GAK has none)
inline constexpr TabDef kChorusTab = { kParamChorus, "Chorus", "", "Off", "On", C::Ivory, "" };
// Brass Symphonizer (owner, 2026-12-19), from the Lowrey GAK25H (Schematic 11): its own plate under the
// hardware strip, as on the GAK's panel: lit square buttons Cancel Upper, Flugel Horn, Cornet, Krumet Horn,
// Post Horn, Cancel Preset (presets can be latched together: Tuba, Saxophone, Trumpet), levers Golden Harp
// Speed, Tremolo Speed, Tremolo Intensity and Volume. All in a registration; after every other one.
inline constexpr const char* kParamBrassVoiceIds[4] = { "brass_flugel", "brass_cornet", "brass_krumet", "brass_post" };
inline constexpr const char* kParamBrassCancel = "brass_cancel_upper";
inline constexpr const char* kParamBrassSpeed  = "brass_trem_speed";
inline constexpr const char* kParamBrassDepth  = "brass_trem_depth";
inline constexpr const char* kParamBrassVolume = "brass_volume";
// Wow Wow (owner, 2026-12-19), same GAK board: tabs Mute / Full (one three-position rocker Mute / On /
// Full here) and Range Low / High in the Controls, Attack and Decay levers on the brass plate.
inline constexpr const char* kParamWowOn     = "wow_on";
inline constexpr const char* kParamWowFull   = "wow_full";
inline constexpr const char* kParamWowHigh   = "wow_high";
inline constexpr const char* kParamWowAttack = "wow_attack";
inline constexpr const char* kParamWowDecay  = "wow_decay";
inline constexpr TabDef kWowRangeTab = { kParamWowHigh, "Wow Wow Range", "", "Low", "High", C::Green, "" };
inline constexpr const char* kBrassVoiceNames[] = { "Off", "Flugel Horn", "Cornet", "Krumet Horn", "Post Horn" };
// String Symphonizer (owner, 2026-12-19), from the Freeman String Symphonizer (see StringSymphonizer.h), on
// a plate above the brass one as on the Lowrey "Brass and String Symphonizer": lit buttons Cancel Lower,
// Chorus, Viola (lower), Violin (lower), Viola (upper), Cancel Preset; levers Bass, Treble, Sustain Length,
// String Volume, Animation, Keyboard Balance. All in a registration; after every other one.
// 2026-12-22 (owner: "all the buttons as on the Freeman", one keyboard, upper or lower): LOW, HIGH, Touch
// Vibrato, the manual and Reverberation came; the three old voice buttons stay as parameters only so older
// projects and presets load (LowreyAudioProcessor::migrateLegacyStrings turns them into the new ones).
inline constexpr const char* kParamStringVoiceIds[3] = { "str_viola_lower", "str_violin_lower", "str_viola_upper" };
inline constexpr const char* kStringVoiceNames[3] = { "Viola (lower)", "Violin (lower)", "Viola (upper)" };
inline constexpr const char* kParamStringLow      = "str_low";
inline constexpr const char* kParamStringHigh     = "str_high";
inline constexpr const char* kParamStringTouchVib = "str_touch_vib";
inline constexpr const char* kParamStringManual   = "str_manual";   // 0 Lower, 1 Upper
inline constexpr const char* kParamStringReverb   = "str_reverb";
inline constexpr const char* kParamStringChorus   = "str_chorus";
inline constexpr const char* kParamStringCancel   = "str_cancel_lower";
inline constexpr const char* kParamStringSustain  = "str_sustain";
inline constexpr const char* kParamStringAnim     = "str_animation";
inline constexpr const char* kParamStringVolume   = "str_volume";
inline constexpr const char* kParamStringBalance  = "str_balance";
inline constexpr const char* kParamStringBass     = "str_bass";
inline constexpr const char* kParamStringTreble   = "str_treble";

// ---------------------------------------------------------------- Great (lower manual), 14 tabs
// The first one, Accomp 8', is a three-state choice (Off / Soft / Med.); the rest are on/off.
inline constexpr TabDef kGreatTabs[] = {
    { "gr_accomp8",      "Accomp",       "8'", "Soft", "Med.", C::Black, "" },
    { "gr_solo8",        "Solo",         "8'", "", "", C::Black, "" },
    { "gr_melodia8",     "Melodia",      "8'", "", "", C::Ivory, "" },
    { "gr_diapason8",    "Dia-pason",    "8'", "", "", C::Ivory, "" },
    { "gr_viola8",       "Viola",        "8'", "", "", C::Ivory, "" },
    { "gr_clarinet8",    "Clari-net",    "8'", "", "", C::Ivory, "" },
    { "gr_cornet8",      "Cornet",       "8'", "", "", C::Ivory, "" },
    { "gr_trombone8",    "Trom-bone",    "8'", "", "", C::Ivory, "" },
    { "gr_frenchhorn8",  "French Horn",  "8'", "", "", C::Ivory, "" },
    { "gr_englishhorn8", "English Horn", "8'", "", "", C::Ivory, "" },
    { "gr_voxhumana8",   "Vox Humana",   "8'", "", "", C::Ivory, "" },
    { "gr_solo4",        "Solo",         "4'", "", "", C::Black, "" },
    { "gr_flute4",       "Flute",        "4'", "", "", C::Ivory, "" },
    { "gr_string4",      "String",       "4'", "", "", C::Ivory, "" },
};

// ---------------------------------------------------------------- Rocker tabs (the Leslie ones are below, no reverb)
// 0..4 vibrato and glide, 5..14 controls, 15..21 pedal. ped_soft / ped_med / ped_full are drawn
// as three tabs but drive one choice parameter (ped_level).
inline constexpr int kFirstControlRocker = 5;
inline constexpr int kFirstPedalRocker   = 15;
inline constexpr TabDef kRockerTabs[] = {
    /* 0*/ { "vib_fast",       "Trem. Vibrato", "", "Slow",   "Fast",    C::Black, "" },
    /* 1*/ { "vib_heavy",      "Vibrato",       "", "Light",  "Heavy",   C::Slate, "" },
    /* 2*/ { "vib_on",         "Vibrato",       "", "Off",    "On",      C::Black, "" },
    /* 3*/ { "glide_vibrato",  "Glide",         "", "Normal", "Vibrato", C::Ivory, "" },
    /* 4*/ { "glide_auto",     "Glide",         "", "Cont.",  "Auto",    C::Ivory, "" },
    /* 5*/ { "aoc_full",       "Auto Orch.",    "", "Soft",   "Full",    C::Bordo, "" },
    /* 6*/ { "aoc_on",         "Auto Orch.",    "", "Off",    "On",      C::Bordo, "" },
    /* 7*/ { "s2g_full",       "Swell to Great 8'-4'-2'", "", "Soft", "Full", C::Bordo, "" },
    /* 8*/ { "s2g_on",         "Swell to Great 8'-4'-2'", "", "Off",  "On",   C::Bordo, "" },
    /* 9*/ { "swell_trem",     "Swell Trem 8'-4'-2'",     "", "Off",  "On",   C::Bordo, "" },
    /*10*/ { "swell_cancel",   "Swell Cancel 8'-4'-2'",   "", "", "",         C::Bordo, "" },
    /*11*/ { "swell_vol_full", "Swell Volume",  "", "Soft",   "Full",    C::Black, "" },
    /*12*/ { "great_vol_full", "Great Volume",  "", "Soft",   "Full",    C::Black, "" },
    /*13*/ { "organ_vol_solo", "Organ Volume",  "", "Normal", "Solo",    C::Slate, "" },
    /*14*/ { "brilliance_full","Brill-iance",    "", "Normal", "Full",    C::Ivory, "" },
    /*15*/ { "ped_bourdon16",  "Pedal Bourdon 16'",     "", "", "",      C::Ivory, "" },
    /*16*/ { "ped_stringbass8","Pedal String Bass 8'",  "", "", "",      C::Ivory, "" },
    /*17*/ { "ped_sust_long",  "Pedal Sust.",   "", "Med.",   "Long",    C::Black, "" },
    /*18*/ { "ped_sust_on",    "Pedal Sust.",   "", "Off",    "On",      C::Black, "" },
    /*19*/ { "ped_soft",       "Pedal Soft",    "", "", "",              C::Ivory, "" },
    /*20*/ { "ped_med",        "Pedal Med.",    "", "", "",              C::Ivory, "" },
    /*21*/ { "ped_full",       "Pedal Full",    "", "", "",              C::Ivory, "" },
};

// ---------------------------------------------------------------- Leslie (stereo) tabs
// Of the console's STEREO row (Add Main to Leslie, Main/Leslie Swell, Main/Leslie Great, Leslie
// Trem, Main Chorus Reverb, Leslie Int./Ext.) only these two (owner, 2026-12-05). Leslie Trem
// picks the fast motor of the built-in speaker (Off = the slow chorus motor); Leslie Int./Ext.
// sends the sound out without the built-in speaker. Their parameters come after every other one
// and Leslie starts on External, so saved projects and presets sound as they did.
inline constexpr TabDef kLeslieTabs[] = {
    { "leslie_trem", "Leslie Trem", "", "Off",      "On",       C::Ivory, "" },
    { "leslie_ext",  "Leslie",      "", "Internal", "External", C::Ivory, "" },
};
inline constexpr const char* kParamLeslieTrem = "leslie_trem";
inline constexpr const char* kParamLeslieExt  = "leslie_ext";
// leslie_ext is a three-way rocker (2026-12-09): its two printed words (above) and a third value,
// LINE: each manual on its own output, dry (no Leslie, no Drive).
inline constexpr const char* kLeslieLineLabel = "Line";
inline constexpr int kLeslieInternal = 0, kLeslieExternal = 1, kLeslieLine = 2;
// leslie_trem is a three-way rocker too (2026-12-11, owner): SLOW at the top (the old Off), STOP in
// the middle (both motors off: the drum coasts to rest), FAST at the bottom (the old On). Its values
// keep the old ones, 0 Slow and 1 Fast, and STOP is added after them as 2, so projects and presets
// saved with Off/On open as they were; the host sees them in the rocker's order (see addParameters).
inline constexpr int kLeslieSlow = 0, kLeslieFast = 1, kLeslieStop = 2;
inline constexpr const char* kLeslieTremWords[3] = { "Slow", "Stop", "Fast" };   // top, middle, bottom

// ---------------------------------------------------------------- three-position rockers (2026-12-19)
// The owner asked to save room as on the Leslie Trem rocker: each pair "Off/On + level" (and the
// three pedal volume tabs) is one rocker with three positions, top / middle / bottom. The rocker
// sets the same parameters the old tabs did, so projects, presets, automation and MIDI Learn are
// unchanged: top = onId off; middle = onId on with levelId at its first value; bottom = onId on with
// levelId at its second. With levelId null, onId is one parameter of three values (0, 1, 2).
struct ComboRocker { TabDef def; const char* onId; const char* levelId; const char* words[3]; const char* hint;
                     bool showName = false; };   // showName: def.name printed between the top and middle words
inline constexpr ComboRocker kComboVibrato = { { "vib_on", "Vibrato", "", "Off", "On", C::Black, "" }, "vib_on", "vib_heavy",
    { "Off", "Light", "Heavy" }, "Vibrato: click the top, middle or bottom of the rocker. Off, Light or Heavy." };
inline constexpr ComboRocker kComboAoc = { { "aoc_on", "Auto Orch.", "", "Off", "On", C::Bordo, "" }, "aoc_on", "aoc_full",
    { "Off", "Soft", "Full" }, "Automatic Orchestra Control: click the top, middle or bottom of the rocker. Off, Soft or Full." };
inline constexpr ComboRocker kComboS2g = { { "s2g_on", "Swell to Great 8'-4'-2'", "", "Off", "On", C::Bordo, "" }, "s2g_on", "s2g_full",
    { "Off", "Soft", "Full" }, "Swell to Great 8'-4'-2': click the top, middle or bottom of the rocker. Off, Soft or Full." };
inline constexpr ComboRocker kComboPedSust = { { "ped_sust_on", "Pedal Sust.", "", "Off", "On", C::Black, "" }, "ped_sust_on", "ped_sust_long",
    { "Off", "Med.", "Long" }, "Pedal Sustain: click the top, middle or bottom of the rocker. Off, Medium or Long." };
inline constexpr ComboRocker kComboPedLevel = { { "ped_level", "Pedal Volume", "", "Soft", "Full", C::Ivory, "" }, "ped_level", nullptr,
    { "Soft", "Med.", "Full" }, "Pedal volume: click the top, middle or bottom of the rocker. Soft, Medium or Full." };
// Percussion and Repeat (owner, 2026-12-23). marimba_repeat keeps its meaning (projects and presets with it
// on open at Marimba); repeat_together turns it into the plain repeat.
inline constexpr ComboRocker kComboPercussion = { { kParamPercussion, "Percussion", "", "Off", "Long", C::Ivory, "" }, kParamPercussion, nullptr,
    { "Off", "Short", "Long" }, "Percussion (as on the Lowrey GAK25H, not on the Festival): every key struck makes the Swell ring and die away, over a "
    "soft bass that stays. Click the top, middle or bottom: Off, Short or Long. Right-click: all the voices, or only the flutes or the reeds and strings." };
inline constexpr ComboRocker kComboRepeat = { { kParamMarimbaRepeat, "Repeat", "", "Off", "Plain", C::Bordo, "" }, kParamMarimbaRepeat, kParamRepeatTogether,
    { "Off", "Marimba", "Plain" }, "Repeat, on the Swell. Click the top, middle or bottom. Marimba (Lowrey GAK25H): F F# G and B C C# strike on the beat, "
    "G# A A# and D D# E off it. Plain: every note together, starting from each key press. Speed: the REPEAT SPEED lever, or the DAW's tempo with SYNC." };
// Ensemble (owner, 2026-12-22), the three-phase bucket-brigade chorus of the Lowrey H25-4 (Schematic 17,
// see dsp/EnsembleBBD.h): Off / Ensemble / Celeste, on every tab of both manuals and the String
// Symphonizer (the H25's Flute Chorus took only its flutes; owner 2026-12-22: every tab), and Chorus Celeste. One choice parameter, after every other one.
inline constexpr const char* kParamEnsemble = "ensemble";
// the Symphonizer model (owner, 2026-12-22): once the Orchestral Symphonizer's (GAK25H, H25-4, D575); since
// the synthesizer took the Orchestral's place it is hidden, only read by the migrations of older presets
inline constexpr const char* kParamSymphModel = "symph_model";
// the whole Symphonizer section on or off (owner, 2026-12-22): off, its plate leaves the panel (the
// window gets shorter) and none of it plays
inline constexpr const char* kParamSymphOn = "symph_on";
// the Lowrey D575 Cotillion's Choir (owner, 2026-12-22): Upper Choir, Lower Choir, Solo Voice and its volume
inline constexpr const char* kParamChoirIds[3] = { "choir_upper", "choir_lower", "choir_solo" };
inline constexpr const char* kChoirNames[3] = { "Upper Choir", "Lower Choir", "Solo Voice" };
inline constexpr const char* kParamChoirVolume = "choir_volume";
// the Lowrey D575 Cotillion's Orchestral and Solo Symphonizers and Double Bass (2026-12-22): gone into the
// synthesizer the same day; hidden, read only by the migration of older presets
inline constexpr const char* kParamD575Orch = "d575_orch";
inline constexpr const char* kD575OrchNames[20] = { "Off", "Hawaiian Guitar", "Harpsichord", "Piano", "Clavecin", "Banjo",
    "Xylophone/Bells", "Guitar", "Mandolin", "Harmonic 2 2/3", "Harmonic 4", "Vibes/Marimba", "Trombone", "Post Horn",
    "Trumpet", "Clarinet", "Wow", "Bassoon", "Accordion", "French Accordion" };
inline constexpr const char* kParamD575Repeat = "d575_repeat";
inline constexpr const char* kParamD575OrchChorus = "d575_orch_chorus";
inline constexpr const char* kParamD575Sustain = "d575_sustain";
inline constexpr const char* kParamD575Vibrato = "d575_vibrato";
inline constexpr const char* kParamD575Solo = "d575_solo";
inline constexpr const char* kD575SoloNames[10] = { "Off", "Jazz Guitar", "Piano", "Vibes", "Sax", "Oboe", "Jazz Flute",
    "Clarinet", "Trombone", "Trumpet" };
inline constexpr const char* kParamD575SoloTuning = "d575_solo_tuning";
inline constexpr const char* kParamD575SoloTremDepth = "d575_solo_trem_depth";
inline constexpr const char* kParamD575SoloTremSpeed = "d575_solo_trem_speed";
inline constexpr const char* kParamD575SoloVolume = "d575_solo_volume";
inline constexpr const char* kParamD575DoubleBass = "d575_double_bass";
// the D575's Magic Genie (owner, 2026-12-22: no drums; dsp/GenieD575.h)
inline constexpr const char* kParamGenieOn = "genie_on";
inline constexpr const char* kParamGenieMcs = "genie_mcs";
inline constexpr const char* kParamGenieRhythm = "genie_rhythm";
inline constexpr const char* kParamGenieStart = "genie_start";
inline constexpr const char* kParamGenieSync = "genie_sync";
inline constexpr const char* kParamGenieTempo = "genie_tempo";
inline constexpr const char* kParamGeniePiano = "genie_piano";
inline constexpr const char* kParamGenieGuitar = "genie_guitar";
inline constexpr const char* kParamGenieBanjo = "genie_banjo";
inline constexpr const char* kParamGenieBass = "genie_bass";
inline constexpr const char* kParamGenieVolume = "genie_volume";
inline constexpr const char* kParamGenieBassVolume = "genie_bass_volume";
// the String Symphonizer's own model (owner, 2026-12-22), apart from the brass/orchestral one: 0 the Freeman,
// 1 the Symphonic Strings (H25-4 and D575, the same circuit). A preset or project without it follows symph_model.
inline constexpr const char* kParamStringsModel = "strings_model";
// The Symphonizer synthesizer (owner, 2026-12-22; in the GAK25H Brass Symphonizer's place, SynthSymphonizer.h):
// a strip of faders, no preset buttons. Faders 0..1; wave 0 Square 1 Saw 2 Pulse; filter 0 Low 1 Band 2 High;
// mode 0 Poly 1 Solo; manual 0 Lower 1 Upper 2 Pedals; cancel: the organ on its manual silenced while it sounds.
// The H25-4 and D575 Orchestral Symphonizers went into it too (owner, 2026-12-22): their params below stay,
// hidden, for presets and projects saved before (LowreyAudioProcessor::migrateLegacyBrass).
struct SynthFaderDef { const char* id; const char* name; const char* label; float def; const char* hint; };
inline constexpr SynthFaderDef kSynthFaders[] = {
    { "synth_16", "Synth 16'", "16'", 0.0f, "The 16' footage: the level of the oscillator an octave below." },
    { "synth_8", "Synth 8'", "8'", 1.0f, "The 8' footage: the level of the oscillator at the key's pitch." },
    { "synth_4", "Synth 4'", "4'", 0.0f, "The 4' footage: the level of the oscillator an octave above." },
    { "synth_pw", "Synth Pulse Width", "WIDTH", 0.5f, "Pulse width (Pulse wave): narrow at the bottom, square at the top." },
    { "synth_pwm", "Synth PWM", "PWM", 0.0f, "How much a slow sweep moves the pulse width (Pulse wave)." },
    { "synth_cutoff", "Synth Cutoff", "CUTOFF", 0.6f, "The filter's corner frequency." },
    { "synth_res", "Synth Resonance", "RES", 0.2f, "The filter's resonance: a peak at the corner." },
    { "synth_env", "Synth Filter Envelope", "ENV", 0.3f, "How far the filter envelope (the Wow) opens the filter." },
    { "synth_kbd", "Synth Keyboard Track", "KBD", 0.5f, "How much the corner follows the key: higher keys brighter." },
    { "synth_fa", "Synth Filter Attack", "A", 0.1f, "Filter envelope attack (the Wow's opening)." },
    { "synth_fd", "Synth Filter Decay", "D", 0.4f, "Filter envelope decay." },
    { "synth_fs", "Synth Filter Sustain", "S", 0.5f, "Filter envelope sustain level." },
    { "synth_fr", "Synth Filter Release", "R", 0.4f, "Filter envelope release." },
    { "synth_aa", "Synth Attack", "A", 0.05f, "Volume envelope attack." },
    { "synth_ad", "Synth Decay", "D", 0.4f, "Volume envelope decay." },
    { "synth_as", "Synth Sustain", "S", 0.8f, "Volume envelope sustain (bottom: percussive, as a piano or a xylophone)." },
    { "synth_ar", "Synth Release", "R", 0.3f, "Volume envelope release." },
    { "synth_trem_speed", "Synth Tremolo Speed", "SPEED", 0.5f, "Tremolo speed (2 to 9 Hz)." },
    { "synth_trem_depth", "Synth Tremolo Depth", "DEPTH", 0.0f, "Tremolo depth: how far the volume pulses." },
    { "synth_repeat", "Synth Repeat", "REPEAT", 0.0f, "Repeat (the Orchestral Symphonizers' Mandolin and Banjo): the held notes struck again and again, faster up the fader (bottom: off)." },
    { "synth_vib_delay", "Synth Vibrato Delay", "DELAY", 0.4f, "How long after the key the vibrato comes in (up to 2 s)." },
    { "synth_vib_depth", "Synth Vibrato Depth", "DEPTH", 0.0f, "Vibrato depth (up to 40 cents)." },
    { "synth_volume", "Synth Volume", "VOLUME", 0.0f, "The synthesizer's volume (bottom: silent, off)." },
    { "synth_ensemble", "Synth Ensemble", "ENS.", 0.0f, "How much of it goes through the Ensemble's three speakers." },
};
inline constexpr int kNumSynthFaders = (int) (sizeof (kSynthFaders) / sizeof (kSynthFaders[0]));
inline constexpr const char* kParamSynthWave = "synth_wave";
inline constexpr const char* kParamSynthFilter = "synth_ftype";
inline constexpr const char* kParamSynthMode = "synth_mode";
inline constexpr const char* kParamSynthManual = "synth_manual";
inline constexpr const char* kParamSynthCancel = "synth_cancel";
// which manual feeds the Ensemble (owner, 2026-12-22): Swell, both (the default, as before), Great; never the pedal
inline constexpr const char* kParamEnsembleManual = "ensemble_manual";   // hidden since 2026-12-22 (the families replaced it)
inline constexpr const char* kParamEnsTibia = "ens_tibia";   // the Ensemble by family (owner, 2026-12-22), as the GAK's stereo rockers
inline constexpr const char* kParamEnsReed  = "ens_reed";
// Tibia white, Reed/String/Diapason golden yellow (owner, 2026-12-22: the families' colours, as on the GAK's panel)
inline constexpr TabDef kEnsTibiaTab = { kParamEnsTibia, "Tibia", "", "Off", "Ens.", C::Ivory, "" };
inline constexpr TabDef kEnsReedTab  = { kParamEnsReed, "Reed String Diap'n", "", "Off", "Ens.", C::Gold, "" };
inline constexpr const char* kParamOrchPreset = "orch_preset";
inline constexpr const char* kParamOrchOctave = "orch_octave";
inline constexpr const char* kParamOrchToLower = "orch_to_lower";
inline constexpr const char* kParamH25StringIds[5] = { "h25_cello16", "h25_viola8_upper", "h25_violina4_upper", "h25_viola8_lower", "h25_violina4_lower" };
inline constexpr const char* kH25StringNames[5] = { "Cello 16'", "Viola 8' (Upper)", "Violina 4' (Upper)", "Viola 8' (Lower)", "Violina 4' (Lower)" };
inline constexpr const char* kOrchPresetNames[17] = { "Off", "Grand Piano", "Honky Tonk", "Harpsichord", "Clavecin", "Classic Guitar",
                                                      "Electric Guitar", "French Horn", "Trombone", "Post Horn", "Trumpet", "Trumpet Mute",
                                                      "Saxophone", "Krumet Horn", "Oboe", "Mandolin", "Banjo" };
inline constexpr ComboRocker kComboEnsemble = { { kParamEnsemble, "Ensemble", "", "Off", "On", C::Slate, "" }, kParamEnsemble, nullptr,
    { "Off", "Ensemble", "Celeste" }, "Ensemble (as on the Lowrey H25-4, not on the Festival): three bucket-brigade delays "
    "swinging 120 degrees apart on every tab of both manuals and the String Symphonizer, heard on the Main and two "
    "chorus speakers (centre, left, right), beside the dry organ. Celeste: the slow swing alone." };
inline constexpr ComboRocker kComboEnsembleManual = { { kParamEnsembleManual, "To Ens.", "", "Swell", "Great", C::Slate, "" }, kParamEnsembleManual, nullptr,
    { "Swell", "Both", "Great" }, "Which manual goes through the Ensemble: the Swell, both, or the Great. The pedal never does; "
    "the String Symphonizer and the synthesizer's Ensemble share go as before.", true };
inline constexpr ComboRocker kComboWow = { { "wow_on", "Wow Wow", "", "Mute", "On", C::Green, "" }, "wow_on", "wow_full",
    { "Mute", "On", "Full" }, "Wow Wow (as on the Lowrey GAK25H): a filter on the brass that opens with the first key and closes "
    "again (Attack and Decay on the brass plate). Mute, On, or Full (sharper, louder, and no brass tremolo)." };

// ---------------------------------------------------------------- the two amplifiers (stereo, 2026-12-20)
// The owner asked for a plugin strong in stereo, from what the organs had. The Lincolnwood / Festival
// has two 36 W amplifiers, Main and Leslie, fed by two separate quality-control chassis "for the
// stereo features" (service manual pp. 318-322): Main/Leslie Swell and Main/Leslie Great send each
// manual to one amplifier, Add Main to Leslie also to the Main; the pedal goes to both. The Main plays
// the stationary 12" + 8", the Leslie the built-in Leslie. The GAK25H switches by family instead:
// Tibia Main/Leslie and Reed/String/Diapason Main/Leslie. Here each is a three-position rocker:
// Main at the top, Both in the middle (Add Main to Leslie, one rocker per source), Leslie at the
// bottom. All four in the middle (Both) is the neutral and the default: both amplifiers hear the same, so
// saved projects and presets sound as before; the left and right of External part once one is moved. (The Lincolnwood's Main Chorus
// Reverb tab, no reverb in it, is not here: its slow motor is the Leslie Trem rocker's Slow, and the
// swap of the two amplifiers' speakers it does is what the rockers do, flipped.)
inline constexpr const char* kParamStereoSwell = "stereo_swell";
inline constexpr const char* kParamStereoGreat = "stereo_great";
inline constexpr const char* kParamStereoTibia = "stereo_tibia";
inline constexpr const char* kParamStereoReed  = "stereo_reed";
// The same four rockers outside the built-in Leslie (External): pan, Left / Centre / Right (the same three
// places, 0 / 1 / 2). Each mode keeps its own values; the rocker shows the set of the mode it is in.
inline constexpr const char* kParamPanSwell = "pan_swell";
inline constexpr const char* kParamPanGreat = "pan_great";
inline constexpr const char* kParamPanTibia = "pan_tibia";
inline constexpr const char* kParamPanReed  = "pan_reed";
inline constexpr const char* kPanWords[3] = { "Left", "Centre", "Right" };
inline constexpr int kStereoMain = 0, kStereoBoth = 1, kStereoLeslie = 2;
inline constexpr ComboRocker kComboStereoSwell = { { kParamStereoSwell, "Swell", "", "Main", "Leslie", C::Ivory, "" }, kParamStereoSwell, nullptr,
    { "Main", "Both", "Leslie" }, "Main/Leslie Swell (Lowrey Lincolnwood): the Swell through the Main amplifier (the stationary "
    "speakers), both (Add Main to Leslie), or the Leslie amplifier. Outside the built-in Leslie: Main left, Both centre, Leslie right.", true };
inline constexpr ComboRocker kComboStereoGreat = { { kParamStereoGreat, "Great", "", "Main", "Leslie", C::Ivory, "" }, kParamStereoGreat, nullptr,
    { "Main", "Both", "Leslie" }, "Main/Leslie Great (Lowrey Lincolnwood): the Great through the Main amplifier (the stationary "
    "speakers), both (Add Main to Leslie), or the Leslie amplifier. Outside the built-in Leslie: Main left, Both centre, Leslie right.", true };
inline constexpr ComboRocker kComboStereoTibia = { { kParamStereoTibia, "Tibia", "", "Main", "Leslie", C::Ivory, "" }, kParamStereoTibia, nullptr,
    { "Main", "Both", "Leslie" }, "Tibia Main/Leslie (Lowrey GAK25H): the flutes of both manuals through the Main amplifier, both, "
    "or the Leslie amplifier. Both leaves them to the Swell and Great rockers (all four at Both: the neutral).", true };
inline constexpr ComboRocker kComboStereoReed = { { kParamStereoReed, "Reeds", "", "Main", "Leslie", C::Gold, "" }, kParamStereoReed, nullptr,
    { "Main", "Both", "Leslie" }, "Reed/String/Diapason Main/Leslie (Lowrey GAK25H): the reeds, strings and diapasons of both manuals "
    "through the Main amplifier, both, or the Leslie amplifier. Both leaves them to the Swell and Great rockers (all four at Both: the neutral).", true };

inline constexpr int kNumSwellTabs  = (int) (sizeof (kSwellTabs)  / sizeof (TabDef));
inline constexpr int kNumEffectTabs = (int) (sizeof (kEffectTabs) / sizeof (TabDef));
inline constexpr int kNumGreatTabs  = (int) (sizeof (kGreatTabs)  / sizeof (TabDef));
inline constexpr int kNumRockerTabs = (int) (sizeof (kRockerTabs) / sizeof (TabDef));
inline constexpr int kNumLeslieTabs = (int) (sizeof (kLeslieTabs) / sizeof (TabDef));

// Other parameter IDs
inline constexpr const char* kParamPedLevel   = "ped_level";   // choice Soft / Med. / Full
inline constexpr const char* kParamGlide      = "glide";       // momentary glide switch (also CC64)
inline constexpr const char* kParamExpression = "expression";  // swell shoe (also CC11)
inline constexpr const char* kParamMaster     = "master";
inline constexpr const char* kParamTune       = "tune";        // cents
inline constexpr const char* kParamClean      = "clean";       // no longer used (2026-12-09); kept so old states load
inline constexpr const char* kParamDrive      = "drive";       // power amp drive, dB (0.8.0)
inline constexpr const char* kParamMidiLayout = "midi_layout"; // choice
// Split point of the one-channel layout (owner, 2026-12-19): the lowest Swell note, C3..C6 (MIDI names;
// value 0 = C3 = MIDI 48). Below it the Great, below C2 the pedal. Default C4, as before.
inline constexpr const char* kParamSplitNote  = "split_note";
inline constexpr int kSplitFirstMidi = 48, kSplitLastMidi = 84, kSplitDefaultMidi = 60;

// ---------------------------------------------------------------- tabs that are not plain switches
constexpr bool sameId (const char* a, const char* b) noexcept
{
    while (*a != 0 && *a == *b) { ++a; ++b; }
    return *a == *b;
}

// Accomp 8': Off / Soft / Med.
constexpr bool isAccompTab (const char* id) noexcept { return sameId (id, "gr_accomp8"); }
// stop tabs with two levels of descent (Off / half way / all the way): Accomp 8'
constexpr bool isLevelTab (const char* id) noexcept { return isAccompTab (id); }

// The Pedal Volume tabs: the level each one sets (0 Soft, 1 Med., 2 Full), or -1 for any other tab.
constexpr int pedalLevelOfTab (const char* id) noexcept
{
    return sameId (id, "ped_soft") ? 0 : sameId (id, "ped_med") ? 1 : sameId (id, "ped_full") ? 2 : -1;
}

// ---------------------------------------------------------------- tab of each engine voice
// Voice order (dsp/Voicing.h): the Swell tabs, the effect voices, the Great tabs after Accomp,
// Accomp 8', then Nazard 2 2/3' and Kinura 8'.
constexpr const char* voiceTabId (int voice) noexcept
{
    return voice < kVoiceEffectBase ? kSwellTabs[voice - kVoiceSwellBase].id
         : voice < kVoiceGreatBase  ? kEffectTabs[kNumEffectSwitches + voice - kVoiceEffectBase].id
         : voice < kVoiceAccomp     ? kGreatTabs[1 + voice - kVoiceGreatBase].id
         : voice == kVoiceAccomp    ? kGreatTabs[0].id
         : voice == kVoiceNazard    ? kNazardTab.id
                                    : kKinuraTab.id;
}

constexpr bool startsWith (const char* s, const char* prefix) noexcept
{
    while (*prefix != 0) if (*s++ != *prefix++) return false;
    return true;
}

constexpr bool soloTabsMatchFamilies() noexcept
{
    for (int f = 0; f < kNumFamilies; ++f)
    {
        const char* id = voiceTabId (kFamilySolo[f]);
        if (! startsWith (id, "sw_solo") && ! startsWith (id, "gr_solo")) return false;
    }
    return true;
}

static_assert (kNumSwellTabs == kVoiceEffectBase - kVoiceSwellBase, "one engine voice per Swell tab");
static_assert (kNumEffectTabs - kNumEffectSwitches == kNumEffectVoices, "one engine voice per effect voice tab");
static_assert (kNumGreatTabs - 1 == kVoiceAccomp - kVoiceGreatBase, "one engine voice per Great tab after Accomp");
static_assert (kVoiceAccomp + 1 == kVoiceNazard && kVoiceNazard + 1 == kVoiceKinura && kVoiceKinura + 1 == kNumVoices,
               "Accomp 8', then Nazard 2 2/3' and Kinura 8', are the last voices");
static_assert (sameId (voiceTabId (kVoiceNazard), kParamNazard), "kVoiceNazard");
static_assert (sameId (voiceTabId (kVoiceKinura), kParamKinura), "kVoiceKinura");
static_assert (isAccompTab (voiceTabId (kVoiceAccomp)), "Accomp 8' is the first Great tab");
static_assert (sameId (voiceTabId (kVoiceQuint), "sw_quint513"), "kVoiceQuint");
static_assert (sameId (voiceTabId (kVoiceToneColor), "sw_tonecolor"), "kVoiceToneColor");
static_assert (sameId (voiceTabId (kVoiceChimes), "fx_chimes"), "kVoiceChimes");
static_assert (soloTabsMatchFamilies(), "kFamilySolo points at the Solo tabs");
static_assert (sameId (kEffectTabs[kNumEffectSwitches].id, "fx_accordion"), "kNumEffectSwitches");
static_assert (sameId (kRockerTabs[kFirstControlRocker].id, "aoc_full"), "kFirstControlRocker");
static_assert (sameId (kRockerTabs[kFirstPedalRocker].id, "ped_bourdon16"), "kFirstPedalRocker");
static_assert (sameId (kLeslieTabs[0].id, kParamLeslieTrem) && sameId (kLeslieTabs[1].id, kParamLeslieExt), "kLeslieTabs");
} // namespace lowrey
