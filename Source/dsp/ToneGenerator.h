#pragma once
// ToneGenerator: the "raw tone" source of the organ.
//
// Hardware being modelled (Lowrey SSO-25 / FLO / CHO service manual, "Tone generator and
// key switch circuits"): twelve master oscillators (V1, a Hartley oscillator per pitch
// family, tuned by a ferrite coil) each drive a chain of Eccles-Jordan flip-flop dividers.
// Families C..E have six tubes (V1..V6), families F..B have five (V1..V5), so the
// generator holds 65 tones:
//      C2 .. E7   (V1 of C..E = C7..E7, V1 of F..B = F6..B6)
// Every divider output is exactly one octave below the stage that drives it, so all the
// octaves of a family are phase-locked to its master ("locked tuning").
//
// Here: twelve master phase accumulators, each followed by a binary counter. A divider
// output is a bit of that counter, so a tone n octaves below its master has the phase
//      ((counter mod 2^n) + masterPhase) / 2^n
// which is exactly what a chain of n flip-flops produces. Vibrato and glide modulate the
// masters only (as the real organ does, through the 6KM8 diode in the oscillator tank),
// and every divided tone follows automatically.
//
// Waveforms (owner, 2026-12-01; V1 shape from the generator schematics, Drawing 2A):
//  - V1 masters: a smoothed pulse with more even harmonics than the dividers. The 6KM8 is a
//    diode plus a three-anode tetrode, wired as an electron-coupled Hartley oscillator: the
//    screen grid is the oscillator anode (22K load, it gives the drive signal to the first
//    divider) and the three plates are the tone outputs. Grid-leak bias runs the tube in
//    class C, so the plates draw current only around the top of each cycle: the tone is a
//    cosine cap (the part of a cosine above a threshold) lasting kV1ConductionDeg of the
//    360 degree cycle. Its second harmonic is what the doubler coils (DBLR, 3400 and 4800
//    cycles) extract to play the octave above the top of the generator (see LowreyEngine.h).
//  - Dividers: almost square (PolyBLEP band-limited), but the rising edge of a tube
//    multivibrator is not instantaneous: it rises with time constant kRiseTau, while the
//    falling edge stays fast.
//
// Tuning: each V1 has its own slug-tuned coil and was tuned by hand, so the twelve masters
// carry small fixed errors (kMasterCents, at most 1.5 cent). Every octave of a family is
// locked to its master, so octaves stay pure while chords beat slowly, as on the real organ.
//
// All 65 tones run all the time; keys and tabs only switch and filter them. Every voice is made
// from these raw tones and the filters: there is no other waveform (owner, 2026-12-02).

#include <cmath>
#include <cstdint>

