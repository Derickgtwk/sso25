// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include "Filters.h"
#include "WowWowTable.h"

namespace lowrey
{

// The Wow Wow of the Lowrey GAK25H (not on the Festival; service manual Schematic 11 "Brass Symphonizer & Wow
// Wow", p. 27, its text pp. 8-9, and the keying chart p. 30). It left with the Brass Symphonizer's buttons and
// came back on its own (owner, 2026-12-24: something was missing for a player used to a Lowrey); the brass
// presets it was added to are the synthesizer's mixer now (BrassNetworks in SynthSymphonizer.h).
//
//  - Keyers (Q145, one per upper key): the key's brass contact charges its 1 MFD through 68K from the steady
//    29.8 V of the Brass Buss against its loads (680K into the base; the collector path half the time 68K, half
//    124K): about 36 ms. Released, the node falls to ground through 10K and D57 empties the 1 MFD: about 9 ms.
//    The key's 8' tone switches the keyer between saturated and off; while off it sends its capacitor's voltage
//    less D58's 0.6 V into the brass collector. (The GAK's tremolo on the buss is not here: it is the synthesizer's.)
//  - Voicing: the collector through 1.5K / 1.5K and .0047 into the middle of a twin-T between the collector and
//    the base of pre-amp Q158 (33K collector, 6.8K emitter; Full adds 1.2K + 8 MFD across it). Resistive arms:
//    6.8K + 22K (Range High shorts the 22K) in series with 330K, a photocell across each 330K; capacitive arms
//    .0022 + .0022, their middle to ground through 3.3K (+10K on Low) and the other two photocells. So it is a
//    band-pass whose centre the light moves: about 250 Hz dark, 1.8 kHz lit on Low (Full 2.2 kHz, +16 dB, Q about
//    4), on High up to 6-7 kHz; On is broad (Q about 1) and about unity at the peak. A nodal analysis of the
//    drawing (WowWowTable.h, cells 1K lit .. 1M dark: ESTIMATES), run as one third-order filter.
//  - Keying of the light: the first upper key (Key Down Detector Q139) frees integrator Q142, a Miller ramp (3 MFD,
//    33K from the Attack VR17 wiper): 60 .. 200 V/s until Z9 + Reset #2 hold it (about 9.1 V: ESTIMATE), and it
//    stays there while any key is held. Through 15K / D67 it charges the .47 that drives the LED (Q144, lit above
//    about 1.5 V). With every key up Q143 grounds the ramp and the .47 runs down through 100K + Decay VR18 (1M):
//    0.05 .. 0.52 s. So the filter opens as the phrase starts, stays open while it is held and closes after it, once
//    per phrase. The cell's own lag (10 ms lit, 80 ms dark) is an ESTIMATE.
class WowWow
{
public:
    static constexpr int kNumKeys = 61;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        hKey     = (1.0 / sr) / 1.0e-6;   // dt / 1 MFD
        // the keyer's backward Euler divisors for each set of conducting parts
        kdLoad   = 1.0 / (1.0 + hKey * kGLoad);
        kdCharge = 1.0 / (1.0 + hKey * (kGLoad + 1.0 / 68.0e3));
        kdRel    = 1.0 / (1.0 + hKey * (kGLoad + 1.0 / 10.0e3));
        cMute    = timeCoef (0.004, sr);
        cCellUp  = timeCoef (0.010, sr);
        cCellDn  = timeCoef (0.080, sr);
        cCharge  = timeCoef (15.0e3 * 0.47e-6, sr);
        set (mode, high, attack, decay, volume);
        reset();
    }

    void reset() noexcept
    {
        std::memset (cap, 0, sizeof (cap));
        filter.reset();
        gain = ramp = led = cell = store = 0.0;
        count = lo = hi = 0;
    }

