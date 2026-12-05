#pragma once
// Filters of the Leslie engine. Its own copies on purpose: the Leslie engine depends on nothing of
// the organ's DSP (Source/dsp), so either can change without touching the other.

#include <cmath>

namespace lowrey::leslie
{
// RBJ biquad (direct form I), for the speaker curves and the crossover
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

struct OnePole
{
    void setLP (double fc, double sr) { a = coef (fc, sr); }
    void reset() { z = 0.0f; }
    inline float lp (float x) noexcept { z += a * (x - z); return z; }
    static float coef (double fc, double sr) { return (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * fc / sr)); }
    float a = 1, z = 0;
};

// one-pole smoother with time constant tau (seconds)
inline float tauCoef (double tauSeconds, double sr)
{
    return tauSeconds <= 0.0 ? 1.0f : (float) (1.0 - std::exp (-1.0 / (tauSeconds * sr)));
}
} // namespace lowrey::leslie
