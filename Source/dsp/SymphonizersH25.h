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

// The Lowrey H25-4 (C500) Symphonizers, the alternative to the GAK25H Brass + Freeman strings set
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
// ---------------------------------------------------------------------------------------------------
// Orchestral Symphonizer (Schematics 22-26)
//  16 presets, one at a time (latched): Grand Piano, Honky Tonk, Harpsichord, Clavecin, Classic
//  Guitar, Electric Guitar, French Horn, Trombone, Post Horn, Trumpet, Trumpet Mute, Saxophone,
//  Krumet Horn, Oboe, Mandolin, Banjo. Octave coupler 8' / 16' / 8'+16'. Orchestral to Lower.
//  Keying (Schematic 24), per key (61):
//   - keyer Q510: the key's capacitor C2 (.33 C1-B2, .27 C3-B3, .22 C4-C6) through a Darlington
//     follower. Two keying lines, only one enabled at a time (Schematic 23, Q499/Q500/Q502):
//       Brass line (French Horn, Trombone, Post Horn, Trumpet, Trumpet Mute, Sax, Krumet, Oboe):
//         330K charges C2: attack tau 109 / 89 / 73 ms; the sustain line is grounded (Q504), so the
//         release is D824 + 120K: 40 / 32 / 26 ms. The vibrato modulates the keying voltage (Q494):
//         the brass tremolo, cancelled for the other groups (Q493).
//       Piano/Guitar line (the rest): 10K + C1 (= C2) is a pulse: the capacitor jumps up at keydown
//         and a strike pulse goes out (D828) to the strike tone amp IC225A. Held, the snub line drains
//         it through D825 + 390K (129 ms) down to the snub voltage (Q499: 1.8K / 11.8K of 24 V = 3.7 V
//         of the 38 V keying for Piano and Guitar; Q500: 3.1 V for Mandolin / Banjo), then only the
//         22M and the Darlington's base hold it (about 13M: 4.3 s). Released: D824 + 120K (40 ms),
//         unless the sustain line is up: Piano with the glide switch (it becomes a sustain switch,
//         Q503/Q505), Mandolin / Banjo with Repeat (Q501, a preset sustain).
//       Low-voltage keying (Q498: Clavecin, Sax, Krumet, Oboe): 38 V -> about 10 V.
//   - pulse keyer Q512, per note: its base gets the envelope through 330K and the key's octave tone
//     through C3 (.0033 C2-E2 ... 360P B5-C7): each fall of the tone starts a pulse that lasts until
//     the base has charged back, so the pulse is WIDE and small while the envelope is low and narrow
//     and full (about 10 % duty) at the top: the breathy brass attack. Width = 330K * C3 * ln (1 + a / e),
//     a set so that the full envelope gives the 10 % the text gives (estimate for the shape).
//   - sawtooth, per note: 27K from the envelope charges C4 (.1 C2-F3, .05 F#3-F4, .02 F#4-B4, .01
//     C5-B5, .005 C6-C7), D830 empties it at each fall of the tone: a rounded sawtooth as big as the
//     envelope.
//  Quality control (Schematic 25): per octave group, sawtooth filters (inverting, 4.7K//.033 ..
//  2.7K//.0033: 1.0, 2.8, 6.0, 14.6, 17.9 kHz) and pulse filters (6.8K//.001); then each preset's own
//  network (see the voice code below, each with its schematic values), a FET switcher, and one of two
//  outputs:
//   - the Main Channel Mixing Preamp IC226B (pianos, guitars, harpsichord, clavecin, French horn,
//     mandolin, banjo): to the organ's R/S mixing (here: the organ, like the GAK brass) and to the
//     Orchestral Chorus (Schematic 26): one bucket brigade, its clock VCO swept by a 0.7 Hz triangle,
//     depth by preset (shunt 1K / 11K / none against 22K: Chorus 1 Grand Piano, Harpsichord,
//     Clavecin, Electric Guitar; Chorus 2 Classic Guitar; Chorus 3 Honky Tonk, French Horn; delay
//     range not printed: 2 ms +- 1.5 ms at Chorus 3, estimate); its output to the chorus channel.
//   - straight into the Chorus Channel regulator IC231 (Trumpet, Trumpet Mute, Trombone, Oboe,
//     Krumet, Post Horn, Sax): they sound from the chorus speakers (Phase 2 and 3), not the organ's.
//  The chorus channel goes to the Ensemble's two speaker channels (the H25's chorus speakers), both
//  sides alike, as on the organ.
//  Not modelled: the detuning pulse of the master oscillator at keydown (Honky Tonk, Clavecin, the
//  guitars, Mandolin, Banjo: it bends the whole organ); the glide cancel of the Piano presets.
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

