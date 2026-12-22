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

// Brass Symphonizer, not on the Festival: the owner asked for it (2026-12-19, "o brass synphoniser do
// gak"). Read from the Lowrey GAK25H service manual (Internet Archive "LowreyGAK25HServiceManual"),
// Schematic 11 "Brass Symphonizer & Wow Wow" (p. 27), its text (pp. 8-9) and the keying chart (p. 30).
//
//  - Keyers (Q145, one per upper key, 61; checked again against the drawing 2026-12-22): the key's
//    brass contact puts the Brass Buss (emitter of the Darlington Q118) on its node, which has 10K to
//    ground. From that node 68K charges the key's 1 MFD; D57 lies across the 68K with its cathode
//    towards the contact, so it conducts only the other way: it EMPTIES the 1 MFD. The 1 MFD feeds the
//    keyer's base through 680K and its collector through 68K; the key's tone ("from the tone
//    generators", the 8' tone of the key here) comes into the base through a factory-tailored
//    capacitor, so the keyer switches between saturated and off, and while off its collector sends
//    (V - 0.6 V) / (68K + 56K) through D58 and the key's 56K into the brass keying line. So:
//      attack: the 1 MFD charges through the 68K against its loads (680K, and the collector path
//              half the time 68K, half 124K): about 36 ms, to about half the buss (90 % in ~85 ms);
//      release: the contact opens, the node falls to ground through 10K and D57 empties the 1 MFD:
//              about 9 ms (gone in ~40 ms);
//      held, the tremolo: when the buss rises the key follows through the 68K (36 ms), when it falls
//              D57 empties the 1 MFD into the buss bar (4.7K and the key's 10K: about 3 ms).
//    Each keyer's level = its capacitor less D58's 0.6 V.
//  - Brass collector Q146 (common base, 27K) and follower Q147: flat. Four voicing amplifiers, each an
//    emitter follower whose input is grounded by its own switcher unless its preset is on (Q148/150/
//    152/154), feed one output bus held at virtual ground by Q156 (common base, 27K), so each voice is
//    the current its network drives into that bus, times 27K. Networks (coil resistance not printed:
//    100 ohm per henry, estimate), worked out by nodal analysis:
//      Flugel Horn: 3 H to .027 then 5.6K, and .47 + 1 H to .1 then 5.6K, both into .033, then 4.7K:
//                   a peak near 530 Hz, about 10 dB over the bass, steep above (-14 dB at 2 kHz)
//      Cornet:      .022 + 2 H to .0047, then 27K: from 237 Hz, a broad peak near 1.6 kHz
//      Post Horn:   10K to .0068, then 22K: one pole at 3.4 kHz
//      Krumet Horn: 15K: flat, 27K / 15K
//    Then the Volume VR19 and follower Q157 into the main mixing pre-amps (with the pedal), so the
//    brass comes after the manuals' pre-amp and before the expression pedal.
//  - Tremolo: multivibrator Q115/Q116 (.1 MFD, 1M bases from the Tremolo Speed VR16 divider: about
//    3.3 .. 7.2 Hz, estimate), its collector (the Darlington Q116 over D54: about 1.4 V when on)
//    through the Tremolo Depth VR15 (Off = steady +31 V, Full = the whole 1.4 .. 31 V square) and 15K
//    into 2 MFD (30 ms), which sets the buss (less the 1.2 V of the Darlington Q118). The Krumet Horn
//    preset adds Q117 (5.6K to ground) and D55 / 22K from its +9 V lamp line: the buss driver's base
//    then sits between about 1.6 and 8.4 V, faster (6.9 ms): softer and choppier.
//  - Cancel Upper Manual (latching): its lamp hangs on the common lamp line (22 ohm from +10 V) with
//    the four presets' lamps, so lit it pulls that line down itself, Relay Switcher #1 conducts and,
//    with #2 cut off by the same lamp, the relay stops the upper manual's own voices (done in the
//    engine): with a preset on only the brass sounds, with none only the Wow Wow (if on).
//  - Wow Wow (owner asked 2026-12-19; checked against Schematic 11 again 2026-12-21), same board. Not a
//    preset: its own voicing on the brass collector, summed into the brass output bus (so the Brass
//    Volume VR19 sets it too), switched by the Wow Wow Mute tab (grounds its output).
//    Voicing: the collector bus through 1.5K / 1.5K and .0047 into the middle of a twin-T that sits
//    between the collector and the base of pre-amp Q158 (33K collector, 6.8K emitter; Full adds
//    1.2K + 8 MFD across it). Resistive arms: 6.8K + 22K (Range High shorts the 22K) in series with
//    330K, a photocell across each 330K; capacitive arms .0022 + .0022, their middle to ground through
//    3.3K (+10K on Low) and the other two photocells. So it is a band-pass whose centre the light
//    moves, not a peak over the dry sound: about 250 Hz dark, 1.8 kHz lit on Low (Full 2.2 kHz,
//    +16 dB, Q about 4), on High up to 6-7 kHz; On is broad (Q about 1) and about unity at the
//    peak, with the lows 10-25 dB down. The response is a nodal analysis of the drawing
//    (WowWowTable.h, cells 1K lit .. 1M dark: estimates), run as one third-order filter.
//    Keying: the first upper key (Key Down Detector Q139) frees integrator Q142, a Miller ramp
//    (3 MFD from collector to base, current through 33K from the Attack VR17 wiper: 47K / 100K from
//    +20 V): it rises at 60 .. 200 V/s until Z9 + Reset #2 hold it (Z9 about 9.1 V: estimate), and
//    stays there while any key is held. Through 15K / D67 it charges the .47 that drives LED driver
//    Q144 (Darlington, 1.5K into the LED, which only lights above about 1.5 V). When every key is up
//    Q143 grounds the ramp and the .47 runs down through 100K + Decay VR18 (1M): 0.05 .. 0.52 s. So
//    the filter opens as the phrase starts, stays open while it is held and closes after it, once per
//    phrase. The cell's own lag (10 ms lit, 80 ms dark) is an estimate.
class BrassSymphonizer
{
public:
    static constexpr int kNumKeys = 61;
    enum Voice { Off = 0, Flugel, Cornet, Krumet, Post, kNumVoices };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        hKey     = (1.0 / sr) / 1.0e-6;   // dt / 1 MFD
        // the keyer's backward Euler divisors for each set of conducting parts, worked out once
        kdLoad   = 1.0 / (1.0 + hKey * kGLoad);
        kdCharge = 1.0 / (1.0 + hKey * (kGLoad + 1.0 / 68.0e3));
        kdSink   = 1.0 / (1.0 + hKey * (kGLoad + 1.0 / kRBussSink));
        kdRel    = 1.0 / (1.0 + hKey * (kGLoad + 1.0 / 10.0e3));
        cTrem    = coef (0.030);
        cTremKr  = coef (0.0069);
        cVoice   = coef (0.004);
        cCellUp  = coef (0.010);
        cCellDn  = coef (0.080);
        cWowChg  = coef (15.0e3 * 0.47e-6);
        setWow (wowMode, wowHigh, wowAtkV, wowDecV);

