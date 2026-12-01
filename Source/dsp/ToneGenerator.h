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
// The divider tones are square waves (PolyBLEP band-limited). The V1 tones themselves are
// the Hartley oscillator output: a near-sine with "a considerable amount of second
// harmonic". That second harmonic is what the doubler coils (DBLR, 3400 and 4800 cycles)
// extract to play the octave above the top of the generator (see LowreyEngine.h).
//
// All 65 tones run all the time; keys and tabs only switch and filter them.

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

class ToneGenerator
{
public:
    static constexpr float kSecondHarmonic = 0.5f; // V1 second harmonic relative to the fundamental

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

    void prepare (double sampleRate) { sr = sampleRate; reset(); }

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
        for (auto& s : st) s = 0.0f;
    }

    void setTuneCents (double cents) { tuneMul = std::pow (2.0, cents / 1200.0); }

    double masterHz (int fam) const { return 440.0 * std::pow (2.0, (masterMidi[fam] - 69) / 12.0) * tuneMul; }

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

        for (int i = 0; i < kNumTones; ++i)
            sq[i] = toneAt (family[i], octavesBelowMaster[i]);

        // "Stacked" tone: the tone plus its upper octaves at 1/2 and 1/4, all taken from the
        // same bank. A sum of octave squares approaches a sawtooth (all harmonics), the raw
        // material for strings and reeds. Above the top of the bank the octaves are missing,
        // as on a real divider organ.
        for (int i = 0; i < kNumTones; ++i)
        {
            float v = sq[i];
            if (i + 12 < kNumTones) v += 0.5f  * sq[i + 12];
            if (i + 24 < kNumTones) v += 0.25f * sq[i + 24];
            st[i] = v * 0.5714f;
        }
    }

    // Any stage of a family (used by the pedal dividers, which count further down).
    float squareForMidi (int midi) const noexcept
    {
        const int fam = ((midi % 12) + 12) % 12;
        return toneAt (fam, (masterMidi[fam] - midi) / 12);
    }

    float sq[kNumTones] {}; // raw tone: square from the dividers, near-sine from the V1 masters
    float st[kNumTones] {}; // stacked (saw-like) tone

private:
    float toneAt (int fam, int n) const noexcept
    {
        if (n <= 0)
        {
            // V1 Hartley oscillator: fundamental plus second harmonic
            const double w = 6.283185307179586 * phase[fam];
            return (float) ((std::sin (w) + kSecondHarmonic * std::sin (2.0 * w)) * 0.8);
        }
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

    double sr = 48000.0;
    double tuneMul = 1.0;
    int masterMidi[12] {};
    double phase[12] {};
    double incNow[12] {};
    uint32_t counter[12] {};
    int family[kNumTones] {};
    int octavesBelowMaster[kNumTones] {};
};
} // namespace lowrey
