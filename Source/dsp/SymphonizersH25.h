// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>
#include "Filters.h"
#include "ToneGenerator.h"

namespace lowrey
{

// The Lowrey H25-4 (C500) Symphonic Strings, the alternative to the Freeman String Symphonizer
// (owner, 2026-12-22: "um seletor se usamos o symphonizer do que temos ou do h25-4"). Read from the
// H25-4 / C500 service manual (172 pages), Schematics 3 and 6 (Symphonic String filters), 22 (latch),
// 23 (control), 24 (keying), 25 (quality control) and 26 (chorus), and the circuit description pp. 38-42.
// Reading notes, with every value: lowrey-plugin/manuais/h25-4/notas-symphonizers.md (project files).
//
// ---------------------------------------------------------------------------------------------------
// Symphonic Strings (Schematics 3 and 6)
//  The organ's own tones through its reed/string keying, each footage in HALF-OCTAVE groups. Every
//  group has one network into the virtual ground of its footage's collector amp (68K feedback):
//      C1 in series, then two branches to the virtual ground:
//        Chp + Rhp            (500P..500P with 220K..33K: the bow's edge, the treble)
//        22K -> node -> Rlo   (the node with C2 to ground: the body)
//  The values follow the PITCH of the tones (the drawing's "octave frequency" boxes): Cello 16',
//  Viola 8' and Violina 4' read the same table two half-octaves apart (checked: the three rows agree
//  once each group is put at its box). Upper: Cello 16', Viola 8', Violina 4'; Lower: Viola 8',
//  Violina 4' (Schematic 6, same networks). FET switchers per footage, Upper / Lower String Volume
//  (VR13 / VR17), then the Chorus Mixing Preamp IC28C: the strings' only way out is the Chorus
//  Modulator (Schematic 17 = the Ensemble, EnsembleBBD.h). So here they are handed to the engine for
//  the Ensemble, whatever the Ensemble rocker says (it is the flutes' Flute Chorus tab).
//  The keying: the organ's reed/string keyers; here a keyer of our own per key (6 ms attack, release
//  from the String Sustain lever) as the H25's R/S keying has, with its sustain control.
//
// (Orchestral Symphonizer, Schematics 22-26: read for the model that was here; see the note at the
// end of this file.)
// ---------------------------------------------------------------------------------------------------

namespace h25
{

// A third-order network, discretised once (trapezoidal): the Symphonic String group networks.
struct Net3
{
    double Ad[3][3] {}, Bd[3] {}, C[3] {}, D = 0.0, x[3] {}, uPrev = 0.0;

