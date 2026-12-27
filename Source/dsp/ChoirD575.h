// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The Choir of the Lowrey D575 "Cotillion" (owner, 2026-12-22), on the organ's own divider tones.
//
// Source: D575 service manual (lowrey-plugin/manuais/d575/, notes in notas-choir.md), Description pp.7,
// 25, 28 and Schematic 17 "Choir Filter" (printed p.94).
//
// What the D575 does
//   - Upper Choir plays the upper keyboard's 16' sawtooth, Lower Choir the lower keyboard's 8' one, Solo
//     Voice the Solo Symphonizer's one oscillator (the highest upper key, 16'). The sawtooth is a
//     stairstep made by mixing the TEK footages (Schematic 4); here the binary-weighted octaves of the
//     divider squares (16' + 8'/2 + 4'/4 + 2'/8 + 1'/16), which is the same stairstep: every harmonic n
//     at about 1/n.
//   - The keyers are the TEK's, with the organ's Sustain control (here the plate's Sustain Length).
//   - All of it goes through ONE filter bank: the Envelope Amplitude Regulator IC17 (a CA3080), then three
//     voltage-controlled 2-pole filters in cascade (dual OTAs IC1, IC2, IC3 with 750 pF, .0047 and
//     .0015 capacitors), coupled through .0033 / .012 / .1 into 33K-39K + 2K (one-pole high-passes at
//     1.38 kHz, 380 Hz and 39 Hz: the first tilts the sawtooth flat, as a formant source should be).
//   - When the vowel changes (Description p.7): on the Upper and the Lower Choir "with each initial keydown", the
//     first key down on a keyboard with none held, so a chord or a legato line keeps its vowel (reported by
//     a player with a recording: issue #160); on the Solo Voice "with each new keydown", also while the Upper Choir
//     is on with it. PIC IC29 raises one Sound line at a time, in order 1 AE, 2 AA, 3 OH, 4 UU, 5 EE, 6 AH. Each line feeds a resistor into each filter's control
//     bus (pulled up to +14 V through 120K / 150K / 180K) and into the amplitude bus (390K).
//
// The filters' frequencies. The tuning procedure (Description p.28) trims each filter at its resting
// bus (the Sound line used then has no resistor to that bus) for the loudest output with Flute 4' at
//   filter one D#3, filter two F#1, filter three A2 (upper keyboard), i.e. by the D575's own Frequency
//   Distribution Chart (Schematic PDF p.22: key X n at 4' sounds X n+3) 1245 Hz, 370 Hz and 880 Hz.
// A Sound line adds its resistor's current to the bus's: f = f_rest * (1 + Rpull / Rsound) (the line
// high at about the +14 V of the bus supply: ESTIMATE, the PIC's output level is not printed). That gives
//            filter two (F1)   filter three (F2)   filter one (F3)    level (390K bus)
//   AE            555 Hz            2098 Hz            1427 Hz            1.83
//   AA            601               1672               1427               1.57
//   OH            488                880               1245               2.00
//   UU            407               1073               1313               2.00
//   EE            370               2098               1743               1.57
//   AH            740               1408               1562               1.00
// which is the textbook order of the vowels' first two formants (EE lowest F1 and highest F2, AH highest
// F1, OH and UU low F2), a good sign the reading holds.
// ESTIMATES: the filters' Q (5, 7, 7), the glide between vowels (the 10 uF integrators: 20 ms), the
// amplitude bus smoothing (10K x 1 uF), the output level.
#include "Filters.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace lowrey
{

class ChoirD575
{
    static constexpr double kPi = 3.14159265358979323846;   // (no M_PI on MSVC)
public:
    static constexpr int kNumKeys = 61;
    static constexpr int kNumTones = 65;
    enum Preset { Upper = 0, Lower = 1, Solo = 2 };   // bits of the mask
    static constexpr int kNumVowels = 6;
    static constexpr const char* kVowelNames[kNumVowels] = { "AE", "AA", "OH", "UU", "EE", "AH" };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        for (int k = 0; k < kNumKeys; ++k)
            for (int o = 0; o < 5; ++o)
            {
                // upper 16' (o = 0) .. 1'; lower 8' .. 1' (o = 1 .. 4): tone index k + 12 (o - 1)
                const int t = k + 12 * (o - 1);
                tone[o][k] = t >= 0 && t < kNumTones ? t : -1;
            }
        // the 16' octave below the bank: its own key an octave up (as the Cello 16' does)
        for (int k = 0; k < 12; ++k) tone[0][k] = k;
        cAtk = 1.0 - std::exp (-1.0 / (0.006 * sr));
        cFade = 1.0 - std::exp (-1.0 / (0.020 * sr));
        cGlide = 1.0 - std::exp (-1.0 / (0.020 * sr));
        cLevel = 1.0 - std::exp (-1.0 / (0.010 * sr));
        auto hp = [this] (double f) { return 1.0 - std::exp (-2.0 * kPi * f / sr); };
        aHp[0] = hp (1.0 / (2.0 * kPi * 35e3 * .0033e-6));
        aHp[1] = hp (1.0 / (2.0 * kPi * 35e3 * .012e-6));
        aHp[2] = hp (1.0 / (2.0 * kPi * 41e3 * .1e-6));
        reset();
    }

    void reset() noexcept
    {
        std::memset (env, 0, sizeof (env));
        for (auto& g : gain) g = 0.0;
        chain.reset(); lowerChain.reset();
        soloEnv = 0.0; soloKey = -1;
        vowel = held > 0 ? held - 1 : kNumVowels - 1;   // the first key down sounds Sound 1 (AE)
        for (int i = 0; i < 3; ++i) freq[i] = target (vowel, i);
        level = levelOf (vowel);
        for (int i = 0; i < 3; ++i) design (i);
        coefTick = 0;
        std::memset (wasHeld, 0, sizeof (wasHeld));
        live = false;
    }

    // mask: bits of Preset; sustain 0..1 (as the strings' release, 50 ms .. 2 s); volume 0..1; hold: 0 the vowels take
    // turns as on the organ, 1 .. 6 that vowel stays (an organist's request, 2026-12-26: the turns tire in regular use)
    void set (unsigned m, float sustain, float volume, int hold) noexcept
    {
        held = std::clamp (hold, 0, kNumVowels);
        if (held > 0)
        {
            vowel = held - 1;
            if (! live)   // silent: the next note starts on it, without the glide
            {
                for (int i = 0; i < 3; ++i) { freq[i] = target (vowel, i); design (i); }
                level = levelOf (vowel);
            }
        }
        mask = m & 7u;
        cRel = 1.0 - std::exp (-1.0 / (sr * 0.05 * std::pow (40.0, (double) std::clamp (sustain, 0.0f, 1.0f))));
        vol = std::clamp ((double) volume, 0.0, 1.0);
    }
    bool active() const noexcept { return mask != 0 || live; }
    int currentVowel() const noexcept { return vowel; }

    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, Need&& need) noexcept
    {
        for (int m = 0; m < 2; ++m) { lo[m] = kNumKeys; hi[m] = 0; }
        for (int k = 0; k < kNumKeys; ++k)
        {
            const bool up = upperHeld[k] || env[1][k] != 0.0 || k == soloKey;
            const bool dn = lowerHeld[k] || env[0][k] != 0.0;
            if (up) { for (int o = 0; o < 5; ++o) if (tone[o][k] >= 0) need (tone[o][k]); lo[1] = std::min (lo[1], k); hi[1] = k + 1; }
            if (dn) { for (int o = 1; o < 5; ++o) if (tone[o][k] >= 0) need (tone[o][k]); lo[0] = std::min (lo[0], k); hi[0] = k + 1; }
        }
    }

    // One sample: the choir, for the Ensemble (the D575 sends it to its three-channel chorus). One filter board, as on
    // the organ; only when the lower manual must leave apart (Line, each manual its own output; External, each at its own
    // place) it has one of its own, and what that one holds goes back to the common one when they join again.
    float process (const bool* upperHeld, const bool* lowerHeld, const float* sq, float* lowerApart = nullptr) noexcept
    {
        // the FET switchers (a short fade)
        bool anyOn = false;
        for (int p = 0; p < 3; ++p)
        {
            const double t = ((mask >> p) & 1u) != 0 ? 1.0 : 0.0;
            gain[p] += (t - gain[p]) * cFade;
            if (t == 0.0 && gain[p] < 1.0e-6) gain[p] = 0.0;
            anyOn = anyOn || gain[p] != 0.0;
        }
        // the next vowel: on each new upper key with the Solo Voice, else on a keyboard's initial keydown
        bool newUpper = false, newLower = false;
        uint8_t before = 0;   // the keyboards that already had a key down
        int highest = -1;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const uint8_t now = (uint8_t) ((upperHeld[k] ? 2 : 0) | (lowerHeld[k] ? 1 : 0));
            const uint8_t was = wasHeld[k];
            newUpper = newUpper || ((now & ~was) & 2) != 0;
            newLower = newLower || ((now & ~was) & 1) != 0;
            before |= (uint8_t) (now & was);
            wasHeld[k] = now;
            if (upperHeld[k]) highest = k;
        }
        const auto on = [this] (int p) { return (mask & (1u << p)) != 0; };
        if (held == 0 && ((newUpper && (on (Solo) || (on (Upper) && (before & 2) == 0))) || (newLower && on (Lower) && (before & 1) == 0)))
            vowel = (vowel + 1) % kNumVowels;

        if (lowerApart == nullptr && wasApart) { chain.add (lowerChain); lowerChain.reset(); }
        wasApart = lowerApart != nullptr;
        double src = 0.0, srcApart = 0.0;
        bool any = false;
        auto saw = [this, sq] (int k, int from)
        {
            double s = 0.0, w = 1.0;
            for (int o = from; o < 5; ++o, w *= 0.5) if (tone[o][k] >= 0) s += w * (double) sq[tone[o][k]];
            return s;
        };
        for (int m = 0; m < 2; ++m)
        {
            const bool* held = m == 0 ? lowerHeld : upperHeld;
            const double g = m == 0 ? gain[Lower] : gain[Upper];
            for (int k = lo[m]; k < hi[m]; ++k)
            {
                double& e = env[m][k];
                if (held[k] && g != 0.0) e += (1.0 - e) * cAtk;
                else { e -= e * cRel; if (e < 1.0e-5) e = 0.0; }
                if (e == 0.0) continue;
                any = true;
                (m == 0 && lowerApart != nullptr ? srcApart : src) += e * g * saw (k, m == 0 ? 1 : 0);
            }
        }
        // the Solo Voice: one oscillator, the highest upper key (16'), louder (Q12 with Q13)
        if (gain[Solo] != 0.0 || soloEnv != 0.0)
        {
            if (highest >= 0 && gain[Solo] != 0.0) { soloKey = highest; soloEnv += (1.0 - soloEnv) * cAtk; }
            else { soloEnv -= soloEnv * cRel; if (soloEnv < 1.0e-5) { soloEnv = 0.0; soloKey = -1; } }
            if (soloKey >= 0 && soloEnv != 0.0) { src += soloEnv * gain[Solo] * kSoloLevel * saw (soloKey, 0); any = true; }
        }

        // the vowel: the control buses glide to it, the amplitude bus follows
        for (int i = 0; i < 3; ++i) freq[i] += (target (vowel, i) - freq[i]) * cGlide;
        level += (levelOf (vowel) - level) * cLevel;
        if (++coefTick >= 16) { coefTick = 0; for (int i = 0; i < 3; ++i) design (i); }

        const double x = through (chain, src * level);
        if (lowerApart != nullptr) *lowerApart = (float) (through (lowerChain, srcApart * level) * vol * kOutputScale);
        live = any || anyOn || std::max (chain.ring(), lowerApart != nullptr ? lowerChain.ring() : 0.0) > 1.0e-6;
        if (! live) { chain.reset(); lowerChain.reset(); }
        return (float) (x * vol * kOutputScale);
    }

