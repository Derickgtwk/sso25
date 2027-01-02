#pragma once
// Shared definition of every stop tab and rocker tab on the panel.
// The order of the voice tabs here is the order of the voice table in the engine
// (see dsp/Voicing.h): voiceTabId() at the end of this file ties the two together, and the
// static_asserts below it stop the build if they drift apart.

#include "dsp/Voicing.h"
#include <algorithm>
#include <cmath>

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
// two alternating keying pulses, note names on and off the beat; see Engine::tickRepeat). On
// the panel it shares a rocker with the plain repeat (kComboRepeat); its speed is a fader (the GAK's Repeat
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
// With SYNC on, the synthesizer's Repeat and Tremolo follow the DAW too (owner, 2026-12-26), on their own faders:
// the Repeat is off at the bottom, then the note values above; the Tremolo's Speed picks how long one swell lasts.
inline constexpr const char* kTremNoteNames[] = { "1/2", "1/4", "1/8.", "1/8", "1/8T", "1/16", "1/16T" };
inline constexpr double kTremNoteQuarters[] = { 2.0, 1.0, 0.75, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0 };
inline constexpr int kNumTremNotes = 7;
inline int synthRepeatNote (float fader) noexcept   // -1: off
{
    return fader <= 0.0f ? -1 : std::clamp ((int) std::lround (fader * (float) kNumRepeatNotes) - 1, 0, kNumRepeatNotes - 1);
}
inline int synthTremNote (float fader) noexcept
{
    return std::clamp ((int) std::lround (fader * (float) (kNumTremNotes - 1)), 0, kNumTremNotes - 1);
}

// Percussion (owner, 2026-12-23): not on the Festival; the Lowrey GAK25H's (service manual Dwg. 5, see
// dsp/Percussion.h): Off / Short / Long, a rocker (kComboPercussion; until 2026-12-30 a stop tab with two
// levels of descent). No choice of family (the GAK has a tab for it; owner:
// not here). The plain repeat strikes every note together, with the Percussion on or off, at the REPEAT SPEED
// lever's speed (and SYNC), like the Marimba Repeat, whose two groups take turns. One repeat at a time on the
// panel; with both on (automation, MIDI) the plain one plays. Parameters after every other one.
inline constexpr const char* kParamPercussion  = "percussion";    // Off / Short / Long
inline constexpr const char* kParamPlainRepeat = "plain_repeat";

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

// Tibia 1 3/5' and Tibia 1' (owner, 2026-12-30), the two high flutes of the Lowrey H25R Theater Console (service manual
// Dwg. 6; see F135 and F1 in dsp/Voicing.h): ivory tabs after Nazard and after Piccolo 2'. Engine voices kVoiceTibia135 and
// kVoiceTibia1; their parameters come after every other one, so what was saved before opens with them Off.
inline constexpr const char* kParamTibia135 = "sw_tibia135";
inline constexpr const char* kParamTibia1   = "sw_tibia1";
inline constexpr TabDef kTibia135Tab = { kParamTibia135, "Tierce", "1 3/5'", "", "", C::Ivory, "" };
inline constexpr TabDef kTibia1Tab   = { kParamTibia1, "Fife", "1'", "", "", C::Ivory, "" };

// Tibia 1 1/3' (owner, 2026-12-31): the plugin's own, the ninth of the flutes' pitches (see F113 in dsp/Voicing.h). An ivory tab
// after Tibia 1 3/5'. Engine voice kVoiceTibia113; its parameter comes after every other one.
inline constexpr const char* kParamTibia113 = "sw_tibia113";
inline constexpr TabDef kTibia113Tab = { kParamTibia113, "Larigot", "1 1/3'", "", "", C::Ivory, "" };

// The drawbars (owner, 2026-12-31): the Swell's nine flutes with a level each, 1 to 8, 3 dB a step; 8 is the level the tab always
// had. A bar pushed in (0) is its tab Off, so the tab and the bar are one stop in every arrangement of the panel and nothing
// saved before sounds otherwise. In the order of a drawbar organ. Parameters after every other one.
struct Drawbar { const char* id; const char* tab; const char* pitch; const char* name; int voice; TabColour colour; };   // the tabs' colours: black below the keys' pitch, ivory its octaves, bordeaux the mutations
inline constexpr int kDrawbarSteps = 8;
inline constexpr Drawbar kDrawbars[] = {
    { "bar_16",  "sw_flute16",   "16'",    "Swell Drawbar 16'",     1,              C::Black },
    { "bar_513", "sw_quint513",  "5 1/3'", "Swell Drawbar 5 1/3'",  kVoiceQuint,    C::Black },
    { "bar_8",   "sw_flute8",    "8'",     "Swell Drawbar 8'",      5,              C::Ivory },
    { "bar_4",   "sw_flute4",    "4'",     "Swell Drawbar 4'",      12,             C::Ivory },
    { "bar_223", "sw_nazard223", "2 2/3'", "Swell Drawbar 2 2/3'",  kVoiceNazard,   C::Bordo },
    { "bar_2",   "sw_piccolo2",  "2'",     "Swell Drawbar 2'",      15,             C::Ivory },
    { "bar_135", "sw_tibia135",  "1 3/5'", "Swell Drawbar 1 3/5'",  kVoiceTibia135, C::Bordo },
    { "bar_113", "sw_tibia113",  "1 1/3'", "Swell Drawbar 1 1/3'",  kVoiceTibia113, C::Bordo },
    { "bar_1",   "sw_tibia1",    "1'",     "Swell Drawbar 1'",      kVoiceTibia1,   C::Ivory },
};
inline constexpr int kNumDrawbars = (int) (sizeof (kDrawbars) / sizeof (Drawbar));