    // mode: 0 Mute, 1 On, 2 Full; Range High; Attack, Decay and Volume 0 .. 1
    void set (int newMode, bool rangeHigh, float newAttack, float newDecay, float newVolume) noexcept
    {
        mode = std::clamp (newMode, 0, 2);
        high = rangeHigh;
        attack = std::clamp (newAttack, 0.0f, 1.0f); decay = std::clamp (newDecay, 0.0f, 1.0f); volume = std::clamp (newVolume, 0.0f, 1.0f);
        // the Miller ramp: (20.4 V - wiper) / 33K less the 0.6 V / 33K pull-up, into 3 MFD
        rampStep = ((20.4 - 13.6 * (double) attack - 0.6) / 33.0e3) / 3.0e-6 / sr;
        cRun = timeCoef (0.47e-6 * (100.0e3 + 1.0e6 * (double) decay), sr);
    }

    bool on() const noexcept { return mode != 0; }
    // on, or still fading: off and faded, the organ is untouched
    bool active() const noexcept { return mode != 0 || gain != 0.0; }

    // Once per block: the keys that may sound in it, and the 8' tones they read (need (t), key 0 = tone 0).
    template <typename Need> void prepareBlock (const bool* held, Need&& need) noexcept
    {
        lo = kNumKeys; hi = 0;
        for (int k = 0; k < kNumKeys; ++k)
            if (held[k] || cap[k] != 0.0) { lo = std::min (lo, k); hi = k + 1; need (k); }
    }

    // One sample: held = the upper keys, sq = the divider tones.
    float process (const bool* held, const float* sq) noexcept
    {
        // the keyers into the brass collector
        double coll = 0.0;
        bool anyHeld = false;
        for (int k = lo; k < hi; ++k)
        {
            anyHeld = anyHeld || held[k];
            double c = cap[k];
            double i = kILoad, d = kdLoad;
            if (held[k])      { i += kBuss * (1.0 / 68.0e3); d = kdCharge; }
            else if (c > 0.6) { i += 0.6 * (1.0 / 10.0e3); d = kdRel; }
            c = (c + hKey * i) * d;
            if (! held[k] && c < 0.6) c = 0.0;   // below D58 it is silent: park it
            cap[k] = c;
            if (c > 0.6) coll += sq[k] * (c - 0.6) * kKeyScale;
        }

        // the Mute tab, as a short fade
        gain = atRest (gain + ((mode != 0 ? 1.0 : 0.0) - gain) * cMute);
        // Faded, it stops running: it starts from rest when it comes back (or a key held at the Mute would sound
        // again by itself then, and the first phrase would find the filter open)
        if (mode == 0 && gain < 1.0e-6)
        {
            if (gain != 0.0) reset();
            return 0.0f;
        }

        // the ramp runs from 0 on the phrase's first key and holds at the top while keys are down
        ramp = anyHeld ? std::min (kCeil, ramp + rampStep) : 0.0;
        // the .47: charged through 15K + D67, run down through 100K + Decay
        const double feed = ramp - 0.6;
        if (feed > store) store += (feed - store) * cCharge;
        else store -= store * cRun;
        if (store < 1.0e-6) store = 0.0;
        // the LED's current: Darlington (1.2 V) + LED (1.7 V) against the -1.44 V of 120 / 1.8K
        led = std::clamp ((store - 1.46) / (kCeil - 0.6 - 1.46), 0.0, 1.0);
        cell = atRest (cell + (led - cell) * (led > cell ? cCellUp : cCellDn));
        if (cell < 1.0e-6) cell = 0.0;

        if (count-- <= 0)
        {
            count = 15;
            filter.tune (mode == 2, high, 1.0e6 * std::pow (1.0e-3, cell), sr);   // 1M dark .. 1K lit
        }
        const double y = filter.process (coll * gain) * (mode == 2 ? kTrimFull : kTrim);
        return (float) (y * (double) (volume * volume) * kOutputScale);
    }

private:
    // Third order, from the table at this cell resistance, run as a one-pole high-pass and a state-variable
    // filter (trapezoidal), which stay well behaved while the light sweeps them fast.
    struct Filter
    {
        double G = 0, g = 0, k = 1, m0 = 0, m1 = 0, m2 = 0;   // one-pole; SVF g, k and output mix
        double s1 = 0, ic1 = 0, ic2 = 0;
        double process (double x) noexcept
        {
            const double v = (x - s1) / (1.0 + G);             // one-pole high-pass: p / (p + r)
            s1 = atRest (s1 + 2.0 * G * v);
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const double v3 = v - ic2;
            const double v1 = a1 * ic1 + a2 * v3;               // band-pass (k-less): w p / D
            const double v2 = ic2 + a2 * ic1 + a3 * v3;          // low-pass: w^2 / D
            ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
            atRest (ic1, ic2);
            const double hp = v - k * v1 - v2;                   // high-pass: p^2 / D
            return m0 * v2 + m1 * v1 + m2 * hp;
        }
        void tune (bool full, bool rangeHigh, double rCell, double sampleRate) noexcept
        {
            using namespace wowtable;
            const int m = (full ? 2 : 0) + (rangeHigh ? 1 : 0);
            const double t = std::clamp (std::log (rCell / kCellLo) / std::log (kCellHi / kCellLo), 0.0, 1.0) * (kSteps - 1);
            const int i = std::min ((int) t, kSteps - 2);
            const double f = t - (double) i;
            double c[6];
            for (int j = 0; j < 6; ++j) c[j] = kCoef[m][i][j] + (kCoef[m][i + 1][j] - kCoef[m][i][j]) * f;
            const double nyq = 0.49 * 3.14159265358979;               // keep the prewarp below Nyquist
            G = std::tan (std::min (c[0] * kW0 / (2.0 * sampleRate), nyq));
            g = std::tan (std::min (c[1] * kW0 / (2.0 * sampleRate), nyq));
            k = c[2];
            m0 = c[3] / (c[1] * c[1]); m1 = c[4] / c[1]; m2 = c[5];
        }
        void reset() noexcept { s1 = ic1 = ic2 = 0.0; }
    };

