#pragma once
// The power amplifier (Dwg. 7/7A; service manual p. 320): a 12AX7 voltage amplifier / phase
// inverter driving two 7591 in push-pull, 36 W, negative feedback from the output transformer's
// secondary to the voltage amplifier's cathode, the 7591 biased at about -19 V from the -31 V
// supply, B+ about 390 V from a voltage doubler (two 150 uF capacitors).
//
// Model:
//  - each 7591 passes a current that follows a 3/2 power of its grid voltage above cut-off. With
//    -19 V bias and cut-off near -33 V (7591 at ~390 V plate, ~300 V screen), in units of the bias the
//    grid of one tube sits at -1 + g and the other at -1 - g; a tube's current is (g + 0.75)^1.5
//    and the output is the difference of the two (class AB: both conduct near zero, one cuts off
//    on large swings, which leaves a little crossover bend).
//  - the driver cannot take a grid above 0 V (grid current). The 12AX7 cathodyne has a high output
//    impedance and the grid is fed through a coupling capacitor and grid leak, so grid current
//    does not clamp at once: it loads the driver more and more from 30% of the bias on. (Until
//    2026-12-08 the knee started at 80% and was 0.2 wide: with the feedback around it, that made
//    the amp clean right up to the ceiling and then flat, a hard clip that went from no
//    harmonics to a full set of high odd ones within 3 dB of Drive. Owner found it harsh.)
//  - negative feedback: about 20 dB around the whole amp. The amount is not printed; it is worked
//    out from the Heritage (DSO) Dwg. 7A: 18K (with 82 pF) from the secondary straight into the
//    unbypassed cathode of the 12AX7 voltage amplifier (220K plate load, no other cathode resistor),
//    cathodyne, 7591 driven to full power with about its bias: loop gain about 10. Solved exactly
//    into a table (the loop has no memory).
//  - supply sag: hard playing pulls the doubler's B+ down, which lowers the ceiling by up to 8%
//    (fast to drop, slow to recover).
//  - Drive (owner's control, 0..+24 dB) is gain ahead of the amp: a triode stage (12AX7 half,
//    grid-current side harder than the cut-off side, so it adds a little 2nd harmonic) that
//    rounds the peaks progressively before the power stage gets them, then its coupling
//    capacitor (DC from the asymmetry). The output comes down by half the drive (in dB).
//  - the nonlinear part runs oversampled (4x at 44.1/48 kHz, 2x at 88.2/96 kHz): the harmonics
//    the clipping makes above the Nyquist frequency used to fold back into the audio band as
//    tones that are not harmonics of the notes (the "cracked" sound at high Drive).
// Calibrated so a small signal passes at unity gain and the ceiling equals that of the generic
// tanh it replaces (1/1.3), so registrations keep their level.

#include "Filters.h"
#include <cmath>
#include <vector>

namespace lowrey
{
// Chebyshev type I low-pass as a cascade of biquads (transposed direct form II), designed on
// the fly for any sample rate: the anti-imaging / anti-aliasing filter of the oversampler.
struct ChebyLP
{
    static constexpr int kOrder = 10, kSections = kOrder / 2;
    void design (double fc, double fs, double rippleDb)
    {
        const double pi = 3.14159265358979;
        const double eps = std::sqrt (std::pow (10.0, rippleDb / 10.0) - 1.0);
        const double mu = std::asinh (1.0 / eps) / kOrder;
        const double K = std::tan (pi * fc / fs);
        for (int k = 0; k < kSections; ++k)
        {
            const double th = pi * (2.0 * k + 1.0) / (2.0 * kOrder);
            const double re = -std::sinh (mu) * std::sin (th), im = std::cosh (mu) * std::cos (th);
            const double w2 = (re * re + im * im) * K * K, b = -2.0 * re * K;
            const double a0 = 1.0 + b + w2;
            auto& s = sec[k];
            s.b0 = (float) (w2 / a0); s.b1 = 2.0f * s.b0; s.b2 = s.b0;   // unity at DC per section
            s.a1 = (float) (2.0 * (w2 - 1.0) / a0); s.a2 = (float) ((1.0 - b + w2) / a0);
        }
        reset();
    }
    void reset() { for (auto& s : sec) s.z1 = s.z2 = 0.0f; }
    inline float process (float x) noexcept
    {
        for (auto& s : sec)
        {
            const float y = s.b0 * x + s.z1;
            s.z1 = s.b1 * x - s.a1 * y + s.z2;
            s.z2 = s.b2 * x - s.a2 * y;
            x = y;
        }
        return x;
    }
    struct Sec { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; } sec[kSections];
};

class PowerAmp
{
public:
    static constexpr double kCutoff    = 0.75;  // tube cut-off below the bias point, in units of the bias
    static constexpr double kGridKnee  = 0.3;   // grid current starts loading the driver here (1 = 0 V)
    static constexpr double kGridWidth = 0.7;   // ...and has clamped the grid by about knee + width
    static constexpr double kFeedback  = 10.0;  // loop gain A*beta*f'(0): ~21 dB of feedback (DSO Dwg. 7A)
    static constexpr float  kCeiling   = 1.0f / 1.3f;
    static constexpr float  kSag       = 0.08f;
    static constexpr float  kPreGain   = 0.8f;  // drive stage: where in its curve the plugin's 1.0 sits
    static constexpr float  kPreBias   = 0.1f;  // its asymmetry (grid-current side vs cut-off side)

