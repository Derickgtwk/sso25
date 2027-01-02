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
//  - Dividers: an imperfect Eccles-Jordan flip-flop (owner, 2026-12-02, from the "Multivibrator
//    Square" the owner drew in Serum). The fall is fast; the plate then stays low for part of
//    the cycle and rises slowly, along a quarter sine, to a flat top. The rise starts early and
//    is slow, so its half-height crossing still lands near the middle of the cycle: the wave is
//    almost symmetric, but the rounded rise gives it even harmonics, with the third harmonic
//    well in front of the second and fourth. Each stage falls on the fall of the stage that
//    drives it, so the octaves lock on their sharp edges.
//    The asymmetry does not fade down the chain. Scope captures of a Lowrey DSO (Heritage),
//    sent by the owner on 2026-12-06 (A family), show it: the 1st divider (880 Hz) has h2 17 dB
//    under the fundamental, h3 13 dB, h4 20 dB; the 3rd divider (220 Hz, two captures) h2 18 dB,
//    h3 10 dB, h4 19 dB, with sharp edges: its plate goes up early, almost in one step. Each
//    stage's shape is fitted to those numbers: stage 1 a slow rise (starts at 0.38 of the cycle,
//    lasts 0.22), stage 3 and below an early, almost sharp one (0.455, 0.02), stage 2 halfway.
//    The 4th and 5th dividers were not measured: they take the 3rd's shape. Since 2027-01-01 only
//    the pedals' dividers, whose own circuit was not simulated, play these shapes: for the manuals
//    see the next point. (Until 2026-12-06
//    half of the first stage's asymmetry was inherited and halved per stage, so C2 had h2 30 dB
//    down; the captures show no such fading.)
//  - The manuals' dividers, from their circuit (owner, 2027-01-01), with a wave for the neons, one for those of the 4' and one for the contacts: TubeDividers.h.
//
// All 65 tones run all the time; keys and tabs only switch and filter them. Every voice is made
// from these raw tones and the filters: there is no other waveform (owner, 2026-12-02).

#include "TubeDividers.h"
#include <cmath>
#include <cstdint>

namespace lowrey
{
// Two generators (owner, 2026-12-30). The Lincolnwood's: 65 tones, C2..E7. The Lowrey H25R's (service manual, Theater
// Console): twelve masters an octave or so higher, six dividers under each and a seventh under C, 85 tones in all, C1..C8;
// the manuals use C2..C8, 73 of them, and the octave below is the pedals'. Its top note is read from the keys where its
// drawings go over to the doubler coils. Its waves are its own (owner, 2026-12-31), simulated from the printed values (service
// manual Dwg. 1 and 2; the trigger capacitors and the oscillator transistor from the Lowrey T2 and the Gibson G101, which share the
// circuit) and read behind the diode gate of a held key: the gate passes the tone's low part and cuts its top at about 7 V, so
// every tone reaches the filters with the same swing.
//  - Dividers: transistor flip-flops. They fall at once, stay low for half the cycle and rise as the .0058 coupling capacitor
//    charges, until the gate cuts the rise. That takes the same time at any pitch, so the high tones are a little rounded and the
//    low ones almost perfect squares: the second harmonic is 19 dB down at the 1st divider and 52 dB down at the 6th; the odd ones
//    stay close to the Lincolnwood's.
//  - Masters: one-transistor Hartley oscillators, squared by a buffer: high for 28.5 % of the cycle. The buffer's rise is what
//    triggers the 1st divider's fall.
// And the Lowrey MX-1's (D-600, 1980; owner, 2027-01-02): one 4 MHz oscillator for the whole organ, halved, and a top octave chip that
// divides it by twelve whole numbers (C#8 to C9); seven dividers under each. Every tone is a plain square wave, and the glide and the
// vibrato move the one oscillator, so all notes alike. 85 tones, C2..C9, without doubler coils (service manual Dwg. 1).
enum GeneratorModel { GenLincolnwood = 0, GenH25R, GenMX1, kNumGenerators };
inline constexpr int kNumTones = 65;  // C2..E7
inline constexpr int kTonesH25R = 73; // C2..C8
inline constexpr int kMaxTones = 85;  // C2..C9, the MX-1's
inline constexpr int kSilentTone = kMaxTones;   // a tone that is always zero: a key without a contact
inline constexpr int kBaseMidi = 36;  // MIDI note of tone 0 (C2)
inline constexpr int kFirstMasterTone = 53; // F6: tones 53..64 are the twelve V1 masters
constexpr int tonesOf (int model) noexcept       { return model == GenMX1 ? kMaxTones : model == GenH25R ? kTonesH25R : kNumTones; }
constexpr int firstMasterOf (int model) noexcept { return tonesOf (model) - 12; }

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
    // V1 plate current flows for this part of the cycle. At 155 degrees the second harmonic is
    // 5.3 dB below the fundamental (the DBLR coils pick it out), the third 19 dB, and from the
    // fourth up the harmonics are 22 dB down or more.
    static constexpr double kV1ConductionDeg = 155.0;

