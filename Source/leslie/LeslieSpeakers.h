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
//
// More drivers for the rotor (owner, 2026-12-12): Jensen ideal, Celestion Eight 15, Radio/PA 50s,
// JBL LE8T and Altec 403A. Each one keeps everything of "Jensen legacy" that belongs to the drum
// (the foam soaking up the presence, the cavity at 700 Hz, the boxy 420 Hz, the treble falling
// through the drum) and swaps only the cone's own response:
//   * Jensen ideal is drawn on Jensen's measured C8R/P8R chart (measuredCone below);
//   * the others against the C8R model the legacy curve was built on: their resonance (2-pole
//     roll-off at fs, Q = 1.2 Qts / 1.86, as the legacy Q 1.2 is from the C8R's 1.86), their top
//     (the coil's inductance corner, first order, relative to the C8R's 6.7 ohm / (2 pi 0.43 mH)
//     = 2.48 kHz) and up to two peaks for what the maker or reviewers describe. MODELLED from
//     published specifications and descriptions, not measured.
// (The Jensen P8R, the Jupiter 8SA/8SC, the Weber 8F150/CVA8 and a 60s hi-fi type were tried the
// same day and taken out by the owner after listening.)

#include "LeslieFilters.h"
#include "LeslieConvolver.h"
#include "JensenIdealIR.h"

namespace lowrey::leslie
{
class Speakers
{
public:
    static constexpr double kR10 = 5.0, kR8 = 8.0;  // ohm: P-6807 10" (printed), Leslie 8" (taken as P-8715's)
    static constexpr double kC = 50.0e-6;           // F, across the 10"
    static constexpr double kL = 2.0e-3;            // H, P-8721 across the 8" (inferred)
    static constexpr double kCrossoverHz = 1.0 / (2.0 * 3.14159265358979 * kR10 * kC);   // ~640 Hz

    // presets and projects save the name, not the number; from here on append only
    enum Voicing { Festival = 0, Lucy = 1, JensenIdeal = 2, CelestionEight15 = 3, RadioPA50s = 4, JblLE8T = 5, Altec403A = 6,
                   kNumVoicings = 7 };
    static constexpr float kLucyTrim = 0.42657952f;  // -7.4 dB: the resonance makes full registrations louder