// Tibia 2 2/3' and Tibia 2' of the Great (owner, 2026-12-31), the H25R's too (Dwg. 4): ivory tabs after its 4' group. Engine
// voices kVoiceGreatTibia223 and kVoiceGreatTibia2; their parameters come after every other one.
inline constexpr const char* kParamGreatTibia223 = "gr_tibia223";
inline constexpr const char* kParamGreatTibia2   = "gr_tibia2";
inline constexpr TabDef kGreatTibia223Tab = { kParamGreatTibia223, "Nazard", "2 2/3'", "", "", C::Ivory, "" };
inline constexpr TabDef kGreatTibia2Tab   = { kParamGreatTibia2, "Piccolo", "2'", "", "", C::Ivory, "" };

// Piano (owner, 2026-12-31), the H25R's (see dsp/Piano.h): an effect voice, among the Special Effects after Harpsichord. Engine
// voice kVoicePiano; its parameter comes after every other one.
inline constexpr const char* kParamPiano = "fx_piano";
inline constexpr TabDef kPianoTab = { kParamPiano, "Piano", "", "", "", C::Ivory, "Sust. L" };

// The H25R's last tabs (owner, 2026-12-31): Diapason 8' on the Swell, Octave 4' on the Great, the Xylophone among the effect voices
// (engine voices kVoiceSwellDiapason, kVoiceOctave and kVoiceXylophone), the Great's own Sustain (its "Accomp. Sustain"), an Off / On
// rocker, and the pedals' Flute 8', which joins the Bourdon on its rocker (kComboPedFlute). Parameters after every other one.
inline constexpr const char* kParamSwellDiapason = "sw_diapason8";
inline constexpr const char* kParamOctave        = "gr_octave4";
inline constexpr const char* kParamXylophone     = "fx_xylophone";
inline constexpr const char* kParamAccompSust    = "accomp_sust";
inline constexpr const char* kParamPedFlute      = "ped_flute8";
inline constexpr TabDef kSwellDiapasonTab = { kParamSwellDiapason, "Dia-pason", "8'", "", "", C::Ivory, "" };
inline constexpr TabDef kOctaveTab        = { kParamOctave, "Octave", "4'", "", "", C::Ivory, "" };
inline constexpr TabDef kXylophoneTab     = { kParamXylophone, "Xylo-phone", "", "", "", C::Ivory, "" };
inline constexpr TabDef kAccompSustTab    = { kParamAccompSust, "Great Sustain", "", "Off", "On", C::Bordo, "" };
// The MX-1's two 16' reeds of the Swell (owner, 2027-01-02): shown and heard on that organ only, which has no Solo tab: they take the
// places of the Solo 16' and the Solo 8'. Parameters after every other one.
inline constexpr const char* kParamClarinet16 = "sw_clarinet16", *kParamCornet16 = "sw_cornet16";
inline constexpr TabDef kClarinet16Tab = { kParamClarinet16, "Clari-net", "16'", "", "", C::Ivory, "" };
inline constexpr TabDef kCornet16Tab   = { kParamCornet16, "Cornet", "16'", "", "", C::Ivory, "" };
inline constexpr TabDef kPedFluteTab      = { kParamPedFlute, "Pedal Flute 8'", "", "", "", C::Ivory, "" };

// Trombone 16' and Bass Guitar 8' of the pedals (owner, 2026-12-31), the H25R's (see dsp/PedalH25R.h). The Trombone has a rocker of its
// own, the Bass Guitar shares the String Bass's (kComboPedBass). Their parameters come after every other one.
inline constexpr const char* kParamPedTrombone = "ped_trombone16";
inline constexpr const char* kParamPedGuitar   = "ped_bassguitar8";
inline constexpr TabDef kPedTromboneTab = { kParamPedTrombone, "Pedal Trombone 16'", "", "", "", C::Ivory, "" };
inline constexpr TabDef kPedGuitarTab   = { kParamPedGuitar, "Pedal Bass Guitar 8'", "", "", "", C::Ivory, "" };