    // Divider waves fitted to the DSO scope captures, in parts of the cycle counted from the fall:
    // low until riseStart, then a quarter-sine rise over riseWidth to a top that lasts to the next fall.
    static constexpr double kStage1Start = 0.380, kStage1Width = 0.22;  // 1st divider: h2 -18, h3 -12, h4 -18 dB
    static constexpr double kStage3Start = 0.455, kStage3Width = 0.02;  // 3rd and below: h2 -19, h3 -10, h4 -19 dB

    // H25R dividers, fitted to the simulation: the rise heads for 'aim' times the swing with this time constant (seconds), and the
    // gate cuts it at the full swing: after 51 us in the 1st divider, 31 in the others, 17 in the last of a chain, which drives no other.
    static constexpr double kH25RiseTau = 37.0e-6;
    static constexpr double kH25Aim1 = 1.34, kH25Aim = 1.78, kH25AimLast = 2.7;
    // H25R masters: part of the cycle the pulse is high (to half height), and the length of its fall
    static constexpr double kH25High = 0.285, kH25Fall = 0.036;

    ToneGenerator()
    {
        for (int n = 0; n <= kMaxStage; ++n)
            shapes[n] = dividerShape (n < 1 ? 1 : n);
        setModel (GenLincolnwood);
        reset();
    }

    // Which organ's generator: its masters and how far its tones reach. The engine calls it while nothing sounds.
    void setModel (int which) noexcept
    {
        generator = which;
        numTones = tonesOf (which);
        const int first = kBaseMidi + firstMasterOf (which);   // F6, C#7 or C#8
        for (int m = first; m < first + 12; ++m) masterMidi[m % 12] = m;
        for (int i = 0; i < numTones; ++i)
        {
            const int midi = kBaseMidi + i;
            family[i] = midi % 12;
            octavesBelowMaster[i] = (masterMidi[family[i]] - midi) / 12;
        }
        for (float& t : sq) t = 0.0f;
        for (float& t : lamp) t = 0.0f;
        for (float& t : lamp4) t = 0.0f;
        forgetLists();
        setTuneCents (tune);
    }
    int model() const noexcept { return generator; }

