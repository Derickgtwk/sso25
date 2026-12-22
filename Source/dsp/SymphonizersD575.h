#pragma once

// The Lowrey D575 Cotillion's Symphonizers (owner, 2026-12-22: the D575 as a third Symphonizer model
// beside the GAK25H and the H25-4). Source: the D575 service manual (owner's paid copy), Specifications
// pp. 6-7 and 12, Circuit Description pp. 30-39, Schematics 6 (DC Control), 7 (Orchestral Symphonizer
// Keyers), 8 (Vibes/Harmonic Filters), 9 (Orchestral Symphonizer Filters), 10 (Solo Symphonizer),
// 11 (Solo Vibrato) and 12 (Bass Filters). Analysis first (CLAUDE.md), then the model.
//
// ORCHESTRAL SYMPHONIZER (Sch. 6-9)
// - Two programmable oscillators make the frequencies of up to EIGHT upper keys; each has dividers for
//   4', 8' and 16'. "Assignment of frequencies to dividers ... is made in order based on the last played
//   note": a new key takes the next of the eight in turn (after eight, the first again). The plugin's
//   divider squares (the organ's own tones) stand in for the POP outputs; the eight slots and their order
//   are the D575's.
// - Three keyers per frequency: percussion / slow attack, brass, clarinet.
//   * Brass: the keying voltage (on the brass enable line) charges 2.2 uF; "as the keying voltage applied
//     to the brass keyer increases, the audio output waveform changes in amplitude and duty cycle", the
//     breathy brass: a pulse (the audio developed across 200P) whose width grows with the keying voltage.
//     Trombone and Bassoon lower the brass enable line (Q16). The vibrato control modulates the line:
//     tremolo on the brass (Q15).
//   * Percussion: the key's voltage on a 1 uF capacitor gives a pulse to the keyer; its length is set by
//     the preset's snub switcher (Q9-Q11) and the Sustain control (Q19); each first keydown empties the
//     sustain capacitors (Q20).
//   * Slow attack (Accordion, French Accordion): 470K into .33 uF: about 155 ms.
// - Repeat (pushbutton, speed control): the repeat oscillator retriggers the percussion keyers of Banjo,
//   Xylophone/Bells, Guitar, Mandolin, Harmonic 2 2/3, Harmonic 4 and Vibes/Marimba; Marimba, Mandolin and
//   Xylophone ALTERNATE (exclusive-OR cascade: the odd and the even held notes take turns, after all of them
//   sounded together for the keydown delay pulse, .33 uF).
// - Vibrato 6.25 Hz (Q5/Q6), depth by the Vibrato control, held off by the keydown delay trigger at the
//   first keydown (delayed vibrato), disabled for Piano, Harpsichord, Clavecin, Bells and Banjo; Hawaiian
//   Guitar gets vibrato even at the control's minimum (33K switched in series, Q13); with Vibes it becomes
//   the tremolo of the 16' (IC17).
// - Sources (Specifications p. 6): Hawaiian Guitar 8' saw; Harpsichord, Piano 16' saw; Clavecin 16' brass;
//   Banjo 16' saw; Xylophone/Bells 4' sine with strike tone; Guitar 16' brass through the VCF; Mandolin 8'
//   saw; Harmonic 2 2/3 and Harmonic 4 sines; Vibes/Marimba 4' and 16' sines; Trombone, Trumpet, Wow 16'
//   brass through the VCF; Post Horn, Bassoon 16' brass; Clarinet 16' square; Accordion 16' square + 8'
//   saw; French Accordion 8' square + 8' saw (its saw also to the three channel chorus). The sines are the
//   divider squares through per-octave filters that leave only the fundamental (Sch. 8).
// - VCF (Sch. 9, IC6): a four-pole low-pass with voltage-controlled frequency and resonance, for Wow,
//   Trumpet, Trombone and Guitar. Its tuning = a coarse adjustment + the octave code of the key (the
//   D/A IC1B: -3.1 V for the lowest group to +3.5 V for the highest; Trumpet and Trombone switch it to
//   -11 V, no tracking) + the filter envelope (IC3: at the first keydown a ramp through the preset's attack
//   resistor until a comparator, then back): a sweep of harmonics on each phrase.
// - Voicing networks after each switcher (Sch. 9), read as a high-pass (series capacitor) and a low-pass
//   (resistor into a shunt capacitor); their values are on the drawing, how they load each other is not:
//   the corner frequencies below are ESTIMATES from those pairs.
// - Orch. Chorus couples the Orchestral audio into the three channel chorus (here the Ensemble).
//
// SOLO SYMPHONIZER (Sch. 10-11): its own programmable oscillator on the HIGHEST upper key (one note), the
//   Tuning control on it; divided to 16' (Jazz Flute 8'); a sawtooth generator; a comparator turns it into
//   a pulse (not for Piano), whose width narrows as a 1 uF capacitor charges after the key for Trumpet,
//   Trombone, Oboe and Sax ("breathiness") and moves with the tremolo; a four-pole VCF tuned by the
//   preset (tracking the octave code for Jazz Guitar, Jazz Flute and Vibes); Trumpet and Trombone get a
//   bandwidth tuning pulse at keydown (a ramp to +7.4 V, steeper for the Trumpet: 50K against 100K);
//   an envelope VCA (percussive for Piano, Vibes, Jazz Guitar through Q18 and .33 uF; keyed for the rest);
//   the tremolo oscillator (Tremolo Speed, Tremolo Depth: vibrato, tremolo, pulse width), held off at
//   keydown (.33 uF), none for Piano; Vibes have a preset tremolo; Jazz Flute = 8' with a burst of 4' and
//   noise at keydown, then 8' with a little 4' and noise.
//
// DOUBLE BASS (Sch. 12): the bass oscillator (pedal, 16') chops a keyed voltage, a .047 turns it into a
//   sawtooth, into the chorus input (the three channel chorus): here the Ensemble.
//
// Estimates are marked ESTIMATE where they are made. Every level is trimmed against the H25-4 Trumpet.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "SymphonizersH25.h"

