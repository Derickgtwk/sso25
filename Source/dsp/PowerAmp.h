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
//  - the driver cannot take a grid above 0 V (grid current): g is held softly below 1. That is
//    where the amp clips.
//  - negative feedback: about 20 dB around the whole amp. The amount is not printed; it is worked
//    out from the Heritage (DSO) Dwg. 7A: 18K (with 82 pF) from the secondary straight into the
//    unbypassed cathode of the 12AX7 voltage amplifier (220K plate load, no other cathode resistor),
//    cathodyne, 7591 driven to full power with about its bias: loop gain about 10. (12 dB, my
//    guess, until 2026-12-06.) It straightens the curve until close to clipping, then the
//    knee is short: clean, then flat. Solved exactly into a table (the loop has no memory).
//  - supply sag: hard playing pulls the doubler's B+ down, which lowers the ceiling by up to 8%
//    (fast to drop, slow to recover).
// Calibrated so a small signal passes at unity gain and the ceiling equals that of the generic
// tanh it replaces (1/1.3), so registrations keep their level.

#include "Filters.h"
#include <cmath>
#include <vector>

namespace lowrey
{
class PowerAmp
{
public:
    static constexpr double kCutoff   = 0.75;  // tube cut-off below the bias point, in units of the bias
    static constexpr double kGridKnee = 0.8;   // the grid starts drawing current here (1 = 0 V)
    static constexpr double kFeedback = 10.0;  // loop gain A*beta*f'(0): ~21 dB of feedback (DSO Dwg. 7A)
    static constexpr float  kCeiling  = 1.0f / 1.3f;
    static constexpr float  kSag      = 0.08f;

    void prepare (double sr)
    {
        (void) shared();
        cSagDown = tauCoef (0.010, sr);
        cSagUp   = tauCoef (0.200, sr);
        reset();
    }
    void reset() { sag = 0.0f; }

    // one sample through the amp (input and output in the plugin's own scale)
    inline float process (float x) noexcept
    {
        const float s = 1.0f - kSag * sag;
        const float y = s * curve (x / s);
        const float e = std::abs (y) * (1.0f / kCeiling);
        sag += (e - sag) * (e > sag ? cSagDown : cSagUp);
        return y;
    }

    // the static curve (no sag), for tests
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

private:
    static constexpr int kTable = 4096;

    // grid swing g -> output of the push-pull pair (open loop, raw units)
    static double grid (double g)
    {
        if (g <= kGridKnee) return g;
        const double k = 1.0 - kGridKnee;
        return kGridKnee + k * std::tanh ((g - kGridKnee) / k);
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

    float sag = 0.0f, cSagDown = 1.0f, cSagUp = 1.0f;
};
} // namespace lowrey