// ===================================================================================================
class OrchestralSymphonizerH25
{
public:
    static constexpr int kNumKeys = 61;
    enum Preset { Off = 0, GrandPiano, HonkyTonk, Harpsichord, Clavecin, ClassicGuitar, ElectricGuitar,
                  FrenchHorn, Trombone, PostHorn, Trumpet, TrumpetMute, Saxophone, Krumet, Oboe, Mandolin,
                  Banjo, kNumPresets };
    enum Group { GPiano, GGuitar, GMandolin, GBrass };

    static constexpr int groupOf (int p) noexcept
    {
        return p <= Clavecin ? GPiano : p <= ElectricGuitar ? GGuitar : p >= Mandolin ? GMandolin : GBrass;
    }
    static constexpr bool lowVoltage (int p) noexcept { return p == Clavecin || p == Saxophone || p == Krumet || p == Oboe; }
    static constexpr bool toSide (int p) noexcept
    {
        return p == Trombone || p == PostHorn || p == Trumpet || p == TrumpetMute || p == Saxophone || p == Krumet || p == Oboe;
    }
    static constexpr double chorusDepth (int p) noexcept
    {
        // Schematic 26: Chorus 1 sees 1K against 22K, Chorus 2 11K, Chorus 3 nothing
        if (p == GrandPiano || p == Harpsichord || p == Clavecin || p == ElectricGuitar) return 1.0 / 23.0;
        if (p == ClassicGuitar) return 11.0 / 33.0;
        if (p == HonkyTonk || p == FrenchHorn) return 1.0;
        return 0.0;
    }

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const double c2 = k < 24 ? (k < 12 ? 0.33e-6 : 0.27e-6) : (k < 36 ? 0.27e-6 : 0.22e-6);   // C1-B2 .33, C3-B3 .27, C4-C6 .22
            // key k = Lowrey C1 + k (plugin C2 = Lowrey C1): C1-B2 = keys 0-23
            const double c2k = k < 24 ? 0.33e-6 : (k < 36 ? 0.27e-6 : 0.22e-6);
            (void) c2;
            cBrassAtk[k] = coef (330.0e3 * c2k);
            cRel[k] = coef (120.0e3 * c2k);
            cSnub[k] = coef (390.0e3 * c2k);
            cHold[k] = coef (13.0e6 * c2k);
            for (int s = 0; s < 2; ++s) tone[s][k] = h25::toneFor (k, s == 0 ? 0 : -1);
        }
        for (int t = 0; t < kNumTones; ++t)
        {
            // C3 by octave-frequency group (tone 0 = C2), C4 likewise
            const double c3 = t <= 4 ? .0033e-6 : t <= 10 ? .0022e-6 : t <= 16 ? .0015e-6 : t <= 22 ? .001e-6
                            : t <= 34 ? 750e-12 : t <= 46 ? 500e-12 : 360e-12;
            const double c4 = t <= 17 ? .1e-6 : t <= 29 ? .05e-6 : t <= 35 ? .02e-6 : t <= 47 ? .01e-6 : .005e-6;
            tau3[t] = 330.0e3 * c3;
            cSaw[t] = 1.0 - std::exp (-1.0 / (sr * 27.0e3 * c4));
            halfPeriod[t] = 0.5 * sr / (65.406 * std::pow (2.0, t / 12.0));
            oct[t] = std::min (t / 12, 4);
        }
        // sawtooth filters (IC218A, IC219A-D): Rf // Cf, input 47K
        static constexpr double kRf[5] { 4.7e3, 4.7e3, 3.9e3, 3.3e3, 2.7e3 };
        static constexpr double kCf[5] { .033e-6, .012e-6, .0068e-6, .0033e-6, .0033e-6 };
        static constexpr double kHornC[5] { .027e-6, .0068e-6, .0033e-6, .0047e-6, .0033e-6 };
        // Classic Guitar (per octave: 68K into Ca, 68K MFB with Cb, Cf), Electric Guitar (68K MFB Ca, Cf)
        static constexpr double kCgA[5] { .1e-6, .047e-6, .027e-6, .012e-6, .0068e-6 };
        static constexpr double kCgB[5] { .15e-6, .068e-6, .033e-6, .018e-6, .01e-6 };
        static constexpr double kCgF[5] { .0022e-6, .0012e-6, 500e-12, 300e-12, 150e-12 };
        static constexpr double kEgA[5] { .039e-6, .027e-6, .022e-6, .012e-6, .0082e-6 };
        static constexpr double kEgF[5] { 800e-12, 680e-12, 360e-12, 360e-12, 200e-12 };
        for (int g = 0; g < 5; ++g)
        {
            sawLP[g].set (1.0 / (2.0 * h25::kPi * kRf[g] * kCf[g]), sr);
            sawGain[g] = kRf[g] / 47.0e3;
            hornHP[g].set (1.0 / (2.0 * h25::kPi * 33.0e3 * kHornC[g]), sr);
            cgPre[g].set (1.0 / (2.0 * h25::kPi * 45.0e3 * kCgA[g]), sr);
            h25::mfbLP (cgMfb[g], 68e3, 68e3, 68e3, kCgB[g], kCgF[g], sr);
            h25::mfbLP (egMfb[g], 68e3, 68e3, 68e3, kEgA[g], kEgF[g], sr);
        }
        // French Horn: IC220B (33K, .068, 33K, 33K, .0012), then 33K straight and 47K-.0068-22K to its node
        h25::mfbLP (hornMfb, 33e3, 33e3, 33e3, .068e-6, .0012e-6, sr);
        hornTail.set (1.0 / (2.0 * h25::kPi * 47e3 * .0068e-6), sr);
        // Grand Piano: buffer IC220C (x4.2), 12K into .022, IC220D MFB (47K, .033, 47K, 47K, 250P), .01 + 33K
        pianoPre.set (1.0 / (2.0 * h25::kPi * 12e3 * .022e-6), sr);
        h25::mfbLP (pianoMfb, 47e3, 47e3, 47e3, .033e-6, 250e-12, sr);
        pianoHP.set (1.0 / (2.0 * h25::kPi * 33e3 * .01e-6), sr);
        // top octave (C6-C7 group): IC220A MFB (33K, .02, 27K, 27K, 750P), 18K into .0022
        h25::mfbLP (topMfb, 33e3, 27e3, 27e3, .02e-6, 750e-12, sr);
        topLP.set (1.0 / (2.0 * h25::kPi * 18e3 * .0022e-6), sr);
        // Honky Tonk: IC225D Sallen-Key (68K, 68K, .033, .0068), then 33K + .0015 into the mixing bus
        h25::skLP (honkySk, 68e3, 68e3, .033e-6, .0068e-6, sr);
        honkyHP.set (1.0 / (2.0 * h25::kPi * 33e3 * .0015e-6), sr);
        // Harpsichord: 33K into .15, IC227A MFB (33K, .27, 33K, 33K, .0015), .15 + 10K; and 750P + 68K
        // from the input straight to the output node
        harpPre.set (1.0 / (2.0 * h25::kPi * 33e3 * .15e-6), sr);
        h25::mfbLP (harpMfb, 33e3, 33e3, 33e3, .27e-6, .0015e-6, sr);
        harpHP.set (1.0 / (2.0 * h25::kPi * 10e3 * .15e-6), sr);
        harpBright.set (1.0 / (2.0 * h25::kPi * 68e3 * 750e-12), sr);
        // Clavecin: 10K into .0022, 8.2K, .22 into 22K
        clavLP.set (1.0 / (2.0 * h25::kPi * (1.0 / (1.0 / 10e3 + 1.0 / 30.2e3)) * .0022e-6), sr);
        // Mandolin: .015 into 22K, .01, 22K into 22K
        mandHP.set (1.0 / (2.0 * h25::kPi * 44e3 * .015e-6), sr);
        mandLP.set (1.0 / (2.0 * h25::kPi * 22e3 * .01e-6), sr);
        // Banjo: IC218D (.015 x3, 910 ohm, 240K) and IC218C (.0039 x3, 750 ohm, 110K): resonant high-passes
        h25::mfbHP (banjo1, .015e-6, .015e-6, .015e-6, 910.0, 240e3, sr);
        h25::mfbHP (banjo2, .0039e-6, .0039e-6, .0039e-6, 750.0, 110e3, sr);
        // Trumpet: IC227B MFB (33K, .0082, 33K, 33K, 500P), 82K + .047, 47K + .0047 into 47K
        h25::mfbLP (trumpetMfb, 33e3, 33e3, 33e3, .0082e-6, 500e-12, sr);
        trumpetHP.set (1.0 / (2.0 * h25::kPi * 94e3 * .0047e-6), sr);
        // Trombone: IC227C MFB (68K, .015, 68K, 68K, 800P), 10K into .022
        h25::mfbLP (tromboneMfb, 68e3, 68e3, 68e3, .015e-6, 800e-12, sr);
        tromboneLP.set (1.0 / (2.0 * h25::kPi * 10e3 * .022e-6), sr);
        // Oboe: IC227D band-pass (5.6K, 910 ohm, 110K, .014, .014) and IC222D (5.6K, 1.2K, 68K, .0056, .0056)
        h25::mfbBP (oboe1, 5.6e3, 910.0, 110e3, .014e-6, .014e-6, sr);
        h25::mfbBP (oboe2, 5.6e3, 1.2e3, 68e3, .0056e-6, .0056e-6, sr);
        // Krumet (and Sax): 10K into 800P, 22K, .22 into 22K; Post Horn: 47K into .0015, 22K, .22 into 47K
        krumetLP.set (1.0 / (2.0 * h25::kPi * (1.0 / (1.0 / 10e3 + 1.0 / 44e3)) * 800e-12), sr);
        postLP.set (1.0 / (2.0 * h25::kPi * (1.0 / (1.0 / 47e3 + 1.0 / 69e3)) * .0015e-6), sr);
        // strike tone (IC225A), Electric Guitar & Honky Tonk strike filter IC225B (68K .0027, MFB 68K
        // .0039 250P), Harpsichord strike IC225C (68K 500P, MFB 68K .0039 15P, then 15K + 250P), Classic
        // Guitar strike IC226A (12K / .01 / 27K: a peak near 900 Hz)
        strikePreE.set (1.0 / (2.0 * h25::kPi * 45e3 * .0027e-6), sr);
        h25::mfbLP (strikeE, 68e3, 68e3, 68e3, .0039e-6, 250e-12, sr);
        strikePreH.set (1.0 / (2.0 * h25::kPi * 45e3 * 500e-12), sr);
        h25::mfbLP (strikeH, 68e3, 68e3, 68e3, .0039e-6, 15e-12, sr);
        strikeHHP.set (1.0 / (2.0 * h25::kPi * 15e3 * 250e-12), sr);
        {
            const double w0 = 2.0 * h25::kPi * 900.0, q = 1.2;
            strikeC.setAnalog (0.0, w0 / q, 0.0, 1.0, w0 / q, w0 * w0, sr);
        }
        strikeHonkyHP.set (1.0 / (2.0 * h25::kPi * 100e3 * .001e-6), sr);
        // Trumpet Mute: the drive (Q484: 680K into .1, 68 ms) opens a state-variable filter
        cMuteUp = coef (0.068);
        cMuteDown = coef (0.0047);
        // the chorus: input low-pass (IC234A, ~8 kHz), the bucket brigade, output low-pass (4.8 kHz x2)
        chorusIn.set (8000.0, sr);
        chorusOut1.set (4800.0, sr);
        chorusOut2.set (4800.0, sr);
        dl.assign ((size_t) kDl, 0.0f);
        cFade = coef (0.030);
        reset();
    }

    void reset() noexcept
    {
        std::memset (env, 0, sizeof (env));
        std::memset (saw, 0, sizeof (saw));
        std::memset (pulseRem, 0, sizeof (pulseRem));
        std::memset (prevSq, 0, sizeof (prevSq));
        std::memset (strikeRem, 0, sizeof (strikeRem));
        std::memset (wasHeld, 0, sizeof (wasHeld));
        for (auto* f : { &sawLP[0], &sawLP[1], &sawLP[2], &sawLP[3], &sawLP[4], &hornHP[0], &hornHP[1], &hornHP[2],
                         &hornHP[3], &hornHP[4], &cgPre[0], &cgPre[1], &cgPre[2], &cgPre[3], &cgPre[4], &hornTail,
                         &pianoPre, &pianoHP, &topLP, &honkyHP, &harpPre, &harpHP, &harpBright, &clavLP, &mandHP,
                         &mandLP, &trumpetHP, &tromboneLP, &krumetLP, &postLP, &strikePreE, &strikePreH,
                         &strikeHHP, &strikeHonkyHP, &chorusIn, &chorusOut1, &chorusOut2 })
            f->reset();
        for (auto* b : { &cgMfb[0], &cgMfb[1], &cgMfb[2], &cgMfb[3], &cgMfb[4], &egMfb[0], &egMfb[1], &egMfb[2],
                         &egMfb[3], &egMfb[4], &hornMfb, &pianoMfb, &topMfb, &honkySk, &harpMfb, &banjo1, &banjo2,
                         &trumpetMfb, &tromboneMfb, &oboe1, &oboe2, &strikeE, &strikeH, &strikeC })
            b->reset();
        muteSvf.reset();
        muteDrive = 0.0;
        std::fill (dl.begin(), dl.end(), 0.0f);
        dw = 0; chPh = 0.0;
        for (auto& g : presetGain) g = 0.0;
        repPh = 0.0; repGate = false;
        live = false;
    }

    // preset 0 (off) .. 16; octave 0 8', 1 16', 2 8'+16'; toLower: played from the lower manual
    void set (int p, int octave, bool toLowerManual, float volume) noexcept
    {
        preset = std::clamp (p, 0, (int) kNumPresets - 1);
        oct8 = octave != 1;
        oct16 = octave != 0;
        toLower = toLowerManual;
        vol = std::clamp ((double) volume, 0.0, 1.0);
    }
    // per block, from the engine: the vibrato (brass tremolo), Repeat, and the glide switch (Piano sustain)
    void setModulation (bool repeatTab, double repeatPeriodSec, bool glideSwitch) noexcept
    {
        repeatOn = repeatTab;
        repeatInc = 1.0 / (std::max (0.02, repeatPeriodSec) * sr);
        glideSustain = glideSwitch;
    }

    bool active() const noexcept { return preset != Off || live; }
    bool playsLower() const noexcept { return toLower; }

    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, Need&& need) noexcept
    {
        const bool* held = toLower ? lowerHeld : upperHeld;
        lo = kNumKeys; hi = 0;
        for (int k = 0; k < kNumKeys; ++k)
            if (held[k] || env[k] != 0.0 || wasHeld[k])
            {
                need (tone[0][k]); need (tone[1][k]);
                lo = std::min (lo, k); hi = k + 1;
            }
    }

    struct Out { float main = 0.0f, side = 0.0f; };

    // One sample. vib = the organ's vibrato signal of the moment (-1..1, 0 with the tab off).
    Out process (const bool* upperHeld, const bool* lowerHeld, const float* sq, float vib) noexcept
    {
        const bool* held = toLower ? lowerHeld : upperHeld;
        // the FET switchers: the lit preset fades in, the others out (30 ms)
        bool anyPreset = false;
        for (int p = 1; p < kNumPresets; ++p)
        {
            const double t = p == preset ? 1.0 : 0.0;
            presetGain[p] += (t - presetGain[p]) * cFade;
            if (t == 0.0 && presetGain[p] < 1.0e-6) presetGain[p] = 0.0;
            anyPreset = anyPreset || presetGain[p] != 0.0;
        }
        const int grp = preset == Off ? GBrass : groupOf (preset);
        const double lv = preset != Off && lowVoltage (preset) ? 10.0 / 38.0 : 1.0;
        const bool repeat = grp == GMandolin && repeatOn && ! toLower;
        bool retrig = false;
        if (repeat)
        {
            repPh += repeatInc;
            if (repPh >= 1.0) { repPh -= 1.0; retrig = true; }
        }
        // brass tremolo: the vibrato on the keying voltage (Q494), estimate of its depth
        const double trem = grp == GBrass ? 1.0 - 0.18 * (0.5 + 0.5 * (double) vib) * (vib != 0.0f ? 1.0 : 0.0) : 1.0;

        double sawBus[5] {}, pulseBus[5] {};
        double strike = 0.0;
        bool anyKey = false, anyHeld = false;
        const bool keyed = preset != Off;
        for (int k = lo; k < hi; ++k)
        {
            const bool h = held[k] && keyed;
            double& e = env[k];
            const bool down = h && ! wasHeld[k];
            wasHeld[k] = h;
            anyHeld = anyHeld || h;
            if (grp == GBrass)
            {
                if (h) e += (lv * trem - e) * cBrassAtk[k];
                else e -= e * cRel[k];
            }
            else
            {
                if (down || (h && retrig))
                {
                    e = std::max (e, lv);
                    strikeRem[k] = strikeLen();
                }
                const double snubLv = grp == GMandolin ? (repeat ? 0.0 : 3.1 / 38.0) : 3.7 / 38.0;
                const bool sustainLine = (grp == GPiano && glideSustain) || repeat;
                if (h || sustainLine)
                {
                    if (! repeat && e > snubLv) e += (snubLv - e) * cSnub[k];
                    else e -= e * (repeat ? cRepeatDecay() : cHold[k]);
                }
                else e -= e * cRel[k];
            }
            if (e < 1.0e-5) e = 0.0;
            if (strikeRem[k] > 0.0)
            {
                strike += std::min (1.0, strikeRem[k]);
                strikeRem[k] -= 1.0;
            }
            // pulse keyer and sawtooth of each footage
            for (int s = 0; s < 2; ++s)
            {
                if ((s == 0 && ! oct8) || (s == 1 && ! oct16))
                {
                    prevSq[s][k] = sq[tone[s][k]];
                    continue;
                }
                const int t = tone[s][k];
                const float cur = sq[t];
                const float prev = prevSq[s][k];
                prevSq[s][k] = cur;
                double p = 0.0, w = saw[s][k];
                if (prev > 0.0f && cur <= 0.0f)
                {
                    const double x = (double) prev / (double) (prev - cur);   // where the fall was
                    const double width = e > 0.0 ? std::min (tau3[t] * std::log (1.0 + kPulseA / std::max (e, 0.01)) * sr, halfPeriod[t]) : 0.0;
                    pulseRem[s][k] = width;
                    const double c = std::min (1.0 - x, width);
                    p = c;
                    pulseRem[s][k] -= 1.0 - x;
                    w = e * cSaw[t] * (1.0 - x);   // D830 empties C4, which charges again for the rest of the sample
                }
                else
                {
                    if (pulseRem[s][k] > 0.0) { p = std::min (1.0, pulseRem[s][k]); pulseRem[s][k] -= 1.0; }
                    w += (e - w) * cSaw[t];
                }
                saw[s][k] = w;
                pulseBus[oct[t]] += p * e;
                sawBus[oct[t]] += w;
            }
            anyKey = anyKey || e != 0.0;
        }

        // the Trumpet Mute drive: rises while a key is held, falls when none is
        muteDrive += ((anyHeld ? 1.0 : 0.0) - muteDrive) * (anyHeld ? cMuteUp : cMuteDown);

        double sawOut[5], pulseOut[5], pulseBuf = 0.0, pianoIn = 0.0, hornIn = 0.0;
        for (int g = 0; g < 5; ++g)
        {
            sawOut[g] = sawLP[g].lp (sawBus[g] * sawGain[g]);
            pulseOut[g] = pulseBus[g] * (6.8 / 66.0);
            pulseBuf += pulseOut[g] * (27.0 / 47.0);
            pianoIn += sawOut[g] * 0.2;
            hornIn += hornHP[g].hp (sawOut[g]);
        }
        const double strikeIn = strike;
        // the paths two presets share (only one preset is lit; while one fades into another, once a sample)
        auto lit = [this] (int p) { return presetGain[p] != 0.0; };
        shStrikeE = lit (HonkyTonk) || lit (ClassicGuitar) || lit (ElectricGuitar) ? strikeE.process (strikePreE.lp (strikeIn)) : 0.0;
        shTrumpet = lit (Trumpet) || lit (TrumpetMute) ? trumpetMfb.process (pulseBuf) : 0.0;
        shTrombone = lit (Trombone) || lit (Saxophone) ? tromboneLP.lp (tromboneMfb.process (pulseBuf)) : 0.0;
        shKrumet = lit (Krumet) || lit (Saxophone) ? krumetLP.lp (pulseBuf) : 0.0;
        shBanjo1 = lit (Mandolin) || lit (Banjo) ? banjo1.process (pulseBuf) : 0.0;

        double mainSum = 0.0, sideSum = 0.0;
        if (anyPreset)
            for (int p = 1; p < kNumPresets; ++p)
            {
                if (presetGain[p] == 0.0) continue;
                const double v = voice (p, sawOut, pulseOut, pulseBuf, pianoIn, hornIn, strikeIn) * kTrim[p] * presetGain[p];
                if (toSide (p)) sideSum += v; else mainSum += v;
            }
        mainSum *= kOutputScale * vol;
        sideSum *= kOutputScale * vol;

        // the orchestral chorus: the main channel through one bucket brigade into the chorus channel
        double depth = 0.0;
        for (int p = 1; p < kNumPresets; ++p) depth += presetGain[p] * chorusDepth (p);
        chPh += 0.7 / sr;
        if (chPh >= 1.0) chPh -= 1.0;
        const double tri = chPh < 0.5 ? 4.0 * chPh - 1.0 : 3.0 - 4.0 * chPh;
        const double delay = (0.0020 + 0.0015 * depth * tri) * sr;
        dl[(size_t) dw] = (float) chorusIn.lp (mainSum);
        double rp = (double) dw - delay;
        while (rp < 0.0) rp += kDl;
        const int i0 = (int) rp;
        const double fr = rp - i0;
        const double y0 = dl[(size_t) i0], y1 = dl[(size_t) ((i0 + 1) & (kDl - 1))];
        const double wet = chorusOut2.lp (chorusOut1.lp (y0 + (y1 - y0) * fr));
        dw = (dw + 1) & (kDl - 1);

        live = anyKey || anyPreset || std::fabs (mainSum) + std::fabs (sideSum) + std::fabs (wet) > 1.0e-7;
        Out o;
        o.main = (float) mainSum;
        o.side = (float) (sideSum + wet);
        return o;
    }

