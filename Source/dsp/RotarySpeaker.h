#pragma once
// The Festival's built-in rotating speaker, after the power amplifier.
//
// What the manuals say (service manual pp. 320-324, Dwg. 7/7A/7B; owner's manual p. 3):
//  - the Leslie amplifier feeds a 12" stationary woofer and a rotating midrange driver through a
//    crossover ("a 10" Leslie rotatable midrange driver"; the units the owner has seen carry an
//    8" Jensen C8R). There is no horn and no bass rotor: in use it behaves like a Leslie 16, one
//    rotor for the mids and highs and a still woofer for the bass.
//  - two AC motors turn it: the slow one (chorus) and the fast one (tremolo). The LESLIE TREM tab
//    picks the fast motor.
//  - the LESLIE INT./EXT. tab sends the Leslie signal to the 6-pin socket of an external Leslie
//    cabinet instead of the built-in speaker. Here External means: the plugin's output without
//    the built-in speaker, for a rotary plugin or a real cabinet of your own.
//
// The speakers themselves (only on Internal):
//  - the rotor's driver, a Jensen C8R 8" (ferrite, paper cone). Published data (on axis, IEC
//    baffle, 1 W / 1 m): fs 125 Hz, Qts 1.86, Le 0.43 mH, usable range 80 Hz - 8 kHz (Jensen data
//    sheet; loudspeakerdatabase.com). The cone fires into the rotating drum (owner: as in a
//    Leslie 16), whose slanted baffle turns its on-axis beam out of the drum's window, so what
//    rotates is the beam and the microphones never hear the bare cone on axis:
//      * the cone itself: resonant roll-off at fs, a small paper-cone presence rise near 2.5 kHz
//        (+2 dB; most of the on-axis rise is lost on the baffle and in the foam drum) and a
//        steep fall above ~6.5 kHz (two poles there, one more at 9 kHz);
//      * the drum: a cavity hump near 700 Hz (about half a wavelength across a ~25 cm drum);
//      * the beam: an 8" cone (radius 8.25 cm) beams above ~660 Hz (ka = 1), so with the window
//        turned away only the side and back radiation is heard, dark (directivity, below:
//        9 kHz facing the microphone, 1.6 kHz facing away).
//  - the 12" woofer: a Jensen P12Q (owner's research; alnico, paper cone, the period's organ and
//    amp speaker). Published data: fs 90 Hz, Qts 2.03, Le 0.67 mH (Jensen data sheet). In the
//    open-back console there is no box to tame it: a resonant 2-pole roll-off at fs, Q 1.5 (a
//    little under Qts: the amp's feedback and the console's air load damp it), so the 90 Hz
//    region is lifted ~3.5 dB and the pedal's lowest fundamentals come out weak, as on the real
//    console; the cone's own top (one pole at 4 kHz) is above the crossover anyway.
// These curves are my reading of that data, not measurements of a Festival.
//
// Rotor speeds and run-up: no data was found for the Festival's own unit (Leslie "tremolo unit"
// 10L-2S, Jensen speaker, two motors: only sale listings). Taken from the Leslie 16 / Fender
// Vibratone, the same idea (one speaker into a Styrofoam drum with a curved chute): chorale about
// 40 rpm, tremolo about 340 rpm, 6-8 s to wind up or down (nmia.com/~vrbass/vibratone).
// What is not in the manuals and was chosen by ear: the crossover (200 Hz, Linkwitz-Riley 4th
// order: with 700 Hz / 2 poles the rotor and the still woofer overlapped so much that their
// interference cancelled most of the level swing, the owner heard only Doppler), the rotor radius,
// the directivity (a beam narrower than a cardioid, -18 dB facing away) and one wall reflection,
// and the two microphones. The console has one place to hear the rotor from, the slotted grille
// on its side panel (owner, photo 2026-12-05), so both microphones face that grille, 10 degrees
// apart: the swirl is mostly a level and tone pulse, with only a little stereo movement.

#include "Filters.h"
#include <cmath>
#include <vector>

