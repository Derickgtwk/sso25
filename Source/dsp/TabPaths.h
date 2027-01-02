#pragma once
// The tabs' paths: from the key collectors to the inputs of the quality control chassis.
//
// The keyed tones are summed into collectors, one per keying system and footage: whole (slot 0) and by flute group
// (slots 1 up). A tab connects collectors to inputs of its manual's chassis (kVoices, kFluteGroups), each connection
// at a gain of its own: a Link. Several tabs often share a connection, so the audio loop does not follow the tabs: it
// follows the paths, one for each pair of collector and input, whose gain is the sum of its tabs' gains. The sound is
// the same (everything between the two is linear), and each path is summed once however many of its tabs are down.
#include "Voicing.h"
#include "FluteGroups.h"
#include "FiltersMX1.h"
#include "VoicesMX1.h"
#include <algorithm>

namespace lowrey
{
// upper key contacts; upper 8'-4'-2' firing points (neons); lower key contacts
enum KeyingSystem { KeyedDirect = 0, KeyedByNeon, KeyedLower, kNumKeyings };

constexpr bool isDirectFootage (Footage f) noexcept { return f == F16 || f == F513 || f == F223 || f == FNazard || f == F135 || f == F113; }
constexpr KeyingSystem keyingOf (Manual m, Footage f) noexcept { return m == Lower ? KeyedLower : (isDirectFootage (f) ? KeyedDirect : KeyedByNeon); }

inline constexpr int kCollectorSlots = 1 + kMaxFluteGroups;
inline constexpr int kNumCollectors = kNumKeyings * kNumFootages * kCollectorSlots;
constexpr int collectorOf (KeyingSystem k, int footage, int slot) noexcept { return ((int) k * kNumFootages + footage) * kCollectorSlots + slot; }

// inputs of one manual's chassis: the flutes' ladder, the reeds' ladder, the string amp, and the two networks of
// single tabs (Kinura's coil, Vox Humana's coupling)
enum ChassisInput { FluteIn = 0, ReedIn = kNumToneFilters, StringIn = 2 * kNumToneFilters, KinuraIn, VoxIn, PianoOut, H25RNetIn, MX1ReedIn = H25RNetIn + 4,
                    MX1DiapasonIn = MX1ReedIn + ReedsMX1::kNumVoices, MX1StringIn = MX1DiapasonIn + kNumDiapasonFiltersMX1,
                    MX1PresetIn = MX1StringIn + StringsMX1::kInputs, MX1FluteIn = MX1PresetIn + PresetsMX1::kNumVoices, kNumChassisInputs = MX1FluteIn + kNumFluteFiltersMX1 };

constexpr int chassisInputOf (Dest d) noexcept
{
    if (d >= MX1Cello) return (int) MX1PresetIn + ((int) d - (int) MX1Cello);
    return d >= CelloNet ? (int) H25RNetIn + ((int) d - (int) CelloNet) : d == StrAmp ? (int) StringIn : d == KinuraCoil ? (int) KinuraIn : d == PianoIn ? (int) PianoOut : d == VoxCoupling ? (int) VoxIn : (int) ReedIn + ((int) d - (int) Form212);
}

// The tabs that take some of a footage's groups name the Lincolnwood's (Grps and into in Voicing.h). The H25R's 8' and 4'
// have one more at the bottom (150 on the 8') and then the same ladder: a tab's groups there are the ones on the same
// figures, one further up, with the extra one joining the lowest.
constexpr unsigned groupsOn (int generator, unsigned groups) noexcept
{
    return generator == GenLincolnwood || groups == kAllGroups ? groups : (groups << 1) | (groups & 1u);
}
constexpr int groupInto (int generator, int into) noexcept { return generator == GenLincolnwood || into == 0 ? into : into + 1; }

// Calls link (voice, manual, collector, input, gain) for every connection of the voice table with that generator.
template <typename F> constexpr void forEachLink (int generator, F&& link)
{
    for (const H25RComp& c : ownWiringOf (generator))   // the tabs it wires in its own way
        {
            const Manual m = kVoices[c.voice].manual;
            const KeyingSystem k = keyingOf (m, c.foot);
            const bool perGroup = c.dest == MX1Diapason || (c.dest >= MX1Viola && c.dest <= MX1Violina);
            if (c.dest == Flute || perGroup)   // the MX-1's: a filter for each key group
            {
                const FluteGroupSet& groups = kFluteGroups[generator][c.foot];
                for (int g = 0; g < groups.numGroups; ++g)
                    link (c.voice, (int) m, collectorOf (k, c.foot, 1 + g), c.dest == Flute ? (int) MX1FluteIn + groups.g[g].filter : (c.dest == MX1Diapason ? (int) MX1DiapasonIn : (int) MX1StringIn + ((int) c.dest - (int) MX1Viola) * StringsMX1::kGroups) + g,
                          c.gain * (c.dest == Flute ? groups.g[g].gain : 1.0f));
            }
            else if (c.groups == kAllGroups) link (c.voice, (int) m, collectorOf (k, c.foot, 0), chassisInputOf (c.dest), c.gain);
            else
                for (int g = 0; g < kMaxFluteGroups; ++g)
                    if (((c.groups >> g) & 1u) != 0) link (c.voice, (int) m, collectorOf (k, c.foot, 1 + g), chassisInputOf (c.dest), c.gain);
        }
    for (int v = 0; v < kNumVoices; ++v)
        for (int c = 0; c < (rewiredOn (generator, v) ? 0 : kVoices[v].numComps); ++c)
        {
            const Comp& cp = kVoices[v].comps[c];
            const Manual m = kVoices[v].manual;
            const KeyingSystem k = keyingOf (m, cp.foot);
            if (cp.dest != Flute && cp.groups == kAllGroups)
            {
                link (v, (int) m, collectorOf (k, cp.foot, 0), chassisInputOf (cp.dest), cp.gain);
                continue;
            }
            const FluteGroupSet& groups = kFluteGroups[generator][cp.foot];
            const unsigned chosen = groupsOn (generator, cp.groups);
            const int into = groupInto (generator, cp.into);
            for (int g = 0; g < groups.numGroups; ++g)
            {
                if (((chosen >> g) & 1u) == 0) continue;
                const bool great223Low = generator == GenH25R && m == Lower && cp.foot == FNazard && g == 0;
                const FluteGroup& fg = great223Low ? kH25RGreat223Low : groups.g[into > 0 ? into - 1 : g];
                if (cp.dest == Flute) link (v, (int) m, collectorOf (k, cp.foot, 1 + g), (int) (generator == GenMX1 ? MX1FluteIn : FluteIn) + fg.filter, cp.gain * fg.gain);
                else                  link (v, (int) m, collectorOf (k, cp.foot, 1 + g), chassisInputOf (cp.dest), cp.gain);
            }
        }
}

constexpr int countLinks (int generator)
{
    int n = 0;
    forEachLink (generator, [&n] (int, int, int, int, float) { ++n; });
    return n;
}

class TabPaths
{
public:
    static constexpr int kNumLinks = std::max ({ countLinks (GenLincolnwood), countLinks (GenH25R), countLinks (GenMX1) });