    // a rotor driver modelled against the C8R of "Jensen legacy" (see the top of this file)
    struct Driver
    {
        const char* name;   // saved in presets and projects: never rename
        const char* note;   // shown in the menu
        double fs, qts;     // resonance (Hz) and total Q
        double fTop;        // voice-coil inductance corner, Re / (2 pi Le), Hz
        double p1Hz, p1Q, p1Db, p2Hz, p2Q, p2Db;
        float trim;         // so organ-like noise comes out at the legacy curve's level
        int base;           // the cone it is drawn on: kBaseLegacy (the legacy C8R model) or a measured curve
    };
    // Measured cones (owner, 2026-12-12: Jensen's own frequency response chart of the reissue C8R
    // and P8R, 8 ohm, SPL on an IEC baffle, sent as a screenshot). Digitized from the image (pixel
    // trace of both SPL curves, 1/6-octave median, the C8R taken from the P8R where the blue line
    // covers it), then least-squares fitted from 55 Hz to 14 kHz with only four filters, so the
    // fine breakup ripple (the 1 kHz wiggle, the 8 kHz notch, 10-12 kHz) is left out and only what
    // matters stays: the fs resonance (~100 dB at 125 Hz), the dip near 400 Hz (~-7 dB under
    // 1 kHz), the broad presence plateau at 2-4 kHz (+5 dB over 1 kHz) and the gentle top.
    // Fit residue: C8R 1.1 dB rms, P8R 1.8 dB rms (most of it the 8-10 kHz breakup).
    // One chart, one sample of each; Jensen ideal uses the mean of the two smoothed curves (the
    // C8R and P8R fits are kept for reference).
    enum { kBaseLegacy = 0, kBaseC8R = 1, kBaseP8R = 2, kBaseAvg = 3, kBaseIR = 4 };
    struct Cone { double hpHz, hpQ, dipHz, dipQ, dipDb, presHz, presQ, presDb, lpHz, lpQ; };
    static const Cone& measuredCone (int base) noexcept
    {
        static constexpr Cone kCones[3] = {
            { 126.3, 2.961,  403.3, 3.165, -4.30,  3515.2, 0.496, 12.19,  11760.0, 0.300 },   // C8R
            { 129.8, 3.148,  412.8, 3.253, -4.18,  3610.0, 0.624, 14.37,  11248.9, 0.300 },   // P8R
            { 128.1, 3.039,  407.7, 3.191, -4.23,  3574.2, 0.562, 13.25,  11479.2, 0.300 },   // mean of the two
        };
        return kCones[base == kBaseP8R ? 1 : (base == kBaseAvg ? 2 : 0)];
    }
    // the published T/S of the measured cones, for the copies' resonance relative to them
    static constexpr double baseFs (int b) noexcept  { return b == kBaseP8R ? 135.0 : (b == kBaseAvg ? 130.5 : 126.0); }
    static constexpr double baseQts (int b) noexcept { return b == kBaseP8R ? 2.28 : (b == kBaseAvg ? 2.04 : 1.80); }
    static constexpr double baseTop (int b) noexcept { return b == kBaseP8R ? 2918.0 : (b == kBaseAvg ? 2690.0 : 2480.0); }
    static constexpr double kC8RTop = 6.7 / (2.0 * 3.14159265358979 * 0.43e-3);   // 2.48 kHz
    static const Driver* driver (int v) noexcept
    {
        // Jensen ideal (owner, 2026-12-12): "the Lowrey's own speaker at its best". First the mean
        //   of Jensen's measured C8R and P8R fitted with four filters (measuredCone, kBaseAvg); then,
        //   the same day, the owner's own impulse response ("ideal j.wav", JensenIdealIR.h), convolved
        //   in their place (kBaseIR). The drum filters stay.
        // Celestion Eight 15: the British 8" sold as a replacement (data sheet: fs 109.7 Hz, Re
        //   6.4 ohm, 95 dB, 100 Hz - 5 kHz, 13 oz ceramic; "a British sound", mids and highs
        //   balanced). No Qts published: taken as 1.0.
        // Radio/PA 50s (ideal): the cheap 8" of 1950s radios and paging, sold by every electronics
        //   shop: thin paper, small magnet, narrow band, nasal mids, little bass or treble. A type.
        // JBL LE8T: JBL's 8" full-range of the 1960s (single cone; published fs 45 Hz, Qts 0.56,
        //   35 Hz - 15 kHz, 89 dB, Aquaplas-damped cone). The older D208 has no published data.
        // Altec 403A (owner, 2026-12-12): Altec's 8" extended-range paging/background-music driver
        //   (data sheet: "frequency response uniform from 70-11,000 Hz", free-air cone resonance
        //   80 Hz, 95 dB SPL at 4 ft with 1 W of 500-3000 Hz pink noise, 12 W, 1" coil, 6.8 oz Alnico V
        //   at 9000 gauss). No Qts published (users: "higher Qts"): taken as 1.5. "Uniform" to 11 kHz
        //   with no described peaks: only its resonance and a top wider than the C8R's (4.5 kHz
        //   corner), no peaks.
        static constexpr Driver kDrivers[] = {
            //  name           note                                                   fs     qts   fTop     p1 Hz/Q/dB          p2 Hz/Q/dB          trim     base
            { "Jensen ideal", "impulse response: the Lowrey Jensen at its best",       130.5, 2.04, 2690.0,  0.0, 0.0, 0.0,      0.0, 0.0, 0.0,     0.2608f, kBaseIR },
            { "Celestion Eight 15", "British replacement: firm mids, top ends 5 kHz",  110.0, 1.00, 2200.0,  2200.0, 1.0, 2.0,   6000.0, 1.0, -2.0, 1.0262f, kBaseLegacy },
            { "Radio/PA 50s", "ideal cheap 50s radio/paging cone: narrow, nasal",     150.0, 2.50, 1500.0,  1200.0, 1.2, 4.0,   5000.0, 0.8, -3.0, 0.9157f, kBaseLegacy },
            { "JBL LE8T",    "60s JBL full-range: published T/S, extended top",        45.0, 0.56, 7000.0,  1200.0, 0.7, -1.0,  9000.0, 1.0, 1.5,  1.0069f, kBaseLegacy },
            { "Altec 403A",  "Altec alnico paging/full-range: uniform 70 Hz-11 kHz",   80.0, 1.50, 4500.0,  0.0, 0.0, 0.0,      0.0, 0.0, 0.0,     0.9284f, kBaseLegacy },
        };
        return v >= JensenIdeal && v < kNumVoicings ? &kDrivers[v - JensenIdeal] : nullptr;
    }
    static int clampVoicing (int v) noexcept { return v >= 0 && v < kNumVoicings ? v : Festival; }

    // may change while playing: new coefficients, the filters keep their state
    void setVoicing (int v) noexcept
    {
        const int nv = clampVoicing (v);
        if (nv == voicing) return;
        if (usesIR (nv)) ir.reset();   // no stale history from the last time it was used
        voicing = nv;
        if (rate > 0.0) setCurves (rate);
    }
    int getVoicing() const noexcept  { return voicing; }

    static bool usesIR (int v) noexcept { const Driver* d = driver (v); return d != nullptr && d->base == kBaseIR; }

