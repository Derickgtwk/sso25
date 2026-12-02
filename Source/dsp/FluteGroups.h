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
// Filter of each group: a 4-pole low-pass (two 2-pole stages, Q1 and Q2), then gain. fc is the
// filter's corner, where it is 3 dB down, as the voice chart's cycles figures are read: the
// poles sit above it (fc / 0.435 for two Q 0.5 stages, see lowpassCornerRatio). With the poles
// at fc the top keys of each group lost 5-12 dB and the level jumped at every group boundary.
// These are plain RC filters in the organ, so they have no resonance: Q 0.5 makes each stage
// two real poles. Only the doubler coils (3400 / 4800) are tuned and resonant.
// Cut-offs come from the low-pass ladder 212, 300, 425, 600, 850, 1200, 1700, 2400, 3400,
// 4800 (there is no low-pass above 4800; do not confuse the top two with the DBLR coils, which
// share their frequencies). Owner rule (2026-12-01): a group of 4' sits one step-pair of the
// ladder (about an octave) above the same group of 8' (212 -> 425, 300 -> 600 ...), 2' one more
// above 4', capped at 4800; the same doubling goes from 5 1/3' to 2 2/3'. Exception from the
// voice chart (both manuals, owner 2026-12-02): 4' group 7 (F6-C7) is "3400~ DBLR", not 2400. (Tone Color, the
// "2 2/3'" collector, plays the same pitch as the Quint: only these filters differ.) By design the top
// group goes back to 3400 on 2' (group 7) and on 2 2/3' (group 9). The mutations repeat at the
// top but never use the coils.
// Keys that the doubler coils play (4' and 2' above E7) go through these groups too: the coil
// output is a tone like any other.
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
    float q1, q2;            // Q of the two 2-pole stages
    float gain;              // linear gain after the filter
};

struct FluteGroupSet
{
    int numGroups;
    FluteGroup g[kMaxFluteGroups];
};

// Indexed by Footage: F16, F8, F4, F2, F513, F223.
inline constexpr FluteGroupSet kFluteGroups[kNumFootages] = {
    /* 16' */ { 5, { { 36, 64,  212, 0.50f, 0.50f, 1.0f }, { 65, 70,  212, 0.50f, 0.50f, 1.0f },
                     { 71, 76,  300, 0.50f, 0.50f, 1.0f }, { 77, 82,  425, 0.50f, 0.50f, 1.0f },
                     { 83, 96,  600, 0.50f, 0.50f, 1.0f } } },
    /* 8'  */ { 7, { { 36, 58,  212, 0.50f, 0.50f, 1.0f }, { 59, 64,  300, 0.50f, 0.50f, 1.0f },
                     { 65, 70,  425, 0.50f, 0.50f, 1.0f }, { 71, 76,  600, 0.50f, 0.50f, 1.0f },
                     { 77, 82,  850, 0.50f, 0.50f, 1.0f }, { 83, 88, 1200, 0.50f, 0.50f, 1.0f },
                     { 89, 96, 1200, 0.50f, 0.50f, 1.0f } } },
    /* 4'  */ { 7, { { 36, 58,  425, 0.50f, 0.50f, 1.0f }, { 59, 64,  600, 0.50f, 0.50f, 1.0f },
                     { 65, 70,  850, 0.50f, 0.50f, 1.0f }, { 71, 76, 1200, 0.50f, 0.50f, 1.0f },
                     { 77, 82, 1700, 0.50f, 0.50f, 1.0f }, { 83, 88, 2400, 0.50f, 0.50f, 1.0f },
                     { 89, 96, 3400, 0.50f, 0.50f, 1.0f } } },
    /* 2'  */ { 7, { { 36, 58,  850, 0.50f, 0.50f, 1.0f }, { 59, 64, 1200, 0.50f, 0.50f, 1.0f },
                     { 65, 70, 1700, 0.50f, 0.50f, 1.0f }, { 71, 76, 2400, 0.50f, 0.50f, 1.0f },
                     { 77, 82, 3400, 0.50f, 0.50f, 1.0f }, { 83, 88, 4800, 0.50f, 0.50f, 1.0f },
                     { 89, 96, 3400, 0.50f, 0.50f, 1.0f } } },
    /* 5 1/3' */ { 8, { { 36, 51,  212, 0.50f, 0.50f, 1.0f }, { 52, 57,  300, 0.50f, 0.50f, 1.0f },
                        { 58, 63,  425, 0.50f, 0.50f, 1.0f }, { 64, 69,  600, 0.50f, 0.50f, 1.0f },
                        { 70, 75,  850, 0.50f, 0.50f, 1.0f }, { 76, 81, 1200, 0.50f, 0.50f, 1.0f },
                        { 82, 87, 1700, 0.50f, 0.50f, 1.0f }, { 88, 96, 2400, 0.50f, 0.50f, 1.0f } } },
    /* 2 2/3' */ { 9, { { 36, 51,  425, 0.50f, 0.50f, 1.0f }, { 52, 57,  600, 0.50f, 0.50f, 1.0f },
                        { 58, 63,  850, 0.50f, 0.50f, 1.0f }, { 64, 69, 1200, 0.50f, 0.50f, 1.0f },
                        { 70, 75, 1700, 0.50f, 0.50f, 1.0f }, { 76, 81, 2400, 0.50f, 0.50f, 1.0f },
                        { 82, 87, 3400, 0.50f, 0.50f, 1.0f }, { 88, 93, 4800, 0.50f, 0.50f, 1.0f },
                        { 94, 96, 3400, 0.50f, 0.50f, 1.0f } } },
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
