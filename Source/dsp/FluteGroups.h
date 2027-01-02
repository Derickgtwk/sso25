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
// Filter of each group: the rung of the flutes' ladder at fc (kToneFilterHz in Voicing.h: 2-pole RC
// low-passes, no resonance), reached at the group's gain. A figure that several groups use is one
// filter, whatever the footage, as in the organ, where the flute groups feed the same triode tone
// filters as the other voices (service text p.314, Dwg. 5). The reeds' ladder has the same filters, so
// a flute and a reed on one figure are in phase and add up instead of cancelling (owner, 2026-12-03:
// Lowrey samples and manuals point to two poles). Only the doubler coils (3400 / 4800) are tuned and
// resonant.
// The gains keep each group at the level it had with the earlier 4-pole filters (owner's
// voicing), measured as the average power of the group's keys: only the slope changed.
// Cut-offs come from the low-pass ladder 212, 300, 425, 600, 850, 1200, 1700, 2400, 3400,
// 4800 (on the Lincolnwood there is no low-pass above 4800; do not confuse the top two with the DBLR coils, which
// share their frequencies). Owner rule (2026-12-01): a group of 4' sits one step-pair of the
// ladder (about an octave) above the same group of 8' (212 -> 425, 300 -> 600 ...), 2' one more
// above 4', capped at 4800; the same doubling goes from 5 1/3' to 2 2/3'. (Tone Color, the
// "2 2/3'" collector, is keyed from the Quint's tones: these filters and, in its groups 7-9, the
// doubler coils set it apart.) By design the top group goes back to 3400 on 2' (group 7) and on
// 2 2/3' (group 9). The Quint repeats at the top and never uses the coils.
// Keys that the doubler coils play (4' and 2' above E7, Tone Color from A#5) go through these groups
// too: the coil output is a tone like any other.
//
// The table can be regenerated from the "Flute Groups" table artifact (Copy C++ button), without its Q column.

#include "Voicing.h"
#include "ToneGenerator.h"
#include "FiltersMX1.h"

namespace lowrey
{
inline constexpr int kMaxFluteGroups = 9;

struct FluteGroup
{
    constexpr FluteGroup() noexcept = default;
    constexpr FluteGroup (int first, int last, float hz, float level) noexcept
        : firstMidi (first), lastMidi (last), fc (hz), gain (level), filter (toneFilterOf (hz)) {}
    constexpr FluteGroup (int first, int last, FluteFilterMX1 own, float level) noexcept
        : firstMidi (first), lastMidi (last), gain (level), filter (own.index) {}

