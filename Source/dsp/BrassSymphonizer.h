// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace lowrey
{

// Brass Symphonizer, not on the Festival: the owner asked for it (2026-12-19, "o brass synphoniser do
// gak"). Read from the Lowrey GAK25H service manual (Internet Archive "LowreyGAK25HServiceManual"),
// Schematic 11 "Brass Symphonizer & Wow Wow" (p. 27), its text (pp. 8-9) and the keying chart (p. 30).
//
//  - Keyers (Q145, one per upper key, 61): the key's brass contact takes the Brass Buss voltage from
//    the buss driver Q118 onto a 10K to ground; through D57 (68K across it) it charges a 1 MFD that
//    biases the keyer's base through 680K. The keyer passes the key's tone "from the tone generators"
//    (text: the 1st divider output, i.e. the 8' tone of the key) while that capacitor is above about
//    1.2 V (two junctions). So: a fast attack (the contact charges the 1 MFD through the diode:
//    a few ms, estimate 2 ms), a decay towards the buss while held (68K || 680K x 1 MFD = 62 ms) and,
//    released, (68K + 10K) x 1 MFD = 78 ms. The tremolo moves the buss voltage, so it moves every
//    held keyer through that 62 ms.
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
//    3.3 .. 7.2 Hz, estimate), its collector through the Tremolo Depth VR15 (Off = steady +31 V,
//    Full = the whole 0 .. 31 V square) and 15K into 2 MFD (30 ms), which sets the buss (minus the
//    0.6 V of Q118). The Krumet Horn preset adds Q117 (5.6K to ground) and D55 / 22K from its +9 V
//    lamp line: the buss then sits between about 1.4 and 8.5 V, faster (6.9 ms): softer and choppier.
//  - Cancel Upper Manual (latching), only while a preset is on: the relay stops the upper manual's
//    own voices, so only the brass sounds (done in the engine).
//  - Wow Wow (owner asked 2026-12-19), same board. Not a preset: its own voicing on the brass collector,
//    summed into the brass output bus (so the Brass Volume VR19 sets it too), switched by the Wow Wow
//    Mute tab (grounds its output). Voicing: pre-amp Q158 (33K collector) with a twin-T in its feedback
//    (.0022 + .0022 with the 3.3K + photocells across; 330K + 330K with .0047 across, the photocells and
//    6.8K / 22K in parallel with the 330Ks): a selective amplifier peaking where the twin-T nulls,
//    H = A (s^2 + 4ws + w^2) / ((1+A) s^2 + 4ws + (1+A) w^2), w = 1 / (R x .0022). Dark cells: R near
//    330K || 1M, about 290 Hz; lit: 330K || (6.8K + 22K + cell), about 2.6 kHz; Range High shorts the
//    22Ks (lit: about 8 kHz, kept under 9 kHz). Gain A: 33K over the 6.8K emitter (about 4.9); Wow Wow
//    Full bypasses it with 1.2K + 8 MFD (about 27): a sharper, louder peak, and it holds the tremolo
//    off (its +V on the oscillator output). Cell values (1M dark, 1K lit) are estimates.
//    Keying: any upper key (Key Down Detector Q139) starts the integrator Q142: its 3 MFD runs down
//    through the Attack VR17 (33K + 0..100K: 0.1 .. 0.4 s); its output charges the .47 at the LED
//    driver; at the top (Z9) Reset #2 stops it and the .47 runs down through the Decay VR18
//    (100K + 0..1M: 0.05 .. 0.52 s): the filter opens, then closes, once per phrase (only after every
//    key is up does a new key start it again). The cell's own lag (10 ms lit, 80 ms dark) is an
//    estimate.
class BrassSymphonizer
{
public:
    static constexpr int kNumKeys = 61;
    enum Voice { Off = 0, Flugel, Cornet, Krumet, Post, kNumVoices };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        cAtk     = coef (0.002);
        cHold    = coef (0.062);
        cRel     = coef (0.078);
        cTrem    = coef (0.030);
        cTremKr  = coef (0.0069);
        cVoice   = coef (0.004);
        cCellUp  = coef (0.010);
        cCellDn  = coef (0.080);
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
        wow.reset(); wowGain = 0.0f; wowInteg = 0.0; wowLed = 0.0; wowCell = 0.0;
        wowRunning = false; wowKeyDown = false; wowCount = 0;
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
        cWowAtk = coef (3.0e-6 * (33.0e3 + 100.0e3 * (double) std::clamp (attack, 0.0f, 1.0f)));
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
        const double drive = wowMode == 2 ? 31.0 : 31.0 * (1.0 - tremDepth * (1.0 - sqw));
        if ((voices & (1u << (Krumet - 1))) != 0)   // Q117 works whenever the Krumet Horn is lit
        {
            // Krumet: the 5.6K of Q117 and the 22K from the +9 V lamp line pull the buss down
            const double target = 1.4 + (8.5 - 1.4) * drive / 31.0;
            bus += (target - bus) * cTremKr;
        }
        else
        {
            trem += (drive - trem) * cTrem;
            bus = trem;
        }
        const double vKey = std::max (0.0, bus - 0.6);

        // keyers into the brass collector
        double coll = 0.0;
        bool anyKey = false, anyHeld = false;
        for (int k = lo; k < hi; ++k)
        {
            anyHeld = anyHeld || held[k];
            double c = cap[k];
            if (held[k]) c += (vKey - c) * (vKey > c ? cAtk : cHold);
            else         c -= c * cRel;
            if (c < 1.0e-4) c = 0.0;
            cap[k] = c;
            if (c != 0.0) anyKey = true;
            const double g = c - 1.2;
            if (g > 0.0) coll += sq[keyTone[k]] * g * (1.0 / 29.8);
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
            if (anyHeld && ! wowKeyDown) { wowRunning = true; wowInteg = 0.0; }
            wowKeyDown = anyHeld;
            if (wowRunning)
            {
                wowInteg += (1.0 - wowInteg) * cWowAtk;
                if (wowInteg > 0.95) wowRunning = false;   // Z9: Reset #2
                wowLed = std::max (wowLed, wowInteg);
            }
            else wowInteg = 0.0;
            wowLed -= wowLed * (wowRunning ? 0.0 : cWowDec);
            wowCell += (wowLed - wowCell) * (wowLed > wowCell ? cCellUp : cCellDn);
            if (wowLed < 1.0e-6) wowLed = 0.0;
            if (wowCell < 1.0e-6) wowCell = 0.0;

            if (wowCount-- <= 0)
            {
                wowCount = 15;
                const double rCell = 1.0e6 * std::pow (1.0e-3, wowCell);           // 1M dark .. 1K lit
                const double arm = (wowHigh ? 6.8e3 : 28.8e3) + rCell;
                const double rT = 330.0e3 * arm / (330.0e3 + arm);
                const double w = std::min (1.0 / (rT * 0.0022e-6), 2.0 * 3.14159265358979 * std::min (9000.0, 0.4 * sr));
                const double A = wowMode == 2 ? 27.5 : 4.85;
                wow.setAnalogKeep (A, 4.0 * w * A, A * w * w, 1.0 + A, 4.0 * w, (1.0 + A) * w * w, sr);
            }
            y += wow.process (coll * (double) wowGain) * kWowTrim;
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
    static constexpr double kTrim[kNumVoices] { 0.0, 0.479, 1.0, 1.95, 1.07 };
    // Wow Wow (On) trimmed like the presets: about the Trumpet 8' over a held chord
    static constexpr double kWowTrim = 0.437;

private:
    // a biquad from its s-domain coefficients, by the bilinear transform (double: the poles are low)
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
            reset();
        }
        // the same, keeping the state (a filter that moves)
        void setAnalogKeep (double B2, double B1, double B0, double A2, double A1, double A0, double fs) noexcept
        {
            const double z1s = z1, z2s = z2;
            setAnalog (B2, B1, B0, A2, A1, A0, fs);
            z1 = z1s; z2 = z2s;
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

    static double mag2 (double re, double im) noexcept { return re * re + im * im; }
    double coef (double tau) const noexcept { return 1.0 - std::exp (-1.0 / (tau * sr)); }

    double sr = 48000.0;
    double cAtk = 0, cHold = 0, cRel = 0, cTrem = 0, cTremKr = 0, cVoice = 0;
    double cap[kNumKeys] {};
    Section flugel[4], cornet[2], post;
    double flugelGain = 0, cornetGain = 0, postGain = 0;
    float voiceGain[kNumVoices] {};
    double bus = 31.0, trem = 31.0, phase = 0.0, tremHz = 5.0;
    float tremDepth = 0.0f, vol = 0.7f;
    unsigned voices = 0;
    bool live = false;
    Section wow;
    int wowMode = 0, wowCount = 0;
    bool wowHigh = false, wowRunning = false, wowKeyDown = false;
    float wowGain = 0.0f, wowAtkV = 0.5f, wowDecV = 0.5f;
    double wowInteg = 0.0, wowLed = 0.0, wowCell = 0.0, cWowAtk = 0.0, cWowDec = 0.0, cCellUp = 0.0, cCellDn = 0.0;
    int lo = 0, hi = 0;
};

} // namespace lowrey
