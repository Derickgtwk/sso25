#pragma once
// The MX-1's electronic rotor for the flutes: its two-channel chorus (service manual Dwg. 10; owner, 2027-01-02).
//
// The flutes go through two bucket brigades (SAD-512D, 512 stages) whose clocks swing in opposite directions, one for each
// speaker: while one side rises in pitch the other falls. Printed: the clocks' range 166 to 333 kHz, the modulator's swing and its 160 ms
// (Vibra Trem, 6.25 turns a second), the input filters (15K, 15K, 15K with .0022, .022 and 100P, then 10.5K and .0015) and the
// output mixer: 76 % of the delayed sound, and through a small capacitor 21 % of the straight one above 390 Hz, which beats against
// it. The slow speed (0.72 a second) is worked out from the modulator's parts. On the organ two tabs choose between them; here the
// Leslie Trem rocker does, and its Stop holds the clocks still.
// Each side had its amplifier and its 8" speaker, but for the lows, which both sent to one bass amplifier (Dwg. 31); the organ's stereo line out
// has the three together. So what the sides have of their own goes through that drawing's high-pass (.082 three times, 10K, 3.9K, 68K:
// 140 Hz) and what they have in common passes whole. No speaker is imitated: this is the sound of that line out (owner).
#include <algorithm>
#include <cmath>
#include <vector>
#include "FiltersMX1.h"

namespace lowrey
{
class StereophazeMX1
{
public:
    enum Speed { Stop = 0, Slow, Fast, Celeste };
    static constexpr int kChannels = 2;   // Line: the Swell's flutes and the Great's keep their own outputs

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = 1;
        while (size < (int) (sr * 0.008) + 8) size <<= 1;
        const auto t = ThirdOrder::of (21.0e3, .0022e-6, 15.0e3, .022e-6, 15.0e3, 100e-12);
        for (auto& c : channel)
        {
            c.line.assign ((size_t) size, 0.0f);
            c.in[0].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0 / t.realPole, 1.0, sr);
            c.in[1].setAnalog (0.0, 0.0, 1.0, 1.0 / (t.pairPole * t.pairPole), 1.0 / (t.q * t.pairPole), 1.0, sr);
            c.in[2].setAnalog (0.0, 0.0, 1.0, 0.0, 10.5e3 * .0015e-6, 1.0, sr);
            c.dry.setLP (389.0, sr);
            setSides (c);
        }
        cMix = timeCoef (0.010, sr);
        cSpeed = timeCoef (0.25, sr);
        reset();
    }
    void reset()
    {
        for (auto& c : channel) { std::fill (c.line.begin(), c.line.end(), 0.0f); for (auto& b : c.in) b.reset(); for (auto& b : c.sides) b.reset(); c.dry.reset(); }
        w = 0; phase = 0.0;
        mix = target; hz = speedHz(); depth = depthWanted();
    }

    void set (bool on, int newSpeed) noexcept
    {
        target = on ? 1.0 : 0.0;
        speed = newSpeed;
        if (on && mix == 0.0) { hz = speedHz(); depth = depthWanted(); }   // silent until now: nothing to turn down or up from
    }
    bool active() const noexcept { return target != 0.0 || mix != 0.0; }

    // Once per sample, before the channels: how much of the flutes goes this way (0 .. 1).
    float tick() noexcept
    {
        glide (mix, target, cMix);
        glide (hz, speed == Stop ? hz : speedHz(), cSpeed);
        glide (depth, depthWanted(), cSpeed);
        phase += hz / sr;
        if (phase >= 1.0) phase -= 1.0;
        const double swing = depth * kSwingHz * std::sin (6.283185307179586 * phase);
        delay[0] = kDelayCycles / (kClockHz + swing) * sr;
        delay[1] = kDelayCycles / (kClockHz - swing) * sr;
        w = (w + 1) & (size - 1);
        return (float) mix;
    }
    void process (int c, float x, float& left, float& right) noexcept
    {
        auto& ch = channel[c];
        ch.line[(size_t) w] = (float) ch.in[2].process (ch.in[1].process (ch.in[0].process (x)));
        const float straight = kDry * ch.dry.hp (x);
        const float a = kWet * read (ch.line, delay[0]), b = kWet * read (ch.line, delay[1]);
        const float both = 0.5f * (a + b) + straight, side = (float) ch.sides[1].process (ch.sides[0].process (0.5f * (a - b)));
        left  = both + side;
        right = both - side;
    }
    // the delayed sound alone, one side each (the Ensemble's flutes, in LowreyEngine.h)
    void copies (int c, float x, float& left, float& right) noexcept
    {
        auto& ch = channel[c];
        ch.line[(size_t) w] = (float) ch.in[2].process (ch.in[1].process (ch.in[0].process (x)));
        const float a = kWet * read (ch.line, delay[0]), b = kWet * read (ch.line, delay[1]);
        const float both = 0.5f * (a + b), side = (float) ch.sides[1].process (ch.sides[0].process (0.5f * (a - b)));
        left = both + side; right = both - side;
    }
    double delayMs (int side) const noexcept { return delay[side] * 1000.0 / sr; }   // tests

    static constexpr double kFastHz = 6.25, kSlowHz = 0.72, kCelesteHz = 0.46;