    void prepare (double sr)
    {
        (void) shared();
        os = sr < 60000.0 ? 4 : (sr < 120000.0 ? 2 : 1);
        const double fs = sr * os;
        if (os > 1)
        {
            const double fc = std::fmin (0.45 * sr, 20000.0);
            up.design (fc, fs, 0.1);
            down.design (fc, fs, 0.1);
        }
        cSagDown = tauCoef (0.010, fs);
        cSagUp   = tauCoef (0.200, fs);
        coupling.setLP (8.0, fs);
        reset();
    }
    void reset() { sag = 0.0f; up.reset(); down.reset(); coupling.reset(); }

    // one sample through the drive stage and the amp, 'drive' as a gain (1 = 0 dB): input and
    // output in the plugin's own scale
    inline float process (float x, float drive = 1.0f) noexcept
    {
        const float gIn = drive * kPreGain;
        const float gOut = 1.0f / std::sqrt (drive);
        if (os == 1) return gOut * nonlinear (x * gIn);
        float y = 0.0f;
        for (int k = 0; k < os; ++k)
        {
            const float u = up.process (k == 0 ? x * (float) os : 0.0f);   // zero-stuffed, then filtered
            y = down.process (nonlinear (u * gIn));
        }
        return gOut * y;
    }

    // the static curve of the power stage alone (no drive stage, no sag), for tests
    float curve (float x) const noexcept
    {
        const Table& t0 = shared();
        const auto& table = t0.v;
        const float p = x * t0.scaleIn;
        const float a = std::abs (p);
        if (a >= t0.range) return std::copysign (table.back(), x);
        const float f = a * (float) (kTable - 1) / t0.range;
        const int i = (int) f;
        const float t = f - (float) i;
        const float v = table[(size_t) i] + (table[(size_t) i + 1] - table[(size_t) i]) * t;
        return std::copysign (v, x);
    }

    // the drive stage's curve (unity slope at rest, before its coupling capacitor), for tests
    static float preStage (float u) noexcept
    {
        return (std::tanh (u + kPreBias) - std::tanh (kPreBias)) / preSlope();
    }

private:
    static constexpr int kTable = 4096;

    static float preSlope() noexcept { const float t = std::tanh (kPreBias); return 1.0f - t * t; }

    // drive stage -> coupling capacitor -> power stage with sag (at the oversampled rate)
    inline float nonlinear (float u) noexcept
    {
        const float v = coupling.hp (preStage (u)) * (1.0f / kPreGain);   // back to the plugin's scale
        const float s = 1.0f - kSag * sag;
        const float y = s * curve (v / s);
        const float e = std::abs (y) * (1.0f / kCeiling);
        sag += (e - sag) * (e > sag ? cSagDown : cSagUp);
        return y;
    }

    // grid swing g -> output of the push-pull pair (open loop, raw units)
    static double grid (double g)
    {
        if (g <= kGridKnee) return g;
        return kGridKnee + kGridWidth * std::tanh ((g - kGridKnee) / kGridWidth);
    }
    static double tube (double g) { const double v = grid (g) + kCutoff; return v > 0.0 ? v * std::sqrt (v) : 0.0; }
    static double stage (double g) { return tube (g) - tube (-g); }

    struct Table { std::vector<float> v; float range = 1.0f, scaleIn = 1.0f; };

    // the same curve for every instance: built once (about 5 ms), on first use
    static const Table& shared()
    {
        static const Table t = build();
        return t;
    }

    static Table build()
    {
        Table out;
        auto& table = out.v;
        float& range = out.range;
        const double slope = 3.0 * std::sqrt (kCutoff);        // stage'(0)
        const double A = kFeedback / slope;                    // with beta = 1
        const double yMax = stage (50.0);
        // closed loop: y = stage (A (x - y)); y rises with x, find it by bisection
        auto solve = [&] (double x)
        {
            double lo = 0.0, hi = yMax;
            for (int it = 0; it < 60; ++it)
            {
                const double m = 0.5 * (lo + hi);
                if (m - stage (A * (x - m)) < 0.0) lo = m; else hi = m;
            }
            return 0.5 * (lo + hi);
        };
        const double gain0 = A * slope / (1.0 + A * slope);    // closed-loop small-signal gain
        const double xClip = yMax / gain0;
        const double K = kCeiling / yMax;                      // output scale: the ceiling
        range = (float) (8.0 * xClip);
        table.assign (kTable, 0.0f);
        for (int i = 0; i < kTable; ++i)
            table[(size_t) i] = (float) (K * solve ((double) range * i / (kTable - 1)));
        out.scaleIn = (float) (1.0 / (K * gain0));             // unity gain for small signals
        return out;
    }

    int os = 1;
    ChebyLP up, down;
    OnePole coupling;
    float sag = 0.0f, cSagDown = 1.0f, cSagUp = 1.0f;
};
} // namespace lowrey
