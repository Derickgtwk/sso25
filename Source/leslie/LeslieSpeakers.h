#pragma once
// The two loudspeakers of the Festival's built-in Leslie, as heard from outside the console.
// Splits the power amp's output in two: the band for the rotating driver and the band for the
// still woofer.
//
//  - the rotor's driver, a Jensen C8R 8" (ferrite, paper cone). Published data (on axis, IEC
//    baffle, 1 W / 1 m): fs 125 Hz, Qts 1.86, Le 0.43 mH, usable range 80 Hz - 8 kHz (Jensen data
//    sheet; loudspeakerdatabase.com). The cone fires into the rotating drum (owner: as in a
//    Leslie 16), whose slanted baffle turns its beam out of the drum's window, so the bare cone is
//    never heard on axis:
//      * the cone itself: resonant roll-off at fs, a small paper-cone presence rise near 2.5 kHz
//        (+2 dB; most of the on-axis rise is lost on the baffle and in the foam drum) and a
//        steep fall above ~6.5 kHz (two poles there, one more at 9 kHz);
//      * the drum: a cavity hump near 700 Hz.
//    What the turning beam does to it (level, tone, Doppler) is in LeslieEngine.
//  - the 12" woofer: a Jensen P12Q (owner's research; alnico, paper cone). Published data: fs
//    90 Hz, Qts 2.03, Le 0.67 mH (Jensen data sheet). In the open-back console there is no box to
//    tame it: a resonant 2-pole roll-off at fs, Q 1.5 (a little under Qts: the amp's feedback and
//    the console's air load damp it), so the 90 Hz region is lifted ~3.5 dB and the pedal's
//    lowest fundamentals come out weak, as on the real console; one pole at 4 kHz.
//  - the crossover: not in the manuals. 200 Hz, Linkwitz-Riley 4th order (owner, 2026-12-05:
//    with 700 Hz / 2 poles the two speakers overlapped so much that their interference cancelled
//    most of the rotor's level swing).
// These curves are my reading of the published data, not measurements of a Festival.

#include "LeslieFilters.h"

namespace lowrey::leslie
{
class Speakers
{
public:
    static constexpr double kCrossoverHz = 200.0;

    void prepare (double sr)
    {
        for (int k = 0; k < 2; ++k)
        {
            xLP[k].set (Biquad::LP, kCrossoverHz, 0.7071, 0.0, sr);
            xHP[k].set (Biquad::HP, kCrossoverHz, 0.7071, 0.0, sr);
        }
        rotorEq[0].set (Biquad::HP,   125.0, 1.2, 0.0, sr);   // C8R: fs, high Qts
        rotorEq[1].set (Biquad::Peak, 2500.0, 1.1, 2.0, sr);  // paper-cone presence, mostly lost in the drum
        rotorEq[2].set (Biquad::LP,   6500.0, 0.9, 0.0, sr);  // top of the cone
        rotorEq[3].set (Biquad::Peak, 700.0, 2.0, 2.5, sr);   // the drum's cavity
        rotorTop.setLP (9000.0, sr);
        wooferEq.set (Biquad::HP, 90.0, 1.5, 0.0, sr);        // P12Q: fs 90 Hz, open back
        wooferTop.setLP (4000.0, sr);
        reset();
    }

    void reset()
    {
        for (auto& b : xLP) b.reset();
        for (auto& b : xHP) b.reset();
        for (auto& b : rotorEq) b.reset();
        wooferEq.reset();
        rotorTop.reset(); wooferTop.reset();
    }

    // x -> what the rotating driver plays (rotor) and what the woofer plays (woofer)
    inline void process (float x, float& rotor, float& woofer) noexcept
    {
        float hi = xHP[1].process (xHP[0].process (x));
        float lo = xLP[1].process (xLP[0].process (x));
        for (auto& b : rotorEq) hi = b.process (hi);
        rotor = rotorTop.lp (hi);
        woofer = wooferTop.lp (wooferEq.process (lo));
    }

private:
    Biquad xLP[2], xHP[2], rotorEq[4], wooferEq;
    OnePole rotorTop, wooferTop;
};
} // namespace lowrey::leslie