private:
    static double coefFor (double tau, double sr) noexcept { return 1.0 - std::exp (-1.0 / (tau * sr)); }
    double coef (double tau) const noexcept { return coefFor (tau, sr); }
    double cRepeatDecay() const noexcept { return coefFor (0.15, sr); }
    double strikeLen() const noexcept
    {
        // the strike pulse's length (IC225A pin 3; Q525 / Q526 shorten it for the classic guitar and
        // the harpsichord): estimate
        const double ms = preset == ClassicGuitar ? 1.5 : preset == Harpsichord ? 1.0 : 3.0;
        return ms * 1.0e-3 * sr;
    }

    double voice (int p, const double* sawOut, const double* pulseOut, double pulseBuf, double pianoIn,
                  double hornIn, double strikeIn) noexcept
    {
        switch (p)
        {
            case GrandPiano:
            {
                double y = pianoHP.hp (pianoMfb.process (pianoPre.lp (pianoIn * 4.2)));
                y += topLP.lp (topMfb.process (sawOut[4])) * 0.5;
                return y;
            }
            case HonkyTonk:
            {
                const double s = strikeHonkyHP.hp (shStrikeE);
                return honkyHP.hp (honkySk.process (pulseBuf)) * 4.0 + s * 0.006;
            }
            case Harpsichord:
            {
                const double body = harpHP.hp (harpMfb.process (harpPre.lp (pulseBuf)));
                const double edge = harpBright.hp (pulseBuf);
                const double s = strikeHHP.hp (strikeH.process (strikePreH.lp (strikeIn)));
                return body * 0.6 + edge + s * 0.05;
            }
            case Clavecin: return clavLP.lp (pulseBuf);
            case ClassicGuitar:
            {
                double y = 0.0;
                for (int g = 0; g < 5; ++g) y += cgMfb[g].process (cgPre[g].lp (sawOut[g]));
                const double s = strikeC.process (shStrikeE);
                return y + s * 0.1;
            }
            case ElectricGuitar:
            {
                double y = 0.0;
                for (int g = 0; g < 5; ++g) y += egMfb[g].process (pulseOut[g]);
                return y + shStrikeE * 0.03;
            }
            case FrenchHorn:
            {
                const double y = hornMfb.process (hornIn);
                return 0.68 * y + 0.32 * hornTail.lp (y);
            }
            case Trombone: return shTrombone;
            case PostHorn: return postLP.lp (pulseBuf);
            case Trumpet: return trumpetHP.hp (shTrumpet);
            case TrumpetMute:
            {
                const double x = shTrumpet;
                const double fc = 150.0 * std::pow (2500.0 / 150.0, muteDrive);
                muteSvf.set (fc, 1.6, sr);
                return (double) muteSvf.lp ((float) x) * muteDrive;
            }
            case Saxophone: return shTrombone + shKrumet * 0.5;
            case Krumet: return shKrumet;
            case Oboe: return oboe1.process (pulseBuf) + oboe2.process (pulseBuf);
            case Mandolin:
            {
                const double y = mandLP.lp (mandHP.hp (pulseBuf));
                return y + shBanjo1 * 0.2;
            }
            case Banjo: return banjo2.process (shBanjo1);
            default: return 0.0;
        }
    }

    // each preset's level (to one loudness, see tests/EngineTest.cpp), and the whole board's
    static constexpr double kTrim[kNumPresets] { 0.0, 29.512, 248.0, 69.183, 18.621, 4.315, 5.49, 14.962, 7.413, 6.383, 7.328, 4.842, 12.303, 15.849, 8.222, 23.988, 47.315 };
    static constexpr double kOutputScale = 0.5;
    static constexpr double kPulseA = 2.67;   // ln (1 + a) = 1.3: about 10 % duty at the full envelope
    static constexpr int kDl = 1 << 12;

    double sr = 48000.0;
    int preset = Off;
    bool oct8 = true, oct16 = false, toLower = false, repeatOn = false, glideSustain = false, live = false;
    double vol = 0.7, repeatInc = 0.0, repPh = 0.0;
    bool repGate = false;
    double cBrassAtk[kNumKeys] {}, cRel[kNumKeys] {}, cSnub[kNumKeys] {}, cHold[kNumKeys] {};
    int tone[2][kNumKeys] {};
    double tau3[kNumTones] {}, cSaw[kNumTones] {}, halfPeriod[kNumTones] {};
    int oct[kNumTones] {};
    double env[kNumKeys] {}, saw[2][kNumKeys] {}, pulseRem[2][kNumKeys] {}, strikeRem[kNumKeys] {};
    float prevSq[2][kNumKeys] {};
    bool wasHeld[kNumKeys] {};
    int lo = 0, hi = kNumKeys;
    double presetGain[kNumPresets] {}, cFade = 0.0;
    double sawGain[5] {};
    h25::LP1 sawLP[5], hornHP[5], cgPre[5], hornTail, pianoPre, pianoHP, topLP, honkyHP, harpPre, harpHP, harpBright,
             clavLP, mandHP, mandLP, trumpetHP, tromboneLP, krumetLP, postLP, strikePreE, strikePreH, strikeHHP,
             strikeHonkyHP, chorusIn, chorusOut1, chorusOut2;
    Biquad cgMfb[5], egMfb[5], hornMfb, pianoMfb, topMfb, honkySk, harpMfb, banjo1, banjo2, trumpetMfb, tromboneMfb,
           oboe1, oboe2, strikeE, strikeH, strikeC;
    SVF muteSvf;
    double shStrikeE = 0.0, shTrumpet = 0.0, shTrombone = 0.0, shKrumet = 0.0, shBanjo1 = 0.0;
    double muteDrive = 0.0, cMuteUp = 0.0, cMuteDown = 0.0;
    std::vector<float> dl;
    int dw = 0;
    double chPh = 0.0;
};

} // namespace lowrey