namespace lowrey
{
namespace d575
{
inline constexpr double kPi = 3.141592653589793;

// a four-pole transistor-ladder-like low-pass with resonance (the CEM-type VCF of Sch. 9 and 10)
struct Ladder4
{
    double g = 0.5, k = 0.0, s[4] {};
    void set (double fc, double res, double sr) noexcept
    {
        fc = std::clamp (fc, 20.0, 0.42 * sr);
        g = 1.0 - std::exp (-2.0 * kPi * fc / sr);
        k = 3.6 * std::clamp (res, 0.0, 0.95);
    }
    double process (double x) noexcept
    {
        double u = std::tanh (x - k * s[3]);
        for (auto& z : s) { z += g * (u - z); u = z; }
        for (auto& z : s) if (std::fabs (z) < 1.0e-15) z = 0.0;
        return s[3] * (1.0 + 0.5 * k);
    }
    void reset() noexcept { std::memset (s, 0, sizeof (s)); }
};

inline double keyHz (int k, double tuneCents) noexcept   // key 0 = plugin C2 at 8'
{
    return 65.40639 * std::pow (2.0, (k + tuneCents / 100.0) / 12.0);
}
} // namespace d575

// ===================================================================================================
class OrchestralD575
{
public:
    static constexpr int kNumKeys = 61, kSlots = 8;
    enum Preset { Off = 0, HawaiianGuitar, Harpsichord, Piano, Clavecin, Banjo, Xylophone, Guitar, Mandolin,
                  Harmonic223, Harmonic4, Vibes, Trombone, PostHorn, Trumpet, Clarinet, Wow, Bassoon,
                  Accordion, FrenchAccordion, kNumPresets };
    enum Kind { Perc, Brass, Clar, Slow };

    static constexpr Kind kindOf (int p) noexcept
    {
        return p <= Vibes ? Perc : p == Clarinet ? Clar : p >= Accordion ? Slow : Brass;
    }
    static constexpr bool repeats (int p) noexcept
    {
        return p == Banjo || p == Xylophone || p == Guitar || p == Mandolin || p == Harmonic223 || p == Harmonic4 || p == Vibes;
    }
    static constexpr bool alternates (int p) noexcept { return p == Xylophone || p == Mandolin || p == Vibes; }
    static constexpr bool noVibrato (int p) noexcept
    {
        return p == Piano || p == Harpsichord || p == Clavecin || p == Xylophone || p == Banjo;
    }
    static constexpr bool usesVcf (int p) noexcept { return p == Wow || p == Trumpet || p == Trombone || p == Guitar; }

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        for (int k = 0; k < kNumKeys; ++k)
        {
            for (int f = 0; f < 5; ++f) tone[f][k] = h25::toneFor (k, f - 1);   // 16', 8', 4', 2', 1'
            toneFifth[k] = h25::toneFor (k + 7, 1);                               // 2 2/3' (POP at 1 1/3')
            for (int f = 0; f < 3; ++f)
            {
                // the per-octave fundamental filters (Sch. 8): three poles at the note itself
                const double hz = d575::keyHz (k, 0.0) * (f == 0 ? 2.0 : f == 1 ? 0.5 : 3.0);   // 4', 16', 2 2/3'
                sineA[f][k] = 1.0 - std::exp (-2.0 * d575::kPi * std::min (hz * 1.1, 0.4 * sr) / sr);
            }
        }
        cBrassAtk = coef (0.045);    // ESTIMATE: 2.2 uF through the keyer's input (~20K)
        cBrassRel = coef (0.050);
        cClarAtk = coef (0.015);
        cClarRel = coef (0.040);
        cSlowAtk = coef (470e3 * 0.33e-6);   // 470K into .33 uF
        cSlowRel = coef (0.080);
        cFade = coef (0.010);
        cVibAmt = coef (0.15);
        for (int p = 1; p < kNumPresets; ++p)
        {
            lp[p].set (kVoice[p].lp, sr);
            hp[p].set (kVoice[p].hp, sr);
        }
        bassoonPk.setAnalog (0.0, 2.0 * d575::kPi * 600.0 / 1.6, 0.0, 1.0, 2.0 * d575::kPi * 600.0 / 1.6,
                             std::pow (2.0 * d575::kPi * 600.0, 2.0), sr);   // the bassoon net's bump (ESTIMATE)
        banjoHP.setAnalog (1.0, 0.0, 0.0, 1.0, 2.0 * d575::kPi * 700.0 / 1.8, std::pow (2.0 * d575::kPi * 700.0, 2.0), sr);
        dl.assign ((size_t) kDl, 0.0f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : slot) s = Slot {};
        std::memset (wasHeld, 0, sizeof (wasHeld));
        for (auto& f : lp) f.reset();
        for (auto& f : hp) f.reset();
        bassoonPk.reset(); banjoHP.reset();
        vcf.reset();
        std::fill (dl.begin(), dl.end(), 0.0f);
        dw = 0;
        next = 0; fEnv = 0.0; fRise = false; lastKey = 24;
        vibPh = 0.0; vibHold = 0.0; vibAmt = 0.0;
        repPh = 0.0; repTick = 0; delayRem = 0.0;
        gain = 0.0; shown = Off;
        live = false;
    }