namespace lowrey
{
inline constexpr int kNumTones = 65;  // C2..E7
inline constexpr int kBaseMidi = 36;  // MIDI note of tone 0 (C2)
inline constexpr int kFirstMasterTone = 53; // F6: tones 53..64 are the twelve V1 masters

inline float polyBlep (double t, double dt) noexcept
{
    if (t < dt)       { t /= dt;           return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

// Band-limiting residual for a corner (a jump in slope of one unit per sample) at phase 0.
inline double polyBlamp (double t, double dt) noexcept
{
    if (t < dt)       { t = 1.0 - t / dt;         return t * t * t / 6.0; }
    if (t > 1.0 - dt) { t = 1.0 + (t - 1.0) / dt; return t * t * t / 6.0; }
    return 0.0;
}

class ToneGenerator
{
public:
    // V1 plate current flows for this part of the cycle. 155 degrees keeps the second and
    // third harmonics where the earlier 30 % pulse had them (h2 -5.3 dB, h3 -19 dB), so the
    // DBLR coils play as before, while the 4th..10th harmonics come out 4 to 15 dB lower.
    static constexpr double kV1ConductionDeg = 155.0;
    static constexpr double kRiseTau         = 30.0e-6; // divider rising edge time constant, seconds

    // Fixed tuning error of each master, in cents, C..B. A is the reference the tuner set first.
    static constexpr double kMasterCents[12] = { +0.8, -1.2, +0.3, +1.5, -0.6, -1.4, +1.0, -0.2, +0.6, 0.0, -0.9, +1.1 };

    ToneGenerator()
    {
        for (int fam = 0; fam < 12; ++fam)
            masterMidi[fam] = (fam <= 4) ? 96 + fam : 84 + fam; // C7..E7, F6..B6
        for (int i = 0; i < kNumTones; ++i)
        {
            const int midi = kBaseMidi + i;
            family[i] = midi % 12;
            octavesBelowMaster[i] = (masterMidi[family[i]] - midi) / 12;
        }
        reset();
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        riseCoef = (float) (1.0 - std::exp (-1.0 / (kRiseTau * sr)));
        reset();
    }

    void reset()
    {
        for (int fam = 0; fam < 12; ++fam)
        {
            // Free-running masters: arbitrary start phase, like a generator running since power-on.
            phase[fam] = std::fmod (0.137 * (fam + 1) * 7.31, 1.0);
            counter[fam] = (uint32_t) fam * 2654435761u;
            incNow[fam] = 0.0;
        }
        for (auto& s : sq) s = 0.0f;
        for (auto& s : v1z) s = 0.0f;
    }

    void setTuneCents (double cents) { tuneMul = std::pow (2.0, cents / 1200.0); }

    double masterHz (int fam) const
    {
        return 440.0 * std::pow (2.0, (masterMidi[fam] - 69) / 12.0 + kMasterCents[fam] / 1200.0) * tuneMul;
    }

    // Advance one sample. pitchMul carries vibrato and glide (applied to all masters).
    void tick (double pitchMul) noexcept
    {
        for (int fam = 0; fam < 12; ++fam)
        {
            const double inc = masterHz (fam) / sr * pitchMul;
            incNow[fam] = inc;
            phase[fam] += inc;
            if (phase[fam] >= 1.0) { phase[fam] -= 1.0; ++counter[fam]; }
        }

        // V1: class-C plate current pulse
        for (int fam = 0; fam < 12; ++fam)
            v1z[fam] = pulseAt (fam);

        // dividers: square with a slow rising edge (rise follows a one-pole, fall is immediate)
        for (int i = 0; i < kNumTones; ++i)
        {
            const int n = octavesBelowMaster[i];
            if (n <= 0) { sq[i] = v1z[family[i]] * kV1Gain; continue; }
            const float target = toneAt (family[i], n);
            sq[i] = target > sq[i] ? sq[i] + riseCoef * (target - sq[i]) : target;
        }
    }

    // Any stage of a family (used by the pedal dividers, which count further down).
    float squareForMidi (int midi) const noexcept
    {
        const int fam = ((midi % 12) + 12) % 12;
        const int n = (masterMidi[fam] - midi) / 12;
        return n <= 0 ? v1z[fam] * kV1Gain : toneAt (fam, n);
    }

    float sq[kNumTones] {}; // raw tone: slow-rise square from the dividers, cosine-cap pulse from the V1 masters

private:
    // Same RMS as the earlier smoothed 30 % pulse (0.7 x its +-1 levels), so the voicing gains stay valid.
    static constexpr float kV1Gain = 1.53f;

    // V1 pulse: cosine cap of peak 1 from phase 0 to phase d (d = conduction / 360), zero mean.
    // The pulse has no jumps, only two corners (its slope steps up by capSlope at both ends), which
    // PolyBLAMP band-limits.
    static constexpr double kPi = 3.141592653589793;
    static constexpr double kD = kV1ConductionDeg / 360.0;
    float pulseAt (int fam) const noexcept
    {
        const double ph = phase[fam], dt = incNow[fam];
        double v = ph < kD ? (std::cos (2.0 * kPi * (ph - 0.5 * kD)) - capCos) * capScale : 0.0;
        double ph2 = ph - kD; if (ph2 < 0.0) ph2 += 1.0;
        v += capSlope * dt * (polyBlamp (ph, dt) + polyBlamp (ph2, dt));
        return (float) (v - capMean);
    }

    // divider stage n >= 1: band-limited square
    float toneAt (int fam, int n) const noexcept
    {
        const uint32_t mask = (1u << n) - 1u;
        const double div = (double) (1u << n);
        const double ph = ((double) (counter[fam] & mask) + phase[fam]) / div;
        const double dt = incNow[fam] / div;
        double ph2 = ph + 0.5; if (ph2 >= 1.0) ph2 -= 1.0;
        float v = ph < 0.5 ? 1.0f : -1.0f;
        v += polyBlep (ph, dt);
        v -= polyBlep (ph2, dt);
        return v;
    }

    // cosine cap constants: threshold, 1/(1 - threshold) for a peak of 1, corner slope step, mean
    static inline const double capCos   = std::cos (kPi * kD);
    static inline const double capScale = 1.0 / (1.0 - capCos);
    static inline const double capSlope = 2.0 * kPi * std::sin (kPi * kD) * capScale; // per unit of phase
    static inline const double capMean  = (std::sin (kPi * kD) / kPi - kD * capCos) * capScale;

    double sr = 48000.0;
    float riseCoef = 1.0f;
    float v1z[12] {};
    double tuneMul = 1.0;
    int masterMidi[12] {};
    double phase[12] {};
    double incNow[12] {};
    uint32_t counter[12] {};
    int family[kNumTones] {};
    int octavesBelowMaster[kNumTones] {};
};
} // namespace lowrey
