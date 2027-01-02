// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Filters.h"
#include "SymphonizerGenerator.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace lowrey
{

// The Symphonizer synthesizer (owner, 2026-12-22): it takes the place of the GAK25H Brass Symphonizer, with
// no preset buttons, only a strip of faders. It is not a model of one circuit; it is built from the parts the
// plugin's Symphonizers already have, each as a free control:
//   source    - the footages 16', 8', 4' as level faders (the GAK took 8' only, the H25/D575 8' + 16');
//               the wave: square, sawtooth or pulse. Since 2027-01-02 (owner) the synthesizer and the Solo have
//               a generator apart from the organ's for all three (SymphonizerGenerator.h), as the MX-1's do (`own`): they take the strip's tuning and
//               vibrato, sound the same on every organ, and follow the organ's vibrato and glide line. Only the
//               Double Bass still is as the synthesizer was before: Square and Saw the organ's own divider tones
//               (owner, 2026-12-22), as every Lowrey Symphonizer took them from its organ's generator:
//               Square = the divider square of each footage (the GAK brass, the Freeman); Saw = the
//               stairstep, each footage's square plus the octaves above at half, a quarter, an eighth, a
//               sixteenth (the H25/D575 TEK footages mixed, as the Choir does), whose harmonic n stands at
//               about 1/n as a sawtooth's. So they carry the generator's tuning, its divider shape, and the
//               organ's vibrato and glide line; the strip's own vibrato cannot bend them. Pulse is its own
//               band-limited oscillator, as the D575 Solo's comparator (IC5A) is, with a width and a slow
//               width sweep, and takes the strip's vibrato; it follows the organ's vibrato and glide line
//               too (organPitch), as the H25-4's and D575's glide detunes the master oscillator for every voice. The bank's 16' ends at C2: the lowest octave's
//               16' takes its own key an octave up (as the Choir and the Cello 16' do).
//   filter    - a state-variable filter, low / band / high pass (the GAK voicing nets are low-pass, peak and
//               high-pass shapes), with resonance (the D575 VCF) and key tracking
//   filter env- attack, decay, sustain, release: the Wow Wow (GAK) and the D575 VCF envelope are this
//   mixer     - (owner, 2026-12-24: the Brass Symphonizer's sum of sounds, lost with its buttons) the GAK's four
//               brass voicing networks side by side with the filter above, each with a level: see BrassNetworks
//   amp env   - attack, decay, sustain, release: the GAK keyer (attack, hold, release) and the H25/D575
//               percussion (sustain 0, short decay)
//   modulation- tremolo (the GAK and H25 brass tremolo: amplitude), and a delayed vibrato (the D575 Solo's
//               and Orchestral's: held off at the keydown)
//   repeat    - (the Orchestral Symphonizers', 2026-12-22) the held notes struck again and again, as the
//               D575's repeat oscillator retriggers its percussion keyers (Mandolin, Banjo, Xylophone): each
//               tick discharges the volume and filter envelopes to a fifth of where they are, through a
//               short RC (kSnub) as a keyer's capacitor does, and starts them over from there. A drop
//               within one sample was a click at every tick (owner, 2026-12-24)
//   mode      - polyphonic (8 voices, the newest key takes the quietest voice) or Solo (the highest key,
//               as the D575 Solo Symphonizer); the lower or upper manual (the H25's Orchestral to Lower),
//               or the pedals (the lowest pedal key, as the D575's Double Bass)
//   cancel    - (in Symphonizers.h) the organ's own voices on the synthesizer's manual silenced, as the
//               Orchestral's Cancel Upper
// The H25-4 and D575 Orchestral Symphonizers (owner, 2026-12-22: "o orchestral implementa tbm no
// sintetizador") went into it the same way: their 8'/16' coupler is the footage faders, their percussion
// keyers (sustain 0, the decay from the snub and Sustain controls) and brass keyers (slow attack) are the
// volume envelope, the D575 VCF and its envelope are the filter, Orchestral to Lower is the manual switch.
// Its output goes where the brass went (before the expression shoe), with a share to the Ensemble.
// Volume at zero and no voice sounding: it does not run, so the organ is bit-identical without it.

// The voicing networks of the GAK25H's Brass Symphonizer (service manual Schematic 11, p. 27). One keyer per key
// feeds one collector, and from there the sound goes through four networks at once into one output bus (Q156);
// each preset button only opens its network's way, so two buttons add two sounds: Tuba = Flugel Horn + Cornet,
// Trumpet = Cornet + Post Horn, Saxophone = Flugel Horn + Krumet Horn. Its Wow Wow is a fifth, swept way beside
// them, with keyers of its own: WowWow.h. Worked out by nodal analysis (coil resistance not printed: 100 ohm per
// henry, ESTIMATE):
//   Flugel Horn: 3 H to .027 then 5.6K, and .47 + 1 H to .1 then 5.6K, both into .033, then 4.7K: a peak near
//                530 Hz, about 10 dB over the bass, steep above
//   Cornet:      .022 + 2 H to .0047, then 27K: from 237 Hz, a broad peak near 1.6 kHz
//   Krumet Horn: 15K: flat
//   Post Horn:   10K to .0068, then 22K: one pole at 3.4 kHz
// kTrim: each alone about as loud as the upper Trumpet 8' at Volume 0.7 (the factory's tailoring is not printed).
class BrassNetworks
{
public:
    enum { Flugel = 0, Cornet, Krumet, Post, kNum };

    void prepare (double sr) noexcept
    {
        auto mag2 = [] (double re, double im) { return re * re + im * im; };
        // poles -20284.6, -423.3 +- 3352.2j, -2260.1 +- 2495.2j, -218.1; zeros -1935.3 +- 2862.5j, -175.8
        flugel[0].setAnalog (1.0, 2.0 * 1935.258, mag2 (1935.258, 2862.542), 1.0, 2.0 * 423.256, mag2 (423.256, 3352.218), sr);
        flugel[1].setAnalog (0.0, 1.0, 175.814, 1.0, 2.0 * 2260.137, mag2 (2260.137, 2495.157), sr);
        flugel[2].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0, 20284.55, sr);
        flugel[3].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0, 218.098, sr);
        // zero at 0; poles -3245.3 +- 10473.7j, -1489.6
        cornet[0].setAnalog (0.0, 1.0, 0.0, 0.0, 1.0, 1489.614, sr);
        cornet[1].setAnalog (0.0, 0.0, 1.0, 1.0, 2.0 * 3245.303, mag2 (3245.303, 10473.671), sr);
        // 18048 / (s + 21390)
        post.setAnalog (0.0, 0.0, 1.0, 0.0, 1.0, 21390.374331550804, sr);
        reset();
    }
    void reset() noexcept
    {
        for (auto& f : flugel) f.reset();
        for (auto& f : cornet) f.reset();
        post.reset();
    }
    // the collector's sound x through the networks whose levels are up, summed
    double process (double x, const double* level) noexcept
    {
        double y = kTrim[Krumet] * level[Krumet] * x;
        if (level[Flugel] > 0.0)
        {
            double f = x * 694636332934.2053;
            for (auto& s : flugel) f = s.process (f);
            y += kTrim[Flugel] * level[Flugel] * f;
        }
        if (level[Cornet] > 0.0)
        {
            double f = x * 106382978.72340426;
            for (auto& s : cornet) f = s.process (f);
            y += kTrim[Cornet] * level[Cornet] * f;
        }
        if (level[Post] > 0.0) y += kTrim[Post] * level[Post] * post.process (x * 18048.128342245986);
        return y;
    }