    // p: 0 off .. 19; repeat: the Repeat pushbutton; chorus: Orch. Chorus; sustain, vibrato (0..1); volume
    void set (int p, bool repeatButton, bool orchChorus, float sustain, float vibrato, float volume) noexcept
    {
        preset = std::clamp (p, 0, (int) kNumPresets - 1);
        repeatOn = repeatButton;
        chorusOn = orchChorus;
        // the Symphonizer Sustain control (Q19): ESTIMATE 0.12 .. 2.5 s of decay
        susTau = 0.12 * std::pow (2.5 / 0.12, std::clamp ((double) sustain, 0.0, 1.0));
        vibDepth = std::clamp ((double) vibrato, 0.0, 1.0);
        vol = std::clamp ((double) volume, 0.0, 1.0);
    }
    void setRepeatPeriod (double sec) noexcept { repeatInc = 1.0 / (std::max (0.03, sec) * sr); }

    bool active() const noexcept { return preset != Off || live; }

    template <typename Need> void neededTones (const bool* upperHeld, Need&& need) noexcept
    {
        for (int i = 0; i < kSlots; ++i)
        {
            const int k = slot[i].key;
            if (k >= 0) { for (int f = 0; f < 5; ++f) need (tone[f][k]); need (toneFifth[k]); }
        }
        for (int k = 0; k < kNumKeys; ++k)
            if (upperHeld[k] && ! wasHeld[k]) { for (int f = 0; f < 5; ++f) need (tone[f][k]); need (toneFifth[k]); }
    }

    struct Out { float main = 0.0f, chorus = 0.0f; };

