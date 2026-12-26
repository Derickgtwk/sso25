// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>
#include "Filters.h"

namespace lowrey
{

// Ensemble: the three-phase bucket-brigade chorus of the Lowrey H25-4 / C500 (owner asked, 2026-12-22).
// Read from its service manual, Schematic 17 "Flute & String Chorus Modulator" (p. 84) and its text
// (p. 25). Circuit analysis:
//  - Input: the Chorus Mixing Preamp IC28C sums the flutes (Flute Chorus tab, Q293, through 330K), the
//    upper and lower Symphonic Strings, the Symphonic Wow, the Vox Celeste and the pedal string; the
//    input preamps Q297 / Q298 feed the three bucket brigades IC169, IC171, IC173 alike.
//  - Each phase: a bucket brigade (8-pin; the stage count is not printed: 512 assumed, Reticon SAD-512
//    class) clocked by a 566 voltage-controlled oscillator (IC168 / IC170 / IC172) through a phase
//    splitter (Q311-Q313: two antiphase clock pulses). VCO: R1 6.8K from +18 V (pin 6), C1 .001 (pin 7),
//    pin 5 biased by 15K / 82K to 15.22 V, so f = 2 (V+ - V5) / (R1 C1 V+) = 45.4 kHz at rest and
//    16.3 kHz per volt on pin 5; delay = N / (2 f) = 5.6 ms at rest. The modulation comes into pin 5
//    through 20 MFD and 10K against the 12.7K bias source: x0.56, high-passed at 0.35 Hz.
//  - The modulation: Clock 1 Q308 (19 Hz, trimmer VR25) and Clock 2 Q299 (2.2 Hz, trimmer) each drive a
//    divide-by-3 network (three outputs 120 degrees apart: 6.33 Hz and 0.733 Hz). For each phase, the
//    slow output comes in through 1M and the fast one through 68K onto .47 MFD (the fast square is
//    rounded by 68K x .47, 5 Hz), then through 2 MFD and 820K into the Phase Filter: Q309 / Q310 with
//    a twin-T (2.2M, 2.2M, .22 / .1, .1, 1.2M) in its feedback, a selective amplifier peaking at
//    1 / (2 pi 2.2M .1u) = 0.72 Hz, the slow clock's third (the trimmers set the clocks onto it). Out of
//    it comes "a low frequency, irregular sine wave": mostly the slow 0.73 Hz swing, with the 6.3 Hz
//    one riding on it about a tenth as strong (10x more of it at the node, ~100x less gain off the peak).
//    Each phase gets its own 120-degree share of both, so the three delays never line up.
//  - Chorus Celeste: Clock 1 is stopped, so only the slow swing is left.
//  - Out: each bucket brigade's output through two Sallen-Key low-passes (Q314 / Q315: 39K, 39K with
//    .0015 / 300P is 6.1 kHz, Q 1.1; the first one's caps are not legible: 11 kHz, Q 0.7 assumed), its
//    level trimmer, then cross-coupled: each output amplifier takes the mean of two neighbouring phases
//    through 15K / 15K (phase 3 + 1, 1 + 2, 2 + 3), "for amplitude variation". Output 1 goes to the
//    R/S Mixing Preamp (the Main channel), outputs 2 and 3 to the Phase 2 and Phase 3 (Chorus I and II)
//    amplifiers and their 6x9 speakers. The dry flutes stay on the Leslie and, the bass only, the Main.
// Not printed, so estimated: the stage count (512), the first low-pass, and the swing's size: a 0.8 V
// slow swing on pin 5 (delay 4.4 .. 8.0 ms, about 14 cents of pitch movement), the fast one riding on it
// through the twin-T's Q (12 assumed) at about a tenth (another ~14 cents at 6.3 Hz).
class EnsembleBBD
{
public:
    static constexpr int kPhases = 3;
    // Up to three sounds go through it apart (Line: the Swell, the Great and the pedal keep their own outputs, owner,
    // 2026-12-23; External with something panned: what goes to the left and what goes to the right): one modulation
    // network, the same three delays for all, so apart they add up to what one alone gives.
    static constexpr int kChannels = 4;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = 1;
        while (size < (int) (sr * 0.020) + 8) size <<= 1;   // 20 ms: past the longest delay the swing reaches
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        // the modulation network, per sample (all in double)
        const double dt = 1.0 / sr;
        const double gL = 1.0 / 1.0e6, gH = 1.0 / 68.0e3, gLoad = 1.0 / 1.21e6, C = 0.47e-6;
        nodeG = gL + gH + gLoad;
        nodeA = 1.0 - std::exp (-dt * nodeG / C);
        couplingA = 1.0 - std::exp (-dt / (2.0e-6 * 1.21e6));
        vcoHpA = 1.0 - std::exp (-dt / (20.0e-6 * 22.7e3));
        // the selective amplifier: a band-pass on the slow clock's third
        const double w0 = 2.0 * 3.141592653589793 * kSlowHz;
        for (auto& f : sel) f.setAnalog (0.0, w0 / kSelQ, 0.0, 1.0, w0 / kSelQ, w0 * w0, sr);
        // scale: the slow square's fundamental at the node, at the peak, makes the 0.8 V swing on pin 5
        const double fund = kVsq * (2.0 / 3.141592653589793) * std::sin (3.141592653589793 * kDuty);
        const double wC = w0 * C;
        const double atNode = fund * gL / std::sqrt (nodeG * nodeG + wC * wC);
        const double hp = 1.0 / std::sqrt (1.0 + 1.0 / std::pow (w0 * 20.0e-6 * 22.7e3, 2.0));
        selScale = kSwingV / (atNode * kVcoIn * hp);
        // the output low-passes
        auto lp = [this] (Biquad& b, double f, double q)
        {
            const double w = 2.0 * 3.141592653589793 * f;
            b.setAnalog (0.0, 0.0, 1.0, 1.0 / (w * w), 1.0 / (q * w), 1.0, sr);
        };
        for (int c = 0; c < kChannels; ++c)
            for (int p = 0; p < kPhases; ++p) { lp (lpA[c][p], 11000.0, 0.707); lp (lpB[c][p], 6100.0, 1.12); }
        cMix = 1.0f - (float) std::exp (-dt / 0.030);
        reset();
        settle();
    }

