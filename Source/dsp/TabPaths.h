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

namespace lowrey
{
// upper key contacts; upper 8'-4'-2' firing points (neons); lower key contacts
enum KeyingSystem { KeyedDirect = 0, KeyedByNeon, KeyedLower, kNumKeyings };

constexpr bool isDirectFootage (Footage f) noexcept { return f == F16 || f == F513 || f == F223 || f == FNazard; }
constexpr KeyingSystem keyingOf (Manual m, Footage f) noexcept { return m == Lower ? KeyedLower : (isDirectFootage (f) ? KeyedDirect : KeyedByNeon); }

inline constexpr int kCollectorSlots = 1 + kMaxFluteGroups;
inline constexpr int kNumCollectors = kNumKeyings * kNumFootages * kCollectorSlots;
constexpr int collectorOf (KeyingSystem k, int footage, int slot) noexcept { return ((int) k * kNumFootages + footage) * kCollectorSlots + slot; }

// inputs of one manual's chassis: the flutes' ladder, the reeds' ladder, the string amp, and the two networks of
// single tabs (Kinura's coil, Vox Humana's coupling)
enum ChassisInput { FluteIn = 0, ReedIn = kNumToneFilters, StringIn = 2 * kNumToneFilters, KinuraIn, VoxIn, kNumChassisInputs };

constexpr int chassisInputOf (Dest d) noexcept
{
    return d == StrAmp ? (int) StringIn : d == KinuraCoil ? (int) KinuraIn : d == VoxCoupling ? (int) VoxIn : (int) ReedIn + ((int) d - (int) Form212);
}

// Calls link (voice, manual, collector, input, gain) for every connection of the voice table.
template <typename F> constexpr void forEachLink (F&& link)
{
    for (int v = 0; v < kNumVoices; ++v)
        for (int c = 0; c < kVoices[v].numComps; ++c)
        {
            const Comp& cp = kVoices[v].comps[c];
            const Manual m = kVoices[v].manual;
            const KeyingSystem k = keyingOf (m, cp.foot);
            if (cp.dest != Flute && cp.groups == kAllGroups)
            {
                link (v, (int) m, collectorOf (k, cp.foot, 0), chassisInputOf (cp.dest), cp.gain);
                continue;
            }
            const FluteGroupSet& groups = kFluteGroups[cp.foot];
            for (int g = 0; g < groups.numGroups; ++g)
            {
                if (((cp.groups >> g) & 1u) == 0) continue;
                const FluteGroup& fg = groups.g[cp.into > 0 ? cp.into - 1 : g];
                if (cp.dest == Flute) link (v, (int) m, collectorOf (k, cp.foot, 1 + g), (int) FluteIn + fg.filter, cp.gain * fg.gain);
                else                  link (v, (int) m, collectorOf (k, cp.foot, 1 + g), chassisInputOf (cp.dest), cp.gain);
            }
        }
}

constexpr int countLinks()
{
    int n = 0;
    forEachLink ([&n] (int, int, int, int, float) { ++n; });
    return n;
}

class TabPaths
{
public:
    static constexpr int kNumLinks = countLinks();

    TabPaths()
    {
        int n = 0;
        forEachLink ([this, &n] (int voice, int manual, int from, int to, float gain)
        {
            int p = 0;
            while (p < numPaths && (paths[p].manual != manual || paths[p].from != from || paths[p].to != to)) ++p;
            if (p == numPaths) paths[numPaths++] = { manual, from, to, 0.0f };
            links[n++] = { voice, p, gain };
        });
    }

    // The tabs' levels have moved: works out the gain of every path again. level: 0 for a tab that is up.
    void setLevels (const float (&level)[kNumVoices]) noexcept
    {
        for (int p = 0; p < numPaths; ++p) paths[p].gain = 0.0f;
        for (const Link& l : links) paths[l.path].gain += l.gain * level[l.voice];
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
    int numPaths = 0, numOpen = 0;
};
} // namespace lowrey