// Chiff (owner, 2026-12-30), the H25R's (see dsp/Chiff.h): a puff of air at the start of the Swell's notes. An Off / On rocker with
// the Percussion and the Repeat, which strikes it too; its parameter comes after every other one.
inline constexpr const char* kParamChiff = "chiff";
inline constexpr TabDef kChiffTab = { kParamChiff, "Chiff", "", "Off", "On", C::Ivory, "" };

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
// AOC's two choices (owner, 2027-01-02), from the MX-1's three AOC tabs (Organ, Open Harmony, Symphonic), with any organ: a field beside the AOC rocker
// that opens a menu. Close / Open, and who plays the added notes: 0 the tabs, 1 the Symphonizers on the Swell, 2 both. After every other parameter.
inline constexpr const char* kParamAocOpen = "aoc_open", *kParamAocPlays = "aoc_plays";
// Multi-Channel Chorus (owner, 2026-12-19), from the Lowrey GAK25H (Schematic 6): Off / On rocker next to AOC
inline constexpr const char* kParamChorus = "multi_chorus";
inline constexpr const char* kParamChorusSpeed = "chorus_speed";   // CHORUS SPEED lever (an addition: the GAK has none)
// "Opto-Phase" since 2027-01-02 (owner): it is a phaser moved by lamps and photocells; the GAK25H calls it Multi-Channel Chorus. The IDs stay
inline constexpr TabDef kChorusTab = { kParamChorus, "Opto Phase", "", "Off", "On", C::Ivory, "" };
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
// Full here) and Range Low / High in the Controls, Attack, Decay and Volume levers on the plate. Away from
// 2026-12-22 to 24, when the synthesizer took the Brass Symphonizer's place; back as a voice of its own. Its
// volume is the brass's old one, which the GAK's Wow Wow shared.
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
// The first one is not on the panel any more: until 2026-12-23 Accomp 8' was a voice of its own (Off / Soft /
// Med.), made by ear. It stays as a parameter, so projects and presets that used it sound as they did; the
// panel's tab is kAccompTab below.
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
    { "leslie_ext",  "Leslie",      "", "Internal", "Stereo",   C::Ivory, "" },
};
inline constexpr const char* kParamLeslieTrem = "leslie_trem";
inline constexpr const char* kParamLeslieExt  = "leslie_ext";
// leslie_ext holds three ways out: its two words (above) and a third value, LINE (2026-12-09): each manual on its own
// output, dry (no Leslie, no Drive). STEREO was called EXTERNAL until 2026-12-28 (the code and the notes still say
// External in places). Since that day the panel chooses it in a field, MODE, not on a rocker: there Internal is one of
// four Leslies, by the name of the real unit (Speakers::Unit), which the Leslie's speaker holds (not a parameter).
inline constexpr const char* kLeslieLineLabel = "Line";
inline constexpr int kLeslieInternal = 0, kLeslieStereo = 1, kLeslieLine = 2;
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
struct ComboRocker { TabDef def; const char* onId; const char* levelId; const char* words[3];
                     const char* printed = nullptr; };   // its name on the tablet, between the top and middle words
inline constexpr ComboRocker kComboVibrato = { { "vib_on", "Vibrato", "", "Off", "On", C::Black, "" }, "vib_on", "vib_heavy",
    { "Off", "Light", "Heavy" }, "Vibrato" };
// The Percussion and the two repeats as rockers (owner, 2026-12-30). OFF at the top, as on every other rocker (owner).
// A repeat excludes the other: middle = marimba_repeat on, bottom = plain_repeat on (the editor wires this one itself).
inline constexpr ComboRocker kComboPercussion = { { kParamPercussion, "Percuss.", "", "Off", "Long", C::Ivory, "" }, kParamPercussion, nullptr,
    { "Off", "Short", "Long" }, "Percuss." };
inline constexpr ComboRocker kComboRepeat = { { kParamMarimbaRepeat, "Repeat", "", "Off", "Repeat", C::Ivory, "" }, kParamMarimbaRepeat, kParamPlainRepeat,
    { "Off", "Marimba", "Repeat" } };
inline constexpr ComboRocker kComboAoc = { { "aoc_on", "Auto Orch.", "", "Off", "On", C::Bordo, "" }, "aoc_on", "aoc_full",
    { "Off", "Soft", "Full" }, "AOC" };
inline constexpr ComboRocker kComboS2g = { { "s2g_on", "Swell to Great 8'-4'-2'", "", "Off", "On", C::Bordo, "" }, "s2g_on", "s2g_full",
    { "Off", "Soft", "Full" }, "To Great" };
// The pedals' flutes: middle = Bourdon 16', bottom = with the Flute 8'
inline constexpr ComboRocker kComboPedFlute = { { "ped_bourdon16", "Pedal Bourdon 16'", "", "Off", "On", C::Ivory, "" }, "ped_bourdon16", kParamPedFlute,
    { "Off", "16'", "16'+8'" }, "Bourdon" };
// The pedals' two 8' basses, one at a time: middle = String Bass, bottom = Bass Guitar (the editor wires this one itself)
inline constexpr ComboRocker kComboPedBass = { { "ped_stringbass8", "Pedal Bass 8'", "", "Off", "On", C::Ivory, "" }, "ped_stringbass8", kParamPedGuitar,
    { "Off", "String", "Guitar" }, "Bass 8'" };