    void reset()
    {
        w = 0;
        slowPh = 0.0; fastPh = 0.0;
        for (int p = 0; p < kPhases; ++p)
        {
            node[p] = 0.0; couple[p] = 0.0; vcoHp[p] = 0.0;
            sel[p].z1 = sel[p].z2 = 0.0;
        }
        for (int c = 0; c < kChannels; ++c) clearChannel (c);
        channels = 1;
        mix = target;
    }

    // 0 off, 1 Ensemble (both clocks), 2 Celeste (Clock 1 stopped: the slow swing alone)
    void setMode (int m) noexcept
    {
        mode = std::clamp (m, 0, 2);
        target = mode != 0 ? 1.0f : 0.0f;
    }
    bool active() const noexcept { return mode != 0 || mix > 0.0f; }

    // how many sounds go through it apart (per block); one that comes in starts from silence, or (alike) as a copy
    // of the first: what it would hold had it been fed the same until now
    void setChannels (int n, bool alike = false) noexcept
    {
        n = std::clamp (n, 1, kChannels);
        for (int c = channels; c < n; ++c)
        {
            if (! alike) { clearChannel (c); continue; }
            std::copy (buf[0].begin(), buf[0].end(), buf[c].begin());
            for (int p = 0; p < kPhases; ++p) { lpA[c][p] = lpA[0][p]; lpB[c][p] = lpB[0][p]; }
        }
        channels = n;
    }

    // one sample in per channel; the three outputs of each: o[c][0] the Main's (phase 3 + 1), o[c][1] Chorus I's
    // (1 + 2), o[c][2] Chorus II's (2 + 3), each faded in and out with the mode
    void process (const float* in, float (*o)[kPhases]) noexcept
    {
        for (int c = 0; c < channels; ++c) buf[c][(size_t) w] = in[c];   // one input for all three bucket brigades (the same audio feeds them)
        if (mix != target)
        {
            mix += (target - mix) * cMix;
            if (std::fabs (target - mix) < 1.0e-5f) mix = target;
        }
        // the clocks and the divide-by-3 networks
        slowPh += kSlowHz / sr; if (slowPh >= 1.0) slowPh -= 1.0;
        if (mode != 2) { fastPh += kFastHz / sr; if (fastPh >= 1.0) fastPh -= 1.0; }
        float ph[kChannels][kPhases];
        for (int p = 0; p < kPhases; ++p)
        {
            const double off = p / 3.0;
            const double sL = frac (slowPh + off) < kDuty ? kVsq : 0.0;
            const double sH = frac (fastPh + off) < kDuty ? kVsq : 0.0;
            // the .47 MFD node, then 2 MFD into the selective amplifier, then 20 MFD into the VCO
            const double vInf = (sL / 1.0e6 + sH / 68.0e3) / nodeG;
            node[p] += (vInf - node[p]) * nodeA;
            couple[p] += (node[p] - couple[p]) * couplingA;
            const double drive = sel[p].process (node[p] - couple[p]) * selScale;
            vcoHp[p] += (drive - vcoHp[p]) * vcoHpA;
            const double v5 = kV5 + std::clamp ((drive - vcoHp[p]) * kVcoIn, -1.6, 2.6);
            const double f = 2.0 * (kVplus - v5) / (6.8e3 * 1.0e-9 * kVplus);
            const double delay = std::clamp (kStages / (2.0 * f) * sr, 2.0, (double) size - 4.0);
            if (p == 0) lastDelayMs = delay * 1000.0 / sr;
            for (int c = 0; c < channels; ++c) ph[c][p] = (float) lpB[c][p].process (lpA[c][p].process ((double) read (buf[c], delay)));
        }
        w = (w + 1) & (size - 1);
        const float g = 0.5f * mix;
        for (int c = 0; c < channels; ++c)
        {
            o[c][0] = (ph[c][2] + ph[c][0]) * g;
            o[c][1] = (ph[c][0] + ph[c][1]) * g;
            o[c][2] = (ph[c][1] + ph[c][2]) * g;
        }
    }

