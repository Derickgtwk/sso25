#pragma once
#include <cmath>
#include "../AtRest.h"

namespace lowrey
{
// Trapezoidal state-variable filter (Cytomic / Simper), the only one of the organ engine. In float (SVF) for the
// fixed voicing filters of the quality control chassis: their cut-offs never move, a tab only decides which filter
// a collector feeds, exactly like the triode filters of the organ. In double (SVFd) for the filters that move while
// they ring (the Choir's formants, the synthesizer's).
template <typename T>
struct StateVariable
{
    void set (double fc, double q, double sr) noexcept { setDamping (fc, 1.0 / q, sr); }
    void setDamping (double fc, double k, double sr) noexcept   // k = 1 / Q
    {
        const double g = std::tan (3.141592653589793 * std::fmin (fc, sr * 0.45) / sr);
        a1 = (T) (1.0 / (1.0 + g * (g + k)));
        a2 = (T) (g * a1);
        a3 = (T) (g * a2);
    }
    void reset() noexcept { ic1 = ic2 = T (0); }

    struct Out { T band, low; };
    inline Out step (T v0) noexcept
    {
        const T v3 = v0 - ic2;
        const T v1 = a1 * ic1 + a2 * v3;
        const T v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = T (2) * v1 - ic1;
        ic2 = T (2) * v2 - ic2;
        atRest (ic1, ic2);
        return { v1, v2 };
    }
    inline T lp (T x) noexcept { return step (x).low; }
    inline T bp (T x) noexcept { return step (x).band; }

    T a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
};
using SVF = StateVariable<float>;
using SVFd = StateVariable<double>;

struct OnePole
{
    void setLP (double fc, double sr) { a = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * fc / sr)); }
    void reset() { z = 0.0f; }
    inline float lp (float x) noexcept { z = atRest (z + a * (x - z)); return z; }
    inline float hp (float x) noexcept { return x - lp (x); }
    float a = 0, z = 0;
};

// A biquad in double precision (low poles at 48 kHz and up), shared by the GAK and Freeman circuits.
// setAnalog: from s-domain coefficients B2 s^2 + B1 s + B0 over A2 s^2 + A1 s + A0, by the bilinear
// transform; it keeps the state, so a moving filter (the Wow Wow) can be retuned while it rings.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setAnalog (double B2, double B1, double B0, double A2, double A1, double A0, double fs) noexcept
    {
        const double K = 2.0 * fs, K2 = K * K;
        const double d = A2 * K2 + A1 * K + A0;
        if (A2 == 0.0 && B2 == 0.0)   // first order: as a second-order one it would keep a pole at Nyquist, cancelled but never at rest
        {
            b0 = (B1 * K + B0) / d; b1 = (B0 - B1 * K) / d; a1 = (A0 - A1 * K) / d;
            b2 = a2 = 0.0;
            return;
        }
        b0 = (B2 * K2 + B1 * K + B0) / d;
        b1 = (2.0 * B0 - 2.0 * B2 * K2) / d;
        b2 = (B2 * K2 - B1 * K + B0) / d;
        a1 = (2.0 * A0 - 2.0 * A2 * K2) / d;
        a2 = (A2 * K2 - A1 * K + A0) / d;
    }
    // RBJ shelves (Q = 0.707)
    void setLowShelf (double f, double dB, double fs) noexcept  { shelf (f, dB, fs, false); }
    void setHighShelf (double f, double dB, double fs) noexcept { shelf (f, dB, fs, true); }
    void shelf (double f, double dB, double fs, bool high) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 6.283185307179586 * f / fs;
        const double cw = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0);
        const double sA = 2.0 * std::sqrt (A) * al, s = high ? -1.0 : 1.0;
        const double B0 = A * ((A + 1) - s * (A - 1) * cw + sA);
        const double B1 = s * 2 * A * ((A - 1) - s * (A + 1) * cw);
        const double B2 = A * ((A + 1) - s * (A - 1) * cw - sA);
        const double A0 = (A + 1) + s * (A - 1) * cw + sA;
        const double A1 = -s * 2 * ((A - 1) + s * (A + 1) * cw);
        const double A2 = (A + 1) + s * (A - 1) * cw - sA;
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        atRest (z1, z2);
        return y;
    }
    bool silent() const noexcept { return std::fabs (z1) + std::fabs (z2) < 1.0e-9; }
    void reset() noexcept { z1 = z2 = 0.0; }
};

// One-pole step coefficient (double) for a time constant tau (seconds) at sample rate sr.
inline double timeCoef (double tau, double sr) noexcept { return 1.0 - std::exp (-1.0 / (tau * sr)); }

// Coefficient for a one-pole smoother with time constant tau (seconds).
inline float tauCoef (double tauSeconds, double sr)
{
    if (tauSeconds <= 0.0) return 1.0f;
    return (float) (1.0 - std::exp (-1.0 / (tauSeconds * sr)));
}
} // namespace lowrey