    Out process (const bool* upperHeld, const float* sq) noexcept
    {
        Out o;
        // the switchers: a new preset fades the old one out, then itself in (10 ms each)
        if (shown != preset) { gain -= gain * cFade * 3.0; if (gain < 1.0e-3) { gain = 0.0; shown = preset; for (auto& f : lp) f.reset(); for (auto& f : hp) f.reset(); vcf.reset(); } }
        else gain += ((preset != Off ? 1.0 : 0.0) - gain) * cFade;
        const int p = shown;
        const Kind kind = p == Off ? Brass : kindOf (p);

        // keys: new keydowns take the next of the eight frequencies in turn
        bool anyHeld = false, firstDown = false, anyDown = false;
        bool before = false;
        for (int k = 0; k < kNumKeys; ++k) before = before || wasHeld[k];
        for (int k = 0; k < kNumKeys; ++k)
        {
            const bool h = upperHeld[k] && preset != Off;
            if (h && ! wasHeld[k])
            {
                Slot& s = slot[next];
                s.key = k; s.held = true; s.trig = true; s.e = 0.0; for (auto& z : s.sz) for (auto& v : z) v = 0.0;
                next = (next + 1) % kSlots;
                anyDown = true;
                lastKey = k;
            }
            else if (! h && wasHeld[k])
                for (auto& s : slot) if (s.key == k) s.held = false;
            wasHeld[k] = h;
            anyHeld = anyHeld || h;
        }
        firstDown = anyDown && ! before;

        // the keydown delay trigger (.33 uF): vibrato held off, repeat oscillator reset, alternating repeat
        // waits; ESTIMATE 0.35 s for the vibrato hold, 60 ms for the repeat reset
        if (firstDown) { vibHold = 0.35 * sr; delayRem = 0.06 * sr; repPh = 0.0; repTick = 0; fEnv = 0.0; fRise = true; }
        if (vibHold > 0.0) vibHold -= 1.0;
        // repeat clock
        bool tick = false;
        const bool rep = repeatOn && repeats (p);
        if (rep && anyHeld)
        {
            if (delayRem > 0.0) delayRem -= 1.0;
            else { repPh += repeatInc; if (repPh >= 1.0) { repPh -= 1.0; tick = true; ++repTick; } }
        }

        // vibrato oscillator, 6.25 Hz
        vibPh += 6.25 / sr; if (vibPh >= 1.0) vibPh -= 1.0;
        const double vib = std::sin (2.0 * d575::kPi * vibPh);
        double depth = p == HawaiianGuitar ? std::max (vibDepth, 0.55) : vibDepth;
        if (p == Off || noVibrato (p) || vibHold > 0.0) depth = 0.0;
        vibAmt += (depth - vibAmt) * cVibAmt;

        // envelopes and the sources, summed by kind of audio
        double b16 = 0.0, s16 = 0.0, s8 = 0.0, q16 = 0.0, q8 = 0.0, sn4 = 0.0, sn16 = 0.0, snH = 0.0, strike = 0.0;
        bool anyEnv = false;
        int order = 0;
        const double sus = susTau * kVoice[p].sus;
        for (int i = 0; i < kSlots; ++i)
        {
            Slot& s = slot[(next + i) % kSlots];   // oldest first: the order the alternating repeat counts in
            if (s.key < 0) continue;
            const int k = s.key;
            const bool myTurn = ! alternates (p) || (order++ + repTick) % 2 == 0;
            if (s.trig || (tick && s.held && myTurn)) { if (kind == Perc) { s.e = 1.0; s.strike = 0.012 * sr; } s.trig = false; }
            switch (kind)
            {
                case Perc:  s.e -= s.e * coef (s.held || rep ? sus : std::min (sus, 0.18)); break;
                case Brass: s.e += ((s.held ? 1.0 : 0.0) - s.e) * (s.held ? cBrassAtk : cBrassRel); break;
                case Clar:  s.e += ((s.held ? 1.0 : 0.0) - s.e) * (s.held ? cClarAtk : cClarRel); break;
                case Slow:  s.e += ((s.held ? 1.0 : 0.0) - s.e) * (s.held ? cSlowAtk : cSlowRel); break;
            }
            if (s.e < 1.0e-5 && ! s.held) { s.e = 0.0; s.key = -1; for (auto& z : s.sz) for (auto& v : z) v = 0.0; continue; }
            anyEnv = true;
            const double e = s.e;
            const double x16 = sq[tone[0][k]], x8 = sq[tone[1][k]], x4 = sq[tone[2][k]], x2 = sq[tone[3][k]], x1 = sq[tone[4][k]];
            const double saw16 = (x16 + 0.5 * x8 + 0.25 * x4 + 0.125 * x2) / 1.875;
            const double saw8 = (x8 + 0.5 * x4 + 0.25 * x2 + 0.125 * x1) / 1.875;
            switch (p)
            {
                case HawaiianGuitar: case Mandolin: s8 += saw8 * e; break;
                case Harpsichord: case Piano: case Banjo: s16 += saw16 * e; break;
                case Clarinet: q16 += x16 * e; break;
                case Accordion: q16 += x16 * e; s8 += saw8 * e; break;
                case FrenchAccordion: q8 += x8 * e; s8 += saw8 * e; break;
                case Xylophone: case Harmonic4: case Vibes: case Harmonic223:
                {
                    // the fundamental filters (three poles at the note)
                    auto sine = [&] (int f, double x) { auto& z = s.sz[f]; const double a = sineA[f][k]; z[0] += a * (x - z[0]); z[1] += a * (z[0] - z[1]); z[2] += a * (z[1] - z[2]); return z[2] * 1.6; };
                    if (p == Harmonic223) snH += sine (2, sq[toneFifth[k]]) * e;
                    else sn4 += sine (0, x4) * e;
                    if (p == Vibes) sn16 += sine (1, x16) * e;
                    if (p == Xylophone && s.strike > 0.0) { strike += x1 * std::min (1.0, s.strike / (0.004 * sr)); s.strike -= 1.0; }
                    break;
                }
                default:
                {
                    // the brass keyer: a pulse whose width grows with the keying voltage (10 % .. 38 %, ESTIMATE)
                    const double duty = 0.10 + 0.28 * e;
                    const double pulse = (saw16 > 1.0 - 2.0 * duty ? 1.0 : 0.0) - duty;
                    b16 += pulse * 2.0 * e * (p == Trombone || p == Bassoon ? 0.75 : 1.0);
                    break;
                }
            }
        }

        // the brass tremolo (Q15) and the Vibes' 16' tremolo (IC17)
        if (kind == Brass) b16 *= 1.0 - 0.25 * vibAmt * (0.5 + 0.5 * vib);
        if (p == Vibes) sn16 *= 1.0 - 0.8 * std::min (1.0, vibDepth * 1.4) * (0.5 + 0.5 * vib);

        // the filter envelope (IC3): a ramp up through the preset's attack resistor, then back down
        if (usesVcf (p))
        {
            const Vcf& f = vcfOf (p);
            if (fRise) { fEnv += (1.05 - fEnv) * coef (f.attack); if (fEnv >= 1.0) { fEnv = 1.0; fRise = false; } }
            else fEnv -= fEnv * coef (f.decay);
            if (((++vcfTick) & 15) == 0)
            {
                const double track = f.tracks ? std::pow (2.0, (lastKey - 24) / 12.0 * 0.8) : 1.0;
                vcf.set (f.base * track * std::pow (f.sweep, fEnv), f.res, sr);
            }
        }

        double y = 0.0;
        switch (p)
        {
            case Off: break;
            case Wow: case Trumpet: case Trombone: case Guitar: y = vcf.process (b16 * 0.7); break;
            case Clavecin: case PostHorn: y = b16; break;
            case Bassoon: y = bassoonPk.process (b16) * 0.6 + b16 * 0.3; break;
            case Banjo: y = banjoHP.process (s16); break;
            case HawaiianGuitar: case Mandolin: y = s8; break;
            case Harpsichord: case Piano: y = s16; break;
            case Clarinet: y = q16; break;
            case Accordion: y = 0.6 * q16 + 0.6 * s8; break;
            case FrenchAccordion: y = 0.6 * q8 + 0.6 * s8; break;
            case Xylophone: y = sn4 + 0.25 * strike; break;
            case Harmonic4: y = sn4; break;
            case Harmonic223: y = snH; break;
            case Vibes: y = sn4 + 0.8 * sn16; break;
            default: break;
        }
        if (p != Off) y = hp[p].hp (lp[p].lp (y)) * kVoice[p].trim;
        y *= gain * vol * kOutputScale;

        // the vibrato: the POP clocks swing (here a short swinging delay, +-14 cents at full, ESTIMATE)
        dl[(size_t) dw] = (float) y;
        double out = y;
        if (vibAmt > 1.0e-4)
        {
            const double d = (0.0015 + 0.00035 * vibAmt * vib) * sr;
            double rp = (double) dw - d;
            while (rp < 0.0) rp += kDl;
            const int i0 = (int) rp;
            const double fr = rp - i0;
            out = dl[(size_t) i0] + (dl[(size_t) ((i0 + 1) & (kDl - 1))] - dl[(size_t) i0]) * fr;
        }
        dw = (dw + 1) & (kDl - 1);

        // Orch. Chorus: the Orchestral audio also into the three channel chorus; French Accordion's 8' saw always
        o.main = (float) out;
        o.chorus = (float) ((chorusOn ? out : 0.0) + (p == FrenchAccordion ? s8 * 0.5 * gain * vol * kOutputScale : 0.0));
        live = anyEnv || gain > 0.0 || std::fabs (out) > 1.0e-7;
        return o;
    }

