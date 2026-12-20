// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include "Filters.h"

namespace lowrey
{

// Multi-Channel Chorus, not on the Festival: the owner asked for it (2026-12-19). Read from the Lowrey
// GAK25H service manual, Schematic 6 "Stereo switching, reverb, wow wow & multi-channel chorus" (p. 22)
// and its text:
//  - Two phasers, Main (Q83, Q84) and Leslie (Q72, Q73), on the flute and reed/string channels only
//    (the pedal, the rhythm and the brass join after them). Each is two split-phase stages: a Darlington
//    with 22K in collector and emitter, .0082 from the collector and a photocell from the emitter to the
//    stage's output, i.e. a first-order all-pass whose corner is 1 / (2 pi R .0082): the phase of the
//    whole channel turns as the photocell's resistance moves.
//  - The lamps: Leslie Phaser Lamp Driver Q81 and Main Phaser Lamp Driver Q82 take the same control
//    voltage through .82 MFD and light their lamps in opposite directions (one brighter as the other
//    dims), each with its own idle trimmer (VR9, VR10). The two speakers then sound the organ with a
//    different, moving phase, and the room adds them: moving notches, a slight pitch wander.
//  - The control voltage: multivibrator Q75 / Q80, .15 MFD crossed, each base fed from +20 V through
//    150K + 2.7M (half period 0.69 x 2.85M x .15 = 0.30 s), interrupted by two unijunction oscillators,
//    Q76 (150K into 8 MFD, about 1.1 s) forcing Q80 off through Q79, and Q78 (150K into 4 MFD, about
//    0.55 s) forcing Q75 off through Q77: three periods that never line up, so the swing is irregular
//    on purpose. Q80's collector goes through three 22K / 4 MFD sections (88 ms each) and 47K / 4 MFD
//    to the drivers; the Leslie Trem tabswitch shorts the 47K, so with the Leslie fast the swing is
//    stronger.
// Not printed, so estimated: the unijunctions' ratio (0.6), the photocells' range (4.7K .. 220K: corners
// 4.1 kHz .. 88 Hz), their times (lighter 10 ms, darker 150 ms), the lamps' (40 ms), the coupling (0.3 s)
// and the lamps' idle point and swing.
class MultiChannelChorus
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        setRateCoefs();
        cMix     = coef (0.020);
        reset();
    }

    void reset() noexcept
    {
        tHalf = 0.0; tUjt1 = 0.0; tUjt2 = 0.0; q80On = false;
        for (auto& v : ladder) v = 0.0;
        couple = 0.0;
        for (int c = 0; c < 2; ++c) { lamp[c] = cell[c] = kIdle; }
        for (auto& ch : chains) for (auto& s : ch) s = Stage {};
        mix = 0.0f;
    }

    // speed 0..1: 0.5 is the circuit's own; the oscillator and its filter run from 3x slower to 3x faster
    // (an addition: the GAK has no speed control for the chorus; owner, 2026-12-19). Every time constant
    // of the swing scales with it, so its character stays and only its pace changes.
    void set (bool onIn, bool leslieFast, float speed = 0.5f) noexcept
    {
        on = onIn; fast = leslieFast;
        const double k = std::pow (3.0, 2.0 * ((double) std::clamp (speed, 0.0f, 1.0f) - 0.5));
        if (k != rate) { rate = k; setRateCoefs(); }
    }
    bool active() const noexcept { return on || mix != 0.0f; }
    // depth of the lamps' swing: 1 = the circuit's own (the organ's chorus never changes it; the
    // strings' copy uses it for their Animation lever, which on the Freeman sets the animation's depth)
    void setDepth (double d) noexcept { depth = d; }

    // Once per sample, before process(): the oscillator, the filter and the lamps.
    void tick() noexcept
    {
        mix += ((on ? 1.0f : 0.0f) - mix) * (float) cMix;
        if (! on && mix < 1.0e-5f) { mix = 0.0f; return; }

        const double dt = rate / sr;
        tHalf += dt; tUjt1 += dt; tUjt2 += dt;
        if (tHalf >= kHalf) { q80On = ! q80On; tHalf = 0.0; }
        if (tUjt1 >= kUjt1) { tUjt1 = 0.0; if (q80On) { q80On = false; tHalf = 0.0; } }   // Q79 pulls Q80's base down
        if (tUjt2 >= kUjt2) { tUjt2 = 0.0; if (! q80On) { q80On = true; tHalf = 0.0; } }  // Q77 pulls Q75's base down
        double v = q80On ? 0.0 : 1.0;   // Q80's collector, scaled 0..1 (0.2 .. 20 V)
        for (auto& l : ladder) { l += (v - l) * cLadder; v = l; }
        if (! fast) { last += (v - last) * cLast; v = last; }
        else last = v;
        couple += (v - couple) * cCouple;
        const double swing = (v - couple) * kSwing * depth;

        // the lamps in opposite directions, their filaments, then the photocells (faster to lighter)
        const double target[2] = { std::clamp (kIdle + swing, 0.0, 1.0), std::clamp (kIdle - swing, 0.0, 1.0) };
        for (int c = 0; c < 2; ++c)
        {
            lamp[c] += (target[c] - lamp[c]) * cLamp;
            cell[c] += (lamp[c] - cell[c]) * (lamp[c] > cell[c] ? cCellOn : cCellOff);
            const double r = kRDark * std::pow (kRLight / kRDark, cell[c]);
            const double w = std::tan (3.141592653589793 / sr * std::min (1.0 / (6.283185307179586 * r * kC), sr * 0.45));
            apCoef[c] = (1.0 - w) / (1.0 + w);
        }
    }

    // One signal (the manuals) through both phasers, added as the room adds the two speakers;
    // chain 0..1 picks a set of filter states (two lines in Line mode).
    float process (float x, int chain) noexcept
    {
        if (mix == 0.0f) return x;
        Stage* s = chains[chain];
        double y = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            double v = x;
            for (int k = 0; k < 2; ++k) v = s[c * 2 + k].allpass (v, apCoef[c]);
            y += v * kSpeaker[c];
        }
        return x + mix * ((float) (y / (kSpeaker[0] + kSpeaker[1])) - x);
    }

    // Both phasers apart (stereo, owner 2026-12-20). On the GAK the two never meet in a wire: the
    // Main phaser feeds the Main amplifier and speakers, the Leslie phaser the Leslie amplifier and
    // rotor (manual pp. 9-10, Drawings 6-7), and only the room adds them. 'mainOut' and 'leslieOut'
    // get each phaser's own channel, 'w' (0..1) of the way from the mono sum process() gives; at
    // w = 0 both are exactly that sum.
    void processPair (float x, int chain, float w, float& mainOut, float& leslieOut) noexcept
    {
        if (mix == 0.0f) { mainOut = leslieOut = x; return; }
        Stage* s = chains[chain];
        double v[2];
        for (int c = 0; c < 2; ++c)
        {
            v[c] = x;
            for (int k = 0; k < 2; ++k) v[c] = s[c * 2 + k].allpass (v[c], apCoef[c]);
        }
        const float sum = (float) ((v[0] * kSpeaker[0] + v[1] * kSpeaker[1]) / (kSpeaker[0] + kSpeaker[1]));
        const float mono = x + mix * (sum - x);
        const float k = mix * w;
        mainOut = mono + k * ((float) v[1] - sum);     // channel 1: the Main phaser (Q83, Q84)
        leslieOut = mono + k * ((float) v[0] - sum);   // channel 0: the Leslie phaser (Q72, Q73)
    }

    // chain 'to' takes chain 'from''s filter states (the Main amplifier's chain starting as a copy)
    void copyChain (int from, int to) noexcept { for (int k = 0; k < 4; ++k) chains[to][k] = chains[from][k]; }