namespace lowrey
{
// RBJ biquad (direct form I), for the speaker curves
struct Biquad
{
    enum Type { HP, LP, Peak };
    void set (Type t, double fc, double q, double gainDb, double sr)
    {
        const double w = 2.0 * 3.14159265358979 * std::fmin (fc, sr * 0.45) / sr;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q), A = std::pow (10.0, gainDb / 40.0);
        double b0, b1, b2, a0, a1, a2;
        if (t == HP)      { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; }
        else if (t == LP) { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; }
        else              { b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; }
        c[0] = (float) (b0 / a0); c[1] = (float) (b1 / a0); c[2] = (float) (b2 / a0);
        c[3] = (float) (a1 / a0); c[4] = (float) (a2 / a0);
    }
    void reset() { x1 = x2 = y1 = y2 = 0.0f; }
    inline float process (float x) noexcept
    {
        const float y = c[0] * x + c[1] * x1 + c[2] * x2 - c[3] * y1 - c[4] * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
    float c[5] {}, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
};

class RotarySpeaker
{
public:
    static constexpr double kSlowHz       = 40.0 / 60.0;   // chorus motor: Leslie 16, about 40 rpm
    static constexpr double kFastHz       = 340.0 / 60.0;  // tremolo motor: Leslie 16, about 340 rpm
    static constexpr double kRunUpTau     = 0.5;    // s: slow -> fast settles in about 1.5 s (owner, 2026-12-05)
    static constexpr double kRunDownTau   = 2.5;    // s: fast -> slow coasts 6-8 s, as the Leslie 16
    static constexpr double kCrossoverHz  = 200.0;
    static constexpr double kRadius       = 0.11;   // m, from the axis to the sound outlet
    static constexpr double kBaseDelay    = 0.0010; // s, rotor to microphone
    static constexpr double kReflDelay    = 0.0013; // s, extra path of the wall reflection
    static constexpr float  kReflGain     = 0.18f;
    static constexpr float  kAmFloor      = 0.12f;  // facing away: -18 dB
    static constexpr float  kAmShape      = 1.5f;   // beam narrower than a cardioid
    static constexpr double kNearHz       = 9000.0; // directivity: bright facing the microphone
    static constexpr double kFarHz        = 1600.0; // dark facing away (the cone's side lobe)
    static constexpr double kMicAngle     = 0.1745; // rad, both at the side grille, 10 degrees either side
    static constexpr float  kMakeup       = 1.45f;  // rotor band level matched to the dry band

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const double maxDelay = kBaseDelay + 2.0 * kRadius / kSoundSpeed + kReflDelay;
        size = 1;
        while (size < (int) std::ceil (maxDelay * sr) + 8) size <<= 1;
        line.assign ((size_t) size, 0.0f);
        lowLine.assign ((size_t) size, 0.0f);
        for (int k = 0; k < 2; ++k)   // Linkwitz-Riley 4th order: little overlap between the two speakers
        {
            xLP[k].set (Biquad::LP, kCrossoverHz, 0.7071, 0.0, sr);
            xHP[k].set (Biquad::HP, kCrossoverHz, 0.7071, 0.0, sr);
        }
        aNear = (float) (1.0 - std::exp (-2.0 * kPi * kNearHz / sr));
        aFar  = (float) (1.0 - std::exp (-2.0 * kPi * kFarHz / sr));
        cUp   = tauCoef (kRunUpTau, sr);
        cDown = tauCoef (kRunDownTau, sr);
        cMix  = tauCoef (0.030, sr);
        // Jensen C8R on the rotor
        rotorEq[0].set (Biquad::HP,   125.0, 1.2, 0.0, sr);
        rotorEq[1].set (Biquad::Peak, 2500.0, 1.1, 2.0, sr);
        rotorEq[2].set (Biquad::LP,   6500.0, 0.9, 0.0, sr);
        rotorEq[3].set (Biquad::Peak, 700.0, 2.0, 2.5, sr);    // the drum's cavity
        rotorTop.setLP (9000.0, sr);
        // Jensen P12Q in the open-back console
        wooferEq.set (Biquad::HP, 90.0, 1.5, 0.0, sr);
        wooferTop.setLP (4000.0, sr);
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        std::fill (lowLine.begin(), lowLine.end(), 0.0f);
        for (auto& b : xLP) b.reset();
        for (auto& b : xHP) b.reset();
        for (auto& b : rotorEq) b.reset();
        wooferEq.reset();
        rotorTop.reset(); wooferTop.reset();
        for (auto& z : dirLP) z = 0.0f;
        pos = 0;
        angle = 0.0;
        speedHz = fast ? kFastHz : kSlowHz;
        mix = internal ? 1.0f : 0.0f;
    }