    static constexpr double kBuss = 29.8;         // +31 V less the Darlington Q118
    static constexpr double kCeil = 10.3;         // Z9 (about 9.1 V, ESTIMATE) + Q143's base + the divider
    // the keyer's loads, as conductance and current (680K into the base at 0.6 V, the collector path half the
    // time 68K to 0.1 V and half 68K + 56K to D58's 0.6 V)
    static constexpr double kGLoad = 1.0 / 680.0e3 + 0.5 / 68.0e3 + 0.5 / 124.0e3;
    static constexpr double kILoad = 0.6 / 680.0e3 + 0.5 * 0.1 / 68.0e3 + 0.5 * 0.6 / 124.0e3;
    // a key held on the buss settles where 68K charges what the loads take; its level is scaled to 0.98 there
    static constexpr double kKeyScale = 0.98 / ((kBuss / 68.0e3 + kILoad) / (1.0 / 68.0e3 + kGLoad) - 0.6);
    // At Volume 0.7 about as loud as the upper Trumpet 8' over a held chord. The drawing gives no absolute levels;
    // Full has about 15 dB more gain at its peak, so its own trim keeps its sweep just under the power amp's
    // ceiling (owner, 2026-12-21: at one trim for both it crackled).
    static constexpr double kOutputScale = 0.153, kTrim = 1.76, kTrimFull = 0.60;

    double sr = 48000.0;
    double hKey = 0, kdLoad = 1, kdCharge = 1, kdRel = 1, cMute = 0, cCellUp = 0, cCellDn = 0, cCharge = 0, cRun = 0, rampStep = 0;
    double cap[kNumKeys] {};
    double gain = 0.0, ramp = 0.0, store = 0.0, led = 0.0, cell = 0.0;
    Filter filter;
    int mode = 0, count = 0, lo = 0, hi = 0;
    bool high = false;
    float attack = 0.5f, decay = 0.5f, volume = 0.7f;
};

} // namespace lowrey