    void prepare (double sr)
    {
        // allocates: only here, never on a voicing change
        ir.prepare (kJensenIdealIR, kJensenIdealIRLength, kJensenIdealIRRate, sr);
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
        drvTrim = 1.0f;
        if (const Driver* d = driver (voicing))
        {
            // the drum stays; only the cone changes
            constexpr double tw = 2.0 * 3.14159265358979;
            auto wire = [] (Biquad& b) { b.c[0] = 1.0f; b.c[1] = b.c[2] = b.c[3] = b.c[4] = 0.0f; };
            auto peak = [sr, &wire] (Biquad& b, double hz, double q, double db)
            {
                if (db == 0.0) wire (b);   // unused: a plain wire
                else b.set (Biquad::Peak, hz, q, db, sr);
            };
            double refFs = 125.0, refQ = 1.2, refQts = 1.86, refTop = kC8RTop;
            if (d->base == kBaseLegacy)
            {
                // relative to the legacy C8R model: its own resonance in place of the C8R's
                rotorEq[0].set (Biquad::HP, d->fs, 1.2 * d->qts / 1.86, 0.0, sr);
                for (auto& b : cone) wire (b);
                wire (drvEq[3]);
            }
            else
            {
                // on a measured cone: the legacy model's cone parts (the C8R resonance and the cone's
                // top, rotorEq[0] and [2]) give way to the measured curve; the drum filters stay
                wire (rotorEq[0]); wire (rotorEq[2]);
                if (d->base == kBaseIR)
                {
                    // the cone is the impulse response (process); nothing else of the cone here
                    for (auto& b : cone) wire (b);
                    for (auto& b : drvEq) wire (b);
                    drvTrim = d->trim;
                    return;
                }
                const Cone& c = measuredCone (d->base);
                cone[0].set (Biquad::HP, c.hpHz, c.hpQ, 0.0, sr);
                cone[1].set (Biquad::Peak, c.dipHz, c.dipQ, c.dipDb, sr);
                cone[2].set (Biquad::Peak, c.presHz, c.presQ, c.presDb, sr);
                cone[3].set (Biquad::LP, c.lpHz, c.lpQ, 0.0, sr);
                refFs = c.hpHz; refQ = c.hpQ; refQts = baseQts (d->base); refTop = baseTop (d->base);
                // the copy's own resonance against the original's: D_orig(s) / D_copy(s), both
                // with the fitted resonance scaled by fs and Qts
                const double fx = c.hpHz * d->fs / baseFs (d->base), qx = c.hpQ * d->qts / refQts;
                const double wb = tw * c.hpHz, wx = tw * fx;
                drvEq[3].setAnalog (wb * wb, wb / c.hpQ, 1.0, wx * wx, wx / qx, 1.0, std::sqrt (c.hpHz * fx), sr);
            }
            (void) refFs; (void) refQ;
            // the coil's top relative to the reference cone's: (1 + s/w0) / (1 + s/w1)
            const double w0 = tw * refTop, w1 = tw * d->fTop;
            drvEq[0].setAnalog (1.0, 1.0 / w0, 0.0, 1.0, 1.0 / w1, 0.0, std::sqrt (refTop * d->fTop), sr);
            peak (drvEq[1], d->p1Hz, d->p1Q, d->p1Db);
            peak (drvEq[2], d->p2Hz, d->p2Q, d->p2Db);
            drvTrim = d->trim;
        }
    }

    void reset()
    {
        xLP.reset(); xHP.reset();
        for (auto& b : rotorEq) b.reset();
        for (auto& b : drvEq) b.reset();
        for (auto& b : cone) b.reset();
        if (ir.irLength() > 0) ir.reset();
        wooferEq.reset();
        rotorTop.reset(); wooferTop.reset();
    }

    // x -> what the rotating driver plays (rotor) and what the woofer plays (woofer)
    inline void process (float x, float& rotor, float& woofer) noexcept
    {
        float hi = xHP.process (x);
        float lo = xLP.process (x);
        for (auto& b : rotorEq) hi = b.process (hi);
        if (voicing >= JensenIdeal)
        {
            if (usesIR (voicing)) { if (ir.irLength() > 0) hi = ir.process (hi); }
            else
            {
                for (auto& b : cone) hi = b.process (hi);
                for (auto& b : drvEq) hi = b.process (hi);
            }
            hi *= drvTrim;
        }
        rotor = rotorTop.lp (hi);
        woofer = wooferTop.lp (wooferEq.process (lo));
        if (voicing == Lucy) { rotor *= kLucyTrim; woofer *= wooferGain * kLucyTrim; }
    }

private:
    Biquad xLP, xHP, rotorEq[5], wooferEq, drvEq[4], cone[4];
    Convolver ir;   // the Jensen ideal cone (kBaseIR)
    OnePole rotorTop, wooferTop;
    float wooferGain = 1.0f, drvTrim = 1.0f;
    double rate = 0.0;
    int voicing = Festival;   // owner, 2026-12-11: Festival ("Jensen legacy") is the default; Lucy is a choice
};
} // namespace lowrey::leslie
