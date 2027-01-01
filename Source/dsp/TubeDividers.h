#pragma once
// The Lincolnwood's tube dividers from their circuit (owner, 2027-01-01): what both manuals play. They replaced the waves of ToneGenerator.h that
// were fitted to scope captures of a Heritage; the pedals still have those.
//
// Each divider is a triode and a multi-plate tetrode wired as a flip-flop: the triode and the tetrode's screen grid hold each other, and
// the tetrode's plates only listen in. So it has several outputs, and they do not sound alike:
//  - the upper manual's 8' and 2': a plate, behind a neon. It falls at once and rises through 3.3M and 4.7M with the stray capacitance
//    across them, in the same time at any pitch: a low tone is almost a perfect square. Its supply, the key's firing pac (270K, .01),
//    sags a little while the plate draws current;
//  - the upper manual's 4': a plate with a capacitor of its own in the firing pac: 30 pF on the 1st divider, 60 on the 2nd, 120 below.
//    On a 6FH8 it is plate 3 (pin 1), which takes 2 % of the current: it can only move the capacitor as slowly down as up, and the tone
//    is mellow. On a 6X8 it is the main plate: down at once, up slowly, with even harmonics;
//  - the contacts: the screen grid through .01, for the upper 16' and mutations and the whole lower manual. It carries the flip-flop's own
//    capacitors, so it rises slowly, and the .01 lets both halves sag: rounder, with more even harmonics.
//
// Tubes (SSO/25 Dwg. 2A to 2C): 6FH8 in the 1st and 2nd dividers, and in the 3rd of C to E; 6X8 below.
// Values: those drawings, and Dwg. 8 of the older Lincolnwood SS-25, which draws the inside of the divider networks (P-8647). Simulated in
// ngspice with the tubes' curves from their data sheets (RCA 6FH8; GE, RCA and Tung-Sol 6X8). Estimates: the
// oscillator's drive, the strays (12 pF on a plate), which plate of a pair feeds the 8' and which the 2' (taken as the main one).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace lowrey::tubes
{
// The flip-flop's capacitors differ by network. The screen grid after each switch, in units of half its swing from its resting level:
// how far off it starts and the time it takes (seconds), in its low half and in its high half.
struct Network { double lowFrom, lowTau, highFrom, highTau; };
inline constexpr Network kP8647_A1 { 0.0,   100.0e-6, -1.520, 138.4e-6 };   // 1000 pF, driven by the oscillator through 1500
inline constexpr Network kP8647_1 { -0.014, 340.2e-6, -1.331,  75.9e-6 };   //  470 pF
inline constexpr Network kP8647_2 { -0.011, 316.9e-6, -1.346, 108.3e-6 };   // 1000 pF
inline constexpr Network kP8647_3 { -0.124,   3.0e-3, -1.355, 226.5e-6 };   // 2200 pF
inline constexpr double kContactTau = 10.7e-3;   // the .01 into the keys' isolation resistors
inline constexpr double kPlateTau = 21.7e-6, kPacTau = 2.7e-3, kPacSag = 0.098;
// The 4' plates: the 6X8's (120 pF) as the others but slower; the 6FH8's by divider, the time down and the time up.
inline constexpr double kFourFootTau = 251.0e-6, kFourFootSag = 0.12;
inline constexpr double kWeakPlate[3][2] = { { 126.0e-6, 73.0e-6 }, { 147.0e-6, 130.0e-6 }, { 269.0e-6, 238.0e-6 } };

// The network of divider n: every 1st has the -A1, F to A# have one tube less than C to E and go through the -1; B goes as C to E.
constexpr const Network& networkOf (int family, int n) noexcept
{
    const bool fToASharp = family >= 5 && family <= 10;
    if (n == 1) return kP8647_A1;
    return fToASharp ? (n == 2 ? kP8647_1 : n == 3 ? kP8647_2 : kP8647_3) : (n == 2 ? kP8647_2 : kP8647_3);
}

// exp (-x) for x from 0 up, within 3e-6 of it: a power of two and a short series, without a branch, so that a loop of them can go four at a
// time. Past 40 it stays at exp (-40), which is nothing. Every tone asks for two a sample. The limit is a step of its own, because a
// compiler (GCC) makes a branch of it inside the series and then does one at a time.
inline float decayEnd (float x) noexcept { return x < 40.0f ? x : 40.0f; }
inline float decayTo (float x) noexcept   // x: 0 to 40
{
    const float y = x * 1.44269504f;
    const int32_t whole = (int32_t) y;
    const float z = (0.5f - (y - (float) whole)) * 0.693147181f;   // -0.35 to 0.35
    const float series = 1.0f + z * (1.0f + z * (1.0f / 2 + z * (1.0f / 6 + z * (1.0f / 24 + z * (1.0f / 120)))));
    const int32_t bits = (127 - whole) * (1 << 23);
    float power;
    std::memcpy (&power, &bits, sizeof (power));
    return series * 0.707106781f * power;
}
inline float decay (float x) noexcept { return decayTo (decayEnd (x)); }

// One cycle: low from phase 0, high from 0.5, each half a level and two exponentials; zero mean. The times are parts of the cycle at the
// tone's written pitch, so vibrato and glide keep the shape. jump and corner: the steps in level and in slope at 0 and at 0.5.
struct Wave
{
    struct Half
    {
        double level = 0.0, a = 0.0, ra = 1.0, b = 0.0, rb = 1.0;   // level + a exp (-ra t) + b exp (-rb t)
        double at (double t) const noexcept { return level + gone (a, ra * t) + gone (b, rb * t); }
        static double gone (double from, double times) noexcept { return from == 0.0 || times > 30.0 ? 0.0 : from * std::exp (-times); }   // past 30 times it is nothing
        double slope (double t) const noexcept { return -a * ra * std::exp (-ra * t) - b * rb * std::exp (-rb * t); }
        double mean() const noexcept { return 0.5 * level + a / ra * (1.0 - std::exp (-0.5 * ra)) + b / rb * (1.0 - std::exp (-0.5 * rb)); }
        void scale (double g) noexcept { level *= g; a *= g; b *= g; }
    };
    Half half[2];
    double jump[2] {}, corner[2] {};

    double at (double ph) const noexcept { return ph < 0.5 ? half[0].at (ph) : half[1].at (ph - 0.5); }

    // zero mean, the level asked for, and what the band-limiting needs
    void finish (double rms) noexcept
    {
        const double mean = half[0].mean() + half[1].mean();
        for (auto& h : half) h.level -= mean;
        double power = 0.0;
        constexpr int kSteps = 1024;
        for (int i = 0; i < kSteps; ++i) { const double v = at ((i + 0.5) / kSteps); power += v * v; }
        for (auto& h : half) h.scale (rms / std::sqrt (power / kSteps));
        for (int i = 0; i < 2; ++i)
        {
            jump[i]   = half[i].at (0.0) - half[1 - i].at (0.5);
            corner[i] = half[i].slope (0.0) - half[1 - i].slope (0.5);
        }
    }
};

// A plate that falls at once, for the lamps. hz: the tone's.
inline Wave lampWave (double hz, double rms, double riseTau = kPlateTau, double pacSag = kPacSag) noexcept
{
    Wave w;
    const double rise = 1.0 / (riseTau * hz), pac = 1.0 / (kPacTau * hz);
    const double sag = pacSag / (1.0 + std::exp (-0.5 * pac));   // it recovers while the plate is up and sags while it is down
    w.half[0].level = -1.0;
    w.half[1] = { 1.0, -(2.0 - sag), rise, -sag, pac };
    w.finish (rms);
    return w;
}

// The 4' lamps' tone, of divider n of a family.
inline Wave fourFootWave (int family, int n, double hz, double rms) noexcept
{
    const bool is6X8 = n >= (family <= 4 ? 4 : 3);
    if (is6X8) return lampWave (hz, rms, kFourFootTau, kFourFootSag);
    Wave w;
    const double fall = 1.0 / (kWeakPlate[n - 1][0] * hz), rise = 1.0 / (kWeakPlate[n - 1][1] * hz);
    const double eFall = std::exp (-0.5 * fall), eRise = std::exp (-0.5 * rise);   // each half starts where the other one ended
    w.half[0] = { -1.0, 2.0 * (1.0 - eRise) / (1.0 - eRise * eFall), fall };
    w.half[1] = { 1.0, -2.0 * (1.0 - eFall) / (1.0 - eRise * eFall), rise };
    w.finish (rms);
    return w;
}

// The screen grid's tone, for the contacts: the network's, through the .01.
inline Wave contactWave (const Network& n, double hz, double rms) noexcept
{
    Wave w;
    const double rLow = 1.0 / (n.lowTau * hz), rHigh = 1.0 / (n.highTau * hz), rOut = 1.0 / (kContactTau * hz);
    const double eLow = std::exp (-0.5 * rLow), eHigh = std::exp (-0.5 * rHigh), eOut = std::exp (-0.5 * rOut);
    // behind the coupling the levels are gone: each half is its own exponential, a little larger, and one that dies with the coupling's
    // time, by as much as makes the steps at 0 and at 0.5 those of the screen grid
    const double low = n.lowFrom * rLow / (rLow - rOut), high = n.highFrom * rHigh / (rHigh - rOut);
    const double down = (-1.0 + n.lowFrom) - (1.0 + n.highFrom * eHigh), up = (1.0 + n.highFrom) - (-1.0 + n.lowFrom * eLow);
    const double p = down + high * eHigh - low, q = up + low * eLow - high;   // kLow - eOut kHigh = p, kHigh - eOut kLow = q
    const double kLow = (p + eOut * q) / (1.0 - eOut * eOut), kHigh = (q + eOut * p) / (1.0 - eOut * eOut);
    w.half[0] = { 0.0, low,  rLow,  kLow,  rOut };
    w.half[1] = { 0.0, high, rHigh, kHigh, rOut };
    w.finish (rms);
    return w;
}
} // namespace lowrey::tubes