        // Flugel Horn: poles -20284.6, -423.3 +- 3352.2j, -2260.1 +- 2495.2j, -218.1;
        // zeros -1935.3 +- 2862.5j, -175.8; gain 6.946e11 (s-domain, from the network)
        flugel[0].setAnalog (1.0, 2.0 * 1935.258, mag2 (1935.258, 2862.542), 1.0, 2.0 * 423.256, mag2 (423.256, 3352.218), sr);
        flugel[1].setAnalog (0.0, 1.0, 175.814, 1.0, 2.0 * 2260.137, mag2 (2260.137, 2495.157), sr);
        flugel[2].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0, 20284.55, sr);
        flugel[3].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0, 218.098, sr);
        flugelGain = 694636332934.2053;
        // Cornet: zero at 0; poles -3245.3 +- 10473.7j, -1489.6; gain 1.0638e8
        cornet[0].setAnalog (0.0, 1.0, 0.0, 0.0, 1.0, 1489.614, sr);
        cornet[1].setAnalog (0.0, 0.0, 1.0, 1.0, 2.0 * 3245.303, mag2 (3245.303, 10473.671), sr);
        cornetGain = 106382978.72340426;
        // Post Horn: 18048 / (s + 21390)
        post.setAnalog (0.0, 0.0, 1.0, 0.0, 1.0, 21390.374331550804, sr);
        postGain = 18048.128342245986;
        reset();
    }

    void reset() noexcept
    {
        std::memset (cap, 0, sizeof (cap));
        for (auto& f : flugel) f.reset();
        for (auto& f : cornet) f.reset();
        post.reset();
        for (auto& g : voiceGain) g = 0.0f;
        bus = 31.0; trem = 31.0; phase = 0.0;
        live = false;
        lo = hi = 0;
        wow.reset(); wowGain = 0.0f; wowInteg = 0.0; wowCap = 0.0; wowLed = 0.0; wowCell = 0.0;
        wowKeyDown = false; wowCount = 0;
    }

    // The settings of the moment: the lit presets (bit v-1 for Voice v: several can be latched together,
    // the panel's Tuba = Flugel + Cornet, Saxophone = Flugel + Krumet, Trumpet = Cornet + Post), Tremolo
    // Speed and Depth (0..1), Volume (0..1).
    // Wow Wow: mode 0 Mute, 1 On, 2 Full; Range High; Attack and Decay (0..1).
    void setWow (int mode, bool high, float attack, float decay) noexcept
    {
        wowMode = std::clamp (mode, 0, 2);
        wowHigh = high;
        wowAtkV = attack; wowDecV = decay;
        // the Miller ramp: (20.4 V - wiper) / 33K less the 0.6 V / 33K pull-up, into 3 MFD
        const double wiper = 13.6 * (double) std::clamp (attack, 0.0f, 1.0f);
        wowRamp = ((20.4 - wiper) / 33.0e3 - 0.6 / 33.0e3) / 3.0e-6 / sr;
        cWowDec = coef (0.47e-6 * (100.0e3 + 1.0e6 * (double) std::clamp (decay, 0.0f, 1.0f)));
    }

    void set (unsigned mask, float speed, float depth, float volume) noexcept
    {
        voices = mask & 15u;
        tremHz = 3.3 * std::pow (7.2 / 3.3, (double) std::clamp (speed, 0.0f, 1.0f));
        tremDepth = std::clamp (depth, 0.0f, 1.0f);
        vol = std::clamp (volume, 0.0f, 1.0f);
    }

    // Anything to work out (a preset on, or one fading out)? Off and faded, the organ is untouched.
    bool active() const noexcept { return voices != 0 || wowMode != 0 || live; }
    // a voice on the brass board sounding (a preset or the Wow Wow): the Cancel Upper relay may work
    bool anySounding() const noexcept { return voices != 0 || wowMode != 0; }

    // The keys that may sound this block (held, or a keyer capacitor still above zero).
    void liveRange (const bool* held, int& loOut, int& hiOut) noexcept
    {
        lo = kNumKeys; hi = 0;
        for (int k = 0; k < kNumKeys; ++k)
            if (held[k] || cap[k] != 0.0) { lo = std::min (lo, k); hi = k + 1; }
        loOut = lo; hiOut = hi;
    }

    // One sample: held = the upper keys, keyTone[k] = the sample of key k's 8' tone (-1..1).
    float process (const bool* held, const float* sq, const int* keyTone) noexcept
    {
        // the voices' switchers, as a short fade
        bool anyVoice = false;
        for (int v = 1; v < kNumVoices; ++v)
        {
            const bool lit = ((voices >> (v - 1)) & 1u) != 0;
            voiceGain[v] += ((lit ? 1.0f : 0.0f) - voiceGain[v]) * (float) cVoice;
            if (voiceGain[v] < 1.0e-6f && ! lit) voiceGain[v] = 0.0f;
            anyVoice = anyVoice || voiceGain[v] != 0.0f;
        }

        // tremolo multivibrator and the buss
        phase += tremHz / sr;
        if (phase >= 1.0) phase -= 1.0;
        const double sqw = phase < 0.5 ? 1.0 : 0.0;
        const double drive = wowMode == 2 ? 31.0 : 31.0 - tremDepth * (31.0 - kTremLow) * (1.0 - sqw);
        if ((voices & (1u << (Krumet - 1))) != 0)   // Q117 works whenever the Krumet Horn is lit
        {
            // Krumet: the 5.6K of Q117 and the 22K from the +9 V lamp line (less D55) load the 2 MFD
            const double target = (drive / 15.0e3 + 8.4 / 22.0e3) / (1.0 / 15.0e3 + 1.0 / 22.0e3 + 1.0 / 5.6e3);
            bus += (target - bus) * cTremKr;
        }
        else
        {
            trem += (drive - trem) * cTrem;
            bus = trem;
        }
        const double vKey = std::max (0.0, bus - 1.2);   // the Darlington Q118's emitter

        // keyers into the brass collector
        double coll = 0.0;
        bool anyKey = false, anyHeld = false;
        for (int k = lo; k < hi; ++k)
        {
            anyHeld = anyHeld || held[k];
            double c = cap[k];
            // backward Euler on the 1 MFD: its loads, then the 68K or D57 that are conducting
            double i = kILoad, d = kdLoad;
            if (held[k])
            {
                if (vKey > c) { i += vKey * (1.0 / 68.0e3); d = kdCharge; }
                else if (c > vKey + 0.6) { i += (vKey + 0.6) * (1.0 / kRBussSink); d = kdSink; }
            }
            else if (c > 0.6) { i += 0.6 * (1.0 / 10.0e3); d = kdRel; }
            c = (c + hKey * i) * d;
            if (! held[k] && c < 0.6) c = 0.0;   // below D58 it is silent: park it
            cap[k] = c;
            if (c != 0.0) anyKey = true;
            const double lv = c - 0.6;
            if (lv > 0.0) coll += sq[keyTone[k]] * lv * kKeyScale;
        }

        // voicing networks into the output bus (virtual ground, 27K)
        double y = 0.0;
        if (voiceGain[Flugel] != 0.0f || ! flugel[0].silent())
        {
            double f = coll * (double) voiceGain[Flugel] * flugelGain * kTrim[Flugel];
            for (auto& s : flugel) f = s.process (f);
            y += f;
        }
        if (voiceGain[Cornet] != 0.0f || ! cornet[0].silent())
        {
            double f = coll * (double) voiceGain[Cornet] * cornetGain * kTrim[Cornet];
            for (auto& s : cornet) f = s.process (f);
            y += f;
        }
        if (voiceGain[Post] != 0.0f || ! post.silent())
            y += post.process (coll * (double) voiceGain[Post] * postGain * kTrim[Post]);
        y += coll * (double) voiceGain[Krumet] * 1.8 * kTrim[Krumet];

        // Wow Wow: its Mute as a short fade, the keying, the photocell and the swept selective amplifier
        wowGain += ((wowMode != 0 ? 1.0f : 0.0f) - wowGain) * (float) cVoice;
        if (wowGain < 1.0e-6f && wowMode == 0) wowGain = 0.0f;
        bool wowRinging = false;
        if (wowGain != 0.0f || ! wow.silent())
        {
            // the ramp runs from 0 on the phrase's first key and holds at the top while keys are down;
            // with every key up Reset #2 grounds it
            if (anyHeld) wowInteg = std::min (kWowCeil, wowInteg + wowRamp);
            else wowInteg = 0.0;
            wowKeyDown = anyHeld;
            // the .47: charged through 15K + D67, run down through 100K + Decay
            const double feed = wowInteg - 0.6;
            if (feed > wowCap) wowCap += (feed - wowCap) * cWowChg;
            else wowCap -= wowCap * cWowDec;
            if (wowCap < 1.0e-6) wowCap = 0.0;
            // LED current: Darlington (1.2 V) + LED (1.7 V) against the -1.44 V of 120 / 1.8K
            wowLed = std::clamp ((wowCap - 1.46) / (kWowCeil - 0.6 - 1.46), 0.0, 1.0);
            wowCell += (wowLed - wowCell) * (wowLed > wowCell ? cCellUp : cCellDn);
            if (wowCell < 1.0e-6) wowCell = 0.0;

            if (wowCount-- <= 0)
            {
                wowCount = 15;
                const double rCell = 1.0e6 * std::pow (1.0e-3, wowCell);           // 1M dark .. 1K lit
                setWowFilter (rCell);
            }
            y += wow.process (coll * (double) wowGain) * (wowMode == 2 ? kWowTrimFull : kWowTrim);
            wowRinging = ! wow.silent() || wowGain != 0.0f;
            if (! wowRinging) wow.reset();
        }

        const bool ringing = ! flugel[0].silent() || ! flugel[1].silent() || ! flugel[2].silent() || ! flugel[3].silent()
                          || ! cornet[0].silent() || ! cornet[1].silent() || ! post.silent();
        live = anyVoice || anyKey || ringing || wowRinging;
        if (! live) { for (auto& f : flugel) f.reset(); for (auto& f : cornet) f.reset(); post.reset(); }

        // Volume VR19 (100K, audio taper: about the square) and the level into the mixing pre-amps
        return (float) (y * (double) (vol * vol) * kOutputScale);
    }

    // brass level into the mixing pre-amps: at Volume 0.7 each preset about as loud as the upper
    // Trumpet 8' alone (mean RMS of C3..C7). The voices' levels against each other hang on the coils'
    // resistance and the factory tailoring, neither printed, so each preset is trimmed to that mean
    // (the Krumet Horn's lower buss alone would make it 12 dB softer). Shapes stay the circuit's.
    static constexpr double kOutputScale = 0.153;
    static constexpr double kTrim[kNumVoices] { 0.0, 0.479, 1.0, 2.03, 1.07 };
    // Wow Wow (On) trimmed like the presets: about the Trumpet 8' over a held chord. Full has about
    // 15 dB more gain at its peak: at the same trim its sweep, crossing the brass's strongest
    // harmonics, went 8 dB past the power amp's ceiling and crackled (owner, 2026-12-21). The drawing
    // gives no absolute levels, so Full gets its own trim: its sweep tops out just under the ceiling
    // at the default Brass Volume (Volume or Drive above that still push it into the amp).
    static constexpr double kWowTrim = 1.76, kWowTrimFull = 0.60;

    // the keyer (see the top): the 1 MFD's loads, as conductance and current (680K into the base at
    // 0.6 V, the collector path half the time 68K to 0.1 V and half 68K + 56K to D58's 0.6 V)
    static constexpr double kGLoad = 1.0 / 680.0e3 + 0.5 / 68.0e3 + 0.5 / 124.0e3;
    static constexpr double kILoad = 0.6 / 680.0e3 + 0.5 * 0.1 / 68.0e3 + 0.5 * 0.6 / 124.0e3;
    static constexpr double kRBussSink = 3.2e3;   // D57 into the buss bar: 4.7K || the key's 10K
    static constexpr double kTremLow = 1.4;       // Q116 on: Darlington + D54
    // a key held on the steady buss (29.8 V) settles where 68K charges what the loads take; its level
    // is scaled to 0.98 there, as before the 2026-12-22 check, so the presets' trims still hold
    static constexpr double kKeySteady = (29.8 / 68.0e3 + kILoad) / (1.0 / 68.0e3 + kGLoad);
    static constexpr double kKeyScale = 0.98 / (kKeySteady - 0.6);