    static constexpr const char* kNames[kNumPresets] = { "Off", "Hawaiian Guitar", "Harpsichord", "Piano", "Clavecin",
        "Banjo", "Xylophone/Bells", "Guitar", "Mandolin", "Harmonic 2 2/3", "Harmonic 4", "Vibes/Marimba", "Trombone",
        "Post Horn", "Trumpet", "Clarinet", "Wow", "Bassoon", "Accordion", "French Accordion" };

private:
    struct Slot { int key = -1; bool held = false, trig = false; double e = 0.0, strike = 0.0; double sz[3][3] {}; };
    struct Voice { double lp, hp, trim, sus; };
    struct Vcf { double base, sweep, res, attack, decay; bool tracks; };

    // the voicing networks of Sch. 9 (low-pass, high-pass corners: ESTIMATES from the drawn R-C pairs),
    // a level trim (against the H25-4 Trumpet), and the snub (how fast the percussion falls, x Sustain)
    static constexpr Voice kVoice[kNumPresets] = {
        { 20000, 20, 0, 1 },
        { 2200, 250, 1.51, 1.0 },  // Hawaiian Guitar: 18K .0012 / .022
        { 4500, 380, 2.83, 0.6 },  // Harpsichord: 6.8K .01, .0068
        { 1600, 110, 1.42, 1.0 },  // Piano: 39K .033, .027 / 8.2K
        { 7000, 500, 2.37, 0.5 },  // Clavecin: 15K .0015 / .047 6.8K
        { 5000, 150, 3.16, 0.45 }, // Banjo: active high-passes IC10A/B (110K .0039, 240K .015)
        { 9000, 200, 2.81, 0.35 }, // Xylophone/Bells
        { 3000, 110, 2.45, 0.7 },  // Guitar (after the VCF): 5.6K .047 / .22 6.8K
        { 3000, 300, 2.92, 0.4 },  // Mandolin: 15K .0068 / .01
        { 9000, 150, 1.64, 0.7 },  // Harmonic 2 2/3
        { 9000, 150, 1.59, 0.7 },  // Harmonic 4
        { 9000, 80, 1.00, 1.2 },   // Vibes/Marimba
        { 9000, 110, 1.95, 1 },    // Trombone (after the VCF): 15K .001 / .15 10K
        { 2300, 180, 0.73, 1 },    // Post Horn: 10K .0068 / .027 33K
        { 2600, 380, 2.67, 1 },    // Trumpet (after the VCF): 15K .0047 / .033 10K
        { 1100, 100, 0.62, 1 },    // Clarinet: Q30, 15K .022, 39K
        { 3200, 72, 1.33, 1 },     // Wow (after the VCF): 15K .0033 / .1 22K
        { 900, 90, 2.01, 1 },      // Bassoon: IC5B, 10K .0033 / .027 / .068
        { 3000, 150, 1.09, 1 },    // Accordion: 47K .0068 / .015 33K
        { 3000, 150, 0.64, 1 } };  // French Accordion
    static const Vcf& vcfOf (int p) noexcept
    {
        // the VCF per preset: base corner, sweep ratio at the envelope's top, resonance, the envelope's
        // attack and decay, octave tracking (Trumpet and Trombone: none). ESTIMATES, from the attack
        // switcher resistors (Guitar 10K fast; Wow 100K slow) and the description.
        static constexpr Vcf guitar   { 700.0, 7.0, 0.35, 0.003, 0.30, true };
        static constexpr Vcf trombone { 450.0, 4.0, 0.20, 0.060, 0.25, false };
        static constexpr Vcf trumpet  { 800.0, 4.0, 0.25, 0.030, 0.18, false };
        static constexpr Vcf wow      { 260.0, 10.0, 0.70, 0.250, 0.60, true };
        return p == Guitar ? guitar : p == Trombone ? trombone : p == Trumpet ? trumpet : wow;
    }
    static constexpr double kOutputScale = 0.11;
    static constexpr int kDl = 1024;