private:
    static constexpr double kTrim[kNum] { 0.327, 0.682, 0.548, 0.729 };
    Biquad flugel[4], cornet[2], post;
};

// The MX-1's Oboe (its service manual, schematic 25, values printed): two fixed resonances side by side on the pulse line, 5.6K / 910 /
// 110K with .015 uF (1143 Hz, Q 5.9, gain 9.8) into 12K and 5.6K / 1.2K / 68K with .0056 uF (3467 Hz, Q 4.1, gain 6.1) into 18K, and the two
// resistors into .068 uF: one pole at 325 Hz. They stand still whatever the note is, as the body of an instrument (owner, 2027-01-02).
class OboeFormants
{
public:
    void prepare (double sr) noexcept
    {
        set (f[0], 1143.0, 5.93, 0.6 * 9.82, sr);
        set (f[1], 3467.0, 4.15, 0.4 * 6.07, sr);
        const double w = 2.0 * 3.141592653589793 * 325.0;
        lp.setAnalog (0.0, 0.0, w, 0.0, 1.0, w, sr);
        reset();
    }
    void reset() noexcept { f[0].reset(); f[1].reset(); lp.reset(); }
    double process (double x) noexcept { return kTrim * lp.process (f[0].process (x) + f[1].process (x)); }

private:
    static constexpr double kTrim = 1.6;   // beside the filter about as loud as it (ESTIMATE)
    static void set (Biquad& b, double hz, double q, double gain, double sr) noexcept
    {
        const double w = 2.0 * 3.141592653589793 * hz;
        b.setAnalog (0.0, gain * w / q, 0.0, 1.0, w / q, w * w, sr);
    }
    Biquad f[2], lp;
};

