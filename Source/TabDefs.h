#pragma once
// Shared definition of every stop tab and rocker tab on the panel.
// The order of the voice tabs here is the order of the voice table in the engine
// (see dsp/Voicing.h), so do not reorder one without the other.

namespace lowrey
{
enum class TabColour { Ivory, Bordo, Black, Slate };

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
    { "sw_tonecolor",   "Tone Color","5 1/3'-2 2/3'", "", "", C::Black, "" },
};

// ---------------------------------------------------------------- Special Effects, 9 tabs
// The first three are switches for the sustain/attack circuits, the other six are voices.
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

// ---------------------------------------------------------------- Great (lower manual), 14 tabs
// gr_accomp8 is a three-state choice (Off / Soft / Med.); the rest are on/off.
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

// ---------------------------------------------------------------- Rocker tabs (no Leslie, no reverb)
// ped_soft / ped_med / ped_full are drawn as three tabs but drive one choice parameter (ped_level).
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
    /*14*/ { "brilliance_full","Brilliance",    "", "Normal", "Full",    C::Ivory, "" },
    /*15*/ { "ped_bourdon16",  "Pedal Bourdon 16'",     "", "", "",      C::Ivory, "" },
    /*16*/ { "ped_stringbass8","Pedal String Bass 8'",  "", "", "",      C::Ivory, "" },
    /*17*/ { "ped_sust_long",  "Pedal Sust.",   "", "Med.",   "Long",    C::Black, "" },
    /*18*/ { "ped_sust_on",    "Pedal Sust.",   "", "Off",    "On",      C::Black, "" },
    /*19*/ { "ped_soft",       "Pedal Soft",    "", "", "",              C::Ivory, "" },
    /*20*/ { "ped_med",        "Pedal Med.",    "", "", "",              C::Ivory, "" },
    /*21*/ { "ped_full",       "Pedal Full",    "", "", "",              C::Ivory, "" },
};

inline constexpr int kNumSwellTabs  = (int) (sizeof (kSwellTabs)  / sizeof (TabDef));
inline constexpr int kNumEffectTabs = (int) (sizeof (kEffectTabs) / sizeof (TabDef));
inline constexpr int kNumGreatTabs  = (int) (sizeof (kGreatTabs)  / sizeof (TabDef));
inline constexpr int kNumRockerTabs = (int) (sizeof (kRockerTabs) / sizeof (TabDef));

// Other parameter IDs
inline constexpr const char* kParamPedLevel   = "ped_level";   // choice Soft / Med. / Full
inline constexpr const char* kParamGlide      = "glide";       // momentary glide switch (also CC64)
inline constexpr const char* kParamExpression = "expression";  // swell shoe (also CC11)
inline constexpr const char* kParamMaster     = "master";
inline constexpr const char* kParamTune       = "tune";        // cents
inline constexpr const char* kParamMidiLayout = "midi_layout"; // choice
} // namespace lowrey