    // Source Rs, C1 in series to node X; X - Chp - node H - Rhp - virtual ground; X - Ra - node N;
    // N - C2 - ground; N - Rlo - virtual ground. Output: 68K times the current into the virtual ground.
    void design (double C1, double Chp, double Rhp, double Rlo, double C2, double sr, double Ra = 22.0e3,
                 double Rs = 10.0e3, double Rf = 68.0e3) noexcept
    {
        // states: v1 across C1, v2 across Chp, v3 = node N. X = (u - v1 + Rs v2 / Rhp + Rs v3 / Ra) / den
        const double den = 1.0 + Rs / Rhp + Rs / Ra;
        const double xu = 1.0 / den, xv1 = -1.0 / den, xv2 = Rs / Rhp / den, xv3 = Rs / Ra / den;
        // i2 = (X - v2) / Rhp, iA = (X - v3) / Ra, i1 = i2 + iA
        double A[3][3], B[3];
        auto i2 = [&] (double* r) { r[0] = xv1 / Rhp; r[1] = (xv2 - 1.0) / Rhp; r[2] = xv3 / Rhp; r[3] = xu / Rhp; };
        auto iA = [&] (double* r) { r[0] = xv1 / Ra; r[1] = xv2 / Ra; r[2] = (xv3 - 1.0) / Ra; r[3] = xu / Ra; };
        double a2[4], aA[4];
        i2 (a2); iA (aA);
        for (int j = 0; j < 3; ++j)
        {
            A[0][j] = (a2[j] + aA[j]) / C1;
            A[1][j] = a2[j] / Chp;
            A[2][j] = aA[j] / C2;
        }
        A[2][2] -= 1.0 / (Rlo * C2);
        B[0] = (a2[3] + aA[3]) / C1; B[1] = a2[3] / Chp; B[2] = aA[3] / C2;
        for (int j = 0; j < 3; ++j) C[j] = Rf * (a2[j] + (j == 2 ? 1.0 / Rlo : 0.0));
        D = Rf * a2[3];
        // trapezoidal: (I - A T/2) x+ = (I + A T/2) x + B T/2 (u + u+)
        const double h = 0.5 / sr;
        double M[3][3], P[3][3];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
            {
                M[i][j] = (i == j ? 1.0 : 0.0) - A[i][j] * h;
                P[i][j] = (i == j ? 1.0 : 0.0) + A[i][j] * h;
            }
        double Mi[3][3];
        invert3 (M, Mi);
        for (int i = 0; i < 3; ++i)
        {
            Bd[i] = 0.0;
            for (int j = 0; j < 3; ++j)
            {
                Ad[i][j] = 0.0;
                for (int k = 0; k < 3; ++k) Ad[i][j] += Mi[i][k] * P[k][j];
                Bd[i] += Mi[i][j] * B[j] * h;
            }
        }
    }
    double process (double u) noexcept
    {
        const double s = u + uPrev;
        double n[3];
        for (int i = 0; i < 3; ++i) n[i] = Ad[i][0] * x[0] + Ad[i][1] * x[1] + Ad[i][2] * x[2] + Bd[i] * s;
        x[0] = n[0]; x[1] = n[1]; x[2] = n[2];
        uPrev = u;
        return C[0] * x[0] + C[1] * x[1] + C[2] * x[2] + D * u;
    }
    bool silent() const noexcept { return std::fabs (x[0]) + std::fabs (x[1]) + std::fabs (x[2]) + std::fabs (uPrev) < 1.0e-9; }
    void reset() noexcept { x[0] = x[1] = x[2] = uPrev = 0.0; }
    // linear, and both designed alike: the two sounds together are the two states added
    void add (const Net3& o) noexcept { for (int i = 0; i < 3; ++i) x[i] += o.x[i]; uPrev += o.uPrev; }