private:
    struct Stage
    {
        double x1 = 0, y1 = 0;
        double allpass (double x, double a) noexcept
        {
            const double y = a * x - x1 + a * y1;   // (a - z^-1) / (1 - a z^-1): the phase turns 0 .. -180 deg
            x1 = x; y1 = y;
            return y;
        }
    };

    double coef (double tau) const noexcept { return timeCoef (tau, sr); }
    void setRateCoefs() noexcept
    {
        cLadder = coef (0.088 / rate);
        cLast   = coef (0.188 / rate);
        cCouple = coef (0.3 / rate);
        // the lamps and photocells too: left at their own times they would smooth a fast swing away
        cLamp    = coef (0.040 / rate);
        cCellOn  = coef (0.010 / rate);
        cCellOff = coef (0.150 / rate);
    }

    static constexpr double kHalf = 0.69 * 2.85e6 * 0.15e-6;           // multivibrator half period
    static constexpr double kUjt1 = 150.0e3 * 8.0e-6 * 0.916;           // Q76: ln (1 / (1 - 0.6))
    static constexpr double kUjt2 = 150.0e3 * 4.0e-6 * 0.916;           // Q78
    static constexpr double kRLight = 4.7e3, kRDark = 220.0e3, kC = 0.0082e-6;
    double depth = 1.0;
    static constexpr double kIdle = 0.5, kSwing = 1.4;
    // the two speakers as the listener hears them: never equal in a room (distance, the rotor, the
    // reflections), so the notches between them stay shallow (estimate: the Leslie 4.4 dB down)
    static constexpr double kSpeaker[2] { 0.6, 1.0 };

    double sr = 48000.0, rate = 1.0;
    double cLadder = 0, cLast = 0, cCouple = 0, cLamp = 0, cCellOn = 0, cCellOff = 0, cMix = 0;
    double tHalf = 0, tUjt1 = 0, tUjt2 = 0;
    bool q80On = false, on = false, fast = false;
    double ladder[3] {}, last = 0, couple = 0;
    double lamp[2] { kIdle, kIdle }, cell[2] { kIdle, kIdle }, apCoef[2] { 0, 0 };
    Stage chains[2][4] {};
    float mix = 0.0f;
};

} // namespace lowrey