// Its Banjo (the same schematic): two resonant high-passes side by side, each of three equal capacitors, 910 / 240K with .015 uF (718 Hz,
// Q 5.4) into 47K and 750 / 110K with .0039 uF (4493 Hz, Q 4.0) into 68K. Made for a percussive envelope and the sawtooth.
class BanjoFormants
{
public:
    void prepare (double sr) noexcept
    {
        set (f[0], 718.0, 5.41, 68.0 / 115.0, sr);
        set (f[1], 4493.0, 4.04, 47.0 / 115.0, sr);
        reset();
    }
    void reset() noexcept { f[0].reset(); f[1].reset(); }
    double process (double x) noexcept { return kTrim * (f[0].process (x) + f[1].process (x)); }

private:
    static constexpr double kTrim = 1.6;
    static void set (Biquad& b, double hz, double q, double gain, double sr) noexcept
    {
        const double w = 2.0 * 3.141592653589793 * hz;
        b.setAnalog (gain, 0.0, 0.0, 1.0, w / q, w * w, sr);
    }
    Biquad f[2];
};

class SynthSymphonizer
{
public:
    static constexpr int kNumKeys = 61, kVoices = 8;
    enum Wave { Square = 0, Saw, Pulse };
    const SymphonizerGenerator* common = nullptr;   // the Symphonizers' generator
    double organPitch = 1.0;   // the organ's vibrato/glide pitch ratio this sample (the Pulse follows it; owner, 2026-12-22)
    enum FilterType { LowPass = 0, BandPass, HighPass };