    static void invert3 (const double (&m)[3][3], double (&r)[3][3]) noexcept
    {
        const double c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1];
        const double c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2];
        const double c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
        const double det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
        const double id = 1.0 / det;
        r[0][0] = c00 * id; r[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * id; r[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * id;
        r[1][0] = c01 * id; r[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * id; r[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * id;
        r[2][0] = c02 * id; r[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * id; r[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * id;
    }
};

// The Symphonic Strings of the Lowrey TGS, Symphonic Holiday (owner, 2026-12-26), service manual Drawing 6. The same
// five voices, but one filter per voice for the whole keyboard, from the voice's collector into the String Volume's 10K:
//   Viola 8', Violina 4':  .015 MFD, 47K parallel with (47K + C), 22K      C = 500P (Viola), 300P (Violina)
//   Cello 16':             .1 MFD, 56K
// So every key keeps the same tone and nearly the same level, where the H25-4's half-octave networks follow the pitch.
// The tones are this organ's own (owner's choice); the TGS's diode keyers give a square with a rounded rise, close to them.
struct NetTgs
{
    double b[3] {}, a[2] {}, z[2] {};
    void design (int footage, double sr) noexcept   // 0 Cello 16', 1 Viola 8', 2 Violina 4'
    {
        const double RL = 10.0e3, k = 2.0 * sr;
        double n[3] {}, d[3] {};
        if (footage == 0)
        {
            const double C = .1e-6;
            n[1] = RL * C; d[0] = 1.0; d[1] = (56.0e3 + RL) * C;
        }
        else
        {
            const double C1 = .015e-6, R = 47.0e3, T = R * (footage == 1 ? 500.0e-12 : 300.0e-12), S = 22.0e3 + RL;
            n[1] = RL * C1; n[2] = 2.0 * RL * C1 * T;
            d[0] = 1.0; d[1] = 2.0 * T + C1 * (S + R); d[2] = C1 * (2.0 * T * S + R * T);
        }
        const double a0 = d[0] + d[1] * k + d[2] * k * k;   // bilinear
        b[0] = (n[1] * k + n[2] * k * k) / a0; b[1] = -2.0 * n[2] * k * k / a0; b[2] = (n[2] * k * k - n[1] * k) / a0;
        a[0] = 2.0 * (d[0] - d[2] * k * k) / a0; a[1] = (d[0] - d[1] * k + d[2] * k * k) / a0;
    }
    double process (double x) noexcept
    {
        const double y = b[0] * x + z[0];
        z[0] = b[1] * x - a[0] * y + z[1];
        z[1] = b[2] * x - a[1] * y;
        return y;
    }
    bool silent() const noexcept { return std::fabs (z[0]) + std::fabs (z[1]) < 1.0e-9; }
    void reset() noexcept { z[0] = z[1] = 0.0; }
    void add (const NetTgs& o) noexcept { z[0] += o.z[0]; z[1] += o.z[1]; }
};

// the organ's tone of key k at 16' (f -1), 8' (f 0) or 4' (f 1): the bank (C2..E7) has no octave under
// key 0, so 16' folds up there (the H25 has a low-octave divider for it); past the top, an octave down
inline int toneFor (int k, int f) noexcept
{
    int t = k + 12 * f;
    while (t < 0) t += 12;
    while (t >= kNumTones) t -= 12;
    return t;
}
} // namespace h25

// ===================================================================================================
class SymphonicStringsH25
{
public:
    static constexpr int kNumKeys = 61;
    static constexpr int kNumGroups = 13;   // box b = -1 .. 11 (b + 1 here)
    enum Footage { Cello16 = 0, Viola8Up, Violina4Up, Viola8Low, Violina4Low };   // bits of the mask

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        // the group networks by box (C1, Chp, Rhp, Rlo, C2), Schematic 3 (all with Ra 22K)
        static constexpr double kNet[kNumGroups][5] = {
            { .047e-6, 500e-12, 220e3, 10e3, .047e-6 },  // b -1
            { .047e-6, 500e-12, 220e3, 10e3, .068e-6 },  // b 0  (Viola 8' C1-F1)
            { .033e-6, 500e-12, 150e3, 10e3, .047e-6 },
            { .022e-6, 500e-12, 150e3, 10e3, .033e-6 },
            { .01e-6,  500e-12, 150e3, 10e3, .022e-6 },
            { .0068e-6, 500e-12, 100e3, 10e3, .015e-6 },
            { .0056e-6, 800e-12, 100e3, 22e3, .01e-6 },
            { .0033e-6, .001e-6, 68e3, 33e3, .0068e-6 },
            { .0022e-6, .001e-6, 56e3, 39e3, .0047e-6 },
            { .0015e-6, .001e-6, 47e3, 47e3, .0033e-6 },
            { .001e-6,  .001e-6, 33e3, 56e3, .0022e-6 },
            { 500e-12, 500e-12, 33e3, 68e3, .0015e-6 },
            { 500e-12, 500e-12, 33e3, 82e3, 800e-12 },   // b 11
        };
        for (int g = 0; g < kNumGroups; ++g)
        {
            net[g].design (kNet[g][0], kNet[g][1], kNet[g][2], kNet[g][3], kNet[g][4], sr);
            lowerNet[g] = net[g];
        }
        for (int f = 0; f < 3; ++f) { tgsNet[f].design (f, sr); lowerTgsNet[f] = tgsNet[f]; }
        for (int k = 0; k < kNumKeys; ++k)
        {
            const int j = k / 6 - (k / 12);   // half-octave of the keyboard: C-F, F#-B
            const int half = (k % 12) < 6 ? 0 : 1;
            const int jj = 2 * (k / 12) + half;
            (void) j;
            for (int f = 0; f < 3; ++f)
            {
                const int fo = f - 1;                       // -1 16', 0 8', 1 4'
                tone[f][k] = h25::toneFor (k, fo);
                group[f][k] = std::clamp (jj + 2 * fo, -1, 11) + 1;
            }
        }
        cAtk = 1.0 - std::exp (-1.0 / (0.006 * sr));
        cFade = 1.0 - std::exp (-1.0 / (0.020 * sr));
        reset();
    }

    void reset() noexcept
    {
        std::memset (env, 0, sizeof (env));
        for (auto& n : net) n.reset();
        for (auto& n : lowerNet) n.reset();
        for (auto& n : tgsNet) n.reset();
        for (auto& n : lowerTgsNet) n.reset();
        tgsMix = tgsTarget;
        for (auto& g : footGain) g = 0.0;
        live = false;
    }

    // mask: bits of Footage; sustain 0..1 (release 50 ms .. 2 s); volume 0..1; balance 0 lower .. 1 upper; tgs: the
    // TGS's filters instead of the H25-4's
    void set (unsigned m, float sustain, float volume, float balance, bool tgs = false) noexcept
    {
        tgsTarget = tgs ? 1.0 : 0.0;
        if (! active()) tgsMix = tgsTarget;   // silent: nothing to fade
        mask = m & 31u;
        cRel = 1.0 - std::exp (-1.0 / (sr * 0.05 * std::pow (40.0, (double) std::clamp (sustain, 0.0f, 1.0f))));
        vol = std::clamp ((double) volume, 0.0, 1.0);
        const double bal = std::clamp ((double) balance, 0.0, 1.0);
        balLower = std::min (1.0, 2.0 * (1.0 - bal));
        balUpper = std::min (1.0, 2.0 * bal);
    }
    bool active() const noexcept { return mask != 0 || live; }
    bool lowerLit() const noexcept { return (mask & ((1u << Viola8Low) | (1u << Violina4Low))) != 0; }

    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, Need&& need) noexcept
    {
        for (int m = 0; m < 2; ++m) { lo[m] = kNumKeys; hi[m] = 0; }
        for (int k = 0; k < kNumKeys; ++k)
        {
            if (upperHeld[k] || env[1][k] != 0.0)
            {
                for (int f = 0; f < 3; ++f) need (tone[f][k]);
                lo[1] = std::min (lo[1], k); hi[1] = k + 1;
            }
            if (lowerHeld[k] || env[0][k] != 0.0)
            {
                need (tone[1][k]); need (tone[2][k]);
                lo[0] = std::min (lo[0], k); hi[0] = k + 1;
            }
        }
    }

    // One sample: the strings of both manuals (for the Ensemble). They play through one set of group networks: the
    // networks are linear and the two manuals leave by the same wire, so each keeps only its keyers and its balance.
    // Only when the lower manual must leave apart (Line, each manual its own output; External, each at its own place) it
    // has a set of its own, into 'lowerApart'; what that set holds goes back to the common one when they join again.
    float process (const bool* upperHeld, const bool* lowerHeld, const float* sq, float* lowerApart = nullptr) noexcept
    {
        // the FET switchers (a short fade)
        bool anyFoot = false;
        for (int f = 0; f < 5; ++f)
        {
            const double t = ((mask >> f) & 1u) != 0 ? 1.0 : 0.0;
            footGain[f] += (t - footGain[f]) * cFade;
            if (t == 0.0 && footGain[f] < 1.0e-6) footGain[f] = 0.0;
            anyFoot = anyFoot || footGain[f] != 0.0;
        }
        if (tgsMix != tgsTarget)   // from one set of filters to the other in a short fade: both run meanwhile
        {
            tgsMix += (tgsTarget - tgsMix) * cFade;
            if (std::fabs (tgsTarget - tgsMix) < 1.0e-5)
            {
                tgsMix = tgsTarget;
                if (tgsTarget == 0.0) for (int f = 0; f < 3; ++f) { tgsNet[f].reset(); lowerTgsNet[f].reset(); }
                else for (int g = 0; g < kNumGroups; ++g) { net[g].reset(); lowerNet[g].reset(); }
            }
        }
        if (lowerApart == nullptr && wasApart)
        {
            for (int g = 0; g < kNumGroups; ++g) { net[g].add (lowerNet[g]); lowerNet[g].reset(); }
            for (int f = 0; f < 3; ++f) { tgsNet[f].add (lowerTgsNet[f]); lowerTgsNet[f].reset(); }
        }
        wasApart = lowerApart != nullptr;
        double both[kNumGroups] {}, apart[kNumGroups] {}, tgsBoth[3] {}, tgsApart[3] {};   // the TGS: one wire per voice
        const bool tgsRuns = tgsMix != 0.0, h25Runs = tgsMix != 1.0;
        bool any = false;
        for (int m = 0; m < 2; ++m)
        {
            double* bus = m == 0 && lowerApart != nullptr ? apart : both;
            double* tgsBus = m == 0 && lowerApart != nullptr ? tgsApart : tgsBoth;
            const bool* held = m == 0 ? lowerHeld : upperHeld;
            const double bal = m == 0 ? balLower : balUpper;
            const double g0 = m == 0 ? 0.0 : footGain[Cello16] * kCelloLevel * bal;
            const double g1 = (m == 0 ? footGain[Viola8Low] : footGain[Viola8Up]) * bal;
            const double g2 = (m == 0 ? footGain[Violina4Low] : footGain[Violina4Up]) * bal;
            for (int k = lo[m]; k < hi[m]; ++k)
            {
                double& e = env[m][k];
                if (held[k] && anyFoot) e += (1.0 - e) * cAtk;
                else { e -= e * cRel; if (e < 1.0e-5) e = 0.0; }
                if (e == 0.0) continue;
                any = true;
                if (tgsRuns)
                {
                    if (g0 != 0.0) tgsBus[0] += e * g0 * (double) sq[tone[0][k]];
                    if (g1 != 0.0) tgsBus[1] += e * g1 * (double) sq[tone[1][k]];
                    if (g2 != 0.0) tgsBus[2] += e * g2 * (double) sq[tone[2][k]];
                    if (! h25Runs) continue;
                }
                if (g0 != 0.0) bus[group[0][k]] += e * g0 * (double) sq[tone[0][k]];
                if (g1 != 0.0) bus[group[1][k]] += e * g1 * (double) sq[tone[1][k]];
                if (g2 != 0.0) bus[group[2][k]] += e * g2 * (double) sq[tone[2][k]];
            }
        }
        bool ring = false;
        auto through = [&ring] (h25::Net3* nets, const double* bus)
        {
            double out = 0.0;
            for (int g = 0; g < kNumGroups; ++g)
            {
                if (bus[g] == 0.0 && nets[g].silent()) continue;
                out += nets[g].process (bus[g]);
                ring = true;
            }
            return out;
        };
        auto throughTgs = [&ring] (h25::NetTgs* nets, const double* bus)
        {
            double out = 0.0;
            for (int f = 0; f < 3; ++f)
            {
                if (bus[f] == 0.0 && nets[f].silent()) continue;
                out += nets[f].process (bus[f]) * (f == 0 ? kTgsLevel / kCelloLevel : kTgsLevel);   // the Cello's own level is the circuit's
                ring = true;
            }
            return out;
        };
        auto filtered = [&] (h25::Net3* nets, const double* bus, h25::NetTgs* tgsNets, const double* tgsBus)
        {
            if (! tgsRuns) return through (nets, bus);
            if (! h25Runs) return throughTgs (tgsNets, tgsBus);
            return through (nets, bus) * (1.0 - tgsMix) + throughTgs (tgsNets, tgsBus) * tgsMix;
        };
        const double out = filtered (net, both, tgsNet, tgsBoth);
        if (lowerApart != nullptr) *lowerApart = (float) (filtered (lowerNet, apart, lowerTgsNet, tgsApart) * vol * kOutputScale);
        live = any || ring || anyFoot;
        return (float) (out * vol * kOutputScale);
    }

private:
    static constexpr double kCelloLevel = 0.6;    // the Cello 16' collector against the others (by ear: estimate)
    static constexpr double kOutputScale = 0.2;    // level: set against the Freeman strings (see tests)
    static constexpr double kTgsLevel = 3.35;      // the TGS's filters lose more: Viola and Violina as loud as the H25-4's (chords)
    double tgsMix = 0.0, tgsTarget = 0.0;          // 0 the H25-4's filters, 1 the TGS's
    h25::NetTgs tgsNet[3], lowerTgsNet[3];
    double sr = 48000.0, cAtk = 0.0, cRel = 0.0, cFade = 0.0, vol = 0.7, balLower = 1.0, balUpper = 1.0;
    unsigned mask = 0;
    bool live = false, wasApart = false;
    double env[2][kNumKeys] {};   // 0 lower, 1 upper
    double footGain[5] {};
    int tone[3][kNumKeys] {}, group[3][kNumKeys] {};
    int lo[2] { 0, 0 }, hi[2] { kNumKeys, kNumKeys };
    h25::Net3 net[kNumGroups], lowerNet[kNumGroups];   // lowerNet: only when the lower manual leaves apart
};

// (The H25-4's Orchestral Symphonizer, Schematics 22-26, was here until 2026-12-22: owner, "o orchestral
// implementa tbm no sintetizador". Its keying shapes, octave coupler, brass tremolo and Repeat sustain are
// the synthesizer's faders now, SynthSymphonizer.h; the reading notes stay in the project files.)

} // namespace lowrey
