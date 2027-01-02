#pragma once
// The Piano of the Lowrey H25R (service manual Dwg. 2 and 6 and its circuit description; owner, 2026-12-31). Not on the
// Lincolnwood.
#include <algorithm>
#include <cmath>
#include "VoicesMX1.h"

namespace lowrey
{

// No sound source of its own: it takes the Swell's reed and string collectors, 8', 4' and 2', from the preamps that mix
// them (the 4' and 2' reach the 8' through 33K after a stage of 27K: .82 of their own currents, through 680 ohm on the
// 8' and 4', 1.5K on the 2'; see kVoicePiano in Voicing.h). Then:
//  - Q30 PIANO KEYER: one stage for all the notes, its gain set by the FET Q29 in its emitter, as in the GAK25H's
//    Percussion (Percussion.h). Any upper key, or a lower one coupled to the Swell, fires a one-shot (0.69 x 100K x .33 =
//    23 ms) that charges 1 MFD through 4.7K. The capacitor falls quickly through D25 and 47K to about 2.4 V, then slowly
//    through 1.5M + 2.2M. VR4 sets when the FET shuts: the manual asks for 2.5 to 3 s, 2.75 s here.
//  - Q31, then three filters side by side, L2 to L4, into the base of Q32. Every value is printed; the network is solved
//    as drawn, with the trapezoidal rule (12 capacitors and coils: a 12 x 12 recursion worked out in prepare).
// The tab also puts the upper keys on Sustain Long, so that a note let go rings on under the keyer's decay.
//
// Not printed, so assumed: the FET (2 V of pinch-off, 200 ohm fully open, as in the Percussion), the coils' resistance, and
// the impedances at the two ends of the filters (1K at Q31, 15K at Q32).
class Piano
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        pulseLen = std::max (1, (int) std::lround (kPulse * sr));
        cCharge = (float) (1.0 - std::exp (-1.0 / (4.7e3 * kCap * sr)));
        cFast   = (float) (1.0 - std::exp (-1.0 / (47.0e3 * kCap * sr)));
        cSlow   = (float) std::exp (-1.0 / (3.7e6 * kCap * sr));
        gateShut = (float) (kKneeVolts * std::exp (-(kLength - kKnee) / (3.7e6 * kCap)) * kGateShare);
        solveNetwork();
        filterMX1.prepare (sr);
        reset();
    }

    void reset() noexcept
    {
        volt = 0.0f; pulseLeft = 0;
        clearNetwork();
        filterMX1.reset();
    }

    // a key went down
    void strike() noexcept { pulseLeft = pulseLen; }

    // One sample of the mixed collectors, in and out. With the Organ on MX-1, that organ's Piano filter after the same keyer.
    float process (float in, bool mx1 = false) noexcept
    {
        const float open = envelope();
        if (mx1)
        {
            if (ringing) clearNetwork();
            if (in == 0.0f && filterMX1.silent()) { filterMX1.reset(); return 0.0f; }
            return (float) (filterMX1.process (in * open) * kOutputMX1);
        }
        filterMX1.reset();
        if (in == 0.0f && ! ringing) return 0.0f;
        const double u = in * open;
        double y = through * u, next[kStates];
        for (int i = 0; i < kStates; ++i) next[i] = from[i] * u;
        for (int j = 0; j < kStates; ++j)
        {
            const double x = state[j];
            y += to[j] * x;
            for (int i = 0; i < kStates; ++i) next[i] += step[j][i] * x;
        }
        double left = 0.0;
        for (int i = 0; i < kStates; ++i) { state[i] = next[i]; left += std::fabs (next[i]) * weight[i]; }
        ringing = true;
        if (in == 0.0f && left < 1.0e-9) clearNetwork();
        return (float) y;
    }

    // The keyer's gain now, relative to fully open. Shut, 220K across the FET still lets a trace through.
    float level() const noexcept
    {
        const float g = std::clamp ((kGateShare * volt - gateShut) / kPinchOff, 0.0f, 1.0f);
        const float fet = 1.0f / (g / kFetOhms + 1.0f / 220.0e3f);
        return (kEmitterOhms + kFetOhms) / (kEmitterOhms + fet);
    }