inline constexpr ComboRocker kComboPedSust = { { "ped_sust_on", "Pedal Sust.", "", "Off", "On", C::Black, "" }, "ped_sust_on", "ped_sust_long",
    { "Off", "Med.", "Long" }, "Sustain" };
// The Manual Sustain, two stop tabs until the Great's two Tibias needed their room (2026-12-31)
inline constexpr ComboRocker kComboManualSust = { { "fx_sust_on", "Manual Sust.", "", "Off", "On", C::Bordo, "" }, "fx_sust_on", "fx_sust_long",
    { "Off", "Med.", "Long" }, "Sustain" };
inline constexpr ComboRocker kComboPedLevel = { { "ped_level", "Pedal Volume", "", "Soft", "Full", C::Ivory, "" }, "ped_level", nullptr,
    { "Soft", "Med.", "Full" }, "Volume" };
// Ensemble (owner, 2026-12-22), the three-phase bucket-brigade chorus of the Lowrey H25-4 (Schematic 17,
// see dsp/EnsembleBBD.h): Off / Ensemble / Celeste, on every tab of both manuals and the String
// Symphonizer (the H25's Flute Chorus took only its flutes; owner 2026-12-22: every tab), and Chorus Celeste. One choice parameter, after every other one.
inline constexpr const char* kParamEnsemble = "ensemble";
// whose circuit plays it (owner, 2027-01-02): 0 the H25-4's, 1 the MX-1's, with any organ; a field beside the rocker. After every other parameter
inline constexpr const char* kParamEnsembleCircuit = "ensemble_circuit";
// the Symphonizer model (owner, 2026-12-22): once the Orchestral Symphonizer's (GAK25H, H25-4, D575); since
// the synthesizer took the Orchestral's place it is hidden, only read by the migrations of older presets
inline constexpr const char* kParamSymphModel = "symph_model";
// the whole Symphonizer section on or off (owner, 2026-12-22): off, its plate leaves the panel (the
// window gets shorter) and none of it plays. Off at first; a preset turns it on only if it plays one of them
// (owner, 2026-12-23)
inline constexpr const char* kParamSymphOn = "symph_on";
// the Lowrey D575 Cotillion's Choir (owner, 2026-12-22): Upper Choir, Lower Choir, Solo Voice and its volume
inline constexpr const char* kParamChoirIds[3] = { "choir_upper", "choir_lower", "choir_solo" };
inline constexpr const char* kChoirNames[3] = { "Upper Choir", "Lower Choir", "Solo Voice" };
inline constexpr const char* kParamChoirVolume = "choir_volume";
inline constexpr const char* kParamChoirVowel = "choir_vowel";   // choice (owner, 2026-12-26): 0 Cycle, 1 .. 6 one vowel held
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
// the String Symphonizer's own model (owner, 2026-12-22), apart from the brass/orchestral one: 0 the Freeman,
// 1 the Symphonic Strings. A preset or project without it follows symph_model.
inline constexpr const char* kParamStringsModel = "strings_model";
// whose Symphonic Strings (owner, 2026-12-26): 0 the H25-4's, 1 the TGS's (Symphonic Holiday). A parameter of its own, not a
// third value of the model: saved projects and automation of strings_model keep their meaning.
inline constexpr const char* kParamStringsSet = "strings_set";
// the Multi-Rank Celeste of the Leslie 102 and 103 (owner, 2026-12-30), a line in the MODE field's menu; nothing on the other Leslies
inline constexpr const char* kParamLeslieCeleste = "leslie_celeste";
// The MX-1's (owner, 2027-01-02): its electronic rotor for the flutes, one of the Leslie's MODE choices, with any organ and no speaker (it is
// leslie_ext on Stereo with this on; the other two ways out leave it silent), and, with the Organ on MX-1, the harmonic of its percussion (in the Percussion rocker's menu)
inline constexpr const char* kParamMX1Trem = "mx1_trem", *kParamPercHarmonic = "perc_harmonic";
// and its two sliders, on the panel with that organ alone (owner, 2027-01-02): how long the Swell rings while the Sustain rocker is on its
// middle (at the bottom, Max, it is the slider at its top), and the percussion's volume
inline constexpr const char* kParamMX1Sustain = "mx1_sustain", *kParamMX1Percuss = "mx1_percuss";
inline constexpr const char* kSustainWordsMX1[] = { "Off", "Slider", "Max" };   // not Med. / Long: both are places of the slider (owner, 2027-01-02)
// The Symphonizer synthesizer (owner, 2026-12-22; in the GAK25H Brass Symphonizer's place, SynthSymphonizer.h):
// a strip of faders, no preset buttons. Faders 0..1; wave 0 Square 1 Saw 2 Pulse; filter 0 Low 1 Band 2 High;
// mode 0 Poly 1 Solo; manual 0 Lower 1 Upper 2 Pedals; cancel: the organ on its manual silenced while it sounds.
// The H25-4 and D575 Orchestral Symphonizers went into it too (owner, 2026-12-22): their params below stay,
// hidden, for presets and projects saved before (LowreyAudioProcessor::migrateLegacyBrass).
struct SynthFaderDef { const char* id; const char* name; const char* label; float def; };
inline constexpr SynthFaderDef kSynthFaders[] = {
    { "synth_16", "Synth 16'", "16'", 0.0f },
    { "synth_8", "Synth 8'", "8'", 1.0f },
    { "synth_4", "Synth 4'", "4'", 0.0f },
    { "synth_pw", "Synth Pulse Width", "PULSE WIDTH", 0.5f },
    { "synth_pwm", "Synth PWM", "WIDTH SWEEP", 0.0f },
    { "synth_cutoff", "Synth Cutoff", "FILTER TUNE", 0.6f },
    { "synth_res", "Synth Resonance", "RESONANCE", 0.2f },
    { "synth_env", "Synth Filter Envelope", "FILTER RANGE", 0.3f },
    { "synth_kbd", "Synth Keyboard Track", "FOLLOW", 0.5f },
    { "synth_fa", "Synth Filter Attack", "FILTER ATTACK", 0.1f },
    { "synth_fd", "Synth Filter Decay", "FILTER DECAY", 0.4f },
    { "synth_fs", "Synth Filter Sustain", "FILTER SUSTAIN", 0.5f },
    { "synth_fr", "Synth Filter Release", "FILTER RELEASE", 0.4f },
    { "synth_aa", "Synth Attack", "VOLUME ATTACK", 0.05f },
    { "synth_ad", "Synth Decay", "VOLUME DECAY", 0.4f },
    { "synth_as", "Synth Sustain", "VOLUME SUSTAIN", 0.8f },
    { "synth_ar", "Synth Release", "VOLUME RELEASE", 0.3f },
    { "synth_trem_speed", "Synth Tremolo Speed", "TREM SPEED", 0.5f },
    { "synth_trem_depth", "Synth Tremolo Depth", "TREM DEPTH", 0.0f },
    { "synth_repeat", "Synth Repeat", "REPEAT", 0.0f },
    { "synth_vib_delay", "Synth Vibrato Delay", "VIBRATO DELAY", 0.4f },
    { "synth_vib_depth", "Synth Vibrato Depth", "VIBRATO DEPTH", 0.0f },
    { "synth_volume", "Synth Volume", "VOLUME", 0.0f },
    { "synth_ensemble", "Synth Ensemble", "ENS.", 0.0f },
};
inline constexpr int kNumSynthFaders = (int) (sizeof (kSynthFaders) / sizeof (kSynthFaders[0]));
// The strip's mixer (owner, 2026-12-24: the Brass Symphonizer's sum of sounds): the synthesizer's own filter and
// the GAK25H's four brass networks side by side after it, each with its level. In BrassNetworks' order; the
// defaults leave the synthesizer as it was. Appended after every other parameter.
inline constexpr SynthFaderDef kSynthMixFaders[] = {
    { "synth_mix_filter", "Synth Mixer Filter", "FILTERED", 1.0f },
    { "synth_mix_flugel", "Synth Mixer Flugel", "FLUGEL", 0.0f },
    { "synth_mix_cornet", "Synth Mixer Cornet", "CORNET", 0.0f },
    { "synth_mix_krumet", "Synth Mixer Krumet", "KRUMET", 0.0f },
    { "synth_mix_post",   "Synth Mixer Post",   "POST HORN",   0.0f },
};
inline constexpr int kNumSynthMixFaders = (int) (sizeof (kSynthMixFaders) / sizeof (kSynthMixFaders[0]));
// Of these only the first is on the panel since 2027-01-02 (owner): one filter does nearly what each of the brass networks does, and the
// four sounds below took their places. Old presets and projects still sound them.
// The MX-1's own beside the filter (SynthSymphonizer::process), appended after every other parameter.
inline constexpr SynthFaderDef kSynthExtraFaders[] = {
    { "synth_oboe", "Synth Oboe", "OBOE", 0.0f },
    { "synth_banjo", "Synth Banjo", "BANJO", 0.0f },
    { "synth_strike", "Synth Strike", "STRIKE", 0.0f },
    { "synth_tuning", "Synth Tuning", "TUNING", 0.5f },
};
inline constexpr int kNumSynthExtraFaders = (int) (sizeof (kSynthExtraFaders) / sizeof (kSynthExtraFaders[0]));
// how far the Pulse opens at each note before it closes to its width (owner, 2027-01-02); the last parameter of all
inline constexpr SynthFaderDef kSynthBreathFader { "synth_breath", "Synth Pulse Breath", "BREATH", 0.0f };
// its Low Pass with four poles, as the MX-1's Custom Symphonizer (owner, 2027-01-02); a switch of its own, so that saved automation of
// synth_ftype keeps its meaning
inline constexpr const char* kParamSynthFourPole = "synth_24db";
// The MX-1's Solo Symphonizer (owner, 2027-01-02): a second synthesizer beside the first, on the highest note alone, always through the
// four-pole filter. One envelope opens the filter and the volume.
inline constexpr SynthFaderDef kSoloFaders[] = {
    { "solo_16", "Solo 16'", "16'", 0.0f },
    { "solo_8", "Solo 8'", "8'", 1.0f },
    { "solo_4", "Solo 4'", "4'", 0.0f },
    { "solo_tuning", "Solo Tuning", "TUNING", 0.5f },
    { "solo_cutoff", "Solo Filter Tune", "FILTER TUNE", 0.45f },
    { "solo_res", "Solo Resonance", "RESONANCE", 0.3f },
    { "solo_env", "Solo Filter Range", "FILTER RANGE", 0.4f },
    { "solo_kbd", "Solo Filter Follow", "FOLLOW", 0.5f },
    { "solo_attack", "Solo Attack", "ATTACK", 0.25f },
    { "solo_decay", "Solo Decay", "DECAY", 0.5f },
    { "solo_sustain", "Solo Sustain", "SUSTAIN", 0.7f },
    { "solo_release", "Solo Release", "RELEASE", 0.35f },
    { "solo_trem_depth", "Solo Tremolo Depth", "TREM DEPTH", 0.0f },
    { "solo_trem_speed", "Solo Tremolo Speed", "TREM SPEED", 0.5f },
    { "solo_vibrato", "Solo Vibrato", "VIBRATO", 0.3f },
    { "solo_volume", "Solo Volume", "VOLUME", 0.6f },
};
inline constexpr int kNumSoloFaders = (int) (sizeof (kSoloFaders) / sizeof (kSoloFaders[0]));
inline constexpr const char* kParamSoloOn = "solo_on", *kParamSoloWave = "solo_wave", *kParamSoloManual = "solo_manual";
// the strings' volume on the lower manual (str_volume: on the upper one, and on both before 2027-01-02), and the MX-1's Double Bass 16' on
// the pedals with its own
inline constexpr const char* kParamStringVolumeLower = "str_volume_lower", *kParamStringsBass = "str_double_bass", *kParamStringsPedalVolume = "str_volume_pedal";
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
    { "Off", "Ensemble", "Celeste" } };