    explicit TabPaths (int generator)
    {
        int n = 0;
        forEachLink (generator, [this, &n] (int voice, int manual, int from, int to, float gain)
        {
            int p = 0;
            while (p < numPaths && (paths[p].manual != manual || paths[p].from != from || paths[p].to != to)) ++p;
            if (p == numPaths) paths[numPaths++] = { manual, from, to, 0.0f };
            links[n++] = { voice, p, gain };
        });
        numLinks = n;
    }

    // The tabs' levels have moved: works out the gain of every path again. level: 0 for a tab that is up.
    void setLevels (const float (&level)[kNumVoices]) noexcept
    {
        for (int p = 0; p < numPaths; ++p) paths[p].gain = 0.0f;
        for (int i = 0; i < numLinks; ++i) paths[links[i].path].gain += links[i].gain * level[links[i].voice];
        numOpen = 0;
        for (int p = 0; p < numPaths; ++p)
            if (paths[p].gain != 0.0f) open[numOpen++] = paths[p];
    }

    // One sample: every open path, once. feed (manual, input, value) adds the value to that input.
    template <typename F> void run (const float (&collector)[kNumCollectors], F&& feed) const noexcept
    {
        for (int i = 0; i < numOpen; ++i) feed (open[i].manual, open[i].to, open[i].gain * collector[open[i].from]);
    }

    int count() const noexcept { return numPaths; }

private:
    struct Link { int voice = 0, path = 0; float gain = 0.0f; };
    struct Path { int manual = 0, from = 0, to = 0; float gain = 0.0f; };
    Link links[kNumLinks];
    Path paths[kNumLinks];   // at most one for each link
    Path open[kNumLinks];    // those with a tab down
    int numLinks = 0, numPaths = 0, numOpen = 0;
};
} // namespace lowrey
