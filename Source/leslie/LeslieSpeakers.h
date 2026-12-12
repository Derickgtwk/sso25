#pragma once
// The two loudspeakers of the Festival's built-in Leslie, as heard from outside the console.
// Splits the power amp's output in two: what the rotating driver plays and what the stationary
// 10" plays.
//
//  - the rotor's driver, a Jensen C8R 8" (ferrite, paper cone). Published data (on axis, IEC
//    baffle, 1 W / 1 m): fs 125 Hz, Qts 1.86, Le 0.43 mH, usable range 80 Hz - 8 kHz (Jensen data
//    sheet; loudspeakerdatabase.com). The cone fires into the rotating drum (owner: as in a
//    Leslie 16), whose slanted baffle turns its beam out of the drum's window, so the bare cone is
//    never heard on axis:
//      * the cone itself: resonant roll-off at fs; its paper-cone presence never reaches the
//        microphone: the foam drum soaks it up (-3 dB near 2.8 kHz) and the treble falls from
//        ~4 kHz (two poles at 4.2 kHz, one more at 5.5 kHz) (owner, 2026-12-05: the 8" sounded
//        too open for a speaker inside a rotor; Vibratone owners call the sound dark);
//      * the drum: a cavity hump near 700 Hz, and the cone loaded by the closed drum (+1.5 dB
//        near 420 Hz, a little boxy).
//    What the turning beam does to it (level, tone, Doppler) is in LeslieEngine.
//  - the 10" stationary speaker (Heritage DSO Dwg. 7B and its text: "Leslie signal in 10"
//    stationary and 8" Leslie speakers"; P-6807, 5 ohm). The drawing gives no maker; in the
//    open-back console: a resonant 2-pole roll-off near 100 Hz, Q 1.2 (my estimate for a 10" organ
//    speaker), one pole at 4 kHz.
//  - the crossover (Dwg. 7B): a series network. The 10" has 50 MFD across it, the 8" Leslie
//    speaker the coil P-8721 across it, and the two are in series on the amp's output: the
//    capacitor shorts the 10" for the highs, the coil shorts the 8" for the lows. First order,
//    1/(2 pi 5 ohm 50 uF) = 640 Hz. The coil's value is not printed; the same P-8721 sits across
//    the main 8" (P-8715, 8 ohm) opposite a 5 ohm 12" with 50 MFD, so it is taken as 2 mH, the
//    value that puts an 8 ohm speaker at the same 640 Hz. Speakers taken as resistors.
//    (Until 2026-12-06: a 12" Jensen P12Q and an LR4 at 200 Hz, both my guesses.)
// These curves are my reading of the published data, not measurements of a Festival.
//
// Voicing Lucy (a choice since 2026-12-11; the default is Festival again, shown as "Jensen legacy", owner): the rotor's 8" and the 10" tuned to the long-term
// spectrum of the isolated organ track of "Lucy in the Sky with Diamonds" (1967), measured
// against the plugin's String 8' playing the same line. That record is mono, has a 7 Hz,
// +-4 cent vibrato and no rotor AM (under 0.5 dB at the vibrato rate), and is far brighter than
// any registration: its harmonics peak at 1.5-3 kHz, ~12 dB over the fundamentals, and fall
// steeply past 5-6 kHz (-20 dB at 10 kHz).
// The first fit (PR #76) took only what looked plausible for a speaker (capped at +9 / -4 dB).
// Refit the same day, at the owner's request, to follow the record itself: its resonance and its
// lack of bass. Source: the owner's "Lucy in the Sky" registration (Harpsichord, Music Box,
// Piccolo 2', fast light vibrato) playing the record's own line (pitch-tracked), long-term
// spectrum of the loud frames of three stretches (0-40, 40-100, 100-160 s), both levelled on
// 300-850 Hz. Against PR #76 the record wanted +8 dB at 1.6 kHz, +11 at 2 kHz, +13 at 2.5 kHz,
// +9 at 3.2 kHz, +4 at 4-5 kHz and a gentler top (+8..+15 dB at 6.3-10 kHz). Least-squares fit of
// the speaker filters (with what the turning drum does measured on noise), 300 Hz - 10 kHz:
//   * the rotor: HP at 250 Hz (Q 0.53) in place of the C8R's 125 Hz, a resonance of +18 dB at
//     2.57 kHz (Q 0.83), a hollow of -8 dB at 790 Hz (Q 1.4), its top a small bump then a cliff
//     at 8 kHz (2 poles, Q 1.9) and two more poles at 13.7 kHz;
//   * the 10" 12 dB down, its top at 1.35 kHz;
//   * both 7.4 dB down, so organ-like noise comes out at the dry level (same as Festival).
// Residue against the record: within +-2 dB from 315 Hz to 10 kHz (but +4 at 2.5 kHz in the
// intro). Under 300 Hz the record's line has no notes (only a few low ones, 20-30 dB down), so
// the low end follows the owner's "little bass" rather than a measurement: 250 Hz sits ~28 dB
// under 3 kHz, 90 Hz ~20 dB under the old curve.
// The 10"'s 100 Hz roll-off and the crossover stay as they are, and so does all of the
// rotation (LeslieEngine).

