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
// Filter of each group: a 4-pole low-pass (two 2-pole stages, Q1 and Q2) at fc, then gain.
// Defaults use the eight triode filter frequencies of the quality control chassis
// (212, 300, 425, 600, 850, 1200, 1700, 2400). 16' and 8' follow the voice chart; 4', 2' and
// the mutations step the same filters up with the pitch. Keys that the doubler coils play
// (4' and 2' above E7) do not use these groups.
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
    /* 16' */ { 5, { { 36, 64,  212, 0.80f, 0.60f, 1.0f }, { 65, 70,  300, 0.80f, 0.60f, 1.0f },
                     { 71, 76,  425, 0.80f, 0.60f, 1.0f }, { 77, 82,  600, 0.80f, 0.60f, 1.0f },
                     { 83, 96,  600, 0.80f, 0.60f, 1.0f } } },
    /* 8'  */ { 7, { { 36, 58,  212, 0.80f, 0.60f, 1.0f }, { 59, 64,  300, 0.80f, 0.60f, 1.0f },
                     { 65, 70,  425, 0.80f, 0.60f, 1.0f }, { 71, 76,  600, 0.80f, 0.60f, 1.0f },
                     { 77, 82,  850, 0.80f, 0.60f, 1.0f }, { 83, 88, 1200, 0.80f, 0.60f, 1.0f },
                     { 89, 96, 1700, 0.80f, 0.60f, 1.0f } } },
    /* 4'  */ { 7, { { 36, 58,  425, 0.80f, 0.60f, 1.0f }, { 59, 64,  600, 0.80f, 0.60f, 1.0f },
                     { 65, 70,  850, 0.80f, 0.60f, 1.0f }, { 71, 76, 1200, 0.80f, 0.60f, 1.0f },
                     { 77, 82, 1700, 0.80f, 0.60f, 1.0f }, { 83, 88, 2400, 0.80f, 0.60f, 1.0f },
                     { 89, 96, 2400, 0.80f, 0.60f, 1.0f } } },
    /* 2'  */ { 7, { { 36, 58,  850, 0.80f, 0.60f, 1.0f }, { 59, 64, 1200, 0.80f, 0.60f, 1.0f },
                     { 65, 70, 1700, 0.80f, 0.60f, 1.0f }, { 71, 76, 2400, 0.80f, 0.60f, 1.0f },
                     { 77, 82, 2400, 0.80f, 0.60f, 1.0f }, { 83, 88, 2400, 0.80f, 0.60f, 1.0f },
                     { 89, 96, 2400, 0.80f, 0.60f, 1.0f } } },
    /* 5 1/3' */ { 8, { { 36, 51,  300, 0.80f, 0.60f, 1.0f }, { 52, 57,  425, 0.80f, 0.60f, 1.0f },
                        { 58, 63,  600, 0.80f, 0.60f, 1.0f }, { 64, 69,  850, 0.80f, 0.60f, 1.0f },
                        { 70, 75, 1200, 0.80f, 0.60f, 1.0f }, { 76, 81, 1700, 0.80f, 0.60f, 1.0f },
                        { 82, 87, 2400, 0.80f, 0.60f, 1.0f }, { 88, 96, 2400, 0.80f, 0.60f, 1.0f } } },
    /* 2 2/3' */ { 9, { { 36, 51,  600, 0.80f, 0.60f, 1.0f }, { 52, 57,  850, 0.80f, 0.60f, 1.0f },
                        { 58, 63, 1200, 0.80f, 0.60f, 1.0f }, { 64, 69, 1700, 0.80f, 0.60f, 1.0f },
                        { 70, 75, 2400, 0.80f, 0.60f, 1.0f }, { 76, 81, 2400, 0.80f, 0.60f, 1.0f },
                        { 82, 87, 2400, 0.80f, 0.60f, 1.0f }, { 88, 93, 2400, 0.80f, 0.60f, 1.0f },
                        { 94, 96, 2400, 0.80f, 0.60f, 1.0f } } },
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
