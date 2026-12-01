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

// Coefficient for a one-pole smoother with time constant tau (seconds).
inline float tauCoef (double tauSeconds, double sr)
{
    if (tauSeconds <= 0.0) return 1.0f;
    return (float) (1.0 - std::exp (-1.0 / (tauSeconds * sr)));
}
} // namespace lowrey
