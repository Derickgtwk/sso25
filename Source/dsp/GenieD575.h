// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Filters.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace lowrey
{

// ===================================================================================================
// The Lowrey D575 Cotillion's "Magic Genie" (owner, 2026-12-22: the features Lowrey made so that anyone
// can make music; only what is on paper, and no drum machine).
//
// Sources: D575 service manual, Description pp. 18-19 (Magic Genie, Music Chord System, Chord
// Recognition Chart), p. 13 (Genie Bass, lower Piano/Guitar/Banjo), and the Schematic book's Rhythm
// Pattern Charts (printed pp. 100-105), transcribed in lowrey-plugin/manuais/d575/genie-padroes.md.
//
// What the D575 does (all in the microprocessor's software, Schematic 1):
// - Music Chord System (MCS): a chord from a single key on the lower keyboard. One key = major; root +
//   minor third = minor; root + diminished fifth = diminished; root + third + raised fifth = augmented;
//   root + the key two semitones below it = seventh. Whole chords are recognised too (a minor seventh
//   reads as minor, so that Am7 and C6 are not confused). F1 = Minor, F#1 = No Chord, G1 = Glide: those
//   three keys make no chord. Chords from A1 to C2 play inversions in the same region; above the key
//   guide (F1-B2) they follow the keyboard. The chord changes only on a new key.
// - The rhythm patterns: per rhythm, two measures of time points; at each point the lower keyboard's
//   accompaniment may strike the chord (Chord), louder (Accent: "Lower Keyboard Accent"), and held
//   (Chord Sustain); the Genie Bass may play the root or the fifth.
// - Genie Accompaniment: the lower Piano, Guitar and Banjo (percussive TEK voices) keyed in the rhythm;
//   two or three of them on take turns. Volume: the GENIE slider.
// - Genie Bass: from the lower keyboard; with the MCS and a rhythm, root and fifth by the chart; without
//   the MCS it alternates the lowest and highest lower keys. A pedal played overrides it.
//
// Not on paper, so estimated here: the TEK voices' tone (a stairstep saw from the organ's tones through
// a per-voice filter), their decay times, the accent's level, the bass voice, the levels.
// Not built (not on paper, or the owner left them out): the drums and intros, Magic Swing Bass and
// Piano, Rhythm Guitar.
// ===================================================================================================
namespace genie
{
struct Pattern
{
    const char* name;
    int points;      // time points in the two measures
    int perCount;    // time points per count (beat)
    uint64_t chord, accent, sustain, fifth, root;   // bit p-1: time point p
};

constexpr uint64_t pts (std::initializer_list<int> l)
{
    uint64_t m = 0;
    for (int p : l) m |= (uint64_t) 1 << (p - 1);
    return m;
}

inline constexpr int kNumRhythms = 18;
inline constexpr Pattern kPatterns[kNumRhythms] = {
    { "Ballad", 24, 3, pts ({ 1, 4, 7, 10, 13, 16, 19, 22 }), pts ({ 4, 10, 16, 22 }), pts ({ 1, 7, 13, 19 }), pts ({ 7, 19 }), pts ({ 1, 6, 13, 18 }) },
    { "Tango", 32, 4, pts ({ 1, 5, 9, 13, 15, 19, 23, 25, 29, 31 }), pts ({ 15, 31 }), pts ({ 15, 31 }), pts ({ 9, 13, 25, 29 }), pts ({ 1, 5, 17, 21 }) },
    { "Rock", 32, 4, pts ({ 5, 7, 13, 21, 23, 29 }), pts ({ 13, 29 }), pts ({ 5, 13, 21, 29 }), pts ({ 9, 25 }), pts ({ 1, 7, 17, 23 }) },
    { "Dixie", 24, 3, pts ({ 1, 4, 7, 10, 13, 16, 19, 21, 22 }), pts ({ 4, 10, 16, 22 }), pts ({ 1, 7, 13, 19, 21 }), pts ({ 7, 19 }), pts ({ 1, 13 }) },
    { "Samba", 32, 4, pts ({ 1, 5, 9, 11, 15, 19, 23, 27, 29 }), pts ({ 1, 5, 15, 19, 23 }), pts ({ 9, 15, 23 }), pts ({ 9, 25 }), pts ({ 1, 17 }) },
    { "March", 48, 4, pts ({ 1, 5, 7, 11, 13, 17, 19, 23, 25, 27, 29, 31, 35, 37, 41, 43, 47 }), pts ({ 1, 7, 13, 19, 25, 27, 31, 37, 43 }),
      pts ({ 1, 7, 13, 19, 25, 27, 31, 37, 43 }), pts ({ 7, 19, 31, 43 }), pts ({ 1, 13, 25, 37 }) },
    { "Swing", 24, 3, pts ({ 4, 9, 13, 18, 22 }), pts ({ 4, 13, 22 }), pts ({ 4 }), pts ({ 7, 10, 19, 22 }), pts ({ 1, 4, 13, 16 }) },
    { "Bossa Nova", 32, 4, pts ({ 1, 5, 9, 11, 15, 19, 23, 27, 29 }), pts ({ 1, 5, 9, 15, 23, 27 }), pts ({ 1, 9, 19 }), pts ({ 9, 25 }), pts ({ 1, 7, 17, 23 }) },
    { "Soft Rock", 32, 4, pts ({ 1, 5, 9, 15, 19, 23, 25, 29 }), pts ({ 9, 25, 29 }), pts ({ 1, 5, 9, 15, 25 }), pts ({ 9, 25 }), pts ({ 1, 5, 15, 19, 23 }) },
    { "Country", 24, 3, pts ({ 1, 4, 6, 7, 10, 12, 13, 16, 18, 19, 21, 22, 24 }), pts ({ 4, 6, 10, 12, 16, 18, 22, 24 }), pts ({ 1, 7, 13, 19, 21 }),
      pts ({ 7, 19 }), pts ({ 1, 13 }) },
    { "Rhumba", 32, 4, pts ({ 3, 7, 11, 15, 19, 23, 27, 31 }), pts ({ 3, 7, 19, 23 }), pts ({ 3, 19 }), pts ({ 9, 13, 25, 29 }), pts ({ 1, 17 }) },
    { "Disco", 32, 4, pts ({ 3, 5, 6, 9, 12, 19, 21, 22, 25, 28 }), pts ({ 5, 12, 21, 28 }), pts ({ 5, 12, 21, 28 }), pts ({ 5, 13, 21, 29 }), pts ({ 1, 9, 17, 25 }) },
    { "Swing Waltz", 18, 3, pts ({ 3, 4, 7, 12, 13, 16 }), pts ({ 4, 7, 13, 16 }), pts ({ 7, 13 }), pts ({ 10 }), pts ({ 1, 6 }) },
    { "Cha Cha", 32, 4, pts ({ 1, 5, 9, 13, 17, 21, 25, 29, 31 }), pts ({ 1, 9, 17, 25 }), pts ({ 1, 5, 9, 13, 17, 21, 25 }), pts ({ 9, 13, 25, 29 }), pts ({ 1, 7, 17, 23 }) },
    { "Polka", 32, 4, pts ({ 1, 5, 9, 13, 17, 21, 23, 25, 29, 31 }), pts ({ 5, 13, 21, 29, 31 }), pts ({ 1, 9, 17, 25 }), pts ({ 9, 25 }), pts ({ 1, 17 }) },
    { "Waltz", 18, 3, pts ({ 4, 7, 12, 13, 16 }), pts ({ 4, 7, 13, 16 }), pts ({ 7, 16 }), pts ({ 10 }), pts ({ 1 }) },
    { "Latin Rock", 32, 4, pts ({ 1, 5, 9, 11, 15, 17, 21, 23, 25, 27, 31 }), pts ({ 5, 11, 21, 27 }), pts ({ 1, 5, 11, 17, 21, 27 }), pts ({ 9, 13, 25, 29 }), pts ({ 1, 17 }) },
    { "Metronome", 32, 4, pts ({ 5, 13, 21, 29 }), pts ({ 13, 29 }), pts ({ 5, 13, 21, 29 }), pts ({ 9, 25 }), pts ({ 1, 17 }) },
};

// ---------------------------------------------------------------------------------------------------
// Music Chord System: lower keys (C1 = key 0, Lowrey names) -> a chord.
enum ChordType { Major = 0, Minor, Seventh, Diminished, Augmented };
inline constexpr int kMinorKey = 5, kNoChordKey = 6, kGlideKey = 7;   // F1, F#1, G1
inline constexpr int kGuideLast = 23;                                  // B2: the key guide ends there

struct Chord
{
    bool valid = false;
    int root = 0;          // pitch class, 0 = C
    int type = Major;
    int octaveShift = 0;   // octaves above the key guide's region (chords played above B2 follow the keyboard)
    bool operator== (const Chord& o) const noexcept { return valid == o.valid && root == o.root && type == o.type && octaveShift == o.octaveShift; }
    bool operator!= (const Chord& o) const noexcept { return ! (*this == o); }
};

// the intervals of each type (semitones above the root)
inline int chordIntervals (int type, int* iv) noexcept
{
    switch (type)
    {
        case Minor:      iv[0] = 0; iv[1] = 3; iv[2] = 7; return 3;
        case Seventh:    iv[0] = 0; iv[1] = 4; iv[2] = 7; iv[3] = 10; return 4;
        case Diminished: iv[0] = 0; iv[1] = 3; iv[2] = 6; iv[3] = 9; return 4;
        case Augmented:  iv[0] = 0; iv[1] = 4; iv[2] = 8; return 3;
        default:         iv[0] = 0; iv[1] = 4; iv[2] = 7; return 3;
    }
}

// The held lower keys (except F1, F#1, G1) -> the chord they name; invalid if they name none.
// Candidates for the root in the order of the keys, lowest first (an ambiguous pair, such as C and F#,
// takes the lower key as its root).
inline Chord recogniseChord (const bool* keys, int numKeys) noexcept
{
    Chord c;
    int lowest = -1;
    unsigned pcs = 0;
    int order[12], n = 0;
    for (int k = 0; k < numKeys; ++k)
    {
        if (! keys[k] || k == kMinorKey || k == kNoChordKey || k == kGlideKey) continue;
        if (lowest < 0) lowest = k;
        const int pc = k % 12;
        if ((pcs & (1u << pc)) == 0) { pcs |= 1u << pc; order[n++] = pc; }
    }
    if (lowest < 0) return c;
    c.valid = true;
    c.octaveShift = lowest > kGuideLast ? (lowest - 12) / 12 : 0;
    auto set = [&] (int r, std::initializer_list<int> ivs)
    {
        unsigned m = 0;
        for (int i : ivs) m |= 1u << ((r + i) % 12);
        return m;
    };
    auto has = [&] (int r, int i) { return (pcs & (1u << ((r + i) % 12))) != 0; };
    if (n == 1) { c.root = order[0]; c.type = Major; return c; }
    for (int j = 0; j < n; ++j)
    {
        const int r = order[j];
        auto within = [&] (unsigned m) { return (pcs & ~m) == 0; };
        if (within (set (r, { 0, 4, 8 })) && has (r, 8)) { c.root = r; c.type = Augmented; return c; }
        if (within (set (r, { 0, 3, 7, 10 })) && has (r, 3)) { c.root = r; c.type = Minor; return c; }    // m7 reads as minor
        if (within (set (r, { 0, 3, 6, 9 })) && has (r, 6)) { c.root = r; c.type = Diminished; return c; }
        if (within (set (r, { 0, 4, 7, 10 })) && has (r, 10)) { c.root = r; c.type = Seventh; return c; }
        if (within (set (r, { 0, 4, 7 }))) { c.root = r; c.type = Major; return c; }
    }
    // nothing it knows: the lowest key's major chord
    c.root = lowest % 12; c.type = Major;
    return c;
}

// The keys the chord sounds on: each chord tone placed in the region A1..G#2 (keys 9..20), so that the
// chords from A1 to C2 come out as inversions in one region; above the guide, octaves up.
inline int chordKeys (const Chord& c, int* keys) noexcept
{
    if (! c.valid) return 0;
    int iv[4];
    const int n = chordIntervals (c.type, iv);
    for (int i = 0; i < n; ++i)
    {
        int k = (c.root + iv[i]) % 12;
        while (k < 9) k += 12;
        keys[i] = k + 12 * c.octaveShift;
    }
    return n;
}
} // namespace genie

// ---------------------------------------------------------------------------------------------------
// The accompaniment (Piano, Guitar, Banjo of the lower keyboard) and the Genie Bass, keyed by the rhythm
// pattern. One shared chord; each of the three voices has its own envelope and voicing.
class GenieD575
{
public:
    static constexpr int kNumTones = 65;
    enum Voice { Piano = 0, Guitar, Banjo };

    void prepare (double sr) noexcept
    {
        fs = sr;
        // voicings (ESTIMATES): piano warm and full, guitar darker and rounder, banjo bright and thin
        static constexpr double lp[3] = { 2600.0, 1500.0, 4200.0 }, hp[3] = { 90.0, 140.0, 650.0 };
        for (int v = 0; v < 3; ++v)
        {
            lpA[v].setLP (lp[v], sr); lpB[v].setLP (lp[v] * 1.6, sr); hpA[v].setLP (hp[v], sr);
        }
        attackC = (float) timeCoef (0.002, sr);
        bassLp.setLP (650.0, sr); bassLp2.setLP (1100.0, sr);
        bassAttackC = (float) timeCoef (0.004, sr);
        reset();
    }

    void reset() noexcept
    {
        for (int v = 0; v < 3; ++v) { env[v] = 0.0f; target[v] = 0.0f; lpA[v].reset(); lpB[v].reset(); hpA[v].reset(); }
        bassEnv = bassTarget = 0.0f; bassPhase = 0.0; bassLp.reset(); bassLp2.reset();
        pos = 0.0; lastPoint = -1; nextVoice = 0; numKeys = 0; wasRunning = false; bassFifthAlt = false;
    }

    // per block
    void set (bool on, int rhythm, bool running, unsigned voices, bool bassOn, float volume, float bassVolume, float cents) noexcept
    {
        enabled = on;
        rhythmIndex = std::clamp (rhythm, 0, genie::kNumRhythms - 1);
        run = on && running;
        voiceMask = on ? (voices & 7u) : 0u;
        bass = on && bassOn;
        vol = volume; bassVol = bassVolume;
        tune = std::pow (2.0, cents / 1200.0);
        if (run && ! wasRunning) { lastPoint = -1; if (! clockFromHost) pos = 0.0; }
        wasRunning = run;
    }
    // per block: where the rhythm is, in counts (beats) since its start, from the DAW (valid) or not
    void setClock (bool fromHost, double counts, double countsPerSecond) noexcept
    {
        clockFromHost = fromHost;
        if (fromHost) pos = counts;
        cps = countsPerSecond / fs;
    }
    // per block: the chord to accompany (from the MCS or the held keys), the bass notes
    void setChord (const int* keys, int n, int bassRootKey, int bassFifthKey, bool pedalHeld) noexcept
    {
        numKeys = std::min (n, 8);
        for (int i = 0; i < numKeys; ++i) chordKey[i] = keys[i];
        rootKey = bassRootKey; fifthKey = bassFifthKey; pedalDown = pedalHeld;
    }

    bool active() const noexcept { return run || env[0] > 1.0e-5f || env[1] > 1.0e-5f || env[2] > 1.0e-5f || bassEnv > 1.0e-5f; }

    // the tones its chord reads: the 8', 4' and 2' tones of each chord key
    template <typename Mark> void neededTones (Mark&& mark) const noexcept
    {
        for (int i = 0; i < numKeys; ++i)
            for (int f = 0; f < 3; ++f)
            {
                const int t = chordKey[i] + 12 * f;
                if (t >= 0 && t < kNumTones) mark (t);
            }
    }

    float process (const float* sq) noexcept
    {
        if (run)
        {
            const auto& p = genie::kPatterns[rhythmIndex];
            double ph = std::fmod (pos * (double) p.perCount, (double) p.points);
            if (ph < 0.0) ph += p.points;
            const int point = std::min (p.points - 1, (int) ph);
            if (point != lastPoint) { lastPoint = point; strike (p, point); }
            pos += cps;
        }
        float out = 0.0f;
        // the chord: one stairstep saw per key (8' + 4' + 2'), shared by the three voices
        float x = 0.0f;
        if (numKeys > 0 && (env[0] + env[1] + env[2]) > 1.0e-6f)
        {
            for (int i = 0; i < numKeys; ++i)
            {
                const int t = chordKey[i];
                float s = t < kNumTones ? sq[t] : 0.0f;
                if (t + 12 < kNumTones) s += 0.5f * sq[t + 12];
                if (t + 24 < kNumTones) s += 0.25f * sq[t + 24];
                x += s;
            }
            x *= 1.0f / 1.75f;
        }
        for (int v = 0; v < 3; ++v)
        {
            if (env[v] < 1.0e-6f && target[v] == 0.0f && lpA[v].z == 0.0f) continue;
            // attack to the strike, then the decay (target falls with decayC)
            env[v] += (target[v] - env[v]) * (env[v] < target[v] ? attackC : decayC[v]);
            if (env[v] >= target[v] * 0.999f && target[v] > 0.0f) target[v] = 0.0f, rising[v] = false;
            float y = x * env[v];
            y = lpB[v].lp (lpA[v].lp (y));
            y -= hpA[v].lp (y);
            if (env[v] < 1.0e-6f && std::fabs (y) < 1.0e-7f) { env[v] = 0.0f; lpA[v].reset(); lpB[v].reset(); hpA[v].reset(); }
            out += y * kVoiceLevel[v];
        }
        out *= vol * kAccompLevel;
        // the bass: a plucked saw
        if (bassEnv > 1.0e-6f || bassTarget > 0.0f)
        {
            bassEnv += (bassTarget - bassEnv) * (bassEnv < bassTarget ? bassAttackC : bassDecayC);
            if (bassTarget > 0.0f && bassEnv >= bassTarget * 0.999f) bassTarget = 0.0f;
            bassPhase += bassInc; if (bassPhase >= 1.0) bassPhase -= 1.0;
            const float saw = (float) (2.0 * bassPhase - 1.0);
            const float b = bassLp2.lp (bassLp.lp (saw)) * bassEnv;
            if (bassEnv < 1.0e-6f) { bassEnv = 0.0f; bassLp.reset(); bassLp2.reset(); }
            out += b * bassVol * kBassLevel;
        }
        return out;
    }

private:
    void strike (const genie::Pattern& p, int point) noexcept
    {
        const uint64_t bit = (uint64_t) 1 << point;
        if ((p.chord & bit) != 0 && numKeys > 0 && voiceMask != 0)
        {
            // two or three voices on: they take turns
            int v = nextVoice;
            for (int i = 0; i < 3 && (voiceMask & (1u << v)) == 0; ++i) v = (v + 1) % 3;
            nextVoice = (v + 1) % 3;
            const bool accent = (p.accent & bit) != 0, sustain = (p.sustain & bit) != 0;
            target[v] = accent ? 1.0f : kUnaccented;
            rising[v] = true;
            static constexpr double susTau[3] = { 0.70, 0.55, 0.30 };   // ESTIMATES
            decayC[v] = (float) timeCoef (sustain ? susTau[v] : 0.09, fs);
        }
        if (! bass || pedalDown) return;
        const bool r = (p.root & bit) != 0, f = (p.fifth & bit) != 0;
        if (! r && ! f) return;
        const int key = f ? fifthKey : rootKey;
        if (key < 0) return;
        // the bass an octave and more below the chord: the pedal's 16' region (E1..D#2 in Lowrey names)
        int pc = key % 12;
        const int semis = pc < 4 ? pc + 12 : pc;
        bassInc = 32.703195662574829 * std::pow (2.0, semis / 12.0) * tune / fs;
        bassTarget = 1.0f;
        bassDecayC = (float) timeCoef (0.45, fs);   // ESTIMATE: a plucked string bass
    }

    static constexpr float kVoiceLevel[3] = { 1.0f, 1.25f, 2.6f };
    static constexpr float kUnaccented = 0.6f;
    static constexpr float kAccompLevel = 0.11f, kBassLevel = 0.30f;   // ESTIMATES (calibrated in the demos)

    double fs = 48000.0, pos = 0.0, cps = 0.0, tune = 1.0, bassPhase = 0.0, bassInc = 0.0;
    bool enabled = false, run = false, wasRunning = false, clockFromHost = false, bass = false, pedalDown = false, bassFifthAlt = false;
    int rhythmIndex = 0, lastPoint = -1, nextVoice = 0, numKeys = 0, rootKey = -1, fifthKey = -1;
    unsigned voiceMask = 0;
    float vol = 0.7f, bassVol = 0.7f;
    int chordKey[8] {};
    float env[3] {}, target[3] {}, decayC[3] { 0.001f, 0.001f, 0.001f };
    bool rising[3] {};
    float attackC = 0.1f, bassEnv = 0.0f, bassTarget = 0.0f, bassAttackC = 0.1f, bassDecayC = 0.001f;
    OnePole lpA[3], lpB[3], hpA[3], bassLp, bassLp2;
};

} // namespace lowrey