    struct Params
    {
        float f16 = 0.0f, f8 = 1.0f, f4 = 0.0f;
        int wave = Saw;
        float pw = 0.5f, pwm = 0.0f, breath = 0.0f;
        float cutoff = 0.6f, res = 0.2f, envAmt = 0.3f, kbd = 0.5f;
        int ftype = LowPass;
        float fA = 0.1f, fD = 0.4f, fS = 0.5f, fR = 0.4f;
        float aA = 0.05f, aD = 0.4f, aS = 0.8f, aR = 0.3f;
        float tremSpeed = 0.5f, tremDepth = 0.0f, vibDelay = 0.4f, vibDepth = 0.0f;
        float volume = 0.0f, ensemble = 0.0f;
        float mixFilter = 1.0f, mixBrass[BrassNetworks::kNum] {};   // the mixer: the filter above, and the GAK's networks
        float repeat = 0.0f;              // 0 off, else the repeat speed
        double repeatPeriod = 0.0, tremPeriod = 0.0;   // s, in time with the DAW; 0: free, at the faders' speeds
        bool solo = false;
        int manual = 1;                   // 0 lower, 1 upper, 2 pedals
        float tuneCents = 0.0f;
        bool fourPole = false;            // the Low Pass as the MX-1's: four poles, 24 dB an octave (owner, 2027-01-02)
        float oboe = 0.0f, banjo = 0.0f, strike = 0.0f;   // the MX-1's, beside the filter (owner, 2027-01-02): see process()
        bool own = false;                 // every wave from the generator here, not the organ's dividers: tuning and vibrato of its own (the synthesizer and the Solo)
    };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        cSmooth = 1.0 - std::exp (-1.0 / (0.010 * sr));
        rSnub = 1.0 - std::exp (-1.0 / (kSnub * sr));
        mine.prepare (sr);
        for (int k = 0; k < kNumKeys; ++k) rBreath[k] = std::exp (-1.0 / (kBreathR * (k < 24 ? 0.33e-6 : k < 36 ? 0.27e-6 : 0.22e-6) * sr));
        brass.prepare (sr);
        oboe.prepare (sr);
        banjo.prepare (sr);
        strikeHigh.setAnalog (0.0, 1.0, 0.0, 0.0, 1.0, 2.0 * kPi * kStrikeHz, sr);
        rStrike = std::exp (-1.0 / (kStrike * sr));
        rRise = std::exp (-1.0 / (0.0003 * sr));
        set (p);
        reset();
    }
    void reset() noexcept
    {
        for (auto& v : voice) v = Voice {};
        std::memset (wasHeld, 0, sizeof (wasHeld));
        brass.reset();
        oboe.reset(); banjo.reset(); strikeHigh.reset();
        for (auto& q : apart) q = 0.0;
        for (int i = 0; i < kMix; ++i) mix[i] = mixTarget[i];
        for (int i = 0; i < kExtra; ++i) extra[i] = extraTarget[i];
        trPh = trShift = vibPh = pwmPh = repPh = 0.0; vol = 0.0; ens = 0.0; counter = 0; live = false; soloKey = -1;
    }

    void set (const Params& np) noexcept
    {
        p = np;
        volTarget = (double) std::clamp (p.volume, 0.0f, 1.0f);
        volTarget = volTarget * volTarget;               // an audio taper
        ensTarget = (double) std::clamp (p.ensemble, 0.0f, 1.0f);
        for (int i = 0; i < kMix; ++i)
        {
            const double x = (double) std::clamp (i == 0 ? p.mixFilter : p.mixBrass[i - 1], 0.0f, 1.0f);
            mixTarget[i] = x * x;                        // an audio taper, as the Volume
        }
        const float x[kExtra] { p.oboe, p.banjo, p.strike };
        for (int i = 0; i < kExtra; ++i) { const double v = (double) std::clamp (x[i], 0.0f, 1.0f); extraTarget[i] = v * v; }
        rA = rate (p.aA, 0.001, 3.0); rD = rate (p.aD, 0.005, 5.0); rR = rate (p.aR, 0.005, 5.0);
        fA = rate (p.fA, 0.001, 3.0); fD = rate (p.fD, 0.005, 5.0); fR = rate (p.fR, 0.005, 5.0);
    }

    // Tempo sync: where the Repeat and the Tremolo are in their periods (0..1), from the DAW's position; before
    // each block while the transport plays. In between, and when it stops, the clocks run on at their periods.
    void sync (double repeatPhase, double tremPhase) noexcept
    {
        if (p.repeat > 0.0f && p.repeatPeriod > 0.0 && repeatPhase >= 0.0 && repeatPhase < 1.0)
        {
            if (repPh - repeatPhase > 0.5 && repeatPhase < 0.25) strike();   // the DAW is already past the beat
            // a hair before the beat that has just been struck: not again
            repPh = repeatPhase - repPh > 0.9 ? repeatPhase - 1.0 : repeatPhase;
        }
        if (p.tremPeriod > 0.0 && tremPhase >= 0.0 && tremPhase < 1.0)
        {
            // loudest on the beat; a jump of the transport is taken up within some 10 ms, not as a click
            trShift = tremPhase + 0.75 - trPh;
            trShift -= std::round (trShift);
        }
    }

    // runs while the volume is up or a voice still sounds
    bool active() const noexcept { return volTarget > 0.0 || live; }

    // the main output (to the brass line) and the Ensemble share; pedal: the lowest held pedal key (key 0
    // = C of the pedal's 8', the manuals' key 0), -1 none
    // the divider tones the live voices read (Square and Saw): index t of the 65-tone bank, C2 = 0
    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, int pedal, Need&& need) const noexcept
    {
        if (p.wave == Pulse || p.own) return;
        auto key = [&] (int k)
        {
            for (int o = 0; o < 6; ++o) { const int t = toneOf (k, o); if (t >= 0) need (t); }
        };
        for (const auto& v : voice) if (v.key >= 0) key (v.key);
        if (p.manual == 2) { if (pedal >= 0) key (pedal < kNumKeys ? pedal : kNumKeys - 1); return; }
        const bool* held = p.manual == 1 ? upperHeld : lowerHeld;
        for (int k = 0; k < kNumKeys; ++k) if (held[k]) key (k);
    }

    void process (const bool* upperHeld, const bool* lowerHeld, int pedal, const float* sq, float& main, float& toEnsemble) noexcept
    {
        main = toEnsemble = 0.0f;
        vol = atRest (vol + (volTarget - vol) * cSmooth);
        ens = atRest (ens + (ensTarget - ens) * cSmooth);
        for (int i = 0; i < kMix; ++i)
            if (mix[i] != mixTarget[i])
            {
                mix[i] += (mixTarget[i] - mix[i]) * cSmooth;
                if (std::fabs (mix[i] - mixTarget[i]) < 1.0e-6) mix[i] = mixTarget[i];
            }
        for (int i = 0; i < kExtra; ++i)
            if (extra[i] != extraTarget[i])
            {
                extra[i] += (extraTarget[i] - extra[i]) * cSmooth;
                if (std::fabs (extra[i] - extraTarget[i]) < 1.0e-6) extra[i] = extraTarget[i];
            }
        // where the Symphonizers' generator stands for this strip, which its tuning makes run a little faster or slower
        if (generated())
        {
            if (common == nullptr) mine.tick (organPitch);
            const auto& g = common != nullptr ? *common : mine;
            const double ratio = organPitch * (p.tuneCents != 0.0f ? std::pow (2.0, (double) p.tuneCents / 1200.0) : 1.0) / sr;
            for (int n = 0; n < 12; ++n)
            {
                apart[n] += 0.5 * SymphonizerGenerator::kNoteHz[n] * ratio - g.step[n];
                apart[n] -= std::floor (apart[n]);
            }
        }
        const bool networks = mix[1] > 0.0 || mix[2] > 0.0 || mix[3] > 0.0 || mix[4] > 0.0;
        if (p.manual == 2) mono (pedal < kNumKeys ? pedal : kNumKeys - 1);
        else keys (p.manual == 1 ? upperHeld : lowerHeld);
        // Repeat: the held notes struck again at each tick (3 .. 16 Hz)
        if (p.repeat > 0.0f)
        {
            repPh += (p.repeatPeriod > 0.0 ? 1.0 / p.repeatPeriod : 3.0 * std::pow (16.0 / 3.0, (double) p.repeat)) / sr;
            if (repPh >= 1.0)
            {
                repPh -= 1.0;
                strike();
            }
        }
        else repPh = 0.0;

        // the shared oscillators: tremolo, vibrato, pulse-width sweep
        const double trHz = p.tremPeriod > 0.0 ? 1.0 / p.tremPeriod : 2.0 + 7.0 * (double) p.tremSpeed;      // free: 2 .. 9 Hz
        trPh += trHz / sr; if (trPh >= 1.0) trPh -= 1.0;
        if (trShift != 0.0)
        {
            const double d = std::fabs (trShift) < 1.0e-9 ? trShift : trShift * cSmooth;
            trShift -= d;
            trPh += d;
            trPh -= std::floor (trPh);
        }
        vibPh += 5.6 / sr; if (vibPh >= 1.0) vibPh -= 1.0;           // the D575 Solo's ~5.6 Hz (ESTIMATE)
        pwmPh += 0.8 / sr; if (pwmPh >= 1.0) pwmPh -= 1.0;
        const double trem = 1.0 - (double) p.tremDepth * 0.5 * (1.0 + std::sin (2.0 * kPi * trPh));
        const double vibSin = std::sin (2.0 * kPi * vibPh);
        const double pwmSin = std::sin (2.0 * kPi * pwmPh);

        const bool update = (counter++ & 15) == 0;
        double sum = 0.0, collector = 0.0, struck = 0.0;
        bool any = false;
        for (auto& v : voice)
        {
            if (v.key < 0) continue;
            if (! advanceEnvelopes (v)) { v.key = -1; continue; }
            any = true;
            v.t += 1.0 / sr;
            const bool upd = update || v.fresh;
            v.fresh = false;
            if (upd)
            {
                const double vd = (double) p.vibDelay * 2.0;                       // 0 .. 2 s
                const double vibAmt = v.t < vd ? 0.0 : std::min (1.0, (v.t - vd) / 0.4);
                const double cents = (double) p.tuneCents + 40.0 * (double) p.vibDepth * vibAmt * vibSin;
                v.hz = 65.40639 * std::pow (2.0, (v.key + cents / 100.0) / 12.0);   // key 0 = C2 at 8'
            }
            const double hz = v.hz * organPitch;
            double pw = p.wave == Square ? 0.5
                      : std::clamp (0.5 - 0.45 * (1.0 - (double) p.pw) + 0.4 * (double) p.pwm * pwmSin, 0.04, 0.96);
            // Breath (owner, 2027-01-02): on the D575's Solo brass and reeds a capacitor charges after the key and narrows the pulse from nearly
            // all of the cycle to its width, "the breathiness of these presets" (IC5A); on the H25-4 and its kin each key's brass keyer does (330K
            // into .33, .27 or .22 uF by octave, Schematic 24), and those times are taken here.
            double x = 0.0;
            if (p.wave == Pulse && p.breath > 0.0f)
            {
                pw += (double) p.breath * v.breath * (kBreathWide - pw);
                x = (1.0 - 2.0 * pw) * (double) (std::max (p.f16, 0.0f) + std::max (p.f8, 0.0f) + std::max (p.f4, 0.0f));   // its moving middle line would thump
                v.breath *= rBreath[v.key];
            }
            if (p.wave == Pulse || p.own)
            {
                if (p.f16 > 0.0f) x += (double) p.f16 * osc (v.ph[0], 0.5 * hz, pw);
                if (p.f8  > 0.0f) x += (double) p.f8  * osc (v.ph[1], hz, pw);
                if (p.f4  > 0.0f) x += (double) p.f4  * osc (v.ph[2], 2.0 * hz, pw);
            }
            else
            {
                // footage o = 0 (16'), 1 (8'), 2 (4'): the square of that footage, or its stairstep
                auto foot = [&] (int o)
                {
                    if (p.wave == Square) { const int t = toneOf (v.key, o); return t >= 0 ? (double) sq[t] : 0.0; }
                    double y = 0.0, w = 1.0;
                    for (int u = o; u < o + 4; ++u, w *= 0.5) { const int t = toneOf (v.key, u, u == o); if (t >= 0) y += w * (double) sq[t]; }
                    return y * kStairScale;
                };
                if (p.f16 > 0.0f) x += (double) p.f16 * foot (0);
                if (p.f8  > 0.0f) x += (double) p.f8  * foot (1);
                if (p.f4  > 0.0f) x += (double) p.f4  * foot (2);
            }

            if (upd)
            {
                const double kt = std::pow (2.0, (double) p.kbd * (v.key - 36) / 12.0);   // around C5
                const double fc = 40.0 * std::pow (2.0, 8.6 * (double) p.cutoff + 6.0 * (double) p.envAmt * v.fEnv) * kt;
                setFilter (v, fc);
            }
            const double y = p.fourPole && p.ftype == LowPass ? ladder (v, x) : svf (v, x);
            sum += y * v.aEnv;
            collector += x * v.aEnv;
            // the MX-1's Strike Tone (schematics 22 and 25): a diode takes from each key's own pulse only the top of its keying, the first
            // moment of the note, and a small capacitor only its edge. Here a fall of its own, so that it is there under a slow attack too.
            if (v.hit > 0.0)
            {
                struck += x * v.hit * (1.0 - v.rise);
                v.rise *= rRise;
                v.hit *= rStrike;
                if (v.hit < 1.0e-4) v.hit = 0.0;
            }
        }
        live = any;
        if (! any && volTarget == 0.0) { vol = 0.0; brass.reset(); oboe.reset(); banjo.reset(); strikeHigh.reset(); return; }
        sum *= mix[0];
        if (networks) sum += brass.process (collector, mix + 1);
        else if (networksRan) brass.reset();
        networksRan = networks;
        if (extra[Oboe] > 0.0) sum += extra[Oboe] * oboe.process (collector);
        else if (oboeRan) oboe.reset();
        oboeRan = extra[Oboe] > 0.0;
        if (extra[Banjo] > 0.0) sum += extra[Banjo] * banjo.process (collector);
        else if (banjoRan) banjo.reset();
        banjoRan = extra[Banjo] > 0.0;
        if (extra[Strike] > 0.0) sum += kStrikeLevel * extra[Strike] * strikeHigh.process (struck);
        else if (strikeRan) strikeHigh.reset();
        strikeRan = extra[Strike] > 0.0;
        const double out = sum * trem * vol * kLevel;
        main = (float) (out * (1.0 - 0.5 * ens));
        toEnsemble = (float) (out * ens);
    }