inline constexpr ComboRocker kComboEnsembleManual = { { kParamEnsembleManual, "To Ens.", "", "Swell", "Great", C::Slate, "" }, kParamEnsembleManual, nullptr,
    { "Swell", "Both", "Great" }, "To Ens." };
inline constexpr ComboRocker kComboWow = { { "wow_on", "Wow Wow", "", "Mute", "On", C::Green, "" }, "wow_on", "wow_full",
    { "Mute", "On", "Full" } };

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
// and with the Leslie 102/103 as MODE (owner, 2026-12-30): the two cabinets by their names, on the same parameters
inline constexpr const char* kCabinetWords[3] = { "103", "Both", "102" };
inline constexpr int kStereoMain = 0, kStereoBoth = 1, kStereoLeslie = 2;
inline constexpr ComboRocker kComboStereoSwell = { { kParamStereoSwell, "Swell", "", "Main", "Leslie", C::Ivory, "" }, kParamStereoSwell, nullptr,
    { "Main", "Both", "Leslie" }, "Swell" };
inline constexpr ComboRocker kComboStereoGreat = { { kParamStereoGreat, "Great", "", "Main", "Leslie", C::Ivory, "" }, kParamStereoGreat, nullptr,
    { "Main", "Both", "Leslie" }, "Great" };
