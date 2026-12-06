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

    void prepare (double sr)
    {
        // V across the 10" = Z1 / (Z1 + Z2), across the 8" = Z2 / (Z1 + Z2),
        // Z1 = R10 || 1/sC, Z2 = R8 || sL; the two add up to the amp's output
        const double A0 = kR10 * kR8, A1 = kL * (kR10 + kR8), A2 = kL * kR8 * kR10 * kC;
        xLP.setAnalog (kR10 * kR8, kR10 * kL, 0.0, A0, A1, A2, kCrossoverHz, sr);
        xHP.setAnalog (0.0, kL * kR8, kL * kR8 * kR10 * kC, A0, A1, A2, kCrossoverHz, sr);
        rotorEq[0].set (Biquad::HP,   125.0, 1.2, 0.0, sr);   // C8R: fs, high Qts
        rotorEq[1].set (Biquad::Peak, 2800.0, 0.9, -3.0, sr); // presence soaked up by the foam drum
        rotorEq[2].set (Biquad::LP,   4200.0, 0.8, 0.0, sr);  // top of the cone, through the drum
        rotorEq[3].set (Biquad::Peak, 700.0, 2.0, 2.5, sr);   // the drum's cavity
        rotorEq[4].set (Biquad::Peak, 420.0, 1.4, 1.5, sr);   // the cone loaded by the closed drum: boxy
        rotorTop.setLP (5500.0, sr);
        wooferEq.set (Biquad::HP, 100.0, 1.2, 0.0, sr);       // 10" P-6807, open back (estimate)
        wooferTop.setLP (4000.0, sr);
        reset();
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
    }

private:
    Biquad xLP, xHP, rotorEq[5], wooferEq;
    OnePole rotorTop, wooferTop;
};
} // namespace lowrey::leslie
