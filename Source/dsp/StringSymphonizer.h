// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace lowrey
{

// String Symphonizer, not on the Festival: the owner asked for it (2026-12-19), on a plate like the one
// of the Lowrey "Brass and String Symphonizer" (owner's photo). No service manual of that Lowrey was at
// hand, so the circuit is the one it comes from, the Freeman String Symphonizer (Lowrey / Norlin
// "Model CSS" service manual, owner's upload): Schematic 1 (generators, animation, dividers),
// Schematic 2 (string keying), Schematic 3 (pre-amps) and the circuit description.
//
//  - Three generator systems per note: the Top Octave Synthesizers (one steady crystal-like master,
//    "TOS") and the twelve Channel 1 and twelve Channel 2 master oscillators, each with its own IC
//    divider. Channel 2 always sounds; the Ensemble pushbutton (here CHORUS) adds the TOS and
//    Channel 1. All three are divider squares.
//  - Animation: six phase-shift oscillators Q8..Q19 (1.4 MFD, 10K / 3.3K / 1M: about 4.6 Hz;
//    each a little apart, estimate 4.2 .. 5.3 Hz) move the Channel 1 and 2 masters (2 MFD + 100K),
//    never the TOS. Which oscillator moves which master is the chart of Schematic 1:
//      Q8&9:  Ch.1 G, B          Ch.2 D#, D, C, C#
//      Q14&15: Ch.1 C, G#, E
//      Q12&13:                   Ch.2 A, A#, B, G#
//      Q10&11: Ch.1 D#            Ch.2 E, F, F#, G
//      Q16&17: Ch.1 A, C#, F
//      Q18&19: Ch.1 A#, F#, D
//    So the three sources of a key drift against each other: the string-section "polyvoice" sound.
//    The Animation control VR2 sets the oscillators' supply, i.e. their depth (largest swing not
//    printed: up to 12 cents, estimate).
//  - Keying (Schematic 2): each source through 1K and its own coupling capacitor into 10K, then a
//    diode into the String Keyer; per octave the capacitor is a high pass at about 2.3 times the
//    octave's C (C-F) and 1.45 times higher for F#-B (chart: .1/.068 for C1, .047/.033 for C2,
//    .015/.01 for C4, .0068/.0047 for C5-C6): the fundamental is thinned, the bright string tone.
//    The keyer's capacitor (4 .. 10 MFD by octave, through 2.7K / 4.7K) gives a soft attack, slower
//    down the keyboard (estimate 25 .. 60 ms); released, it discharges through the Sustain Control
//    Line: the Sustain Length control sets how fast (here 50 ms .. 4 s, estimate).
//  - Each octave has its collector pre-amp, whose output network (22K into a capacitor) is a low
//    pass that falls with the octave (estimate 6 times the octave's C), then the String Pre-amps
//    Q48/Q49 through a bridged T (2.2K + 2.2K, .015 across, .12 to ground): a notch of about 14 dB
//    at 1.7 kHz.
//  - Bass and Treble controls before the mixer (shelves of +-10 dB at 200 Hz and 3 kHz, estimate),
//    the Volume, then the main pre-amps.
// On the Lowrey plate the strings are pushbuttons per keyboard: Viola (lower), Violin (lower), Viola
// (upper). Viola = the keys' 8' pitch; Violin = an octave up (inference from the names). Cancel Lower
// stops the lower manual's own voices while a lower string is on (like the brass Cancel Upper).
// Keyboard Balance (the Freeman's VR4, here between the lower and the upper strings).
class StringSymphonizer
{
public:
    static constexpr int kNumKeys = 61;
    static constexpr int kFirstMidi = 36;     // key 0 = C2 (plugin naming)
    enum Voice { ViolaLower = 0, ViolinLower, ViolaUpper, kNumVoices };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        for (int fam = 0; fam < 12; ++fam)
        {
            const int m = (fam <= 4) ? 96 + fam : 84 + fam;   // the organ's own master layout (C7..E7, F6..B6)
            masterMidi[fam] = m;
            hz[fam] = 440.0 * std::pow (2.0, (m - 69) / 12.0);
        }
        for (int k = 0; k < kNumKeys; ++k)
        {
            const int oct = std::min (k / 12, 4);
            const bool upperHalf = (k % 12) >= 6;
            const double cHz = 440.0 * std::pow (2.0, (kFirstMidi + oct * 12 - 69) / 12.0);
            hpA[k] = onePoleA (2.3 * cHz * (upperHalf ? 1.45 : 1.0));
            atk[k] = coef (0.060 - 0.0085 * oct);
        }
        // the 4' (Violin) keys sound an octave up: their keyer and coupling as for that octave
        for (int k = 0; k < kNumKeys; ++k)
        {
            const int k4 = std::min (k + 12, kNumKeys - 1);
            hpA4[k] = hpA[k4];
        }
        for (int o = 0; o < 5; ++o)
        {
            const double cHz = 440.0 * std::pow (2.0, (kFirstMidi + o * 12 - 69) / 12.0);
            lpA[o] = onePoleA (std::min (6.0 * cHz, 7000.0));
        }
        // bridged T: H(s) = (1 + 2sRC1 + s^2 R^2 C1 C2) / (1 + sR(2C1 + C2) + s^2 R^2 C1 C2)
        {
            const double R = 2200.0, C1 = 0.015e-6, C2 = 0.12e-6;
            for (auto& t : tee) t.setAnalog (R * R * C1 * C2, 2.0 * R * C1, 1.0, R * R * C1 * C2, R * (2.0 * C1 + C2), 1.0, sr);
        }
        for (auto& b : bassSh) b.setLowShelf (200.0, 0.0, sr);
        for (auto& t : trebSh) t.setHighShelf (3000.0, 0.0, sr);
        cVoice = coef (0.004);
        cFast = coef (0.020);
        static constexpr double lfoHz[6] { 4.6, 5.1, 4.3, 5.3, 4.8, 4.2 };
        for (int i = 0; i < 6; ++i) lfoInc[i] = lfoHz[i] / sr;
        reset();
    }

    void reset() noexcept
    {
        for (int c = 0; c < 3; ++c)
            for (int fam = 0; fam < 12; ++fam)
            {
                phase[c][fam] = std::fmod (0.173 * (fam + 1) * (c + 2) * 3.17, 1.0);
                counter[c][fam] = (uint32_t) (fam * 7 + c * 3) * 2654435761u;
                inc[c][fam] = 0.0;
            }
        for (int i = 0; i < 6; ++i) lfoPh[i] = 0.17 * i;
        std::memset (env, 0, sizeof (env));
        std::memset (hpZ, 0, sizeof (hpZ));
        std::memset (lpZ, 0, sizeof (lpZ));
        for (auto& t : tee) t.reset();
        for (auto& b : bassSh) b.reset();
        for (auto& t : trebSh) t.reset();
        for (auto& g : voiceGain) g = 0.0f;
        ensGain = 0.0f;
        live = false;
    }

    // The settings of the moment: the lit string pushbuttons (bit v for Voice v), Chorus (Ensemble),
    // and the levers (0..1): Sustain Length, Animation, Volume, Keyboard Balance (0 lower .. 1 upper),
    // Bass, Treble (0.5 = flat).
    void set (unsigned mask, bool ensemble, float sustain, float animation, float volume, float balance,
              float bass, float treble) noexcept
    {
        voices = mask & 7u;
        ens = ensemble;
        relCoef = coef (0.05 * std::pow (4.0 / 0.05, (double) std::clamp (sustain, 0.0f, 1.0f)));
        depth = 0.012 * std::log (2.0) / 1.2 * (double) std::clamp (animation, 0.0f, 1.0f);   // up to 12 cents
        vol = std::clamp (volume, 0.0f, 1.0f);
        const float bal = std::clamp (balance, 0.0f, 1.0f);
        balLower = std::min (1.0f, 2.0f * (1.0f - bal));
        balUpper = std::min (1.0f, 2.0f * bal);
        const double bDb = 20.0 * ((double) std::clamp (bass, 0.0f, 1.0f) - 0.5);
        const double tDb = 20.0 * ((double) std::clamp (treble, 0.0f, 1.0f) - 0.5);
        if (bDb != lastBass)   { for (auto& b : bassSh) b.setLowShelf (200.0, bDb, sr);   lastBass = bDb; }
        if (tDb != lastTreble) { for (auto& t : trebSh) t.setHighShelf (3000.0, tDb, sr); lastTreble = tDb; }
    }

    bool active() const noexcept { return voices != 0 || live; }
    bool lowerOn() const noexcept { return (voices & 3u) != 0; }

    // One sample. pitchMul = the organ's pitch of the moment (glide), as the masters get it.
    // outLower / outUpper: the strings of each keyboard (in Line mode they go with their manual).
    void process (const bool* upperHeld, const bool* lowerHeld, double pitchMul, float& outLower, float& outUpper) noexcept
    {
        bool anyVoice = false;
        for (int v = 0; v < kNumVoices; ++v)
        {
            const bool lit = ((voices >> v) & 1u) != 0;
            voiceGain[v] += ((lit ? 1.0f : 0.0f) - voiceGain[v]) * (float) cVoice;
            if (voiceGain[v] < 1.0e-6f && ! lit) voiceGain[v] = 0.0f;
            anyVoice = anyVoice || voiceGain[v] != 0.0f;
        }
        ensGain += ((ens ? 1.0f : 0.0f) - ensGain) * (float) cVoice;

        // the animation oscillators and the masters
        double lfo[6];
        for (int i = 0; i < 6; ++i)
        {
            lfoPh[i] += lfoInc[i];
            if (lfoPh[i] >= 1.0) lfoPh[i] -= 1.0;
            lfo[i] = std::sin (6.283185307179586 * lfoPh[i]);
        }
        static constexpr int ch1Lfo[12] { 1, 4, 5, 3, 1, 4, 5, 0, 1, 4, 5, 0 };
        static constexpr int ch2Lfo[12] { 0, 0, 0, 0, 3, 3, 3, 3, 2, 2, 2, 2 };
        for (int fam = 0; fam < 12; ++fam)
        {
            const double base = hz[fam] / sr * pitchMul;
            inc[0][fam] = base;                                     // TOS: steady
            inc[1][fam] = base * (1.0 + depth * lfo[ch1Lfo[fam]]);
            inc[2][fam] = base * (1.0 + depth * lfo[ch2Lfo[fam]]);
            for (int c = 0; c < 3; ++c)
            {
                phase[c][fam] += inc[c][fam];
                if (phase[c][fam] >= 1.0) { phase[c][fam] -= 1.0; ++counter[c][fam]; }
            }
        }

        // keyers, octave collectors
        double coll[2][5] {};
        bool anyKey = false;
        const double eg = (double) ensGain;
        const float vLo = voiceGain[ViolaLower], vVn = voiceGain[ViolinLower], vUp = voiceGain[ViolaUpper];
        for (int m = 0; m < 2; ++m)   // 0 lower, 1 upper
        {
            const bool* held = m == 0 ? lowerHeld : upperHeld;
            for (int f = 0; f < 2; ++f)   // 0 = 8' (Viola), 1 = 4' (Violin, lower only)
            {
                if (m == 1 && f == 1) continue;   // the upper keyboard has its Viola only
                const float vg = m == 1 ? vUp : (f == 0 ? vLo : vVn);
                const int slot = m * 2 + f;
                for (int k = 0; k < kNumKeys; ++k)
                {
                    double e = env[slot][k];
                    const bool on = held[k] && vg != 0.0f;
                    if (on)            e += (1.0 - e) * atk[k];
                    else if (e != 0.0) e -= e * (vg != 0.0f ? relCoef : cFast);
                    if (e < 1.0e-5 && ! on) { e = 0.0; hpZ[slot][k] = 0.0; }
                    env[slot][k] = e;
                    if (e == 0.0) continue;
                    anyKey = true;
                    int midi = kFirstMidi + k + f * 12;
                    const int fam = midi % 12;
                    int n = (masterMidi[fam] - midi) / 12;
                    if (n < 0) n = 0;
                    double s = square (2, fam, n);
                    if (eg != 0.0) s += eg * (square (0, fam, n) + square (1, fam, n));
                    // coupling high pass (1st order), then the keyer
                    const double a = f == 0 ? hpA[k] : hpA4[k];
                    const double lp = hpZ[slot][k] + a * (s - hpZ[slot][k]);
                    hpZ[slot][k] = lp;
                    const int oct = std::min ((k + f * 12) / 12, 4);
                    coll[m][oct] += (s - lp) * e * (double) vg;
                }
            }
        }
        double y[2] {};
        bool ringing = false;
        for (int m = 0; m < 2; ++m)
        {
            for (int o = 0; o < 5; ++o)
            {
                lpZ[m][o] += lpA[o] * (coll[m][o] - lpZ[m][o]);
                if (std::fabs (lpZ[m][o]) < 1.0e-12) lpZ[m][o] = 0.0;
                else ringing = true;
                y[m] += lpZ[m][o];
            }
            y[m] = trebSh[m].process (bassSh[m].process (tee[m].process (y[m])));
            if (! tee[m].silent()) ringing = true;
        }
        live = anyVoice || anyKey || ringing;
        if (! live)
        {
            for (auto& t : tee) t.reset();
            for (auto& b : bassSh) b.reset();
            for (auto& t : trebSh) t.reset();
            std::memset (lpZ, 0, sizeof (lpZ));
        }
        const double g = (double) (vol * vol) * kOutputScale;
        outLower = (float) (y[0] * g * balLower);
        outUpper = (float) (y[1] * g * balUpper);
    }

    // level into the mixing pre-amps: at Volume 0.7, Chorus on, a held chord about as loud as the
    // upper Trumpet 8' (set by measurement, like the brass)
    static constexpr double kOutputScale = 0.50;

private:
    struct Section
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void setAnalog (double B2, double B1, double B0, double A2, double A1, double A0, double fs) noexcept
        {
            const double K = 2.0 * fs, K2 = K * K;
            const double d = A2 * K2 + A1 * K + A0;
            b0 = (B2 * K2 + B1 * K + B0) / d;
            b1 = (2.0 * B0 - 2.0 * B2 * K2) / d;
            b2 = (B2 * K2 - B1 * K + B0) / d;
            a1 = (2.0 * A0 - 2.0 * A2 * K2) / d;
            a2 = (A2 * K2 - A1 * K + A0) / d;
        }
        // RBJ shelves (Q = 0.707)
        void setLowShelf (double f, double dB, double fs) noexcept  { shelf (f, dB, fs, false); }
        void setHighShelf (double f, double dB, double fs) noexcept { shelf (f, dB, fs, true); }
        void shelf (double f, double dB, double fs, bool high) noexcept
        {
            const double A = std::pow (10.0, dB / 40.0), w = 6.283185307179586 * f / fs;
            const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0);
            const double sA = 2.0 * std::sqrt (A) * al, s = high ? -1.0 : 1.0;
            const double B0 = A * ((A + 1) - s * (A - 1) * cw + sA);
            const double B1 = s * 2 * A * ((A - 1) - s * (A + 1) * cw);
            const double B2 = A * ((A + 1) - s * (A - 1) * cw - sA);
            const double A0 = (A + 1) + s * (A - 1) * cw + sA;
            const double A1 = -s * 2 * ((A - 1) + s * (A + 1) * cw);
            const double A2 = (A + 1) + s * (A - 1) * cw - sA;
            b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
        }
        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        bool silent() const noexcept { return std::fabs (z1) + std::fabs (z2) < 1.0e-9; }
        void reset() noexcept { z1 = z2 = 0.0; }
    };

    // divider stage n of channel c's master fam: a square, band-limited (PolyBLEP at both edges)
    double square (int c, int fam, int n) const noexcept
    {
        const uint32_t mask = (1u << n) - 1u;
        const double div = (double) (1u << n);
        const double ph = ((double) (counter[c][fam] & mask) + phase[c][fam]) / div;
        const double dt = inc[c][fam] / div;
        double v = ph < 0.5 ? 1.0 : -1.0;
        v += blep (ph, dt);
        double p2 = ph + 0.5; if (p2 >= 1.0) p2 -= 1.0;
        v -= blep (p2, dt);
        return v;
    }
    static double blep (double t, double dt) noexcept
    {
        if (t < dt)       { t /= dt;           return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    double onePoleA (double fc) const noexcept { return 1.0 - std::exp (-6.283185307179586 * fc / sr); }
    double coef (double tau) const noexcept { return 1.0 - std::exp (-1.0 / (tau * sr)); }

    double sr = 48000.0;
    int masterMidi[12] {};
    double hz[12] {};
    double phase[3][12] {}, inc[3][12] {};
    uint32_t counter[3][12] {};
    double lfoPh[6] {}, lfoInc[6] {};
    double env[4][kNumKeys] {}, hpZ[4][kNumKeys] {};
    double hpA[kNumKeys] {}, hpA4[kNumKeys] {}, atk[kNumKeys] {};
    double lpA[5] {}, lpZ[2][5] {};
    Section tee[2], bassSh[2], trebSh[2];
    double relCoef = 0.0, cVoice = 0.0, cFast = 0.0, depth = 0.0;
    double lastBass = 0.0, lastTreble = 0.0;
    float voiceGain[kNumVoices] {}, ensGain = 0.0f, vol = 0.7f, balLower = 1.0f, balUpper = 1.0f;
    unsigned voices = 0;
    bool ens = false, live = false;
};

} // namespace lowrey
