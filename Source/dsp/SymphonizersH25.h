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
inline constexpr double kPi = 3.141592653589793;

struct LP1
{
    double a = 1.0, z = 0.0;
    void set (double fc, double sr) noexcept { a = 1.0 - std::exp (-2.0 * kPi * std::min (fc, 0.45 * sr) / sr); }
    double lp (double x) noexcept { z += a * (x - z); return z; }
    double hp (double x) noexcept { return x - lp (x); }
    void reset() noexcept { z = 0.0; }
};

// op-amp sections (inverting signs dropped: each voice keeps one consistent sign)
inline void mfbLP (Biquad& b, double R1, double R2, double R3, double C1, double C2, double sr) noexcept
{
    // input R1 to node A, C1 A-ground, R2 A-output, R3 A-(-), C2 (-)-output
    b.setAnalog (0.0, 0.0, R2 / R1, C1 * C2 * R2 * R3, C2 * (R2 + R3 + R2 * R3 / R1), 1.0, sr);
}
inline void skLP (Biquad& b, double R1, double R2, double C1, double C2, double sr) noexcept
{
    // unity Sallen-Key: R1, R2 in series, C1 from their junction to the output, C2 at the + input
    b.setAnalog (0.0, 0.0, 1.0, R1 * R2 * C1 * C2, C2 * (R1 + R2), 1.0, sr);
}
inline void mfbBP (Biquad& b, double R1, double R2, double R3, double C1, double C2, double sr) noexcept
{
    // input R1 to node A, R2 A-ground, C1 A-output, C2 A-(-), R3 (-)-output
    const double k = R3 * C1 * C2;
    b.setAnalog (0.0, C2 * R3 / R1, 0.0, k, (C1 + C2), (1.0 / R1 + 1.0 / R2), sr);
}
inline void mfbHP (Biquad& b, double C1, double C2, double C3, double R1, double R2, double sr) noexcept
{
    // input C1 to node A, R1 A-ground, C3 A-output, C2 A-(-), R2 (-)-output
    b.setAnalog (C1 / C3, 0.0, 0.0, 1.0, (C1 + C2 + C3) / (R2 * C2 * C3), 1.0 / (R1 * R2 * C2 * C3), sr);
}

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
        for (int m = 0; m < 2; ++m)
            for (int g = 0; g < kNumGroups; ++g)
                net[m][g].design (kNet[g][0], kNet[g][1], kNet[g][2], kNet[g][3], kNet[g][4], sr);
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
        for (auto& mm : net) for (auto& n : mm) n.reset();
        for (auto& g : footGain) g = 0.0;
        live = false;
    }

    // mask: bits of Footage; sustain 0..1 (release 50 ms .. 2 s); volume 0..1; balance 0 lower .. 1 upper
    void set (unsigned m, float sustain, float volume, float balance) noexcept
    {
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

    // One sample: the strings of each manual (for the Ensemble)
    void process (const bool* upperHeld, const bool* lowerHeld, const float* sq, float& outLower, float& outUpper) noexcept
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
        double bus[2][kNumGroups] {};
        bool any = false;
        for (int m = 0; m < 2; ++m)
        {
            const bool* held = m == 0 ? lowerHeld : upperHeld;
            const double g0 = m == 0 ? 0.0 : footGain[Cello16] * kCelloLevel;
            const double g1 = m == 0 ? footGain[Viola8Low] : footGain[Viola8Up];
            const double g2 = m == 0 ? footGain[Violina4Low] : footGain[Violina4Up];
            for (int k = lo[m]; k < hi[m]; ++k)
            {
                double& e = env[m][k];
                if (held[k] && anyFoot) e += (1.0 - e) * cAtk;
                else { e -= e * cRel; if (e < 1.0e-5) e = 0.0; }
                if (e == 0.0) continue;
                any = true;
                if (g0 != 0.0) bus[m][group[0][k]] += e * g0 * (double) sq[tone[0][k]];
                if (g1 != 0.0) bus[m][group[1][k]] += e * g1 * (double) sq[tone[1][k]];
                if (g2 != 0.0) bus[m][group[2][k]] += e * g2 * (double) sq[tone[2][k]];
            }
        }
        double o[2] { 0.0, 0.0 };
        bool ring = false;
        for (int m = 0; m < 2; ++m)
            for (int g = 0; g < kNumGroups; ++g)
            {
                auto& n = net[m][g];
                if (bus[m][g] == 0.0 && n.silent()) continue;
                o[m] += n.process (bus[m][g]);
                ring = true;
            }
        live = any || ring || anyFoot;
        outLower = (float) (o[0] * vol * balLower * kOutputScale);
        outUpper = (float) (o[1] * vol * balUpper * kOutputScale);
    }

private:
    static constexpr double kCelloLevel = 0.6;    // the Cello 16' collector against the others (by ear: estimate)
    static constexpr double kOutputScale = 0.2;    // level: set against the Freeman strings (see tests)
    double sr = 48000.0, cAtk = 0.0, cRel = 0.0, cFade = 0.0, vol = 0.7, balLower = 1.0, balUpper = 1.0;
    unsigned mask = 0;
    bool live = false;
    double env[2][kNumKeys] {};   // 0 lower, 1 upper
    double footGain[5] {};
    int tone[3][kNumKeys] {}, group[3][kNumKeys] {};
    int lo[2] { 0, 0 }, hi[2] { kNumKeys, kNumKeys };
    h25::Net3 net[2][kNumGroups];
};

// (The H25-4's Orchestral Symphonizer, Schematics 22-26, was here until 2026-12-22: owner, "o orchestral
// implementa tbm no sintetizador". Its keying shapes, octave coupler, brass tremolo and Repeat sustain are
// the synthesizer's faders now, SynthSymphonizer.h; the reading notes stay in the project files.)

} // namespace lowrey