private:
    static constexpr double kPi = 3.141592653589793;
    // the stairstep's peak (1 + 1/2 + 1/4 + 1/8 = 1.875) brought back near a full-scale sawtooth's
    static constexpr double kStairScale = 1.0 / 1.875;
    // key k's footage o (0 = 16', 1 = 8', 2 = 4' .. 5 = 1') in the 65-tone bank. Past its top (E7) a
    // footage folds back an octave, as the organ's 4' and 2' do (owner, 2026-12-22: the 4' fell silent from
    // F6 up); a stairstep's upper octaves past the top are left out (-1), as the Choir leaves them.
    static int toneOf (int k, int o, bool fold = true) noexcept
    {
        int t = k + 12 * (o - 1);
        if (t < 0) t += 12;                       // the 16' below C2: its key an octave up
        if (t < 65) return t;
        if (! fold) return -1;
        while (t >= 65) t -= 12;
        return t;
    }
    static constexpr double kLevel = 0.22;   // one voice of 8' saw at volume 0.7 near the old Trumpet level (ESTIMATE)

    struct Voice
    {
        int key = -1;
        bool gate = false;
        double ph[3] {}, breath = 0.0, hit = 0.0, rise = 0.0, t = 0.0, hz = 261.6;
        double aEnv = 0.0, fEnv = 0.0;
        int aStage = 0, fStage = 0;        // 0 attack, 1 decay/sustain, 2 release, kSnubbed
        double aFloor = 0.0, fFloor = 0.0; // where the Repeat's discharge ends and the attack starts over
        SVFd filter;
        double pole[4] {}, fourG = 0.1;    // the four-pole filter's: what its capacitors hold, and its corner
        double k = 1.4;   // its damping
        uint32_t age = 0;
        bool fresh = true;
    };

    // the keys of the chosen manual: a new key takes a free voice, or the quietest, oldest one
    void keys (const bool* held) noexcept
    {
        if (p.solo)
        {
            int top = -1;
            for (int k = 0; k < kNumKeys; ++k) if (held[k]) top = k;
            for (int k = 0; k < kNumKeys; ++k) wasHeld[k] = held[k];
            mono (top);
            return;
        }
        soloKey = -1;
        for (int k = 0; k < kNumKeys; ++k)
        {
            if (held[k] == wasHeld[k]) continue;
            wasHeld[k] = held[k];
            if (held[k]) noteOn (k); else noteOff (k);
        }
        for (auto& v : voice) if (v.key >= 0 && v.gate && ! held[v.key]) v.gate = false;
    }
    // one note: the given key (-1 none) on voice 0, legato from one key to the next
    void mono (int top) noexcept
    {
        auto& v = voice[0];
        for (int i = 1; i < kVoices; ++i) voice[i].gate = false;
        if (top >= 0 && top != soloKey)
        {
            const bool legato = soloKey >= 0;
            v.key = top; v.gate = true; v.t = legato ? v.t : 0.0; v.fresh = true;
            if (! legato) { v.aStage = 0; v.fStage = 0; hit (v); }
        }
        else if (top < 0 && v.key >= 0) v.gate = false;
        soloKey = top;
    }
    void noteOn (int k) noexcept
    {
        Voice* best = nullptr;
        for (auto& v : voice) if (v.key == k) { best = &v; break; }
        if (best == nullptr) for (auto& v : voice) if (v.key < 0) { best = &v; break; }
        if (best == nullptr)
        {
            best = &voice[0];
            for (auto& v : voice)
                if ((! v.gate && best->gate) || (v.gate == best->gate && v.age < best->age)) best = &v;
        }
        auto& v = *best;
        if (v.key < 0) { v.filter.reset(); for (auto& c : v.pole) c = 0.0; v.aEnv = v.fEnv = 0.0; for (auto& q : v.ph) q = 0.0; if (generated()) seed (v, k); }
        v.key = k; v.gate = true; v.t = 0.0; v.aStage = 0; v.fStage = 0; v.age = ++ageCounter; v.fresh = true;
        hit (v);
    }
    // key k's three footages where the generator's dividers stand now, so octaves are locked to each other
    void seed (Voice& v, int k) const noexcept
    {
        const double at = (common != nullptr ? *common : mine).phase[k % 12] + apart[k % 12];
        for (int o = 0; o < 3; ++o) { const double x = at * (double) (1 << (k / 12 + o)); v.ph[o] = x - std::floor (x); }
    }
    // and its breath: the pulse wide open, closing to its width (see process())
    void hit (Voice& v) const noexcept { v.breath = 1.0; if (p.strike > 0.0f) { v.hit = 1.0; v.rise = 1.0; } }
    void noteOff (int k) noexcept
    {
        for (auto& v : voice) if (v.key == k) v.gate = false;
    }

    // a tick of the Repeat. In time with the DAW a note played just before the beat is not struck twice.
    void strike() noexcept
    {
        for (auto& v : voice)
            if (v.key >= 0 && v.gate && (p.repeatPeriod <= 0.0 || v.t >= 0.03))
            {
                v.aStage = v.fStage = kSnubbed;
                hit (v);
                v.aFloor = 0.2 * v.aEnv;
                v.fFloor = 0.2 * v.fEnv;
            }
    }

    // per sample: 1 - exp(-1/(T*sr)) for a time T, fader 0..1 -> min..max seconds (exponential)
    double rate (float f, double tmin, double tmax) const noexcept
    {
        const double t = tmin * std::pow (tmax / tmin, (double) std::clamp (f, 0.0f, 1.0f));
        return 1.0 - std::exp (-1.0 / (t * sr));
    }
    static constexpr int kSnubbed = 3;         // an envelope stage: discharging at a tick of the Repeat
    static constexpr double kSnub = 0.003;     // its RC, s (ESTIMATE): a fifth after 4.8 ms, the free ticks being 62 ms or more apart
    static void env (double& e, int& stage, bool gate, double ra, double rd, double s, double rr, double rs, double floor) noexcept
    {
        if (! gate) stage = 2;
        if (stage == kSnubbed)
        {
            e -= e * rs;
            if (e <= floor) stage = 0;
            return;
        }
        if (stage == 0)
        {
            e += (1.25 - e) * ra;                 // an RC charging towards above full, as a capacitor keyer
            if (e >= 1.0) { e = 1.0; stage = 1; }
        }
        else if (stage == 1) e += (s - e) * rd;
        else e -= e * rr;
    }
    // false when the voice has finished
    bool advanceEnvelopes (Voice& v) noexcept
    {
        env (v.aEnv, v.aStage, v.gate, rA, rD, (double) p.aS, rR, rSnub, v.aFloor);
        env (v.fEnv, v.fStage, v.gate, fA, fD, (double) p.fS, fR, rSnub, v.fFloor);
        if (! v.gate && v.aEnv < 1.0e-5 && v.hit == 0.0) { v.aEnv = 0.0; return false; }
        return true;
    }

    // a band-limited oscillator (polyBLEP): square/pulse of width pw, or a falling sawtooth
    double osc (double& ph, double hz, double pw) const noexcept
    {
        const double dt = std::min (hz / sr, 0.45);
        ph += dt; if (ph >= 1.0) ph -= 1.0;
        if (p.wave == Saw) return 1.0 - 2.0 * ph + blep (ph, dt);
        double y = ph < pw ? 1.0 : -1.0;
        y += blep (ph, dt);
        double q = ph - pw; if (q < 0.0) q += 1.0;
        y -= blep (q, dt);
        return y;
    }
    static double blep (double t, double dt) noexcept { return SymphonizerGenerator::blep (t, dt); }

    // the topology-preserving state-variable filter (Zavalishin)
    void setFilter (Voice& v, double fc) const noexcept
    {
        v.k = 2.0 - 1.9 * (double) std::clamp (p.res, 0.0f, 1.0f);
        v.filter.setDamping (std::max (fc, 20.0), v.k, sr);
        if (p.fourPole) { const double w = std::tan (kPi * std::clamp (fc, 20.0, 0.45 * sr) / sr); v.fourG = w / (1.0 + w); }
    }
    // The MX-1's voltage-controlled filter (its service manual, schematics 25 and 27): four equal transconductance stages with
    // 750 pF each and the output fed back to the first. The resistors give a feedback of 0.13 with the Resonance slider down and
    // 3.06 with it up: some 16 dB of peak, and short of the 4 where such a loop starts to whistle by itself. What the
    // feedback takes from the lows is given back, so that the slider does not turn the sound down.
    double ladder (Voice& v, double x) const noexcept
    {
        const double k = 0.13 + 2.93 * (double) std::clamp (p.res, 0.0f, 1.0f), G = v.fourG, h = 1.0 - G;
        double held = 0.0;
        for (const double c : v.pole) held = held * G + c * h;
        double y = ((1.0 + k) * x - k * held) / (1.0 + k * G * G * G * G);
        for (auto& c : v.pole)
        {
            const double u = (y - c) * G;
            y = u + c;
            c = y + u;
            if (std::fabs (c) < 1.0e-15) c = 0.0;
        }
        if (! std::isfinite (y)) { for (auto& c : v.pole) c = 0.0; return 0.0; }
        return y;
    }
    double svf (Voice& v, double x) const noexcept
    {
        auto& f = v.filter;
        const auto y = f.step (x);
        if (std::fabs (f.ic1) < 1.0e-15) f.ic1 = 0.0;
        if (std::fabs (f.ic2) < 1.0e-15) f.ic2 = 0.0;
        if (! std::isfinite (f.ic1) || ! std::isfinite (f.ic2)) { f.reset(); return 0.0; }
        switch (p.ftype)
        {
            case BandPass: return y.band * v.k;
            case HighPass: return x - v.k * y.band - y.low;
            default:       return y.low;
        }
    }

    Params p;
    double sr = 48000.0, cSmooth = 0.001, vol = 0.0, volTarget = 0.0, ens = 0.0, ensTarget = 0.0;
    double trPh = 0.0, trShift = 0.0, vibPh = 0.0, pwmPh = 0.0, repPh = 0.0, rA = 0.01, rD = 0.001, rR = 0.001, fA = 0.01, fD = 0.001, fR = 0.001, rSnub = 0.01;
    static constexpr int kMix = 1 + BrassNetworks::kNum;
    double mix[kMix] { 1.0 }, mixTarget[kMix] { 1.0 };   // the filter, then the networks
    BrassNetworks brass;
    enum { Oboe = 0, Banjo, Strike, kExtra };   // what stands beside the filter
    double extra[kExtra] {}, extraTarget[kExtra] {}, rStrike = 0.999, rRise = 0.95;
    static constexpr double kBreathR = 330.0e3, kBreathWide = 0.92;
    double rBreath[kNumKeys] {};
    static constexpr double kStrike = 0.018, kStrikeHz = 4823.0, kStrikeLevel = 2.0;   // the fall, s (ESTIMATE); the Mandolin's 22K and .0015 uF
    OboeFormants oboe;
    BanjoFormants banjo;
    SymphonizerGenerator mine;   // when there is none to share
    double apart[12] {};         // how far this strip's notes are from the generator's, in cycles of their lowest octave
    bool generated() const noexcept { return p.own && p.wave != Pulse; }
    Biquad strikeHigh;
    bool networksRan = false, oboeRan = false, banjoRan = false, strikeRan = false;
    Voice voice[kVoices];
    bool wasHeld[kNumKeys] {}, live = false;
    int soloKey = -1;
    uint32_t counter = 0, ageCounter = 0;
};

} // namespace lowrey