private:
    float envelope() noexcept
    {
        if (pulseLeft > 0) { --pulseLeft; volt += (kChargeVolts - volt) * cCharge; }
        else if (volt != 0.0f)
        {
            if (volt > kKneeVolts) volt -= (volt - kKneeVolts) * cFast;
            volt *= cSlow;
            if (volt < 1.0e-3f) volt = 0.0f;
        }
        return level();
    }

    void clearNetwork() noexcept
    {
        for (auto& x : state) x = 0.0;
        ringing = false;
    }

    // ---------------- the filters' network
    // Nodes: 0 Q31's collector, 1 after .27, 2 and 3 the ends of L2, 4 and 5 of L3, 6 and 7 of L4, 8 Q32's base, 9 and 10
    // between the capacitor and the resistor that lead to L2 and L3; -1 ground.
    static constexpr int kNodes = 11, kStates = 12;
    struct Resistor { int a, b; double ohms; };
    struct Reactance { int a, b; double value, ohms; bool coil; };   // farads, or henries with the coil's own resistance
    static constexpr Resistor kResistors[] = {
        { 0, -1, 1.0e3 }, { 8, -1, 15.0e3 },
        { 9, 2, 47.0e3 }, { 2, 3, 18.0e3 }, { 3, 8, 22.0e3 },
        { 10, 4, 22.0e3 }, { 4, 5, 18.0e3 }, { 5, 8, 22.0e3 },
        { 1, 6, 22.0e3 }, { 7, 8, 22.0e3 } };
    static constexpr Reactance kReactances[kStates] = {
        { 0, 1, .27e-6, 0, false },
        { 1, 9, .068e-6, 0, false }, { 2, -1, .056e-6, 0, false }, { 3, -1, .056e-6, 0, false }, { 2, 3, .25, 150, true },
        { 1, 10, .0039e-6, 0, false }, { 4, -1, .068e-6, 0, false }, { 5, -1, .1e-6, 0, false }, { 4, 5, .2, 130, true },
        { 6, -1, .082e-6, 0, false }, { 7, -1, .082e-6, 0, false }, { 6, 7, .4, 220, true } };

    // The trapezoidal rule makes each capacitor or coil a conductance g and a current source, the state: i = g v + s.
    // One sample is then linear in the 12 states and the input, so its matrix is read off by trying each one alone.
    void solveNetwork()
    {
        const double T = 1.0 / sr;
        double g[kStates], y[kNodes][kNodes] {};
        auto stamp = [&y] (int a, int b, double c)
        {
            if (a >= 0) y[a][a] += c;
            if (b >= 0) y[b][b] += c;
            if (a >= 0 && b >= 0) { y[a][b] -= c; y[b][a] -= c; }
        };
        for (const auto& r : kResistors) stamp (r.a, r.b, 1.0 / r.ohms);
        for (int e = 0; e < kStates; ++e)
        {
            const auto& x = kReactances[e];
            g[e] = x.coil ? 1.0 / (2.0 * x.value / T + x.ohms) : 2.0 * x.value / T;
            weight[e] = 1.0 / g[e];
            stamp (x.a, x.b, g[e]);
        }
        for (int probe = 0; probe <= kStates; ++probe)
        {
            double s[kStates] {}, m[kNodes][kNodes + 1];
            const double u = probe == kStates ? 1.0 : 0.0;
            if (probe < kStates) s[probe] = 1.0;
            for (int r = 0; r < kNodes; ++r) { for (int c = 0; c < kNodes; ++c) m[r][c] = y[r][c]; m[r][kNodes] = 0.0; }
            m[0][kNodes] = u / 1.0e3;   // Q31, as a source behind its 1K
            for (int e = 0; e < kStates; ++e)
            {
                if (kReactances[e].a >= 0) m[kReactances[e].a][kNodes] -= s[e];
                if (kReactances[e].b >= 0) m[kReactances[e].b][kNodes] += s[e];
            }
            for (int p = 0; p < kNodes; ++p)   // diagonally dominant: no pivoting needed
                for (int r = 0; r < kNodes; ++r)
                {
                    if (r == p) continue;
                    const double f = m[r][p] / m[p][p];
                    for (int c = p; c <= kNodes; ++c) m[r][c] -= f * m[p][c];
                }
            double v[kNodes];
            for (int n = 0; n < kNodes; ++n) v[n] = m[n][kNodes] / m[n][n];
            auto at = [&v] (int n) { return n < 0 ? 0.0 : v[n]; };
            (probe < kStates ? to[probe] : through) = v[8] * kOutput;
            for (int e = 0; e < kStates; ++e)
            {
                const auto& x = kReactances[e];
                const double volts = at (x.a) - at (x.b), amps = g[e] * volts + s[e];
                const double next = x.coil ? g[e] * (volts + (2.0 * x.value / T - x.ohms) * amps) : -g[e] * volts - amps;
                (probe < kStates ? step[probe][e] : from[e]) = next;
            }
        }
    }

    static constexpr double kPulse = 0.0228, kCap = 1.0e-6, kKnee = 0.25, kLength = 2.75;   // s: reaching the knee; from the strike to silence
    static constexpr float  kChargeVolts = 10.3f;              // 20 V x 1.2 / 2.2, less D26
    static constexpr float  kKneeVolts = 2.4f;                 // 20 V x 470 / 5170, plus D25
    static constexpr float  kGateShare = 2.2f / 3.7f;
    static constexpr float  kPinchOff = 2.0f, kFetOhms = 200.0f;
    static constexpr float  kEmitterOhms = 136.0f;             // Q30 at .19 mA
    static constexpr double kOutputMX1 = .1;                   // as loud as with the H25R's network
    static constexpr double kOutput = 1.8;                     // not printed: a chord struck as loud as the Harpsichord

    double sr = 48000.0;
    float cCharge = 0, cFast = 0, cSlow = 0, gateShut = 0;
    PianoFilterMX1 filterMX1;
    float volt = 0.0f;                                         // the 1 MFD capacitor
    int pulseLen = 1, pulseLeft = 0;
    bool ringing = false;
    double state[kStates] {}, weight[kStates] {}, from[kStates] {}, to[kStates] {}, step[kStates][kStates] {}, through = 0.0;
};

} // namespace lowrey
