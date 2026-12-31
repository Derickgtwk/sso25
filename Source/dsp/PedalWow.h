#pragma once
// The Wow Wow of the Lowrey H25R Theater Console (service manual, Dwg. 9; owner, 2026-12-30), played with the foot. Not the
// GAK25H's, which is a voice of its own with an envelope (WowWow.h): this one filters the tabs that are already sounding.
#include <algorithm>
#include <cmath>
#include "Filters.h"

namespace lowrey
{

// Q86 with a 500 mH coil and .012 MFD in its feedback: the well known wah circuit. Q87 returns part of the output to the far end
// of the capacitor, which makes it look up to (1 + k * gain) times as large; the part, k, is what 68K and the photocell P5
// leave, and the foot lights P5: more light, less of it, a higher peak.
//  - On the H25R the same pedal did this instead of the volume, which a control on the console then set; here it has a shoe of its own.
//  - It stood on the Main channel; the bass had an amplifier of its own. Here: on both manuals, not on the pedals.
// Printed: all the parts. Not printed: the photocell's range (the peak goes from 330 to 1900 Hz, in even steps of pitch), its
// speed (20 ms) and the transistor (its gain of 59 follows from the resistors, for a usual one). kGain makes up for
// what the filter takes away, as that volume control did.
class PedalWow
{
public:
    static constexpr int kLines = 4;              // each manual's sound, and the flutes' part of it

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        cFoot = timeCoef (0.02, sr);
        cMix = tauCoef (0.004, sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : state) s = {};
        foot = footTarget;
        mix = target;
        tuned = -1.0;
        countdown = 0;
    }

    void set (bool on, float pedal) noexcept
    {
        target = on ? 1.0f : 0.0f;
        footTarget = std::clamp ((double) pedal, 0.0, 1.0);
        if (! active()) return;
        if (idle) { reset(); mix = 0.0f; idle = false; }
    }

    bool active() const noexcept { return target != 0.0f || mix != 0.0f; }

    // Once a sample, before the lines
    void tick() noexcept
    {
        mix += (target - mix) * cMix;
        if (std::fabs (mix - target) < 1.0e-5f) mix = target;
        if (! active()) { idle = true; return; }
        foot += (footTarget - foot) * cFoot;
        if (std::fabs (foot - footTarget) < 1.0e-7) foot = footTarget;
        if (--countdown <= 0)
        {
            countdown = kEvery;
            if (foot != tuned) tune (foot);
        }
    }

    float process (int line, float x) noexcept
    {
        // trapezoidal: the state in the middle of the step solves (1 - h/2 M) mid = state + h/2 B x
        auto& s = state[line];
        const double z0 = s.v[0] + in0 * x, z1 = s.v[1] + in1 * x, z2 = s.v[2] + in2 * x;
        double mid[3];
        for (int i = 0; i < 3; ++i) mid[i] = inv[i][0] * z0 + inv[i][1] * z1 + inv[i][2] * z2;
        for (int i = 0; i < 3; ++i) s.v[i] = atRest (2.0 * mid[i] - s.v[i]);
        const double base = (((double) x - mid[0]) / kRin + mid[2] / kRtank) / sum;
        return x + mix * ((float) (kGain * kAmp * base) - x);
    }

    static double peakHz (double foot) noexcept { return kLowHz * std::pow (kHighHz / kLowHz, foot); }

private:
    struct State { double v[3] {}; };             // the input capacitor's voltage, the coil's current, the .012's voltage

    void tune (double f) noexcept
    {
        tuned = f;
        const double w = 6.283185307179586 * peakHz (f);
        const double k = std::clamp ((1.0 / (kCoil * w * w) / kCap - 1.0) / kAmp, 0.0, 0.89);
        sum = 1.0 / kRin + 1.0 / kRbase + 1.0 / kRtank + k * kAmp / kRtank;
        // base = ((x - v0) / Rin + v2 / Rtank) / sum;  tank = v2 - k A base
        const double b0 = -1.0 / (kRin * sum), b2 = 1.0 / (kRtank * sum), bx = 1.0 / (kRin * sum), ka = k * kAmp;
        const double h = 0.5 / sr;
        // d v0 = (x - v0 - base) / (Rin Cin);  d v1 = (tank - Rcoil v1) / L;  d v2 = ((base - tank) / Rtank - v1 - tank / Rdamp) / C
        const double c0 = h / (kRin * kCin), c1 = h / kCoil, c2 = h / kCap, y = 1.0 / kRtank + 1.0 / kRdamp;
        const double m[3][3] = { { 1.0 + c0 * (1.0 + b0), 0.0, c0 * b2 },
                                 { c1 * ka * b0, 1.0 + c1 * kRcoil, -c1 * (1.0 - ka * b2) },
                                 { -c2 * b0 * (1.0 / kRtank + ka * y), c2, 1.0 - c2 * (b2 / kRtank - y * (1.0 - ka * b2)) } };
        in0 = c0 * (1.0 - bx);
        in1 = -c1 * ka * bx;
        in2 = c2 * bx * (1.0 / kRtank + ka * y);
        const double d = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
            {
                const int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, e = (i + 2) % 3;
                inv[i][j] = (m[a][c] * m[b][e] - m[a][e] * m[b][c]) / d;
            }
    }

    static constexpr double kRin = 120.0e3, kCin = 0.047e-6, kRtank = 680.0, kRdamp = 47.0e3, kCoil = 0.5, kRcoil = 70.0, kCap = 0.012e-6;
    static constexpr double kAmp = 59.0, kRbase = 29.0e3;
    static constexpr double kLowHz = 330.0, kHighHz = 1900.0;
    static constexpr double kGain = 0.43;
    static constexpr int kEvery = 8;              // samples between two tunings while the foot moves

    double sr = 48000.0, cFoot = 0.001, foot = 0.0, footTarget = 0.0, tuned = -1.0;
    float cMix = 0.005f, mix = 0.0f, target = 0.0f;
    bool idle = true;
    int countdown = 0;
    double inv[3][3] {}, in0 = 0.0, in1 = 0.0, in2 = 0.0, sum = 1.0;
    State state[kLines];
};
} // namespace lowrey