private:
    // the filters by bus: 0 filter one (F3, 750 pF), 1 filter two (F1, .0047), 2 filter three (F2, .0015)
    static constexpr double kRest[3] = { 1245.0, 370.0, 880.0 };
    static constexpr double kPull[3] = { 120e3, 150e3, 180e3 };
    static constexpr double kQ[3] = { 7.0, 5.0, 7.0 };   // ESTIMATE
    static constexpr int kOrder[3] = { 0, 1, 2 };
    // Sound resistors, by vowel (AE AA OH UU EE AH) and bus; 0 = none (Schematic 17)
    static constexpr double kR[kNumVowels][4] = {
        // filter one, filter two, filter three, amplitude
        { 820e3, 300e3, 130e3, 470e3 },   // AE
        { 820e3, 240e3, 200e3, 680e3 },   // AA
        { 0.0,   470e3, 0.0,   390e3 },   // OH
        { 2.2e6, 1.5e6, 820e3, 390e3 },   // UU
        { 300e3, 0.0,   130e3, 680e3 },   // EE
        { 470e3, 150e3, 300e3, 0.0   },   // AH
    };
    static double target (int v, int bus) noexcept
    {
        const double r = kR[v][bus];
        return kRest[bus] * (1.0 + (r > 0.0 ? kPull[bus] / r : 0.0));
    }
    static double levelOf (int v) noexcept
    {
        const double r = kR[v][3];
        return 0.5 * (1.0 + (r > 0.0 ? 390e3 / r : 0.0));   // 0.5 .. 1
    }

    // a formant: a 2-pole resonant low-pass (unity at DC), the OTA pair as two integrators
    // the filter board's three high-passes and three filters
    struct Chain
    {
        SVFd svf[3];
        double hp[3] {};
        void reset() noexcept { for (auto& s : svf) s.reset(); for (auto& h : hp) h = 0.0; }
        // linear, and both designed alike: the two sounds together are the two states added
        void add (const Chain& o) noexcept { for (int i = 0; i < 3; ++i) { svf[i].ic1 += o.svf[i].ic1; svf[i].ic2 += o.svf[i].ic2; hp[i] += o.hp[i]; } }
        double ring() const noexcept
        {
            double r = 0.0;
            for (auto& s : svf) r = std::max (r, std::abs (s.ic1) + std::abs (s.ic2));
            return r;
        }
    };

    void design (int i) noexcept { chain.svf[i].set (freq[i], kQ[i], sr); lowerChain.svf[i].set (freq[i], kQ[i], sr); }

    // (high-pass, filter) x 3 in the board's order: one, two, three; x comes from the amplitude regulator
    double through (Chain& c, double x) const noexcept
    {
        for (int i = 0; i < 3; ++i)
        {
            c.hp[i] = atRest (c.hp[i] + (x - c.hp[i]) * aHp[i]);
            x -= c.hp[i];
            x = c.svf[kOrder[i]].lp (x);
        }
        return x;
    }

    static constexpr double kSoloLevel = 1.6;     // Q12 + Q13 in parallel (estimate)
    static constexpr double kOutputScale = 0.22;  // level: an Upper Choir chord about as loud as the H25 Viola 8

    double sr = 48000.0, cAtk = 0.0, cRel = 0.0, cFade = 0.0, cGlide = 0.0, cLevel = 0.0, vol = 0.7;
    double aHp[3] {};
    double freq[3] {}, level = 0.5;
    Chain chain, lowerChain;   // lowerChain: only when the lower manual leaves apart
    int coefTick = 0;
    unsigned mask = 0;
    bool live = false, wasApart = false;
    int vowel = 0, held = 0, soloKey = -1;
    double env[2][kNumKeys] {}, gain[3] {}, soloEnv = 0.0;
    uint8_t wasHeld[kNumKeys] {};
    int tone[5][kNumKeys] {};
    int lo[2] { 0, 0 }, hi[2] { kNumKeys, kNumKeys };
};

} // namespace lowrey