    double coef (double tau) const noexcept { return 1.0 - std::exp (-1.0 / (std::max (1.0e-4, tau) * sr)); }

    double sr = 48000.0;
    int tone[5][kNumKeys] {}, toneFifth[kNumKeys] {};
    double sineA[3][kNumKeys] {};
    Slot slot[kSlots];
    bool wasHeld[kNumKeys] {};
    int next = 0, lastKey = 24, preset = Off, shown = Off, repTick = 0;
    unsigned vcfTick = 0;
    bool repeatOn = false, chorusOn = false, fRise = false, live = false;
    double susTau = 0.6, vibDepth = 0.0, vol = 0.7, repeatInc = 0.0, repPh = 0.0, delayRem = 0.0;
    double vibPh = 0.0, vibHold = 0.0, vibAmt = 0.0, fEnv = 0.0, gain = 0.0;
    double cBrassAtk = 0, cBrassRel = 0, cClarAtk = 0, cClarRel = 0, cSlowAtk = 0, cSlowRel = 0, cFade = 0, cVibAmt = 0;
    h25::LP1 lp[kNumPresets], hp[kNumPresets];
    Biquad bassoonPk, banjoHP;
    d575::Ladder4 vcf;
    std::vector<float> dl;
    int dw = 0;
};

// ===================================================================================================
class SoloD575
{
public:
    static constexpr int kNumKeys = 61;
    enum Preset { Off = 0, JazzGuitar, Piano, Vibes, Sax, Oboe, JazzFlute, Clarinet, Trombone, Trumpet, kNumPresets };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        cFade = coef (0.010);
        cBreath = coef (1.0e3 * 1.0e-6 * 150.0);   // the 1 uF charging after the key (ESTIMATE ~0.15 s)
        noiseLP.set (3500.0, sr);
        flute4.set (4000.0, sr);
        reset();
    }
    void reset() noexcept
    {
        ph = 0.0; ph4 = 0.0; key = -1; held = false; e = 0.0; breath = 0.0; tPulse = 0.0; tKey = 10.0;
        trPh = 0.0; gain = 0.0; shown = Off; vcf.reset(); noiseLP.reset(); flute4.reset();
        std::memset (wasHeld, 0, sizeof (wasHeld));
        live = false;
    }
    // p 0 off .. 9; tuning, tremolo depth, tremolo speed, volume (0..1); the organ's tuning in cents
    void set (int p, float tuning, float tremDepth, float tremSpeed, float volume, float organCents) noexcept
    {
        preset = std::clamp (p, 0, (int) kNumPresets - 1);
        tuneCents = organCents + (std::clamp ((double) tuning, 0.0, 1.0) - 0.5) * 100.0;   // +-50 cents (ESTIMATE)
        depth = std::clamp ((double) tremDepth, 0.0, 1.0);
        speedHz = 3.0 + 6.0 * std::clamp ((double) tremSpeed, 0.0, 1.0);   // ESTIMATE 3 .. 9 Hz
        vol = std::clamp ((double) volume, 0.0, 1.0);
    }
    bool active() const noexcept { return preset != Off || live; }

    float process (const bool* upperHeld) noexcept
    {
        if (shown != preset) { gain -= gain * cFade * 3.0; if (gain < 1.0e-3) { gain = 0.0; shown = preset; vcf.reset(); } }
        else gain += ((preset != Off ? 1.0 : 0.0) - gain) * cFade;
        const int p = shown;
        // the highest held upper key; a new top key is a new keydown
        int top = -1;
        bool newDown = false;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const bool h = upperHeld[k] && preset != Off;
            if (h && ! wasHeld[k]) newDown = true;
            wasHeld[k] = h;
            if (h) top = k;
        }
        if (top >= 0 && (top != key || ! held || newDown))
        {
            if (top != key || ! held) { tKey = 0.0; tPulse = 0.0; if (perc (p)) e = std::max (e, 0.0); }
            if (perc (p)) e = 1.0;
            key = top;
        }
        held = top >= 0;
        tKey += 1.0 / sr;
        tPulse += 1.0 / sr;
        if (key < 0) { live = false; return 0.0f; }

        // tremolo oscillator, held off for .33 uF after the key (ESTIMATE 0.3 s), none for Piano
        trPh += speedHz / sr; if (trPh >= 1.0) trPh -= 1.0;
        const double tr = std::sin (2.0 * d575::kPi * trPh);
        double d = p == Piano ? 0.0 : tKey < 0.3 ? 0.0 : std::min (1.0, (tKey - 0.3) / 0.3) * depth;
        if (p == JazzFlute) d *= 0.4;
        const double vibCents = 18.0 * d * tr;

        // the oscillator: 16' (Jazz Flute 8')
        const double hz = d575::keyHz (key, tuneCents + vibCents) * (p == JazzFlute ? 1.0 : 0.5);
        ph += hz / sr; if (ph >= 1.0) ph -= 1.0;
        ph4 += 2.0 * hz / sr; if (ph4 >= 1.0) ph4 -= 1.0;
        const double saw = 1.0 - 2.0 * ph;   // vertical rise, ramp down (as described)
        // the comparator (IC5A): a pulse, narrower as the breath capacitor charges (brass, reeds), its width
        // moved by the tremolo
        const bool reed = p == Trumpet || p == Trombone || p == Oboe || p == Sax;
        breath += ((held ? 1.0 : 0.0) - breath) * cBreath;
        if (! held) breath = 0.0;
        double x;
        if (p == Piano) x = saw;
        else
        {
            double width = p == Clarinet ? 0.5 : p == JazzGuitar ? 0.3 : 0.45;
            if (reed) width = 0.45 - 0.25 * breath + 0.08 * d * tr;
            width = std::clamp (width, 0.05, 0.6);
            x = (ph < width ? 1.0 : 0.0) - width;
            x *= 2.0;
        }
        // Vibes: 16' saw darkened, with a 4' sine (ESTIMATE of the mix)
        if (p == Vibes) x = 0.6 * saw + 0.6 * std::sin (2.0 * d575::kPi * ph4 * 2.0);
        // Jazz Flute: 8' with a burst of 4' and noise at keydown, then a little of both
        if (p == JazzFlute)
        {
            const double burst = tPulse < 0.06 ? 1.0 : 0.15;
            noise = noise * 1664525u + 1013904223u;
            const double n = noiseLP.lp (((double) (noise >> 8) / 8388608.0 - 1.0));
            x = std::sin (2.0 * d575::kPi * ph) * (tPulse < 0.06 ? 0.2 : 1.0) + flute4.lp (std::sin (2.0 * d575::kPi * ph4)) * burst * 0.6 + n * burst * 0.5;
        }

        // the VCF
        if (((++vcfTick) & 15) == 0)
        {
            const Vcf& f = vcfOf (p);
            double fc = f.base * (f.tracks ? std::pow (2.0, (key - 24) / 12.0 * 0.9) : 1.0);
            if (p == Trumpet || p == Trombone)
            {
                const double rise = p == Trumpet ? 0.04 : 0.08;   // the tuning pulse: 50K against 100K
                const double env = tPulse < rise ? tPulse / rise : std::max (0.0, 1.0 - (tPulse - rise) / rise);
                fc *= std::pow (3.0, env);
            }
            if (p == JazzGuitar) fc *= 1.0 + 3.0 * e;
            vcf.set (fc, f.res, sr);
        }
        double y = vcf.process (x * 0.6);

        // the envelope VCA
        if (perc (p))
        {
            const double tau = p == Piano ? 1.2 : p == Vibes ? 2.2 : 0.6;   // ESTIMATES (Q18, .33 uF)
            e -= e * coef (held ? tau : tau * 0.3);
        }
        else
        {
            const double atk = p == Clarinet ? 0.02 : p == JazzFlute ? 0.04 : 0.06;
            const double target = held && ! (p == JazzFlute && tPulse < 0.06) ? 1.0 : 0.0;
            e += (target - e) * coef (target > e ? atk : 0.07);
        }
        if (e < 1.0e-5 && ! held) e = 0.0;
        // tremolo (IC24): amplitude; Vibes keep a preset tremolo
        double am = 1.0 - 0.35 * d * (0.5 + 0.5 * tr);
        if (p == Vibes) am = 1.0 - 0.5 * (0.5 + 0.5 * tr);
        y *= e * am * gain * vol * kOutputScale * kTrim[p];
        live = e > 0.0 || gain > 0.0;
        return (float) y;
    }

    static constexpr const char* kNames[kNumPresets] = { "Off", "Jazz Guitar", "Piano", "Vibes", "Sax", "Oboe",
        "Jazz Flute", "Clarinet", "Trombone", "Trumpet" };

