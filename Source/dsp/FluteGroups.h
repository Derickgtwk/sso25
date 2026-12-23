#pragma once
// Flute collector groups.
//
// In the organ the flute voices are not filtered note by note. The key switches gather the
// keys into collector groups (ranges of keys), and every group of a footage feeds one fixed
// tone filter. This table says which keys belong to which group, for each footage, and the
// filter each group feeds.
//
// Key ranges use MIDI note names as the plugin does (C2 = MIDI 36 = the lowest key, called C1
// in the Lowrey manual). Ranges are inclusive and must cover C2..C7 without gaps.
// Group layout given by the project owner (2026-12-01):
//   16'          : C2-E4, F4-A#4, B4-E5, F5-A#5, B5-C7
//   8' / 4' / 2' : C2-A#3, B3-E4, F4-A#4, B4-E5, F5-A#5, B5-E6, F6-C7
//   5 1/3', 2 2/3': C2-D#3, E3-A3, A#3-D#4, E4-A4, A#4-D#5, E5-A5, A#5-D#6, E6-A6,
//                  A#6-C7 (group 9, 2 2/3' only; on 5 1/3' those keys stay in group 8)
//
// Filter of each group: a 2-pole low-pass at fc, then gain. In the organ the flute groups feed
// the same triode tone filters as the other voices (service text p.314, Dwg. 5), plain RC
// networks with no resonance, so Q 0.5 (two real poles) like the triode filters of
// LowreyEngine.h. Same filter, same phase: a flute and a reed on one filter add up instead of
// cancelling (owner, 2026-12-03: Lowrey samples and manuals point to two poles). Only the
// doubler coils (3400 / 4800) are tuned and resonant, and so are the packs of Tone Color (kToneColorPack).
// The gains keep each group at the level it had with the earlier 4-pole filters (owner's
// voicing), measured as the average power of the group's keys: only the slope changed.
// Cut-offs come from the low-pass ladder 212, 300, 425, 600, 850, 1200, 1700, 2400, 3400,
// 4800 (there is no low-pass above 4800; do not confuse the top two with the DBLR coils, which
// share their frequencies). Owner rule (2026-12-01): a group of 4' sits one step-pair of the
// ladder (about an octave) above the same group of 8' (212 -> 425, 300 -> 600 ...), 2' one more
// above 4', capped at 4800; the same doubling goes from 5 1/3' to 2 2/3'. (Tone Color, the
// "2 2/3'" collector, is keyed from the Quint's tones: these filters and, in its groups 7-9, the
// doubler coils set it apart.) By design the top group goes back to 3400 on 2' (group 7) and on
// 2 2/3' (group 9). The Quint repeats at the top and never uses the coils.
// Keys that the doubler coils play (4' and 2' above E7, Tone Color from A#5) go through these groups
// too: the coil output is a tone like any other.
//
// This file can be regenerated from the "Flute Groups" table artifact (Copy C++ button).

#include "Voicing.h"

