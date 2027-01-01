#pragma once
// The Lincolnwood's tube dividers from their circuit (owner, 2027-01-01): an option, beside the waves of ToneGenerator.h that were
// fitted to scope captures of a Heritage.
//
// Each divider is a triode and a multi-plate tetrode wired as a flip-flop: the triode and the tetrode's screen grid hold each other, and
// the tetrode's plates only listen in. So it has two outputs, and they do not sound alike:
//  - the lamps: the plates, behind the neons of the upper manual's 8', 4' and 2'. A plate falls at once and rises through 3.3M and
//    4.7M with the stray capacitance across them, in the same time at any pitch: a low tone is almost a perfect square. Its supply, the
//    key's firing pac (270K, .01), sags a little while the plate draws current;
//  - the contacts: the screen grid through .01, for the upper 16' and mutations and the whole lower manual. It carries the flip-flop's own
//    capacitors, so it rises slowly, its low half creeps up, and the .01 lets both sag: rounder, with more even harmonics.
//
// Values: SSO/25 service manual Dwg. 2A to 2C, and Dwg. 8 of the older Lincolnwood SS-25, which draws the inside of the divider networks
// (P-8647). Simulated in ngspice; the tubes' curves, the oscillator's drive and the strays are estimates. The constants below are
// fitted to those runs: harmonics 2 to 8 within 1 dB for the networks -2 and -3, within 3 dB for the -1.
//
// The contact of each 1st divider keeps the Heritage's wave: there the simulation leans on the oscillator's drive, and missed the capture.
#include <algorithm>
#include <cmath>

namespace lowrey::tubes
{
// The flip-flop's capacitors differ by network. The screen grid after each switch, in units of half its swing from its resting level:
// how far off it starts and the time it takes (seconds), in its low half and in its high half.
struct Network { double lowFrom, lowTau, highFrom, highTau; };
inline constexpr Network kP8647_1 { -0.264, 134.6e-6, -1.433,  78.2e-6 };   //  470 pF
inline constexpr Network kP8647_2 { -0.291, 136.6e-6, -1.476, 106.7e-6 };   // 1000 pF
inline constexpr Network kP8647_3 { -0.302, 279.7e-6, -1.460, 213.5e-6 };   // 2200 pF
inline constexpr double kContactTau = 10.7e-3;   // the .01 into the keys' isolation resistors
inline constexpr double kPlateTau = 24.0e-6, kPacTau = 2.7e-3, kPacSag = 0.07;

// The network of divider n (2 and up; every 1st has the -A1): F to A# have one tube less than C to E and go through the -1; B goes as C to E.
constexpr const Network& networkOf (int family, int n) noexcept
{
    const bool fToASharp = family >= 5 && family <= 10;
    return fToASharp ? (n == 2 ? kP8647_1 : n == 3 ? kP8647_2 : kP8647_3) : (n == 2 ? kP8647_2 : kP8647_3);
}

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

// The plate's tone, for the lamps. hz: the tone's.
inline Wave lampWave (double hz, double rms) noexcept
{
    Wave w;
    const double rise = 1.0 / (kPlateTau * hz), pac = 1.0 / (kPacTau * hz);
    const double sag = kPacSag / (1.0 + std::exp (-0.5 * pac));   // it recovers while the plate is up and sags while it is down
    w.half[0].level = -1.0;
    w.half[1] = { 1.0, -(2.0 - sag), rise, -sag, pac };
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