private:
    static constexpr double kClockHz = 250.0e3, kSwingHz = 41.7e3, kDelayCycles = 1024.0;
    static constexpr float kWet = 0.76f, kDry = 30.0f / 146.0f;

    struct Channel { std::vector<float> line; Biquad in[3], sides[2]; OnePole dry; };

    // H = s^3 / (s^3 + a s^2 + b s + c), the three pole high-pass with its 3.9K to the emitter
    void setSides (Channel& ch) const
    {
        constexpr double C = .082e-6, r1 = 10e3, r2 = 3.9e3, r3 = 68e3;
        const double a = (3.0 / r3 + 1.0 / r1) / C, b = 2.0 * (1.0 / (r2 * r3) + 1.0 / (r1 * r3)) / (C * C), c = 1.0 / (r1 * r2 * r3 * C * C * C);
        double lo = 0.0, hi = a;   // the real pole at -p: p^3 - a p^2 + b p - c = 0
        for (int i = 0; i < 80; ++i) { const double p = 0.5 * (lo + hi); (((p - a) * p + b) * p - c < 0.0 ? lo : hi) = p; }
        const double p = 0.5 * (lo + hi), q1 = a - p, q0 = c / p;
        ch.sides[0].setAnalog (0.0, 1.0 / p, 0.0, 0.0, 1.0 / p, 1.0, sr);
        ch.sides[1].setAnalog (1.0 / q0, 0.0, 0.0, 1.0 / q0, q1 / q0, 1.0, sr);
    }
    double speedHz() const noexcept { return speed == Fast ? kFastHz : speed == Celeste ? kCelesteHz : kSlowHz; }
    double depthWanted() const noexcept { return speed == Stop ? 0.0 : 1.0; }
    static void glide (double& x, double to, double c) noexcept
    {
        if (x == to) return;
        x += (to - x) * c;
        if (std::fabs (to - x) < 1.0e-5) x = to;
    }
    float read (const std::vector<float>& b, double d) const noexcept   // cubic Hermite, as the Ensemble's
    {
        const double rp = (double) w - d;
        const int i = (int) std::floor (rp);
        const float t = (float) (rp - i);
        auto at = [&] (int k) { return b[(size_t) ((k + size) & (size - 1))]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    Channel channel[kChannels];
    double sr = 48000.0, phase = 0.0, hz = kFastHz, depth = 1.0, mix = 0.0, target = 0.0, cMix = 0.0, cSpeed = 0.0, delay[2] { 100.0, 100.0 };
    int size = 1, w = 0, speed = Fast;
};
} // namespace lowrey