    // tests: the delay each phase would read now (ms)
    double delayMs() const noexcept { return lastDelayMs; }   // phase 1's, for tests

private:
    static constexpr double kSlowHz = 2.2 / 3.0, kFastHz = 19.0 / 3.0;
    static constexpr double kDuty = 2.0 / 3.0;      // a ring of three: each output high two thirds of the time
    static constexpr double kVsq = 10.0;            // the networks run from +10 V
    static constexpr double kSelQ = 12.0;           // twin-T selective amplifier (estimate)
    // slow swing on the VCO's pin 5 (estimate): this scales the square's fundamental alone; with its
    // other harmonics through the twin-T the swing peaks at about 0.8 V (pin 5 between 14.4 and 16.1 V)
    static constexpr double kSwingV = 0.675;
    static constexpr double kVcoIn = 12.7 / 22.7;   // 10K into the 15K || 82K bias
    static constexpr double kVplus = 18.0, kV5 = 18.0 * 82.0 / 97.0;
    static constexpr double kStages = 512.0;        // bucket-brigade stages (estimate)

    static double frac (double x) noexcept { return x - std::floor (x); }

    void clearChannel (int c) noexcept
    {
        std::fill (buf[c].begin(), buf[c].end(), 0.0f);
        for (int p = 0; p < kPhases; ++p) lpA[c][p].z1 = lpA[c][p].z2 = lpB[c][p].z1 = lpB[c][p].z2 = 0.0;
    }

    float read (const std::vector<float>& b, double d) const noexcept
    {
        // cubic Hermite between the samples d behind the one just written
        const double rp = (double) w - d;
        const int i = (int) std::floor (rp);
        const float t = (float) (rp - i);
        auto at = [&] (int k) { return b[(size_t) ((k + size) & (size - 1))]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void settle() noexcept
    {
        // start the modulation network at its steady swing (no 20 s of drift from rest; prepare only)
        const int n = (int) (sr * 8.0);
        for (int i = 0; i < n; ++i)
        {
            slowPh += kSlowHz / sr; if (slowPh >= 1.0) slowPh -= 1.0;
            if (mode != 2) { fastPh += kFastHz / sr; if (fastPh >= 1.0) fastPh -= 1.0; }
            for (int p = 0; p < kPhases; ++p)
            {
                const double off = p / 3.0;
                const double sL = frac (slowPh + off) < kDuty ? kVsq : 0.0;
                const double sH = frac (fastPh + off) < kDuty ? kVsq : 0.0;
                const double vInf = (sL / 1.0e6 + sH / 68.0e3) / nodeG;
                node[p] += (vInf - node[p]) * nodeA;
                couple[p] += (node[p] - couple[p]) * couplingA;
                const double drive = sel[p].process (node[p] - couple[p]) * selScale;
                vcoHp[p] += (drive - vcoHp[p]) * vcoHpA;
            }
        }
    }

    double sr = 48000.0;
    int size = 1, w = 0;
    std::vector<float> buf[kChannels];
    int channels = 1;
    double slowPh = 0.0, fastPh = 0.0;
    double nodeG = 1.0, nodeA = 0.0, couplingA = 0.0, vcoHpA = 0.0, selScale = 1.0;
    double node[kPhases] {}, couple[kPhases] {}, vcoHp[kPhases] {};
    Biquad sel[kPhases], lpA[kChannels][kPhases], lpB[kChannels][kPhases];
    int mode = 0;
    float target = 0.0f, mix = 0.0f, cMix = 0.0f;
    double lastDelayMs = 0.0;
};

} // namespace lowrey