inline constexpr ComboRocker kComboStereoTibia = { { kParamStereoTibia, "Tibia", "", "Main", "Leslie", C::Ivory, "" }, kParamStereoTibia, nullptr,
    { "Main", "Both", "Leslie" }, "Tibia" };
inline constexpr ComboRocker kComboStereoReed = { { kParamStereoReed, "Reeds", "", "Main", "Leslie", C::Gold, "" }, kParamStereoReed, nullptr,
    { "Main", "Both", "Leslie" }, "Reeds" };

inline constexpr int kNumSwellTabs  = (int) (sizeof (kSwellTabs)  / sizeof (TabDef));
inline constexpr int kNumEffectTabs = (int) (sizeof (kEffectTabs) / sizeof (TabDef));

// Accomp 8' (owner, 2026-12-23, from the drawings): not a voice but the level of the Great's 8' voices. On the
// Lincolnwood / Festival (Dwg. 5B) the tab loads every 8' group of the lower manual to ground, 47K up (SOFT)
// or 150K down (MED.), and Solo 8' takes the load off. Heritage, DSA and T2 print SOFT / FULL; the GAK25H has
// two tabs, Med and Full. Med. is the level the voices always had, so it is the default. After every other parameter.
inline constexpr const char* kParamAccompLevel = "gr_accomp_level";   // Soft / Med.
inline constexpr TabDef kAccompTab = { kParamAccompLevel, "Accomp", "8'", "Soft", "Med.", C::Black, "" };

