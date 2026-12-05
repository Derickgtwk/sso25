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
// What is not in the manuals and was chosen by ear: the crossover (700 Hz, 2 poles), the rotor
// speeds and run-up times (taken from the Leslie 16: about 45 and 400 rpm, a light rotor), the
// rotor radius, the directivity and one wall reflection, and the two microphones that make the
// stereo picture.

#include "Filters.h"
#include <cmath>
#include <vector>

namespace lowrey
{
class RotarySpeaker
{
public:
    static constexpr double kSlowHz       = 0.75;   // chorus motor, rotations per second
    static constexpr double kFastHz       = 6.6;    // tremolo motor
    static constexpr double kRunUpTau     = 0.45;   // s, time constant towards fast
    static constexpr double kRunDownTau   = 0.90;   // s, towards slow (coasting is slower)
    static constexpr double kCrossoverHz  = 700.0;
    static constexpr double kRadius       = 0.11;   // m, from the axis to the sound outlet
    static constexpr double kBaseDelay    = 0.0010; // s, rotor to microphone
    static constexpr double kReflDelay    = 0.0013; // s, extra path of the wall reflection
    static constexpr float  kReflGain     = 0.30f;
    static constexpr float  kAmDepth      = 0.50f;  // facing away: half the level (-6 dB)
    static constexpr double kNearHz       = 9000.0; // directivity: bright facing the microphone
    static constexpr double kFarHz        = 2200.0; // dark facing away
    static constexpr double kMicAngle     = 1.0472; // rad, each microphone 60 degrees off centre
    static constexpr float  kMakeup       = 1.12f;  // rotor band level matched to the dry band

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const double maxDelay = kBaseDelay + 2.0 * kRadius / kSoundSpeed + kReflDelay;
        size = 1;
        while (size < (int) std::ceil (maxDelay * sr) + 8) size <<= 1;
        line.assign ((size_t) size, 0.0f);
        lowLine.assign ((size_t) size, 0.0f);
        xover.set (kCrossoverHz, 0.7071, sr);
        aNear = (float) (1.0 - std::exp (-2.0 * kPi * kNearHz / sr));
        aFar  = (float) (1.0 - std::exp (-2.0 * kPi * kFarHz / sr));
        cUp   = tauCoef (kRunUpTau, sr);
        cDown = tauCoef (kRunDownTau, sr);
        cMix  = tauCoef (0.030, sr);
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        std::fill (lowLine.begin(), lowLine.end(), 0.0f);
        xover.reset();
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

            const float low = xover.lp (x);
            line[(size_t) pos] = x - low;   // complementary split: low + high = x
            lowLine[(size_t) pos] = low;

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
                const float hi = (d * (1.0f - kAmDepth + kAmDepth * facing)
                                + b * kReflGain * (1.0f - kAmDepth * facing)) * kMakeup;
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

    float directivity (float& z, float x, float facing) const noexcept
    {
        z += (aFar + (aNear - aFar) * facing) * (x - z);
        return z;
    }

    double sr = 48000.0;
    std::vector<float> line, lowLine;
    int size = 1, pos = 0;
    SVF xover;
    float dirLP[4] {};
    float aNear = 1.0f, aFar = 1.0f, cUp = 1.0f, cDown = 1.0f, cMix = 1.0f;
    double angle = 0.0, speedHz = kSlowHz;
    float mix = 0.0f;
    bool internal = false, fast = false;
};
} // namespace lowrey
