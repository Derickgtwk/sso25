// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Filters.h"
#include "ToneGenerator.h"

namespace lowrey
{

// String Symphonizer, not on the Festival: the owner asked for it (2026-12-19), on a plate like the one
// of the Lowrey "Brass and String Symphonizer" (owner's photo). No service manual of that Lowrey was at
// hand, so the circuit is the one it comes from, the Freeman String Symphonizer (Lowrey / Norlin
// "Model CSS" service manual, owner's upload): Schematic 1 (generators, animation, dividers),
// Schematic 2 (string keying), Schematic 3 (pre-amps) and the circuit description.
//
//  - Tone source: the Freeman has three generator systems per note (a steady top-octave one and two
//    animated channels: Schematic 1). Here, at the owner's request (2026-12-19: "use what we already
//    have"), the strings take the organ's own tones, as the GAK's brass does: each key's 8' (Viola) or
//    4' (Violin) divider tone, with the organ's vibrato and glide.
//  - Chorus (the Freeman's Ensemble) and Animation (Schematic 1, circuit description): Channel 2
//    always sounds; the steady top-octave generator (TOS) and Channel 1 join it only with Ensemble on.
//    The animation oscillators Q8-Q19 swing the masters of Channels 1 and 2 up and down in pitch,
//    each its own way, so with Ensemble three slightly different "players" sound each note: the
//    string section. The Animation control VR2 sets how hard (the supply of those oscillators, through
//    the Animation Driver Q7). Here, with the organ's tones as the source (owner, 2026-12-19: the
//    lamp-phaser chorus used before gave no string-section effect), the two animated channels are two
//    taps of a short delay line on each keyboard's string signal, each swept by three slow oscillators
//    at their own rates (a delay that moves shifts the pitch, as the animated masters do): Channel 1
//    and Channel 2; the TOS is the signal straight. Ensemble off: Channel 2 alone (the Freeman's
//    vibrato); on: TOS + Channel 1 + Channel 2. Animation: from a bare drift (the masters are never
//    locked to the TOS) to about 20 cents. Rates and depths are estimates (the oscillators' values
//    are not printed legibly).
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
        // the delay lives on the heap: 64 KB inside the engine would overflow the stack of a
        // caller that keeps an Engine there (1 MB on Windows)
        dlv.assign (2 * (size_t) kDlSize, 0.0f);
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
            for (int f = 0; f < 2; ++f)
            {
                toneOf[f][k] = toneFor (k, f);
                octOf[f][k] = std::min ((k + f * 12) / 12, 4);
            }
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
        cAnim = coef (0.050);
        for (int i = 0; i < kNumLfo; ++i) lfoInc[i] = kLfoHz[i] / sr;
        reset();
    }

    void reset() noexcept
    {
        std::fill (dlv.begin(), dlv.end(), 0.0f);
        dlPos = 0; tail = 0;
        for (int i = 0; i < kNumLfo; ++i) lfoPh[i] = kLfoStart[i];
        ensGain = 0.0f;
        std::memset (env, 0, sizeof (env));
        std::memset (hpZ, 0, sizeof (hpZ));
        std::memset (lpZ, 0, sizeof (lpZ));
        for (auto& t : tee) t.reset();
        for (auto& b : bassSh) b.reset();
        for (auto& t : trebSh) t.reset();
        for (auto& g : voiceGain) g = 0.0f;
        live = false;
    }

    // The settings of the moment: the lit string pushbuttons (bit v for Voice v), Chorus (Ensemble),
    // and the levers (0..1): Sustain Length, Animation, Volume, Keyboard Balance (0 lower .. 1 upper),
    // Bass, Treble (0.5 = flat).
    void set (unsigned mask, bool ensemble, float sustain, float animation, float volume, float balance,
              float bass, float treble) noexcept
    {
        voices = mask & 7u;
        ensOn = ensemble;
        relCoef = coef (0.05 * std::pow (4.0 / 0.05, (double) std::clamp (sustain, 0.0f, 1.0f)));
        animTarget = std::clamp ((double) animation, 0.0, 1.0);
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
    // the keys that may sound this block: their tones must be worked out by the generator
    // Also notes each keyboard's live keys for the block: outside them every keyer is 0 and stays 0.
    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, Need&& need) noexcept
    {
        lo[0] = lo[1] = kNumKeys; hi[0] = hi[1] = 0;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const bool up = upperHeld[k] || env[2][k] != 0.0;
            const bool l8 = lowerHeld[k] || env[0][k] != 0.0, l4 = lowerHeld[k] || env[1][k] != 0.0;
            if (up) { need (toneOf[0][k]); lo[1] = std::min (lo[1], k); hi[1] = k + 1; }
            if (l8) need (toneOf[0][k]);
            if (l4) need (toneOf[1][k]);
            if (l8 || l4) { lo[0] = std::min (lo[0], k); hi[0] = k + 1; }
        }
    }
    // the organ's tone of key k at 8' (f 0) or 4' (f 1): bank tone = key (+12); past the bank's top, an
    // octave down
    static int toneFor (int k, int f) noexcept
    {
        int t = k + 12 * f;
        while (t >= kNumTones) t -= 12;
        return t;
    }
    bool lowerOn() const noexcept { return (voices & 3u) != 0; }

    // One sample. pitchMul = the organ's pitch of the moment (glide), as the masters get it.
    // outLower / outUpper: the strings of each keyboard (in Line mode they go with their manual).
    // mainLower / mainUpper (if given): of the outputs, the Ensemble's Channel 1 with half the TOS, which the
    // stereo amplifiers send to the Main (2026-12-20: an addition, the Freeman sums its channels)
    void process (const bool* upperHeld, const bool* lowerHeld, const float* sq, float& outLower, float& outUpper,
                  float* mainLower = nullptr, float* mainUpper = nullptr) noexcept
    {
        bool anyVoice = false;
        for (int v = 0; v < kNumVoices; ++v)
        {
            const bool lit = ((voices >> v) & 1u) != 0;
            voiceGain[v] += ((lit ? 1.0f : 0.0f) - voiceGain[v]) * (float) cVoice;
            if (voiceGain[v] < 1.0e-6f && ! lit) voiceGain[v] = 0.0f;
            anyVoice = anyVoice || voiceGain[v] != 0.0f;
        }
        // keyers, octave collectors
        double coll[2][5] {};
        bool anyKey = false;
        const float vLo = voiceGain[ViolaLower], vVn = voiceGain[ViolinLower], vUp = voiceGain[ViolaUpper];
        for (int m = 0; m < 2; ++m)   // 0 lower, 1 upper
        {
            const bool* held = m == 0 ? lowerHeld : upperHeld;
            for (int f = 0; f < 2; ++f)   // 0 = 8' (Viola), 1 = 4' (Violin, lower only)
            {
                if (m == 1 && f == 1) continue;   // the upper keyboard has its Viola only
                const float vg = m == 1 ? vUp : (f == 0 ? vLo : vVn);
                const int slot = m * 2 + f;
                const double* hpCoef = f == 0 ? hpA : hpA4;
                for (int k = lo[m]; k < hi[m]; ++k)
                {
                    double e = env[slot][k];
                    const bool on = held[k] && vg != 0.0f;
                    if (on)            e += (1.0 - e) * atk[k];
                    else if (e != 0.0) e -= e * (vg != 0.0f ? relCoef : cFast);
                    if (e < 1.0e-5 && ! on) { e = 0.0; hpZ[slot][k] = 0.0; }
                    env[slot][k] = e;
                    if (e == 0.0) continue;
                    anyKey = true;
                    const double s = (double) sq[toneOf[f][k]];
                    // coupling high pass (1st order), then the keyer
                    const double a = hpCoef[k];
                    const double lp = hpZ[slot][k] + a * (s - hpZ[slot][k]);
                    hpZ[slot][k] = lp;
                    coll[m][octOf[f][k]] += (s - lp) * e * (double) vg;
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
        double ch1[2] {};
        animate (y, ch1);
        if (tail > 0) ringing = true;
        live = anyVoice || anyKey || ringing;
        if (! live)
        {
            if (dlDirty) { std::fill (dlv.begin(), dlv.end(), 0.0f); dlDirty = false; }
            for (auto& t : tee) t.reset();
            for (auto& b : bassSh) b.reset();
            for (auto& t : trebSh) t.reset();
            std::memset (lpZ, 0, sizeof (lpZ));
        }
        const double g = (double) (vol * vol) * kOutputScale;
        outLower = (float) (y[0] * g * balLower);
        outUpper = (float) (y[1] * g * balUpper);
        if (mainLower != nullptr) *mainLower = (float) (ch1[0] * g * balLower);
        if (mainUpper != nullptr) *mainUpper = (float) (ch1[1] * g * balUpper);
    }

    // level into the mixing pre-amps: at Volume 0.7, Chorus on, a held chord about as loud as the
    // upper Trumpet 8' (set by measurement, like the brass)
    static constexpr double kOutputScale = 0.50;

private:
    // ---- the Ensemble and the Animation: Channel 1 and Channel 2 as two swept taps of a short delay
    static constexpr int kDlSize = 8192;                 // > 20 ms at 192 kHz
    static constexpr int kNumLfo = 6;                    // three per channel
    static constexpr double kLfoHz[kNumLfo]    { 5.3, 6.7, 0.63,   5.9, 7.3, 0.41 };
    static constexpr double kLfoStart[kNumLfo] { 0.0, 0.31, 0.55,  0.5, 0.83, 0.12 };
    static constexpr double kBaseDelay[2] { 0.0070, 0.0105 };   // s, Channel 1, Channel 2

    // Each channel's delay sweep, in seconds: two vibrato-rate oscillators (pitch swing ~ 2 pi f A)
    // and a slow one; at Animation full about +-20 cents in all, at its bottom a bare drift.
    double sweep (int ch) const noexcept
    {
        const double* ph = lfoPh + ch * 3;
        const double tp = 6.283185307179586;
        const double fast = 0.00022 * std::sin (tp * ph[0]) + 0.00016 * std::sin (tp * ph[1]);
        const double slow = 0.0016 * std::sin (tp * ph[2]);
        return anim * (fast + slow) + 0.00035 * std::sin (tp * ph[2] + 1.3);
    }

    double tap (int m, double delaySec) const noexcept
    {
        double d = delaySec * sr;
        d = std::clamp (d, 2.0, (double) (kDlSize - 3));
        const int di = (int) d;
        const double fr = d - (double) di;
        auto at = [&] (int i) { return (double) dlv[(size_t) (m * kDlSize + ((dlPos - i) & (kDlSize - 1)))]; };
        const double xm1 = at (di - 1), x0 = at (di), x1 = at (di + 1), x2 = at (di + 2);
        // 4-point Hermite
        const double c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2;
        const double c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
        return ((c3 * fr + c2) * fr + c1) * fr + x0;
    }

    void animate (double* y, double* ch1Share) noexcept
    {
        anim += (animTarget - anim) * cAnim;
        ensGain += ((ensOn ? 1.0f : 0.0f) - ensGain) * (float) cVoice;
        for (int i = 0; i < kNumLfo; ++i) { lfoPh[i] += lfoInc[i]; if (lfoPh[i] >= 1.0) lfoPh[i] -= 1.0; }
        const double d1 = kBaseDelay[0] + sweep (0), d2 = kBaseDelay[1] + sweep (1);
        dlPos = (dlPos + 1) & (kDlSize - 1);
        bool any = false;
        for (int m = 0; m < 2; ++m)
        {
            dlv[(size_t) (m * kDlSize + dlPos)] = (float) y[m];
            if (y[m] != 0.0) any = true;
            const double ch2 = tap (m, d2);
            const double e = (double) ensGain;
            // TOS (straight) and Channel 1 only with the Ensemble; three about equal players add to
            // about sqrt 3 of one: kept as loud as Channel 2 alone
            if (e != 0.0)
            {
                const double ch1 = tap (m, d1);
                ch1Share[m] = e * (0.5 * y[m] + ch1) / (1.0 + 0.732 * e);
                y[m] = (ch2 + e * (y[m] + ch1)) / (1.0 + 0.732 * e);
            }
            else y[m] = ch2;
        }
        tail = any ? kDlSize : std::max (0, tail - 1);
        dlDirty = true;
    }

    double onePoleA (double fc) const noexcept { return 1.0 - std::exp (-6.283185307179586 * fc / sr); }
    double coef (double tau) const noexcept { return timeCoef (tau, sr); }

    double sr = 48000.0;
    std::vector<float> dlv;
    bool dlDirty = false;
    int dlPos = 0, tail = 0;
    double lfoPh[kNumLfo] {}, lfoInc[kNumLfo] {};
    double anim = 0.5, animTarget = 0.5, cAnim = 0.0;
    float ensGain = 0.0f;
    bool ensOn = false;
    double env[4][kNumKeys] {}, hpZ[4][kNumKeys] {};
    double hpA[kNumKeys] {}, hpA4[kNumKeys] {}, atk[kNumKeys] {};
    double lpA[5] {}, lpZ[2][5] {};
    int toneOf[2][kNumKeys] {}, octOf[2][kNumKeys] {};
    int lo[2] { 0, 0 }, hi[2] { kNumKeys, kNumKeys };   // live keys of the block, lower / upper
    Biquad tee[2], bassSh[2], trebSh[2];
    double relCoef = 0.0, cVoice = 0.0, cFast = 0.0;
    double lastBass = 0.0, lastTreble = 0.0;
    float voiceGain[kNumVoices] {}, vol = 0.7f, balLower = 1.0f, balUpper = 1.0f;
    unsigned voices = 0;
    bool live = false;
};

} // namespace lowrey
