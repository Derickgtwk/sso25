#pragma once
// ToneGenerator: the "raw tone" source of the organ.
//
// Hardware being modelled (Lowrey SSO-25 / FLO / CHO service manual, "Tone generator and
// key switch circuits"): twelve master oscillators (V1, a Hartley oscillator per pitch
// family, tuned by a ferrite coil) each drive a chain of Eccles-Jordan flip-flop dividers
// (V2..V6). Every divider output is exactly one octave below the stage that drives it, so
// all the octaves of a family are phase-locked to its master ("locked tuning").
//
// Here: twelve master phase accumulators, each followed by a binary counter. A divider
// output is a bit of that counter, so a tone n octaves below its master has the phase
//      ((counter mod 2^n) + masterPhase) / 2^n
// which is exactly what a chain of n flip-flops produces. Vibrato and glide modulate the
// masters only (as the real organ does, through the 6KM8 diode in the oscillator tank),
// and every divided tone follows automatically.
//
// The bank holds the 61 tones C2 (65.4 Hz) .. C7 (2093 Hz), the 8' pitch of every key of
// a 61-note manual. These tones run all the time; keys and tabs only switch and filter
// them. The masters run one octave above the top tone of each family (C#7..C8), so every
// one of the 61 tones is a flip-flop square wave, band-limited with PolyBLEP.

#include <cmath>
#include <cstdint>

namespace lowrey
{
inline constexpr int kNumTones = 61;  // C2..C7
inline constexpr int kBaseMidi = 36;  // MIDI note of tone 0 (C2)

inline float polyBlep (double t, double dt) noexcept
{
    if (t < dt)       { t /= dt;           return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

class ToneGenerator
{
public:
    ToneGenerator()
    {
        for (int fam = 0; fam < 12; ++fam)
        {
            // Top bank tone of each family: C7 for C, C#6..B6 for the others (C2..C7 = 61 tones).
            const int topMidi = (fam == 0) ? 96 : 84 + fam;
            masterMidi[fam] = topMidi + 12;
        }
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
            // Free-running masters: give each family an arbitrary start phase, like a real
            // generator that has been running since power-on.
            phase[fam] = std::fmod (0.137 * (fam + 1) * 7.31, 1.0);
            counter[fam] = (uint32_t) (fam * 2654435761u);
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
            const double inc = baseInc (fam) * pitchMul;
            incNow[fam] = inc;
            phase[fam] += inc;
            if (phase[fam] >= 1.0) { phase[fam] -= 1.0; ++counter[fam]; }
        }

        for (int i = 0; i < kNumTones; ++i)
            sq[i] = squareAt (family[i], octavesBelowMaster[i]);

        // "Stacked" tone: the tone plus its upper octaves at 1/2 and 1/4, all taken from the
        // same bank. A sum of octave squares approaches a sawtooth (all harmonics), which is
        // the raw material for strings and reeds. Above the top of the bank the octaves are
        // simply missing, as on a real divider organ.
        for (int i = 0; i < kNumTones; ++i)
        {
            float v = sq[i];
            if (i + 12 < kNumTones) v += 0.5f  * sq[i + 12];
            if (i + 24 < kNumTones) v += 0.25f * sq[i + 24];
            st[i] = v * 0.5714f; // normalise peak to ~1
        }
    }

    // Square wave of an arbitrary divider stage: used by the pedal dividers, which count
    // a generator tone further down (V81..V83 in the organ).
    float squareForMidi (int midi) const noexcept
    {
        const int fam = ((midi % 12) + 12) % 12;
        const int n = (masterMidi[fam] - midi) / 12;
        return squareAt (fam, n);
    }

    float sq[kNumTones] {}; // square tone, one per bank tone
    float st[kNumTones] {}; // stacked (saw-like) tone

private:
    double baseInc (int fam) const noexcept { return masterHz (fam) / sr; }

    float squareAt (int fam, int n) const noexcept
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