namespace lowrey
{
inline constexpr int kMaxFluteGroups = 9;

struct FluteGroup
{
    int firstMidi, lastMidi; // key range, inclusive
    float fc;                // low-pass cut-off, Hz
    float q;                 // Q of the 2-pole low-pass (0.5 = two real poles, no resonance)
    float gain;              // linear gain after the filter
};

struct FluteGroupSet
{
    int numGroups;
    FluteGroup g[kMaxFluteGroups];
};

// Indexed by Footage: F16, F8, F4, F2, F513, F223, FNazard.
inline constexpr FluteGroupSet kFluteGroups[kNumFootages] = {
    /* 16' */ { 5, { { 36, 64,  212, 0.50f, 0.83f }, { 65, 70,  212, 0.50f, 0.54f },
                     { 71, 76,  300, 0.50f, 0.54f }, { 77, 82,  425, 0.50f, 0.54f },
                     { 83, 96,  600, 0.50f, 0.48f } } },
    /* 8'  */ { 7, { { 36, 58,  212, 0.50f, 0.78f }, { 59, 64,  300, 0.50f, 0.54f },
                     { 65, 70,  425, 0.50f, 0.54f }, { 71, 76,  600, 0.50f, 0.54f },
                     { 77, 82,  850, 0.50f, 0.54f }, { 83, 88, 1200, 0.50f, 0.54f },
                     { 89, 96, 1200, 0.50f, 0.36f } } },
    /* 4'  */ { 7, { { 36, 58,  425, 0.50f, 0.78f }, { 59, 64,  600, 0.50f, 0.54f },
                     { 65, 70,  850, 0.50f, 0.54f }, { 71, 76, 1200, 0.50f, 0.54f },
                     { 77, 82, 1700, 0.50f, 0.53f }, { 83, 88, 2400, 0.50f, 0.54f },
                     { 89, 96, 2400, 0.50f, 0.45f } } },
    /* 2'  */ { 7, { { 36, 58,  850, 0.50f, 0.78f }, { 59, 64, 1200, 0.50f, 0.54f },
                     { 65, 70, 1700, 0.50f, 0.53f }, { 71, 76, 2400, 0.50f, 0.54f },
                     { 77, 82, 3400, 0.50f, 0.57f }, { 83, 88, 4800, 0.50f, 0.58f },
                     { 89, 96, 3400, 0.50f, 0.58f } } },
    /* 5 1/3' */ { 8, { { 36, 51,  212, 0.50f, 0.70f }, { 52, 57,  300, 0.50f, 0.54f },
                        { 58, 63,  425, 0.50f, 0.54f }, { 64, 69,  600, 0.50f, 0.54f },
                        { 70, 75,  850, 0.50f, 0.54f }, { 76, 81, 1200, 0.50f, 0.54f },
                        { 82, 87, 1700, 0.50f, 0.53f }, { 88, 96, 2400, 0.50f, 0.64f } } },
    /* 2 2/3' */ { 9, { { 36, 51,  425, 0.50f, 0.88f }, { 52, 57,  600, 0.50f, 0.81f },
                        { 58, 63,  850, 0.50f, 0.81f }, { 64, 69, 1200, 0.50f, 0.81f },
                        { 70, 75, 1700, 0.50f, 0.82f }, { 76, 81, 2400, 0.50f, 0.82f },
                        { 82, 87, 3400, 0.50f, 0.81f }, { 88, 93, 4800, 0.50f, 0.81f },
                        { 94, 96, 3400, 0.50f, 0.83f } } },
    // Nazard 2 2/3' (true pitch, 2026-12-18): the Tone Color's groups (owner). Its groups 7-9 are the
    // keys that the doubler coils play, A#5-D#6 on 3400, E6-A6 on 4800, A#6-C7 back on 3400, and their
    // low-passes sit on the same figures.
    /* Nazard */ { 9, { { 36, 51,  425, 0.50f, 0.88f }, { 52, 57,  600, 0.50f, 0.81f },
                        { 58, 63,  850, 0.50f, 0.81f }, { 64, 69, 1200, 0.50f, 0.81f },
                        { 70, 75, 1700, 0.50f, 0.82f }, { 76, 81, 2400, 0.50f, 0.82f },
                        { 82, 87, 3400, 0.50f, 0.81f }, { 88, 93, 4800, 0.50f, 0.81f },
                        { 94, 96, 3400, 0.50f, 0.83f } } },
};

// Tone Color below its coil keys (groups 1-6): the organ's own tone filter pack, P-5789, instead of the
// 2-pole low-pass (owner, 2026-12-23). In the pack a twin-T from the triode's plate back to its grid makes
// the gain peak near the printed figure, so the octave above the Quint, the tab's "2 2/3'", comes through.
// The circuit is drawn in the DSA (Dwg. 6) and Heritage DSO (Dwg. 5B) manuals. The resistor that tunes each
// pack is not printed: here it puts the peak on the printed figure. Three Heritage recordings have the
// 2 2/3' well above what the 2-pole low-pass gave (median about -4 dB against the 8', it was -17, now
// -6 to -10). The other flutes keep the 2-pole low-pass (owner, after listening).
// Nodal analysis of the pack, factored in s / (2 pi fc): a low-pass and two biquads, with the triode's
// inversion left out (every pack has it, and the other filters here have none). The gain keeps the
// average power of the group's keys at what the 2-pole low-pass gave.
inline constexpr int kToneColorPacks = 6;
struct TonePack
{
    double gain;
    double lpA1, lpA0;           // gain / (s^2 + A1 s + A0)
    double sec[2][5];            // (B2 s^2 + B1 s + B0) / (s^2 + A1 s + A0): B2, B1, B0, A1, A0
};
inline constexpr TonePack kToneColorPack[kToneColorPacks] = {
    /*  425 */ { 0.1638972, 3.479187, 2.821843,
                 { { 0.7933038, 7.636935, 9.615701, 0.442187, 1.129879 },
                   { 0.9940264, 0.6083775, -0.0006666377, 0.3935189, 0.003128749 } } },
    /*  600 */ { 0.1713167, 3.745637, 3.283374,
                 { { 0.7149633, 7.35517, 9.582661, 0.4292908, 1.115104 },
                   { 0.9929746, 0.6237293, -0.0004841557, 0.4446866, 0.003165184 } } },
    /*  850 */ { 0.3654499, 3.72618, 3.173875,
                 { { 0.6640595, 6.074181, 7.4044, 0.3878071, 1.073467 },
                   { 1.028428, 0.6648659, -0.0003643411, 1.175398, 0.008128676 } } },
    /* 1200 */ { 0.4347293, 3.887904, 3.420528,
                 { { 0.5851793, 5.193594, 6.250702, 0.3206531, 1.046715 },
                   { 1.038306, 0.6920016, -0.000241504, 1.17929, 0.005375223 } } },
    /* 1700 */ { 0.5014889, 3.686571, 3.089978,
                 { { 0.4930448, 4.396447, 5.259059, 0.3087563, 1.047428 },
                   { 1.063723, 0.6867392, -0.0001691845, 1.258983, 0.004080013 } } },
    /* 2400 */ { 0.4766636, 3.896612, 3.441679,
                 { { 0.4005538, 3.609966, 4.402018, 0.3198693, 1.052782 },
                   { 1.016782, 0.6842521, -0.0001194085, 0.7908142, 0.001635018 } } },
};

// Group of a key (0-based key index, key 0 = MIDI 36) for a footage; -1 if not covered.
inline int fluteGroupOfKey (Footage f, int key) noexcept
{
    const int midi = 36 + key;
    const FluteGroupSet& s = kFluteGroups[f];
    for (int i = 0; i < s.numGroups; ++i)
        if (midi >= s.g[i].firstMidi && midi <= s.g[i].lastMidi) return i;
    return -1;
}
} // namespace lowrey