    // The Lincolnwood's dividers (TubeDividers.h) have outputs of their own for the neons: lamp, and lamp4 for the 4'. On the H25R's generator every key reads sq.
    bool hasLamps() const noexcept { return generator == GenLincolnwood; }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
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
        for (auto& s : lamp) s = 0.0f;
        for (auto& s : lamp4) s = 0.0f;
        for (auto& s : v1z) s = 0.0f;
    }

    // The master frequencies change only with the tuning, so they are worked out here and not per sample.
    void setTuneCents (double cents)
    {
        tune = cents;
        const double tuneMul = std::pow (2.0, cents / 1200.0);
        for (int fam = 0; fam < 12; ++fam)
            hz[fam] = (generator == GenMX1 ? 2.0e6 / kTopOctaveMX1[fam] : 440.0 * std::pow (2.0, (masterMidi[fam] - 69) / 12.0)) * tuneMul;
    }

    double masterHz (int fam) const { return hz[fam]; }

    // Advance one sample. pitchMul carries vibrato and glide, one ratio per master (C, C#, ... B): the glide
    // drops each master by its own amount.
    // need (optional): bit i of need[i / 64] set = tone i is read this sample. The other divider
    // tones are not worked out (sq[i] keeps an old value): a tone is a pure function of the
    // masters' phase and count, so the ones that are worked out come out exactly the same.
    // The V1 tones (masters) are always worked out. needLamp and needLamp4: the same for lamp and lamp4, read only with hasLamps().
    void tick (const double (&pitchMul)[12], const uint64_t* need = nullptr, const uint64_t* needLamp = nullptr, const uint64_t* needLamp4 = nullptr) noexcept
    {
        for (int fam = 0; fam < 12; ++fam)
        {
            const double inc = masterHz (fam) / sr * pitchMul[fam];
            incNow[fam] = inc;
            phase[fam] += inc;
            if (phase[fam] >= 1.0) { phase[fam] -= 1.0; ++counter[fam]; }
        }

        // the masters: the V1's class-C plate current pulse, or the H25R's
        for (int fam = 0; fam < 12; ++fam)
            v1z[fam] = generator == GenMX1 ? squareAt (phase[fam], incNow[fam]) : generator == GenH25R ? h25PulseAt (fam) : pulseAt (fam) * kV1Gain;

        for (int i = numTones - 12; i < numTones; ++i) sq[i] = v1z[family[i]];   // the masters are the top twelve

        // the dividers read this sample
        if (! hasLamps())
        {
            listTones (need, listed, list, numListed);
            for (int j = 0; j < numListed; ++j) sq[list[j]] = toneAt (family[list[j]], octavesBelowMaster[list[j]]);
            return;
        }
        for (int i = numTones - 12; i < numTones; ++i) lamp[i] = lamp4[i] = v1z[family[i]];
        const uint64_t all = ~(uint64_t) 0, contacts[2] = { need != nullptr ? need[0] : all, need != nullptr ? need[1] : all },
                       lamps[2] = { needLamp != nullptr ? needLamp[0] : all, needLamp != nullptr ? needLamp[1] : all },
                       lamps4[2] = { needLamp4 != nullptr ? needLamp4[0] : all, needLamp4 != nullptr ? needLamp4[1] : all };
        const uint64_t any[2] = { contacts[0] | lamps[0] | lamps4[0], contacts[1] | lamps[1] | lamps4[1] };
        listTones (any, anyListed, anyList, numAny);
        whereStagesAre();
        tubeTones (tubeWaves->contact, tubeContacts, contacts, sq);
        tubeTones (tubeWaves->lamp, tubeLamps, lamps, lamp);
        tubeTones (tubeWaves->lamp4, tubeLamps4, lamps4, lamp4);
    }

    // The same ratio for all twelve.
    void tick (double pitchMul, const uint64_t* need = nullptr) noexcept
    {
        double all[12];
        for (double& m : all) m = pitchMul;
        tick (all, need);
    }

    // Any stage of a family (used by the pedal dividers, which count further down).
    float squareForMidi (int midi) const noexcept
    {
        const int fam = ((midi % 12) + 12) % 12;
        const int n = (masterMidi[fam] - midi) / 12;
        return n <= 0 ? v1z[fam] : toneAt (fam, n);
    }

    float lamp[kMaxTones + 1] {}; // the same tones as the neons pass them (hasLamps() only)
    float lamp4[kMaxTones + 1] {}; // and as those of the 4' pass them
    float sq[kMaxTones + 1] {}; // raw tone: the divider wave at the key contacts, the cosine-cap pulse from the V1 masters