inline constexpr int kNumGreatTabs  = (int) (sizeof (kGreatTabs)  / sizeof (TabDef));
inline constexpr int kNumRockerTabs = (int) (sizeof (kRockerTabs) / sizeof (TabDef));
inline constexpr int kNumLeslieTabs = (int) (sizeof (kLeslieTabs) / sizeof (TabDef));

// Other parameter IDs
inline constexpr const char* kParamPedLevel   = "ped_level";   // choice Soft / Med. / Full
inline constexpr const char* kParamGlide      = "glide";       // momentary glide switch (also CC64)
// The H25R's foot-played Wow Wow (owner, 2026-12-30; see dsp/PedalWow.h): On or Off, and where the
// foot is: the expression pedal's shoe plays it while it is on (2026-12-31).
inline constexpr const char* kParamPedalWow = "pedal_wow";
inline constexpr const char* kParamPedalWowFoot = "pedal_wow_foot";
inline constexpr const char* kParamExpression = "expression";  // swell shoe (also CC11)
inline constexpr const char* kParamMaster     = "master";
inline constexpr const char* kParamTune       = "tune";        // cents
inline constexpr const char* kParamClean      = "clean";       // no longer used (2026-12-09); kept so old states load
inline constexpr const char* kParamDrive      = "drive";       // power amp drive, dB (0.8.0)
inline constexpr const char* kParamMidiLayout = "midi_layout"; // choice
// Split point of the one-channel layout (owner, 2026-12-19): the lowest Swell note, C3..C6 (MIDI names;
// value 0 = C3 = MIDI 48). Below it the Great, below C2 the pedal. Default C4, as before.
inline constexpr const char* kParamSplitNote  = "split_note";
// The MIDI channel each division answers without the split (owner, 2026-12-26): value 0 = channel 1. Swell, Great, pedal.
inline constexpr const char* kParamMidiChannels[3] = { "midi_ch_swell", "midi_ch_great", "midi_ch_pedal" };
inline constexpr int kSplitFirstMidi = 48, kSplitLastMidi = 84, kSplitDefaultMidi = 60;

// ---------------------------------------------------------------- tabs that are not plain switches
constexpr bool sameId (const char* a, const char* b) noexcept
{
    while (*a != 0 && *a == *b) { ++a; ++b; }
    return *a == *b;
}

// the old Accomp 8' voice: Off / Soft / Med., only a parameter now
constexpr bool isOldAccomp (const char* id) noexcept { return sameId (id, "gr_accomp8"); }

// The Pedal Volume tabs: the level each one sets (0 Soft, 1 Med., 2 Full), or -1 for any other tab.
constexpr int pedalLevelOfTab (const char* id) noexcept
{
    return sameId (id, "ped_soft") ? 0 : sameId (id, "ped_med") ? 1 : sameId (id, "ped_full") ? 2 : -1;
}

// ---------------------------------------------------------------- what the flutes are called
// Each organ has its own words for them (owner, 2026-12-31). On the Lincolnwood Flute, and the pipe organ's names for the high ones: Quint
// 5 1/3', Nazard 2 2/3', Piccolo 2', Tierce 1 3/5', Larigot 1 1/3', Fife 1'. On the H25R every one of them is a Tibia, the Melodia too. Only the lettering changes: a tab keeps its parameter, whose name in the
// DAW stays the one it has with the Lincolnwood. The Ensemble's and the stereo's rockers for the flutes follow.
// No tab changes its pitch or its place from one organ to another (owner, 2027-01-02): a registration stays the one that was set.
inline constexpr const char* kFluteTabs[] = { "sw_flute16", "sw_flute8", "sw_flute4", "sw_piccolo2", "sw_quint513", kParamNazard, kParamTibia135,
                                              kParamTibia113, kParamTibia1, "gr_melodia8", "gr_flute4", kParamGreatTibia223, kParamGreatTibia2 };
inline constexpr const char* kFluteRockers[] = { kParamEnsTibia, kParamStereoTibia };
constexpr const char* fluteNameOn (int organ, const char* id) noexcept   // null: its own name
{
    const bool h25r = organ == 1;
    for (auto* t : kFluteTabs) if (sameId (t, id)) return h25r ? "Tibia" : nullptr;
    for (auto* t : kFluteRockers) if (sameId (t, id)) return h25r ? "Tibias" : "Flutes";
    return nullptr;
}

