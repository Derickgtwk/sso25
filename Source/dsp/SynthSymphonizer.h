// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Filters.h"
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
//               the wave: square, sawtooth or pulse. Square and Saw are the organ's own divider tones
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
class SynthSymphonizer
{
public:
    static constexpr int kNumKeys = 61, kVoices = 8;
    enum Wave { Square = 0, Saw, Pulse };
    double organPitch = 1.0;   // the organ's vibrato/glide pitch ratio this sample (the Pulse follows it; owner, 2026-12-22)
    enum FilterType { LowPass = 0, BandPass, HighPass };

    struct Params
    {
        float f16 = 0.0f, f8 = 1.0f, f4 = 0.0f;
        int wave = Saw;
        float pw = 0.5f, pwm = 0.0f;
        float cutoff = 0.6f, res = 0.2f, envAmt = 0.3f, kbd = 0.5f;
        int ftype = LowPass;
        float fA = 0.1f, fD = 0.4f, fS = 0.5f, fR = 0.4f;
        float aA = 0.05f, aD = 0.4f, aS = 0.8f, aR = 0.3f;
        float tremSpeed = 0.5f, tremDepth = 0.0f, vibDelay = 0.4f, vibDepth = 0.0f;
        float volume = 0.0f, ensemble = 0.0f;
        float repeat = 0.0f;              // 0 off, else the repeat speed
        bool solo = false;
        int manual = 1;                   // 0 lower, 1 upper, 2 pedals
        float tuneCents = 0.0f;
    };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        cSmooth = 1.0 - std::exp (-1.0 / (0.010 * sr));
        rSnub = 1.0 - std::exp (-1.0 / (kSnub * sr));
        reset();
        set (p);
    }
    void reset() noexcept
    {
        for (auto& v : voice) v = Voice {};
        std::memset (wasHeld, 0, sizeof (wasHeld));
        trPh = vibPh = pwmPh = repPh = 0.0; vol = 0.0; ens = 0.0; counter = 0; live = false; soloKey = -1;
    }

    void set (const Params& np) noexcept
    {
        p = np;
        volTarget = (double) std::clamp (p.volume, 0.0f, 1.0f);
        volTarget = volTarget * volTarget;               // an audio taper
        ensTarget = (double) std::clamp (p.ensemble, 0.0f, 1.0f);
        rA = rate (p.aA, 0.001, 3.0); rD = rate (p.aD, 0.005, 5.0); rR = rate (p.aR, 0.005, 5.0);
        fA = rate (p.fA, 0.001, 3.0); fD = rate (p.fD, 0.005, 5.0); fR = rate (p.fR, 0.005, 5.0);
    }

    // runs while the volume is up or a voice still sounds
    bool active() const noexcept { return volTarget > 0.0 || live; }

    // the main output (to the brass line) and the Ensemble share; pedal: the lowest held pedal key (key 0
    // = C of the pedal's 8', the manuals' key 0), -1 none
    // the divider tones the live voices read (Square and Saw): index t of the 65-tone bank, C2 = 0
    template <typename Need> void neededTones (const bool* upperHeld, const bool* lowerHeld, int pedal, Need&& need) const noexcept
    {
        if (p.wave == Pulse) return;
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
        vol += (volTarget - vol) * cSmooth;
        ens += (ensTarget - ens) * cSmooth;
        if (p.manual == 2) mono (pedal < kNumKeys ? pedal : kNumKeys - 1);
        else keys (p.manual == 1 ? upperHeld : lowerHeld);
        // Repeat: the held notes struck again at each tick (3 .. 16 Hz)
        if (p.repeat > 0.0f)
        {
            repPh += 3.0 * std::pow (16.0 / 3.0, (double) p.repeat) / sr;
            if (repPh >= 1.0)
            {
                repPh -= 1.0;
                for (auto& v : voice)
                    if (v.key >= 0 && v.gate) { v.aStage = v.fStage = kSnubbed; v.aFloor = 0.2 * v.aEnv; v.fFloor = 0.2 * v.fEnv; }
            }
        }
        else repPh = 0.0;

        // the shared oscillators: tremolo, vibrato, pulse-width sweep
        const double trHz = 2.0 + 7.0 * (double) p.tremSpeed;      // 2 .. 9 Hz
        trPh += trHz / sr; if (trPh >= 1.0) trPh -= 1.0;
        vibPh += 5.6 / sr; if (vibPh >= 1.0) vibPh -= 1.0;           // the D575 Solo's ~5.6 Hz (ESTIMATE)
        pwmPh += 0.8 / sr; if (pwmPh >= 1.0) pwmPh -= 1.0;
        const double trem = 1.0 - (double) p.tremDepth * 0.5 * (1.0 + std::sin (2.0 * kPi * trPh));
        const double vibSin = std::sin (2.0 * kPi * vibPh);
        const double pwmSin = std::sin (2.0 * kPi * pwmPh);

        const bool update = (counter++ & 15) == 0;
        double sum = 0.0;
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
            const double pw = p.wave == Square ? 0.5
                            : std::clamp (0.5 - 0.45 * (1.0 - (double) p.pw) + 0.4 * (double) p.pwm * pwmSin, 0.04, 0.96);
            double x = 0.0;
            if (p.wave == Pulse)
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
            const double y = svf (v, x);
            sum += y * v.aEnv;
        }
        live = any;
        if (! any && volTarget == 0.0) { vol = 0.0; return; }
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
        double ph[3] {}, t = 0.0, hz = 261.6;
        double aEnv = 0.0, fEnv = 0.0;
        int aStage = 0, fStage = 0;        // 0 attack, 1 decay/sustain, 2 release, kSnubbed
        double aFloor = 0.0, fFloor = 0.0; // where the Repeat's discharge ends and the attack starts over
        SVFd filter;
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
            if (! legato) { v.aStage = 0; v.fStage = 0; }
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
        if (v.key < 0) { v.filter.reset(); v.aEnv = v.fEnv = 0.0; for (auto& q : v.ph) q = 0.0; }
        v.key = k; v.gate = true; v.t = 0.0; v.aStage = 0; v.fStage = 0; v.age = ++ageCounter; v.fresh = true;
    }
    void noteOff (int k) noexcept
    {
        for (auto& v : voice) if (v.key == k) v.gate = false;
    }

    // per sample: 1 - exp(-1/(T*sr)) for a time T, fader 0..1 -> min..max seconds (exponential)
    double rate (float f, double tmin, double tmax) const noexcept
    {
        const double t = tmin * std::pow (tmax / tmin, (double) std::clamp (f, 0.0f, 1.0f));
        return 1.0 - std::exp (-1.0 / (t * sr));
    }
    static constexpr int kSnubbed = 3;         // an envelope stage: discharging at a tick of the Repeat
    static constexpr double kSnub = 0.003;     // its RC, s (ESTIMATE): a fifth after 4.8 ms, the ticks being 62 ms or more apart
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
        if (! v.gate && v.aEnv < 1.0e-5) { v.aEnv = 0.0; return false; }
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
    static double blep (double t, double dt) noexcept
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }

    // the topology-preserving state-variable filter (Zavalishin)
    void setFilter (Voice& v, double fc) const noexcept
    {
        v.k = 2.0 - 1.9 * (double) std::clamp (p.res, 0.0f, 1.0f);
        v.filter.setDamping (std::max (fc, 20.0), v.k, sr);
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
    double trPh = 0.0, vibPh = 0.0, pwmPh = 0.0, repPh = 0.0, rA = 0.01, rD = 0.001, rR = 0.001, fA = 0.01, fD = 0.001, fR = 0.001, rSnub = 0.01;
    Voice voice[kVoices];
    bool wasHeld[kNumKeys] {}, live = false;
    int soloKey = -1;
    uint32_t counter = 0, ageCounter = 0;
};

} // namespace lowrey