private:
    struct Vcf { double base, res; bool tracks; };
    static bool perc (int p) noexcept { return p == Piano || p == Vibes || p == JazzGuitar; }
    static const Vcf& vcfOf (int p) noexcept
    {
        // the preset's tuning of the VCF (Sch. 10 dividers): ESTIMATES
        static constexpr Vcf v[kNumPresets] = {
            { 2000, 0.0, false },
            { 700, 0.35, true },    // Jazz Guitar
            { 3000, 0.0, true },    // Piano
            { 900, 0.0, true },     // Vibes
            { 1500, 0.35, false },  // Sax
            { 2300, 0.6, false },   // Oboe
            { 2500, 0.0, true },    // Jazz Flute
            { 1300, 0.2, false },   // Clarinet
            { 700, 0.25, false },   // Trombone
            { 1300, 0.3, false } }; // Trumpet
        return v[p];
    }
    static constexpr double kTrim[kNumPresets] { 0, 1.68, 1.66, 2.64, 1.16, 1.24, 1.10, 0.90, 1.15, 1.15 };
    static constexpr double kOutputScale = 0.16;

    double coef (double tau) const noexcept { return 1.0 - std::exp (-1.0 / (std::max (1.0e-4, tau) * sr)); }

    double sr = 48000.0, ph = 0.0, ph4 = 0.0, e = 0.0, breath = 0.0, tPulse = 0.0, tKey = 10.0, trPh = 0.0, gain = 0.0;
    double tuneCents = 0.0, depth = 0.3, speedHz = 6.0, vol = 0.7, cFade = 0.0, cBreath = 0.0;
    int preset = Off, shown = Off, key = -1;
    unsigned vcfTick = 0;
    uint32_t noise = 22222u;
    bool held = false, live = false;
    bool wasHeld[kNumKeys] {};
    d575::Ladder4 vcf;
    h25::LP1 noiseLP, flute4;
};