// ---------------------------------------------------------------- tab of each engine voice
// Voice order (dsp/Voicing.h): the Swell tabs, the effect voices, the Great tabs after Accomp,
// Accomp 8', then Nazard 2 2/3', Kinura 8', Tibia 1 3/5' and Tibia 1', the Great's Tibia 2 2/3' and 2', Piano, Tibia 1 1/3',
// Diapason 8', Octave 4', Xylophone, the MX-1's Clarinet 16' and Cornet 16'.
constexpr const char* voiceTabId (int voice) noexcept
{
    return voice < kVoiceEffectBase ? kSwellTabs[voice - kVoiceSwellBase].id
         : voice < kVoiceGreatBase  ? kEffectTabs[kNumEffectSwitches + voice - kVoiceEffectBase].id
         : voice < kVoiceAccomp     ? kGreatTabs[1 + voice - kVoiceGreatBase].id
         : voice == kVoiceAccomp    ? kGreatTabs[0].id
         : voice == kVoiceNazard    ? kNazardTab.id
         : voice == kVoiceKinura    ? kKinuraTab.id
         : voice == kVoiceTibia135  ? kTibia135Tab.id
         : voice == kVoiceTibia1    ? kTibia1Tab.id
         : voice == kVoiceGreatTibia223 ? kGreatTibia223Tab.id
         : voice == kVoiceGreatTibia2 ? kGreatTibia2Tab.id
         : voice == kVoicePiano     ? kPianoTab.id
         : voice == kVoiceTibia113  ? kTibia113Tab.id
         : voice == kVoiceSwellDiapason ? kSwellDiapasonTab.id
         : voice == kVoiceOctave    ? kOctaveTab.id
         : voice == kVoiceXylophone ? kXylophoneTab.id
         : voice == kVoiceClarinet16 ? kClarinet16Tab.id
                                    : kCornet16Tab.id;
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
static_assert (kVoiceAccomp + 1 == kVoiceNazard && kVoiceNazard + 1 == kVoiceKinura && kVoiceKinura + 1 == kVoiceTibia135
               && kVoiceTibia135 + 1 == kVoiceTibia1 && kVoiceTibia1 + 1 == kVoiceGreatTibia223
               && kVoiceGreatTibia223 + 1 == kVoiceGreatTibia2 && kVoiceGreatTibia2 + 1 == kVoicePiano
               && kVoicePiano + 1 == kVoiceTibia113 && kVoiceTibia113 + 1 == kVoiceSwellDiapason
               && kVoiceSwellDiapason + 1 == kVoiceOctave && kVoiceOctave + 1 == kVoiceXylophone && kVoiceXylophone + 1 == kVoiceClarinet16
               && kVoiceClarinet16 + 1 == kVoiceCornet16 && kVoiceCornet16 + 1 == kNumVoices,
               "Accomp 8', then Nazard 2 2/3', Kinura 8', the Swell's two Tibias, the Great's two, Piano, Tibia 1 1/3', Diapason, Octave, Xylophone and the MX-1's two 16' reeds are the last voices");
static_assert (sameId (voiceTabId (kVoiceNazard), kParamNazard), "kVoiceNazard");
static_assert (sameId (voiceTabId (kVoiceKinura), kParamKinura), "kVoiceKinura");
static_assert (sameId (voiceTabId (kVoiceTibia135), kParamTibia135) && sameId (voiceTabId (kVoiceTibia1), kParamTibia1), "the Tibias");
static_assert (sameId (voiceTabId (kVoiceGreatTibia223), kParamGreatTibia223) && sameId (voiceTabId (kVoiceGreatTibia2), kParamGreatTibia2), "the Great's Tibias");
static_assert (sameId (voiceTabId (kVoicePiano), kParamPiano), "kVoicePiano");
static_assert (sameId (voiceTabId (kVoiceTibia113), kParamTibia113), "kVoiceTibia113");
static_assert (sameId (voiceTabId (kVoiceSwellDiapason), kParamSwellDiapason) && sameId (voiceTabId (kVoiceOctave), kParamOctave)
               && sameId (voiceTabId (kVoiceXylophone), kParamXylophone), "Diapason, Octave, Xylophone");
static_assert (sameId (voiceTabId (kVoiceClarinet16), kParamClarinet16) && sameId (voiceTabId (kVoiceCornet16), kParamCornet16), "the MX-1's 16' reeds");
constexpr bool drawbarsMatchTabs() noexcept
{
    for (const auto& d : kDrawbars) if (! sameId (voiceTabId (d.voice), d.tab)) return false;
    return true;
}
static_assert (drawbarsMatchTabs(), "each drawbar is the level of its own tab");
static_assert (isOldAccomp (voiceTabId (kVoiceAccomp)), "the old Accomp 8' is the first Great parameter");
static_assert (sameId (voiceTabId (kVoiceQuint), "sw_quint513"), "kVoiceQuint");
static_assert (sameId (voiceTabId (kVoiceToneColor), "sw_tonecolor"), "kVoiceToneColor");
static_assert (sameId (voiceTabId (kVoiceChimes), "fx_chimes"), "kVoiceChimes");
static_assert (soloTabsMatchFamilies(), "kFamilySolo points at the Solo tabs");
static_assert (sameId (kEffectTabs[kNumEffectSwitches].id, "fx_accordion"), "kNumEffectSwitches");
static_assert (sameId (kRockerTabs[kFirstControlRocker].id, "aoc_full"), "kFirstControlRocker");
static_assert (sameId (kRockerTabs[kFirstPedalRocker].id, "ped_bourdon16"), "kFirstPedalRocker");
static_assert (sameId (kLeslieTabs[0].id, kParamLeslieTrem) && sameId (kLeslieTabs[1].id, kParamLeslieExt), "kLeslieTabs");
} // namespace lowrey