    int firstMidi = 0, lastMidi = 0; // key range, inclusive
    float fc = 0.0f;                 // cut-off, Hz: a figure of the ladder (the MX-1's filters have none)
    float gain = 0.0f;               // linear gain into the filter
    int filter = -1;                 // its rung (kToneFilterHz), or the MX-1's filter (kFluteFiltersMX1)
};

struct FluteGroupSet
{
    int numGroups;
    FluteGroup g[kMaxFluteGroups];
};

// Indexed by generator (ToneGenerator.h), then Footage: F16, F8, F4, F2, F513, F223, FNazard, F135, F1, F113.
inline constexpr FluteGroupSet kFluteGroups[kNumGenerators][kNumFootages] = {
  { // ---- Lincolnwood
    /* 16' */ { 5, { { 36, 64,  212, 0.83f }, { 65, 70,  212, 0.54f },
                     { 71, 76,  300, 0.54f }, { 77, 82,  425, 0.54f },
                     { 83, 96,  600, 0.48f } } },
    /* 8'  */ { 7, { { 36, 58,  212, 0.78f }, { 59, 64,  300, 0.54f },
                     { 65, 70,  425, 0.54f }, { 71, 76,  600, 0.54f },
                     { 77, 82,  850, 0.54f }, { 83, 88, 1200, 0.54f },
                     { 89, 96, 1200, 0.36f } } },
    /* 4'  */ { 7, { { 36, 58,  425, 0.78f }, { 59, 64,  600, 0.54f },
                     { 65, 70,  850, 0.54f }, { 71, 76, 1200, 0.54f },
                     { 77, 82, 1700, 0.53f }, { 83, 88, 2400, 0.54f },
                     { 89, 96, 2400, 0.45f } } },
    /* 2'  */ { 7, { { 36, 58,  850, 0.78f }, { 59, 64, 1200, 0.54f },
                     { 65, 70, 1700, 0.53f }, { 71, 76, 2400, 0.54f },
                     { 77, 82, 3400, 0.57f }, { 83, 88, 4800, 0.58f },
                     { 89, 96, 3400, 0.58f } } },
    /* 5 1/3' */ { 8, { { 36, 51,  212, 0.70f }, { 52, 57,  300, 0.54f },
                        { 58, 63,  425, 0.54f }, { 64, 69,  600, 0.54f },
                        { 70, 75,  850, 0.54f }, { 76, 81, 1200, 0.54f },
                        { 82, 87, 1700, 0.53f }, { 88, 96, 2400, 0.64f } } },
    /* 2 2/3' */ { 9, { { 36, 51,  425, 0.88f }, { 52, 57,  600, 0.81f },
                        { 58, 63,  850, 0.81f }, { 64, 69, 1200, 0.81f },
                        { 70, 75, 1700, 0.82f }, { 76, 81, 2400, 0.82f },
                        { 82, 87, 3400, 0.81f }, { 88, 93, 4800, 0.81f },
                        { 94, 96, 3400, 0.83f } } },
    // Nazard 2 2/3' (true pitch, 2026-12-18): the Tone Color's groups (owner). Its groups 7-9 are the
    // keys that the doubler coils play, A#5-D#6 on 3400, E6-A6 on 4800, A#6-C7 back on 3400, and their
    // low-passes sit on the same figures.
    /* Nazard */ { 9, { { 36, 51,  425, 0.88f }, { 52, 57,  600, 0.81f },
                        { 58, 63,  850, 0.81f }, { 64, 69, 1200, 0.81f },
                        { 70, 75, 1700, 0.82f }, { 76, 81, 2400, 0.82f },
                        { 82, 87, 3400, 0.81f }, { 88, 93, 4800, 0.81f },
                        { 94, 96, 3400, 0.83f } } },
    // The H25R's two Tibias on this generator go by the Lincolnwood's own logic, not by the H25R's groups (owner, 2026-12-31):
    // the 1' has the 2's key ranges a step-pair up, as the 2' has the 4's; the 1 3/5' has the figure the 2' has for the same
    // sounding pitch, four keys further up. Then the keys the coils play sit on their coil's figure, 3400 and 4800 by turns,
    // through every repetition.
    /* 1 3/5' */ { 8, { { 36, 54,  850, 0.88f }, { 55, 60, 1200, 0.81f }, { 61, 66, 1700, 0.82f },
                        { 67, 72, 2400, 0.82f }, { 73, 78, 3400, 0.81f }, { 79, 84, 4800, 0.81f },
                        { 85, 90, 3400, 0.81f }, { 91, 96, 4800, 0.81f } } },
    /* 1'     */ { 8, { { 36, 58, 1700, 0.88f }, { 59, 64, 2400, 0.82f }, { 65, 70, 3400, 0.81f },
                        { 71, 76, 4800, 0.81f }, { 77, 82, 3400, 0.81f }, { 83, 88, 4800, 0.81f },
                        { 89, 94, 3400, 0.81f }, { 95, 96, 4800, 0.81f } } },
    // The plugin's own 1 1/3': the Nazard's key ranges a step-pair up, then its coils' figures by turns
    /* 1 1/3' */ { 9, { { 36, 51,  850, 0.88f }, { 52, 57, 1200, 0.81f }, { 58, 63, 1700, 0.82f }, { 64, 69, 2400, 0.82f },
                        { 70, 75, 3400, 0.81f }, { 76, 81, 4800, 0.81f }, { 82, 87, 3400, 0.81f }, { 88, 93, 4800, 0.81f },
                        { 94, 96, 3400, 0.81f } } }
  },
  { // ---- H25R (Dwg. 5 and 6 of the R-1's half of the manual, checked against the R-2's): the groups and figures printed
    // there, the gains by the rule above. Its ladder starts at 150 and its breaks lie about two notes higher.
    // The Great (Dwg. 4) has the same, but for its 8', which goes over to its second group two notes later (kH25RGreat8Group2),
    // and its 2 2/3', whose lowest group is on 425 (kH25RGreat223Low). The 5 1/3' and Tone
    // Color are not on the H25R and keep the Lincolnwood's groups.
    /* 16'    */ { 6, { { 36, 66,  150, 0.83f }, { 67, 72,  212, 0.54f }, { 73, 78,  300, 0.54f },
                        { 79, 84,  425, 0.54f }, { 85, 90,  600, 0.54f }, { 91, 96,  850, 0.54f } } },
    /* 8'     */ { 8, { { 36, 52,  150, 0.78f }, { 53, 60,  212, 0.54f }, { 61, 66,  300, 0.54f },
                        { 67, 72,  425, 0.54f }, { 73, 78,  600, 0.54f }, { 79, 84,  850, 0.54f },
                        { 85, 90, 1200, 0.54f }, { 91, 96, 1700, 0.54f } } },
    /* 4'     */ { 8, { { 36, 54,  300, 0.78f }, { 55, 60,  425, 0.54f }, { 61, 66,  600, 0.54f },
                        { 67, 72,  850, 0.54f }, { 73, 78, 1200, 0.54f }, { 79, 84, 1700, 0.54f },
                        { 85, 90, 2400, 0.54f }, { 91, 96, 3400, 0.54f } } },
    /* 2'     */ { 8, { { 36, 54,  600, 0.78f }, { 55, 60,  850, 0.54f }, { 61, 66, 1200, 0.54f },
                        { 67, 72, 1700, 0.54f }, { 73, 78, 2400, 0.54f }, { 79, 84, 3400, 0.54f },
                        { 85, 90, 4800, 0.54f }, { 91, 96, 6800, 0.54f } } },
    /* 5 1/3' */ { 8, { { 36, 51,  212, 0.70f }, { 52, 57,  300, 0.54f },
                        { 58, 63,  425, 0.54f }, { 64, 69,  600, 0.54f },
                        { 70, 75,  850, 0.54f }, { 76, 81, 1200, 0.54f },
                        { 82, 87, 1700, 0.53f }, { 88, 96, 2400, 0.64f } } },
    /* 2 2/3' */ { 9, { { 36, 51,  425, 0.88f }, { 52, 57,  600, 0.81f },
                        { 58, 63,  850, 0.81f }, { 64, 69, 1200, 0.81f },
                        { 70, 75, 1700, 0.82f }, { 76, 81, 2400, 0.82f },
                        { 82, 87, 3400, 0.81f }, { 88, 93, 4800, 0.81f },
                        { 94, 96, 3400, 0.83f } } },
    /* Nazard */ { 8, { { 36, 53,  300, 0.88f }, { 54, 59,  600, 0.81f }, { 60, 65,  850, 0.81f },
                        { 66, 71, 1200, 0.81f }, { 72, 77, 1700, 0.81f }, { 78, 83, 2400, 0.81f },
                        { 84, 89, 3400, 0.81f }, { 90, 96, 4800, 0.81f } } },
    /* 1 3/5' */ { 8, { { 36, 50,  600, 0.88f }, { 51, 56,  850, 0.81f }, { 57, 62, 1200, 0.81f },
                        { 63, 68, 1700, 0.81f }, { 69, 74, 2400, 0.81f }, { 75, 80, 3400, 0.81f },
                        { 81, 86, 4800, 0.81f }, { 87, 92, 6800, 0.81f } } },
    /* 1'     */ { 8, { { 36, 54, 1200, 0.88f }, { 55, 60, 1700, 0.81f }, { 61, 66, 2400, 0.81f },
                        { 67, 72, 3400, 0.81f }, { 73, 78, 4800, 0.81f }, { 79, 84, 6800, 0.81f },
                        { 85, 90, 4800, 0.81f }, { 91, 96, 6800, 0.81f } } },
    // The 1 1/3' is not on the H25R: the figures its other Tibias have for the same tones
    /* 1 1/3' */ { 9, { { 36, 47,  600, 0.88f }, { 48, 53,  850, 0.81f }, { 54, 59, 1200, 0.81f }, { 60, 65, 1700, 0.81f },
                        { 66, 71, 2400, 0.81f }, { 72, 77, 3400, 0.81f }, { 78, 83, 4800, 0.81f }, { 84, 89, 6800, 0.81f },
                        { 90, 96, 4800, 0.81f } } }
  },
  { // ---- MX-1 (D-600, Dwg. 4): its keys' ranges, each on a filter of its own (FiltersMX1.h), all at one gain but for the two lowest of
    // the 16', which go through 100K instead of 68K. Its upper manual begins an octave above this one: that octave has the next filter
    // down, which its lower manual has for the same tones (Dwg. 8). The Great has the Swell's. The 1 3/5' and 1 1/3' are not on
    // it and have the filters of its 2' for the same tones; the Tone Color, the 2 2/3's.
    /* 16'    */ { 7, { { 36, 59, fluteFilterMX1 (.082, .33, 1800, .12), .3672f }, { 60, 65, fluteFilterMX1 (.056, .22, 1200, .068), .3672f },
                        { 66, 71, fluteFilterMX1 (.039, .18, 1000, .047), .54f }, { 72, 77, fluteFilterMX1 (.033, .12, 680, .033), .54f },
                        { 78, 83, fluteFilterMX1 (.022, .082, 470, .022), .54f }, { 84, 89, fluteFilterMX1 (.015, .056, 330, .018), .54f },
                        { 90, 96, fluteFilterMX1 (.01, .039, 220, .012), .54f } } },
    /* 8'     */ { 8, { { 36, 47, fluteFilterMX1 (.056, .22, 1200, .1), .54f }, { 48, 59, fluteFilterMX1 (.039, .18, 1000, .068), .54f },
                        { 60, 65, fluteFilterMX1 (.033, .12, 680, .033), .54f }, { 66, 71, fluteFilterMX1 (.022, .082, 470, .022), .54f },
                        { 72, 77, fluteFilterMX1 (.015, .056, 330, .018), .54f }, { 78, 83, fluteFilterMX1 (.01, .039, 240, .012), .54f },
                        { 84, 89, fluteFilterMX1 (.0082, .027, 160, .0082), .54f }, { 90, 96, fluteFilterMX1 (.0047, .018, 120, .0056), .54f } } },
    /* 4'     */ { 8, { { 36, 47, fluteFilterMX1 (.033, .12, 680, .047), .54f }, { 48, 59, fluteFilterMX1 (.022, .082, 470, .033), .54f },
                        { 60, 65, fluteFilterMX1 (.015, .056, 330, .015), .54f }, { 66, 71, fluteFilterMX1 (.01, .039, 240, .012), .54f },
                        { 72, 77, fluteFilterMX1 (.0082, .027, 160, .0082), .54f }, { 78, 83, fluteFilterMX1 (.0056, .022, 120, .0056), .54f },
                        { 84, 89, fluteFilterMX1 (.0039, .015, 82, .0039), .54f }, { 90, 96, fluteFilterMX1 (.0027, .01, 56, .0027), .54f } } },
    /* 2'     */ { 8, { { 36, 47, fluteFilterMX1 (.015, .056, 330, .027), .54f }, { 48, 59, fluteFilterMX1 (.01, .039, 240, .015), .54f },
                        { 60, 65, fluteFilterMX1 (.0082, .027, 160, .0082), .54f }, { 66, 71, fluteFilterMX1 (.0056, .022, 120, .0056), .54f },
                        { 72, 77, fluteFilterMX1 (.0039, .015, 82, .0039), .54f }, { 78, 83, fluteFilterMX1 (.0027, .01, 56, .0027), .54f },
                        { 84, 89, fluteFilterMX1 (.0018, .0068, 39, .0022), .54f }, { 90, 96, fluteFilterMX1 (.0012, .0047, 33, .0015), .54f } } },
    /* 5 1/3' */ { 8, { { 36, 47, fluteFilterMX1 (.039, .18, 1000, .047), .54f }, { 48, 59, fluteFilterMX1 (.027, .12, 620, .047), .54f },
                        { 60, 65, fluteFilterMX1 (.022, .082, 470, .022), .54f }, { 66, 71, fluteFilterMX1 (.015, .056, 330, .015), .54f },
                        { 72, 77, fluteFilterMX1 (.01, .039, 270, .01), .54f }, { 78, 83, fluteFilterMX1 (.0068, .027, 160, .0082), .54f },
                        { 84, 89, fluteFilterMX1 (.0047, .018, 120, .0056), .54f }, { 90, 96, fluteFilterMX1 (.0033, .012, 68, .0039), .54f } } },
    /* 2 2/3' */ { 8, { { 36, 47, fluteFilterMX1 (.022, .082, 470, .022), .54f }, { 48, 59, fluteFilterMX1 (.015, .056, 330, .022), .54f },
                        { 60, 65, fluteFilterMX1 (.01, .039, 220, .01), .54f }, { 66, 71, fluteFilterMX1 (.0068, .027, 160, .0082), .54f },
                        { 72, 77, fluteFilterMX1 (.0047, .018, 120, .0056), .54f }, { 78, 83, fluteFilterMX1 (.0033, .015, 82, .0039), .54f },
                        { 84, 89, fluteFilterMX1 (.0027, .01, 56, .0027), .54f }, { 90, 96, fluteFilterMX1 (.0015, .0068, 39, .0018), .54f } } },
    /* Nazard */ { 8, { { 36, 47, fluteFilterMX1 (.022, .082, 470, .022), .54f }, { 48, 59, fluteFilterMX1 (.015, .056, 330, .022), .54f },
                        { 60, 65, fluteFilterMX1 (.01, .039, 220, .01), .54f }, { 66, 71, fluteFilterMX1 (.0068, .027, 160, .0082), .54f },
                        { 72, 77, fluteFilterMX1 (.0047, .018, 120, .0056), .54f }, { 78, 83, fluteFilterMX1 (.0033, .015, 82, .0039), .54f },
                        { 84, 89, fluteFilterMX1 (.0027, .01, 56, .0027), .54f }, { 90, 96, fluteFilterMX1 (.0015, .0068, 39, .0018), .54f } } },
    /* 1 3/5' */ { 8, { { 36, 43, fluteFilterMX1 (.015, .056, 330, .027), .54f }, { 44, 55, fluteFilterMX1 (.01, .039, 240, .015), .54f },
                        { 56, 61, fluteFilterMX1 (.0082, .027, 160, .0082), .54f }, { 62, 67, fluteFilterMX1 (.0056, .022, 120, .0056), .54f },
                        { 68, 73, fluteFilterMX1 (.0039, .015, 82, .0039), .54f }, { 74, 79, fluteFilterMX1 (.0027, .01, 56, .0027), .54f },
                        { 80, 85, fluteFilterMX1 (.0018, .0068, 39, .0022), .54f }, { 86, 96, fluteFilterMX1 (.0012, .0047, 33, .0015), .54f } } },
    /* 1'     */ { 8, { { 36, 47, fluteFilterMX1 (.0082, .027, 160, .0082), .54f }, { 48, 59, fluteFilterMX1 (.0056, .022, 120, .0082), .54f },
                        { 60, 65, fluteFilterMX1 (.0039, .015, 82, .0039), .54f }, { 66, 71, fluteFilterMX1 (.0027, .01, 56, .0027), .54f },
                        { 72, 77, fluteFilterMX1 (.0018, .0068, 39, .0022), .54f }, { 78, 84, fluteFilterMX1 (.0012, .0047, 33, .0015), .54f },
                        { 85, 89, fluteFilterMX1 (.0018, .0068, 39, .0022), .54f }, { 90, 96, fluteFilterMX1 (.0012, .0047, 33, .0015), .54f } } },
    /* 1 1/3' */ { 8, { { 36, 40, fluteFilterMX1 (.015, .056, 330, .027), .54f }, { 41, 52, fluteFilterMX1 (.01, .039, 240, .015), .54f },
                        { 53, 58, fluteFilterMX1 (.0082, .027, 160, .0082), .54f }, { 59, 64, fluteFilterMX1 (.0056, .022, 120, .0056), .54f },
                        { 65, 70, fluteFilterMX1 (.0039, .015, 82, .0039), .54f }, { 71, 76, fluteFilterMX1 (.0027, .01, 56, .0027), .54f },
                        { 77, 82, fluteFilterMX1 (.0018, .0068, 39, .0022), .54f }, { 83, 96, fluteFilterMX1 (.0012, .0047, 33, .0015), .54f } } }
  }
};

// Every group of the table feeds a filter that exists.
constexpr bool fluteGroupsOnLadder() noexcept
{
    // by index: MSVC does not take a range-for over the rows of this table as a constant
    for (int organ = 0; organ < kNumGenerators; ++organ)
        for (int f = 0; f < kNumFootages; ++f)
            for (int i = 0; i < kFluteGroups[organ][f].numGroups; ++i)
                if (kFluteGroups[organ][f].g[i].filter < 0) return false;
    return true;
}
static_assert (fluteGroupsOnLadder(), "a flute group has a cut-off that is not in kToneFilterHz");

// Group of a key (0-based key index, key 0 = MIDI 36) for a footage; -1 if not covered.
inline constexpr int kH25RGreat8Group2 = 19;   // G2 (Lowrey's name), key 0 = C1
inline constexpr FluteGroup kH25RGreat223Low { 36, 53, 425, 0.88f };
inline int fluteGroupOfKey (Footage f, int key, int generator = GenLincolnwood) noexcept
{
    const int midi = 36 + key;
    const FluteGroupSet& s = kFluteGroups[generator][f];
    for (int i = 0; i < s.numGroups; ++i)
        if (midi >= s.g[i].firstMidi && midi <= s.g[i].lastMidi) return i;
    return -1;
}
} // namespace lowrey