private:
    static double mag2 (double re, double im) noexcept { return re * re + im * im; }
    double coef (double tau) const noexcept { return timeCoef (tau, sr); }

    double sr = 48000.0;
    double hKey = 0, kdLoad = 1, kdCharge = 1, kdSink = 1, kdRel = 1, cTrem = 0, cTremKr = 0, cVoice = 0;
    double cap[kNumKeys] {};
    Biquad flugel[4], cornet[2], post;
    double flugelGain = 0, cornetGain = 0, postGain = 0;
    float voiceGain[kNumVoices] {};
    double bus = 31.0, trem = 31.0, phase = 0.0, tremHz = 5.0;
    float tremDepth = 0.0f, vol = 0.7f;
    unsigned voices = 0;
    bool live = false;
    // the Wow Wow voicing: third order, from the table at this cell resistance, run as a one-pole
    // high-pass and a state-variable filter (trapezoidal), which stay well behaved while the light
    // sweeps them fast
    struct WowFilter
    {
        double G = 0, g = 0, k = 1, m0 = 0, m1 = 0, m2 = 0;   // one-pole; SVF g, k and output mix
        double s1 = 0, ic1 = 0, ic2 = 0;
        double process (double x) noexcept
        {
            const double v = (x - s1) / (1.0 + G);             // one-pole high-pass: p / (p + r)
            s1 += 2.0 * G * v;
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const double v3 = v - ic2;
            const double v1 = a1 * ic1 + a2 * v3;               // band-pass (k-less): w p / D
            const double v2 = ic2 + a2 * ic1 + a3 * v3;          // low-pass: w^2 / D
            ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
            const double hp = v - k * v1 - v2;                   // high-pass: p^2 / D
            return m0 * v2 + m1 * v1 + m2 * hp;
        }
        bool silent() const noexcept { return std::fabs (s1) + std::fabs (ic1) + std::fabs (ic2) < 1.0e-9; }
        void reset() noexcept { s1 = ic1 = ic2 = 0.0; }
    };
    void setWowFilter (double rCell) noexcept
    {
        using namespace lowrey::wowtable;
        const int m = (wowMode == 2 ? 2 : 0) + (wowHigh ? 1 : 0);
        const double t = std::clamp (std::log (rCell / kCellLo) / std::log (kCellHi / kCellLo), 0.0, 1.0) * (kSteps - 1);
        const int i = std::min ((int) t, kSteps - 2);
        const double f = t - (double) i;
        double c[6];
        for (int j = 0; j < 6; ++j) c[j] = kCoef[m][i][j] + (kCoef[m][i + 1][j] - kCoef[m][i][j]) * f;
        const double nyq = 0.49 * 3.14159265358979;               // keep the prewarp below Nyquist
        wow.G = std::tan (std::min (c[0] * kW0 / (2.0 * sr), nyq));
        wow.g = std::tan (std::min (c[1] * kW0 / (2.0 * sr), nyq));
        wow.k = c[2];
        wow.m0 = c[3] / (c[1] * c[1]); wow.m1 = c[4] / c[1]; wow.m2 = c[5];
    }
    WowFilter wow;
    int wowMode = 0, wowCount = 0;
    bool wowHigh = false, wowKeyDown = false;
    float wowGain = 0.0f, wowAtkV = 0.5f, wowDecV = 0.5f;
    static constexpr double kWowCeil = 10.3;   // Z9 (about 9.1 V, estimate) + Q143's base + the divider
    double wowInteg = 0.0, wowCap = 0.0, wowRamp = 0.0, cWowChg = 0.0, wowLed = 0.0, wowCell = 0.0, cWowDec = 0.0, cCellUp = 0.0, cCellDn = 0.0;
    int lo = 0, hi = 0;
};

} // namespace lowrey