// ===================================================================================================
// The Double Bass (Sch. 12): the pedal's 16' through a keyed chopper into a .047 sawtooth, to the chorus.
class DoubleBassD575
{
public:
    void prepare (double sampleRate) noexcept { sr = sampleRate; lp.set (900.0, sr); reset(); }
    void reset() noexcept { ph = 0.0; e = 0.0; key = -1; lp.reset(); }
    void set (bool lit, float volume, float organCents) noexcept { on = lit; vol = std::clamp ((double) volume, 0.0, 1.0); cents = organCents; }
    bool active() const noexcept { return on || e > 0.0; }
    // pedal: the lowest held pedal key (0 = C of 32.7 Hz at 16') or -1
    float process (int pedal) noexcept
    {
        if (pedal >= 0 && on) key = pedal;
        const bool h = pedal >= 0 && on;
        e += ((h ? 1.0 : 0.0) - e) * (1.0 - std::exp (-1.0 / ((h ? 0.03 : 0.35) * sr)));   // ESTIMATES
        if (! h && e < 1.0e-5) { e = 0.0; return 0.0f; }
        if (key < 0) return 0.0f;
        const double hz = 32.7032 * std::pow (2.0, (key + cents / 100.0) / 12.0);
        ph += hz / sr; if (ph >= 1.0) ph -= 1.0;
        return (float) (lp.lp (1.0 - 2.0 * ph) * e * vol * 0.22);
    }
private:
    double sr = 48000.0, ph = 0.0, e = 0.0, vol = 0.7, cents = 0.0;
    int key = -1;
    bool on = false;
    h25::LP1 lp;
};

} // namespace lowrey
