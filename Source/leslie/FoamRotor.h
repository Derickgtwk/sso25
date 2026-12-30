#pragma once
// The foam rotor of the 10L-2S and the 17L-2S, computed from its shape (owner, 2026-12-30: "take the Leslie 16's data for the
// 10", and look up the drum's material and mass besides its geometry"). A still speaker fires along the axis into a drum of
// moulded polystyrene; a curved channel turns the sound out through a mouth in the drum's side.
//
// Where the numbers come from:
//  - the Leslie 16 / Fender Vibratone, the same kind of rotor with a 10" speaker: a 15" drum;
//  - US patent 3,315,760 (Electro Music, 1967), drawn "in true scale": the mouth 0.466 of the diameter wide, the drum 0.44 of
//    it tall, the channel's section about 0.4 of it tall, about 0.65 of it from the speaker to the mouth and about 0.2 of it
//    of solid foam behind; "molded expanded polystyrene"; a conical deflector on the axis that spreads the treble, so
//    the mouth sends its sound out in a round front, not in a flat one;
//  - moulded polystyrene is sold at 16 to 32 kg/m3: 22 here. Its cells are closed: it reflects sound and hardly soaks it up. Its
//    mass (about 0.25 kg for the 15" drum) decides how little goes through it, not how fast it starts: that is the label's;
//  - estimated: the 8" unit's drum, 12" (the 15" in the speakers' proportion), the cones' moving masses, the
//    channel's losses. No measurement of such a drum was found.
//
// Two parts. The channel, a pipe between the cone and the mouth that loads the cone and resonates near 400 Hz, never
// changes with the angle: it is folded into the cone's impulse response once (inChannel). What the turn does is the sum of
// Rotosonic.h, with this drum's size and mouth.

#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace lowrey::leslie
{
struct FoamRotor
{
    double diameter;            // m, the drum
    double cone, mass, fs, q;   // the speaker: area m2, moving mass kg, resonance Hz, total Q (Jensen's published fs and Qts)

    static constexpr double kPi = 3.14159265358979323846, kSound = 343.0;
    static constexpr double kImpedance = 415.0;   // rho c of air
    static constexpr double kFoam = 22.0;         // kg/m3
    static constexpr double kLoss = 0.12;         // nepers from the cone to the mouth: the gap at the speaker, the foam (estimate)

    static constexpr FoamRotor eight() { return { 12.0 * 0.0254, 0.0214, 0.010, 125.0, 1.86 }; }    // 10L-2S: as the C8R
    static constexpr FoamRotor ten()   { return { 15.0 * 0.0254, 0.0330, 0.017, 96.6, 1.47 }; }     // 17L-2S: as the C10R

    constexpr double radius() const { return 0.5 * diameter; }
    constexpr double mouth() const  { return 0.466 * diameter; }
    constexpr double wall() const   { return kFoam * 0.2 * diameter; }   // kg/m2 behind the channel

    // the mouth's volume velocity over that of the same cone in the open, the channel's pure delay taken out
    std::complex<double> channel (double hz) const
    {
        const double section = mouth() * 0.4 * diameter, x = 2.0 * kPi * hz / kSound * std::sqrt (section / kPi);
        // the air outside, as a mouth of that area sees it: the usual circuit of a piston in a wall (Beranek, "Acoustics"), a mass
        // beside 1 + (0.441 || 5.94 a^3), which keeps the response causal
        const std::complex<double> i (0.0, 1.0), rest = 1.0 + 0.441 / (1.0 + i * (0.441 * 5.94 / kPi) * x), moved = i * (8.0 / (3.0 * kPi)) * x;
        const auto z = moved * rest / (moved + rest);
        const auto there = std::polar (std::exp (-2.0 * kLoss), -4.0 * kPi * hz / kSound * 0.65 * diameter);   // to the mouth and back
        // the cone is no perfect piston: the air in the channel pushes back
        const double w = 2.0 * kPi * hz;
        const std::complex<double> own (2.0 * kPi * fs * mass / q, w * mass * (1.0 - fs * fs / (hz * hz)));
        const auto back = (z - 1.0) / (z + 1.0) * there;
        const auto air = kImpedance / section * cone * cone * (1.0 + back) / (1.0 - back);
        return 2.0 / ((1.0 + z) + (1.0 - z) * there) * own / (own + air);
    }

    // a cone's impulse response heard through the channel (allocates)
    std::vector<float> inChannel (const float* ir, int length, double rate) const
    {
        constexpr int period = 4096, taps = 1024, fade = 256;
        std::vector<double> wave ((size_t) period), pipe ((size_t) taps, 0.0);
        for (int i = 0; i < period; ++i) wave[(size_t) i] = std::cos (2.0 * kPi * i / period);
        for (auto& v : pipe) v = 1.0 / period;   // the constant term: far under its resonance the cone does not feel the channel
        for (int b = 1; b <= period / 2; ++b)
        {
            const auto h = channel (b * rate / period);
            const double re = h.real() * (b == period / 2 ? 1.0 : 2.0) / period, im = b == period / 2 ? 0.0 : h.imag() * 2.0 / period;
            for (int n = 0; n < taps; ++n)
            {
                const int at = (int) ((int64_t) b * n % period);
                pipe[(size_t) n] += re * wave[(size_t) at] - im * wave[(size_t) ((at + 3 * period / 4) % period)];
            }
        }
        for (int n = taps - fade; n < taps; ++n) pipe[(size_t) n] *= 0.5 + 0.5 * std::cos (kPi * (n - (taps - fade)) / fade);
        std::vector<double> sum ((size_t) (length + taps - 1), 0.0);
        for (int i = 0; i < length; ++i) for (int n = 0; n < taps; ++n) sum[(size_t) (i + n)] += (double) ir[i] * pipe[(size_t) n];
        return std::vector<float> (sum.begin(), sum.end());
    }
};
} // namespace lowrey::leslie
