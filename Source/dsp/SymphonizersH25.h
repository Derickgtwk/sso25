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
        discretise (A, B, sr);
    }
    void discretise (const double (&A)[3][3], const double (&B)[3], double sr) noexcept
    {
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

// The Symphonic Strings of the Lowrey D575, the Cotillion (owner, 2026-12-26), service manual Schematics 4 and 16.
//   Source:  the key's own footages stacked into a stairstep sawtooth: 2K, 3.9K, 8.2K from the voice's pitch up (Viola
//            8' + 4' + 2', Violina 4' + 2' + 1'; the lower Violina 4' + 2' only), and for the Cello the 16' sawtooth of
//            the Choir (2K, 3.9K, 8.2K, 16K, 33K).
//   Filters: the H25-4's network, one per OCTAVE of pitch, C# to C, into 150K.
//   Mixer:   each voice by 32K and a capacitor of its own into 15K; the Cello by a network of its own; then 47K and
//            .047 MFD to the chorus. The upper Viola's first resistor has no value on the drawing: 22K, as the other three.
struct CotillionStrings
{
    enum Voice { ViolaLow = 0, ViolinaLow, ViolaUp, ViolinaUp, Cello, kVoices };
    static constexpr int kBoxes = 6;         // C#2-C3 (and below) .. C#7-C8
    static constexpr int kSteps = 5;
    Net3 net[4][kBoxes], celloNet;
    struct HighPass
    {
        double a = 0.0, g = 0.0, x1 = 0.0, y1 = 0.0;
        void design (double RC, double gain, double sr) noexcept { const double k = 2.0 * RC * sr; g = gain * k / (1.0 + k); a = (k - 1.0) / (k + 1.0); }
        double process (double x) noexcept { y1 = g * (x - x1) + a * y1; x1 = x; return y1; }
        bool silent() const noexcept { return std::fabs (x1) + std::fabs (y1) < 1.0e-9; }
        void reset() noexcept { x1 = y1 = 0.0; }
    } mixer[4], toChorus[2];
    double step[kVoices][kSteps] {};         // each step's share of the source, from the voice's pitch up

    void prepare (double sr) noexcept
    {
        static constexpr double kNet[kBoxes][5] = {   // C1, Chp, Rhp, Rlo, C2
            { .022e-6,  470e-12, 180e3, 10e3, .047e-6 },
            { .01e-6,   470e-12, 150e3, 10e3, .022e-6 },
            { .0056e-6, 820e-12, 100e3, 22e3, .01e-6 },
            { .0033e-6, .001e-6, 68e3,  33e3, .0068e-6 },
            { .0015e-6, .001e-6, 47e3,  47e3, .0033e-6 },
            { 470e-12,  470e-12, 33e3,  68e3, .0015e-6 },
        };
        static constexpr double kFeed[kSteps] = { 2.0e3, 3.9e3, 8.2e3, 16.0e3, 33.0e3 };
        static constexpr int kCount[kVoices] = { 3, 2, 3, 3, 5 };
        static constexpr double kMixer[4] = { .033e-6, .0033e-6, .047e-6, .027e-6 };
        double Rs = 0.0;
        for (int v = 0; v < kVoices; ++v)
        {
            double G = 0.0;
            for (int i = 0; i < kCount[v]; ++i) G += 1.0 / kFeed[i];
            for (int i = 0; i < kSteps; ++i) step[v][i] = i < kCount[v] ? 1.0 / kFeed[i] / G : 0.0;
            Rs = 1.0 / G;
            if (v == Cello) break;
            for (int b = 0; b < kBoxes; ++b) net[v][b].design (kNet[b][0], kNet[b][1], kNet[b][2], kNet[b][3], kNet[b][4], sr, 22.0e3, Rs, 150.0e3);
            mixer[v].design (32.0e3 * kMixer[v], 15.0 / 32.0, sr);
        }
        for (auto& h : toChorus) h.design (47.0e3 * .047e-6, 1.0, sr);
        // The Cello: X - 22K - P - 10K - Y, .015 from P to ground; X - 22K - .033 - Y; Y - .1 - virtual ground, 15K.
        // States: P, across the .033, Y (across the .1). X = (u + Rs/22K (P + v33 + Y)) / (1 + 2 Rs/22K)
        const double R = 22.0e3, q = Rs / R, d = 1.0 + 2.0 * q;
        const double x[4] = { q / d, q / d, q / d, 1.0 / d };
        double iA[4], iB[4] = { 1.0 / 10.0e3, 0.0, -1.0 / 10.0e3, 0.0 }, i33[4];
        for (int j = 0; j < 4; ++j)
        {
            iA[j] = (x[j] - (j == 0 ? 1.0 : 0.0)) / R;
            i33[j] = (x[j] - (j == 1 || j == 2 ? 1.0 : 0.0)) / R;
        }
        double A[3][3], B[3];
        for (int j = 0; j < 4; ++j)
        {
            const double r[3] = { (iA[j] - iB[j]) / .015e-6, i33[j] / .033e-6, (iB[j] + i33[j]) / .1e-6 };
            for (int i = 0; i < 3; ++i) (j < 3 ? A[i][j] : B[i]) = r[i];
            (j < 3 ? celloNet.C[j] : celloNet.D) = 15.0e3 * (iB[j] + i33[j]);
        }
        celloNet.discretise (A, B, sr);
    }
    void reset() noexcept
    {
        for (auto& v : net) for (auto& n : v) n.reset();
        celloNet.reset();
        for (auto& h : mixer) h.reset();
        for (auto& h : toChorus) h.reset();
    }
    // the box of the pitch `semitones` above C2 (65 Hz)
    static int box (int semitones) noexcept { return std::clamp ((semitones - 1) / 12, 0, kBoxes - 1); }

    // one sample of one manual (0 lower, 1 upper), from its voices' collected sources
    double process (int manual, const double (*bus)[kBoxes], double cello, bool& ring) noexcept
    {
        double out = 0.0;
        for (int v = 2 * manual; v < 2 * manual + 2; ++v)
        {
            double s = 0.0;
            bool rings = ! mixer[v].silent();
            for (int b = 0; b < kBoxes; ++b)
            {
                if (bus[v][b] == 0.0 && net[v][b].silent()) continue;
                s += net[v][b].process (bus[v][b]);
                rings = true;
            }
            if (rings) { out += mixer[v].process (s); ring = true; }
        }
        if (manual == 1 && (cello != 0.0 || ! celloNet.silent())) { out += celloNet.process (cello); ring = true; }
        if (out != 0.0 || ! toChorus[manual].silent()) { out = toChorus[manual].process (out); ring = true; }
        return out;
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
    enum Set { H25 = 0, Tgs, Cotillion, kNumSets };   // whose Symphonic Strings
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
        cot.prepare (sr);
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
                cotBox[f][k] = h25::CotillionStrings::box (k + 12 * fo);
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
        cot.reset();
        for (int i = 0; i < kNumSets; ++i) mix[i] = i == set_ ? 1.0 : 0.0;
        for (auto& g : footGain) g = 0.0;
        live = false;
    }

    // mask: bits of Footage; sustain 0..1 (release 50 ms .. 2 s); volume 0..1; balance 0 lower .. 1 upper; from: whose
    // strings (Set)
    void set (unsigned m, float sustain, float volume, float balance, int from = H25, float lowerVolume = -1.0f) noexcept
    {
        set_ = std::clamp (from, 0, kNumSets - 1);
        if (! active()) for (int i = 0; i < kNumSets; ++i) mix[i] = i == set_ ? 1.0 : 0.0;   // silent: nothing to fade
        mask = m & 31u;
        cRel = 1.0 - std::exp (-1.0 / (sr * 0.05 * std::pow (40.0, (double) std::clamp (sustain, 0.0f, 1.0f))));
        vol = std::clamp ((double) volume, 0.0, 1.0);
        const double bal = std::clamp ((double) balance, 0.0, 1.0);
        balLower = std::min (1.0, 2.0 * (1.0 - bal));
        balUpper = std::min (1.0, 2.0 * bal);
        // each manual's own volume, as shares of the louder one, which goes over the sum
        const double lowerVol = lowerVolume < 0.0f ? vol : std::clamp ((double) lowerVolume, 0.0, 1.0), most = std::max (vol, lowerVol);
        if (most > 0.0) { balLower *= lowerVol / most; balUpper *= vol / most; }
        vol = most;
    }
    bool active() const noexcept { return mask != 0 || live; }
    bool lowerLit() const noexcept { return (mask & ((1u << Viola8Low) | (1u << Violina4Low))) != 0; }

    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, Need&& need) noexcept
    {
        for (int m = 0; m < 2; ++m) { lo[m] = kNumKeys; hi[m] = 0; }
        const bool stairs = set_ == Cotillion || mix[Cotillion] != 0.0;   // the Cotillion's sawtooth takes the octaves above too
        for (int k = 0; k < kNumKeys; ++k)
        {
            if (upperHeld[k] || env[1][k] != 0.0)
            {
                for (int f = 0; f < 3; ++f) need (tone[f][k]);
                if (stairs) for (int t = tone[0][k]; t < kNumTones; t += 12) need (t);
                lo[1] = std::min (lo[1], k); hi[1] = k + 1;
            }
            if (lowerHeld[k] || env[0][k] != 0.0)
            {
                need (tone[1][k]); need (tone[2][k]);
                if (stairs) for (int t = tone[1][k]; t < kNumTones; t += 12) need (t);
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
        for (int i = 0; i < kNumSets; ++i)   // from one set to another in a short fade: both run meanwhile
        {
            const double t = i == set_ ? 1.0 : 0.0;
            if (mix[i] == t) continue;
            mix[i] += (t - mix[i]) * cFade;
            if (std::fabs (t - mix[i]) >= 1.0e-5) continue;
            mix[i] = t;
            if (t != 0.0) continue;
            if (i == H25) for (int g = 0; g < kNumGroups; ++g) { net[g].reset(); lowerNet[g].reset(); }
            if (i == Tgs) for (int f = 0; f < 3; ++f) { tgsNet[f].reset(); lowerTgsNet[f].reset(); }
            if (i == Cotillion) cot.reset();
        }
        if (lowerApart == nullptr && wasApart)
        {
            for (int g = 0; g < kNumGroups; ++g) { net[g].add (lowerNet[g]); lowerNet[g].reset(); }
            for (int f = 0; f < 3; ++f) { tgsNet[f].add (lowerTgsNet[f]); lowerTgsNet[f].reset(); }
        }
        wasApart = lowerApart != nullptr;
        double both[kNumGroups] {}, apart[kNumGroups] {}, tgsBoth[3] {}, tgsApart[3] {};   // the TGS: one wire per voice
        using Cot = h25::CotillionStrings;
        double cotBus[4][Cot::kBoxes] {}, cotCello = 0.0;
        const bool h25Runs = mix[H25] != 0.0, tgsRuns = mix[Tgs] != 0.0, cotRuns = mix[Cotillion] != 0.0;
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
                }
                if (cotRuns)
                {
                    const auto saw = [&] (int f, int voice)
                    {
                        double s = 0.0;
                        for (int i = 0, t = tone[f][k]; i < Cot::kSteps && t < kNumTones; ++i, t += 12) s += cot.step[voice][i] * (double) sq[t];
                        return s;
                    };
                    const int v = 2 * m;
                    if (g0 != 0.0) cotCello += e * footGain[Cello16] * bal * saw (0, Cot::Cello);
                    if (g1 != 0.0) cotBus[v][cotBox[1][k]] += e * g1 * saw (1, v);
                    if (g2 != 0.0) cotBus[v + 1][cotBox[2][k]] += e * g2 * saw (2, v + 1);
                }
                if (! h25Runs) continue;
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
            double s = 0.0;
            if (h25Runs) s += through (nets, bus) * mix[H25];
            if (tgsRuns) s += throughTgs (tgsNets, tgsBus) * mix[Tgs];
            return s;
        };
        double out = filtered (net, both, tgsNet, tgsBoth), low = lowerApart != nullptr ? filtered (lowerNet, apart, lowerTgsNet, tgsApart) : 0.0;
        if (cotRuns)   // its two manuals have their own filters
        {
            const double g = mix[Cotillion] * kCotillionLevel, l = cot.process (0, cotBus, 0.0, ring) * g;
            out += cot.process (1, cotBus, cotCello, ring) * g;
            (lowerApart != nullptr ? low : out) += l;
        }
        if (lowerApart != nullptr) *lowerApart = (float) (low * vol * kOutputScale);
        live = any || ring || anyFoot;
        return (float) (out * vol * kOutputScale);
    }

private:
    static constexpr double kCelloLevel = 0.6;    // the Cello 16' collector against the others (by ear: estimate)
    static constexpr double kOutputScale = 0.2;    // level: set against the Freeman strings (see tests)
    static constexpr double kTgsLevel = 3.35;      // the TGS's filters lose more: Viola and Violina as loud as the H25-4's (chords)
    static constexpr double kCotillionLevel = 1.25;     // the Viola about as loud as the H25-4's; its voices among themselves as in the circuit
    int set_ = H25;                                // whose strings play, and how much of each is heard (one of them, but in a change)
    double mix[kNumSets] { 1.0, 0.0, 0.0 };
    h25::CotillionStrings cot;
    int cotBox[3][kNumKeys] {};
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