    void setInternal (bool on) noexcept { internal = on; }
    void setFast (bool on) noexcept     { fast = on; }
    double rotorHz() const noexcept     { return speedHz; }
    float internalMix() const noexcept  { return mix; }

    // in -> left/right. While External (and after its crossfade) the output is the input itself.
    void process (const float* in, float* left, float* right, int n) noexcept
    {
        const float target = internal ? 1.0f : 0.0f;
        const double r = kRadius / kSoundSpeed * sr;               // samples
        const double lowDelay = kBaseDelay * sr + r;               // the woofer: at the mean distance
        const double refl = kReflDelay * sr;
        const double speedTarget = fast ? kFastHz : kSlowHz;
        const double c = speedTarget > speedHz ? cUp : cDown;

        for (int i = 0; i < n; ++i)
        {
            const float x = in[i];
            speedHz += (speedTarget - speedHz) * c;
            angle += 2.0 * kPi * speedHz / sr;
            if (angle >= 2.0 * kPi) angle -= 2.0 * kPi;

            float loIn = xLP[1].process (xLP[0].process (x));
            float hiIn = xHP[1].process (xHP[0].process (x));
            for (auto& b : rotorEq) hiIn = b.process (hiIn);
            hiIn = rotorTop.lp (hiIn);
            loIn = wooferEq.process (loIn);
            loIn = wooferTop.lp (loIn);
            line[(size_t) pos] = hiIn;
            lowLine[(size_t) pos] = loIn;

            if (mix == 0.0f && target == 0.0f)
            {
                // External: keep the rotor turning and the lines filled, but nothing is heard of them
                pos = (pos + 1) & (size - 1);
                left[i] = x; right[i] = x;
                continue;
            }

            float out[2];
            const float lowOut = read (lowLine, lowDelay);
            for (int m = 0; m < 2; ++m)
            {
                const double rel = angle + (m == 0 ? -kMicAngle : kMicAngle);
                const double cs = std::cos (rel);
                const float facing = (float) (0.5 + 0.5 * cs);
                // direct sound: nearer and brighter while the outlet faces the microphone
                float d = read (line, kBaseDelay * sr + r * (1.0 - cs));
                d = directivity (dirLP[m], d, facing);
                // the reflection off the cabinet wall behind: the opposite side of the rotor
                float b = read (line, kBaseDelay * sr + refl + r * (1.0 + cs));
                b = directivity (dirLP[2 + m], b, 1.0f - facing);
                const float gd = beam (facing), gb = beam (1.0f - facing);
                const float hi = (d * gd + b * kReflGain * gb) * kMakeup;
                out[m] = lowOut + hi;
            }
            pos = (pos + 1) & (size - 1);

            mix += (target - mix) * cMix;
            if (std::abs (target - mix) < 1.0e-5f) mix = target;
            if (mix == 0.0f)      { left[i] = x; right[i] = x; }
            else if (mix == 1.0f) { left[i] = out[0]; right[i] = out[1]; }
            else
            {
                left[i]  = x + (out[0] - x) * mix;
                right[i] = x + (out[1] - x) * mix;
            }
        }
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kSoundSpeed = 343.0;

    // 4-point Hermite read 'delay' samples behind the sample just written
    float read (const std::vector<float>& buf, double delay) const noexcept
    {
        const double p = (double) pos - delay;
        const double fl = std::floor (p);
        const float t = (float) (p - fl);
        const int i = (int) fl;
        const int mask = size - 1;
        const float y0 = buf[(size_t) ((i - 1) & mask)], y1 = buf[(size_t) (i & mask)];
        const float y2 = buf[(size_t) ((i + 1) & mask)], y3 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    static float beam (float facing) noexcept
    {
        return kAmFloor + (1.0f - kAmFloor) * facing * std::sqrt (facing);   // facing^kAmShape
    }

    float directivity (float& z, float x, float facing) const noexcept
    {
        z += (aFar + (aNear - aFar) * facing) * (x - z);
        return z;
    }

    double sr = 48000.0;
    std::vector<float> line, lowLine;
    int size = 1, pos = 0;
    Biquad xLP[2], xHP[2], rotorEq[4], wooferEq;
    OnePole rotorTop, wooferTop;
    float dirLP[4] {};
    float aNear = 1.0f, aFar = 1.0f, cUp = 1.0f, cDown = 1.0f, cMix = 1.0f;
    double angle = 0.0, speedHz = kSlowHz;
    float mix = 0.0f;
    bool internal = false, fast = false;
};
} // namespace lowrey