#include "LeslieFilters.h"

namespace lowrey::leslie
{
class Speakers
{
public:
    static constexpr double kR10 = 5.0, kR8 = 8.0;  // ohm: P-6807 10" (printed), Leslie 8" (taken as P-8715's)
    static constexpr double kC = 50.0e-6;           // F, across the 10"
    static constexpr double kL = 2.0e-3;            // H, P-8721 across the 8" (inferred)
    static constexpr double kCrossoverHz = 1.0 / (2.0 * 3.14159265358979 * kR10 * kC);   // ~640 Hz

    enum Voicing { Festival = 0, Lucy = 1 };
    static constexpr float kLucyTrim = 0.42657952f;  // -7.4 dB: the resonance makes full registrations louder
    // may change while playing: new coefficients, the filters keep their state
    void setVoicing (int v) noexcept
    {
        const int nv = v == Lucy ? Lucy : Festival;
        if (nv == voicing) return;
        voicing = nv;
        if (rate > 0.0) setCurves (rate);
    }
    int getVoicing() const noexcept  { return voicing; }

    void prepare (double sr)
    {
        rate = sr;
        setCurves (sr);
        reset();
    }

    void setCurves (double sr)
    {
        // V across the 10" = Z1 / (Z1 + Z2), across the 8" = Z2 / (Z1 + Z2),
        // Z1 = R10 || 1/sC, Z2 = R8 || sL; the two add up to the amp's output
        const double A0 = kR10 * kR8, A1 = kL * (kR10 + kR8), A2 = kL * kR8 * kR10 * kC;
        xLP.setAnalog (kR10 * kR8, kR10 * kL, 0.0, A0, A1, A2, kCrossoverHz, sr);
        xHP.setAnalog (0.0, kL * kR8, kL * kR8 * kR10 * kC, A0, A1, A2, kCrossoverHz, sr);
        if (voicing == Lucy)
        {
            // refit 2026-12-11 (owner: "more faithful to the sample", its resonance and its lack of bass)
            rotorEq[0].set (Biquad::HP,   250.0, 0.53, 0.0, sr);   // the cone in the drum: little below the window's range
            rotorEq[1].set (Biquad::Peak, 2570.0, 0.83, 18.0, sr); // the resonance through the window
            rotorEq[2].set (Biquad::LP,   8000.0, 1.9, 0.0, sr);   // the cone's top: a small bump, then the cliff
            rotorEq[3].set (Biquad::LP,   13700.0, 0.7071, 0.0, sr);
            rotorEq[4].set (Biquad::Peak, 790.0, 1.4, -8.0, sr);   // hollow under the resonance
            rotorTop.a = 1.0f;                                      // (no extra pole)
            wooferEq.set (Biquad::HP, 100.0, 1.2, 0.0, sr);
            wooferTop.setLP (1350.0, sr);
            wooferGain = 0.25118864f;                               // -12 dB: little bass
            return;
        }
        wooferGain = 1.0f;
        rotorEq[0].set (Biquad::HP,   125.0, 1.2, 0.0, sr);   // C8R: fs, high Qts
        rotorEq[1].set (Biquad::Peak, 2800.0, 0.9, -3.0, sr); // presence soaked up by the foam drum
        rotorEq[2].set (Biquad::LP,   4200.0, 0.8, 0.0, sr);  // top of the cone, through the drum
        rotorEq[3].set (Biquad::Peak, 700.0, 2.0, 2.5, sr);   // the drum's cavity
        rotorEq[4].set (Biquad::Peak, 420.0, 1.4, 1.5, sr);   // the cone loaded by the closed drum: boxy
        rotorTop.setLP (5500.0, sr);
        wooferEq.set (Biquad::HP, 100.0, 1.2, 0.0, sr);       // 10" P-6807, open back (estimate)
        wooferTop.setLP (4000.0, sr);
    }

    void reset()
    {
        xLP.reset(); xHP.reset();
        for (auto& b : rotorEq) b.reset();
        wooferEq.reset();
        rotorTop.reset(); wooferTop.reset();
    }

    // x -> what the rotating driver plays (rotor) and what the woofer plays (woofer)
    inline void process (float x, float& rotor, float& woofer) noexcept
    {
        float hi = xHP.process (x);
        float lo = xLP.process (x);
        for (auto& b : rotorEq) hi = b.process (hi);
        rotor = rotorTop.lp (hi);
        woofer = wooferTop.lp (wooferEq.process (lo));
        if (voicing == Lucy) { rotor *= kLucyTrim; woofer *= wooferGain * kLucyTrim; }
    }

private:
    Biquad xLP, xHP, rotorEq[5], wooferEq;
    OnePole rotorTop, wooferTop;
    float wooferGain = 1.0f;
    double rate = 0.0;
    int voicing = Festival;   // owner, 2026-12-11: Festival ("Jensen legacy") is the default; Lucy is a choice
};
} // namespace lowrey::leslie
