#pragma once
#include <cmath>

namespace lowrey
{
// Trapezoidal state-variable filter (Cytomic / Simper). Used for the fixed voicing filters
// of the quality control chassis. Cut-offs never move: a tab only decides which filter a
// collector feeds, exactly like the triode filters of the organ.
struct SVF
{
    void set (double fc, double q, double sr)
    {
        const double g = std::tan (3.14159265358979 * std::fmin (fc, sr * 0.45) / sr);
        const double k = 1.0 / q;
        a1 = (float) (1.0 / (1.0 + g * (g + k)));
        a2 = (float) (g * a1);
        a3 = (float) (g * a2);
    }
    void reset() { ic1 = ic2 = 0.0f; }

    inline float lp (float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return v2;
    }

    inline float bp (float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return v1;
    }

    float a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
};

struct OnePole
{
    void setLP (double fc, double sr) { a = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * fc / sr)); }
    void reset() { z = 0.0f; }
    inline float lp (float x) noexcept { z += a * (x - z); return z; }
    inline float hp (float x) noexcept { return x - lp (x); }
    float a = 0, z = 0;
};

// An SVF low-pass (Q q1), or a cascade of two (Q q1 and q2; q2 <= 0 means one stage), with
// its poles at f0 is 3 dB down at f0 * lowpassCornerRatio (q1, q2). One Q 0.5 stage (two real
// poles) gives 0.644, two give 0.435: a filter meant to be 3 dB down at fc needs its poles at
// fc / ratio.
inline double lowpassCornerRatio (double q1, double q2 = 0.0)
{
    auto mag2 = [] (double w, double q) { const double a = 1.0 - w * w, b = w / q; return 1.0 / (a * a + b * b); };
    double lo = 0.01, hi = 1.0;
    for (int i = 0; i < 60; ++i)
    {
        const double w = 0.5 * (lo + hi);
        (mag2 (w, q1) * (q2 > 0.0 ? mag2 (w, q2) : 1.0) > 0.5 ? lo : hi) = w;
    }
    return 0.5 * (lo + hi);
}

// Coefficient for a one-pole smoother with time constant tau (seconds).
inline float tauCoef (double tauSeconds, double sr)
{
    if (tauSeconds <= 0.0) return 1.0f;
    return (float) (1.0 - std::exp (-1.0 / (tauSeconds * sr)));
}
} // namespace lowrey
