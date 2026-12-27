#pragma once
// The few filters the tube stages need, kept here so Source/tube/ depends on nothing else in the
// plugin (like Source/leslie/). Same code as the organ's dsp/Filters.h.
#include <cmath>
#include "../AtRest.h"

namespace lowrey::tube
{
struct OnePole
{
    void setLP (double fc, double sr) { a = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * fc / sr)); }
    void reset() { z = 0.0f; }
    inline float lp (float x) noexcept { z = atRest (z + a * (x - z)); return z; }
    inline float hp (float x) noexcept { return x - lp (x); }
    float a = 0, z = 0;
};

// Coefficient for a one-pole smoother with time constant tau (seconds).
inline float tauCoef (double tauSeconds, double sr)
{
    if (tauSeconds <= 0.0) return 1.0f;
    return (float) (1.0 - std::exp (-1.0 / (tauSeconds * sr)));
}
} // namespace lowrey::tube