private:
    // Level of the V1 tones: the same RMS as a divider wave (about 0.93). The schematic gives the
    // V1 its smoother shape, not a lower level (owner, 2026-12-04); before, the V1 tones sat about
    // 4 dB under the dividers, a level kept from an earlier V1 shape with no source behind it.
    static constexpr float kV1Gain = 2.45f;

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

    // The H25R's master: a jump up at phase 0, high, then a short straight fall. The dividers' swing (-1 to 1), zero mean.
    float h25PulseAt (int fam) const noexcept
    {
        constexpr double top = kH25High - 0.5 * kH25Fall, bottom = kH25High + 0.5 * kH25Fall;
        const double ph = phase[fam], dt = incNow[fam];
        double v = ph < top ? 1.0 : ph < bottom ? (bottom - ph) / kH25Fall : 0.0;
        v += 0.5 * polyBlep (ph, dt);
        const double p1 = ph < top ? ph + 1.0 - top : ph - top, p2 = ph < bottom ? ph + 1.0 - bottom : ph - bottom;
        v += dt / kH25Fall * (polyBlamp (p2, dt) - polyBlamp (p1, dt));
        return (float) (2.0 * (v - kH25High));
    }

    // Shape of divider stage n (1 = first divider): see the header. Stage 2 lies halfway between
    // the two measured shapes.
    struct DividerShape { double riseStart, riseWidth, riseSlope, mean; };
    static constexpr int kMaxStage = 8; // the pedal dividers count one stage further than the generator (C1 = stage 6)
    static constexpr DividerShape dividerShape (int n) noexcept
    {
        const double k = n <= 1 ? 0.0 : n == 2 ? 0.5 : 1.0;
        const double s = kStage1Start + (kStage3Start - kStage1Start) * k;
        const double w = kStage1Width + (kStage3Width - kStage1Width) * k;
        // slope step at the start of the rise, per unit of phase: 2 x (pi/2) / width; mean of the wave
        return { s, w, kPi / w, -s + (1.0 - s - w) + w * (4.0 / kPi - 1.0) };
    }

    // Divider stage n >= 1, band-limited, zero mean. Phase 0 is the fall: the stage counts the
    // master's cycles, so it falls when its own count and the count of every stage above it
    // wrap together. The fall is a jump (PolyBLEP); the start of the rise is a corner, where the
    // slope steps up by riseSlope (PolyBLAMP); the top of the quarter sine is smooth.
    float toneAt (int fam, int n) const noexcept
    {
        if (generator == GenH25R) return h25ToneAt (fam, n);
        if (generator == GenMX1)
        {
            const double divide = (double) (1u << n);
            return squareAt (((double) (counter[fam] & ((1u << n) - 1u)) + phase[fam]) / divide, incNow[fam] / divide);
        }
        const DividerShape& sh = shapes[n < kMaxStage ? n : kMaxStage];
        const uint32_t mask = (1u << n) - 1u;
        const double div = (double) (1u << n);
        const double ph = ((double) (counter[fam] & mask) + phase[fam]) / div;
        const double dt = incNow[fam] / div;
        double v = ph < sh.riseStart                ? -1.0
                 : ph < sh.riseStart + sh.riseWidth ? 2.0 * std::sin (0.5 * kPi * (ph - sh.riseStart) / sh.riseWidth) - 1.0
                                                    : 1.0;
        v -= polyBlep (ph, dt);
        double pr = ph - sh.riseStart; if (pr < 0.0) pr += 1.0;
        v += sh.riseSlope * dt * polyBlamp (pr, dt);
        return (float) (v - sh.mean);
    }

    // The MX-1's: low for half the cycle, high for the other.
    static float squareAt (double ph, double dt) noexcept
    {
        return (ph < 0.5 ? -1.0f : 1.0f) - polyBlep (ph, dt) + polyBlep (ph < 0.5 ? ph + 0.5 : ph - 0.5, dt);
    }
    // its top octave chip's divisors of 2 MHz, C9 and C#8 to B8: within 2 cents of equal temperament
    static constexpr double kTopOctaveMX1[12] = { 239, 451, 426, 402, 379, 358, 338, 319, 301, 284, 268, 253 };

    // The same from the circuit. Here a stage switches when the plates of the one above it rise (its triode's plate falls then), not when
    // they fall: 2^(n-1) - 1 cycles of the master later.
    // First where every stage stands, once for its three outputs; then, for each output, all its tones at once in short passes that the
    // compiler can do several at a time (owner, 2027-01-01: it is the costly part of a full organ).
    void whereStagesAre() noexcept
    {
        for (int j = 0; j < numAny; ++j)
        {
            const int i = anyList[j], fam = family[i];
            const uint32_t cycles = 1u << octavesBelowMaster[i];
            const double div = oneOver[octavesBelowMaster[i]];
            const double ph = ((double) ((counter[fam] + 1u - (cycles >> 1)) & (cycles - 1u)) + phase[fam]) * div;
            const double dt = incNow[fam] * div;
            const int high = ph < 0.5 ? 0 : 1;
            stageHalf[i] = high;
            stageTime[i] = ph - 0.5 * high;
            stageStep[i] = dt;
        }
    }

    // One output: its tones and, for each, the half of the wave it is in, looked up again only when that changes.
    struct TubeOutput
    {
        uint64_t listed[2] {};
        int tones[kMaxTones] {}, count = 0, half[kMaxTones] {};
        double level[kMaxTones] {}, corners[kMaxTones] {}, ra[kMaxTones] {}, rb[kMaxTones] {};
        float a[kMaxTones] {}, b[kMaxTones] {};
        void forget() noexcept { listed[0] = listed[1] = 0; count = 0; }
    };
    void tubeTones (const tubes::Wave* waves, TubeOutput& o, const uint64_t* need, float* out) noexcept
    {
        if (need[0] != o.listed[0] || need[1] != o.listed[1])
        {
            listTones (need, o.listed, o.tones, o.count);
            for (int& h : o.half) h = -1;
        }
        const int count = o.count;
        double t[kMaxTones], dt[kMaxTones], edges[kMaxTones];
        for (int j = 0; j < count; ++j)
        {
            const int i = o.tones[j], high = stageHalf[i];
            t[j] = stageTime[i]; dt[j] = stageStep[i];
            if (high != o.half[j])
            {
                const tubes::Wave& w = waves[i];
                const auto& h = w.half[high];
                o.half[j] = high;
                o.level[j] = h.level; o.corners[j] = -(w.corner[0] + w.corner[1]);
                o.a[j] = (float) h.a; o.ra[j] = h.ra; o.b[j] = (float) h.b; o.rb[j] = h.rb;
            }
        }
        for (int j = 0; j < count; ++j) edges[j] = o.corners[j] * dt[j] * dt[j] * (1.0 / 12.0);   // less the PolyBLAMP's own mean
        for (int j = 0; j < count; ++j)
            if (t[j] < dt[j] || t[j] > 0.5 - dt[j])   // beside a step
            {
                const tubes::Wave& w = waves[o.tones[j]];
                const double here = t[j] + 0.5 * o.half[j], there = o.half[j] == 0 ? here + 0.5 : here - 0.5;   // since the step at 0, and since the one at 0.5
                edges[j] += 0.5 * (w.jump[0] * polyBlep (here, dt[j]) + w.jump[1] * polyBlep (there, dt[j]))
                          + dt[j] * (w.corner[0] * polyBlamp (here, dt[j]) + w.corner[1] * polyBlamp (there, dt[j]));
            }
        float level[kMaxTones], ta[kMaxTones], tb[kMaxTones], value[kMaxTones];
        for (int j = 0; j < count; ++j) level[j] = (float) (o.level[j] + edges[j]);
        for (int j = 0; j < count; ++j) ta[j] = tubes::decayEnd ((float) (o.ra[j] * t[j]));
        for (int j = 0; j < count; ++j) tb[j] = tubes::decayEnd ((float) (o.rb[j] * t[j]));
        for (int j = 0; j < count; ++j) value[j] = level[j] + o.a[j] * tubes::decayTo (ta[j]) + o.b[j] * tubes::decayTo (tb[j]);
        for (int j = 0; j < count; ++j) out[o.tones[j]] = value[j];
    }
    static constexpr double oneOver[kMaxStage + 1] = { 1.0, 0.5, 0.25, 0.125, 0.0625, 0.03125, 0.015625, 0.0078125, 0.00390625 };

    // Every Lincolnwood divider's three waves, at the level of the shape above for its stage. Made once, by the first generator.
    struct TubeWaves
    {
        tubes::Wave lamp[kFirstMasterTone], lamp4[kFirstMasterTone], contact[kFirstMasterTone];
        TubeWaves()
        {
            for (int i = 0; i < kFirstMasterTone; ++i)
            {
                const int midi = kBaseMidi + i, n = (kFirstMasterTone + 11 - i) / 12;
                const double hz = 440.0 * std::pow (2.0, (midi - 69) / 12.0), rms = dividerRms (n);
                lamp[i] = tubes::lampWave (hz, rms);
                lamp4[i] = tubes::fourFootWave (midi % 12, n, hz, rms);
                contact[i] = tubes::contactWave (tubes::networkOf (midi % 12, n), hz, rms);
            }
        }
        static double dividerRms (int n)
        {
            const DividerShape sh = dividerShape (n);   // -1, a quarter sine from -1 to 1, 1
            const double top = 1.0 - sh.riseStart - sh.riseWidth, rise = sh.riseWidth * (3.0 - 8.0 / kPi);
            return std::sqrt (sh.riseStart + top + rise - sh.mean * sh.mean);
        }
    };
    static const TubeWaves& allTubeWaves() { static const TubeWaves waves; return waves; }

    // The same for the H25R: a jump down at phase 0, a corner at half the cycle, an exponential rise and the corner where the gate cuts it.
    float h25ToneAt (int fam, int n) const noexcept
    {
        const double div = (double) (1u << n);
        const double ph = ((double) (counter[fam] & ((1u << n) - 1u)) + phase[fam]) / div;
        const double dt = incNow[fam] / div;
        const H25Rise& r = h25Rise[n == 1 ? 0 : n >= (fam == 0 ? 7 : 6) ? 2 : 1];   // C has a seventh divider
        const double tau = kH25RiseTau * sr * dt, end = 0.5 + r.length * tau;        // in parts of the cycle
        double v = ph < 0.5 ? -1.0 : ph < end ? 2.0 * r.aim * (1.0 - std::exp ((0.5 - ph) / tau)) - 1.0 : 1.0;
        v -= polyBlep (ph, dt);
        const double p1 = ph < 0.5 ? ph + 0.5 : ph - 0.5, p2 = ph < end ? ph + 1.0 - end : ph - end;
        v += 2.0 / tau * dt * (r.aim * polyBlamp (p1, dt) - (r.aim - 1.0) * polyBlamp (p2, dt));
        return (float) (v - 2.0 * tau * ((r.aim - 1.0) * r.length - 1.0) - dt * dt / (6.0 * tau));   // zero mean; the last term is the PolyBLAMP's own
    }
    struct H25Rise { double aim, length; };   // length: until the gate cuts it, in time constants
    static H25Rise riseTo (double aim) { return { aim, -std::log (1.0 - 1.0 / aim) }; }
    static inline const H25Rise h25Rise[3] = { riseTo (kH25Aim1), riseTo (kH25Aim), riseTo (kH25AimLast) };

    // cosine cap constants: threshold, 1/(1 - threshold) for a peak of 1, corner slope step, mean
    static inline const double capCos   = std::cos (kPi * kD);
    static inline const double capScale = 1.0 / (1.0 - capCos);
    static inline const double capSlope = 2.0 * kPi * std::sin (kPi * kD) * capScale; // per unit of phase
    static inline const double capMean  = (std::sin (kPi * kD) / kPi - kD * capCos) * capScale;

    // the divider tones a mask asks for (none: all of them); the list is made again only when the mask changes
    void forgetLists() noexcept
    {
        for (int i = 0; i < 2; ++i) listed[i] = anyListed[i] = 0;
        numListed = numAny = 0;
        tubeContacts.forget(); tubeLamps.forget(); tubeLamps4.forget();
    }
    void listTones (const uint64_t* mask, uint64_t (&was)[2], int (&tones)[kMaxTones], int& count) const noexcept
    {
        const uint64_t wanted[2] = { mask != nullptr ? mask[0] : ~(uint64_t) 0, mask != nullptr ? mask[1] : ~(uint64_t) 0 };
        if (wanted[0] == was[0] && wanted[1] == was[1]) return;
        was[0] = wanted[0]; was[1] = wanted[1];
        count = 0;
        for (int i = 0; i < numTones - 12; ++i)
            if (((wanted[i >> 6] >> (i & 63)) & 1u) != 0) tones[count++] = i;
    }

    double sr = 48000.0;
    DividerShape shapes[kMaxStage + 1] {};
    float v1z[12] {};
    double hz[12] {};
    int masterMidi[12] {};
    int generator = GenLincolnwood, numTones = kNumTones;
    double tune = 0.0;   // cents
    double phase[12] {};
    double incNow[12] {};
    uint32_t counter[12] {};
    int family[kMaxTones] {};
    int octavesBelowMaster[kMaxTones] {};
    uint64_t listed[2] {};   // the tones in 'list' (tick)
    int list[kMaxTones] {}, numListed = 0;
    uint64_t anyListed[2] {};   // the same for the tubes' stages that any output is read from
    int anyList[kMaxTones] {}, numAny = 0;
    int stageHalf[kMaxTones] {};
    double stageTime[kMaxTones] {}, stageStep[kMaxTones] {};   // since its last step and per sample, in parts of its cycle
    TubeOutput tubeContacts, tubeLamps, tubeLamps4;
    const TubeWaves* tubeWaves = &allTubeWaves();
};
} // namespace lowrey
