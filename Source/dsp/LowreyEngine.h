#pragma once
// LowreyEngine: the whole organ, independent of any plugin framework.
//
// Signal path (after the service manual, Lowrey SSO-25 / FLO / CHO):
//
//   ToneGenerator (12 masters + dividers -> 65 locked tones C2..E7, always running)
//        |
//        +-- direct keying (key contacts)      upper 16', 5 1/3', 2 2/3'   lower 8', 4'
//        +-- sustain keying ("firing", neons) upper 8'-4'-2', also fired from the lower
//        |                                     manual by Swell to Great, by Chimes and by AOC
//        v
//   footage collectors (key k -> tone fold(k + footage offset))
//        v
//   quality control chassis, one per manual: flute group filters, 8 triode tone filters,
//   string doubler amp. Tabs only set routing gains into this fixed network.
//        v
//   volume tabs -> Brilliance -> expression shoe (with bass boost) -> power amp
//
//   Pedal: monophonic, lowest note priority, drive taken from the generator and counted
//   down by its own dividers (V81..V83), 150 cycle filter.
//
// Polyphony is unlimited: every key of both manuals can be held with every tab on and the
// cost does not change, because nothing is allocated per note or per tab.

#include "ToneGenerator.h"
#include "Filters.h"
#include "Voicing.h"
#include "FluteGroups.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace lowrey
{
inline constexpr int kNumKeys = 61;
inline constexpr int kNumPedals = 25;

// Where a footage on a key takes its tone from.
//  - In range: the bank tone key + offset (8' always is: the bank covers C2..E7).
//  - Below C2 (16'): the lowest octave repeats, one octave up ("REPEAT" in the tubes chart).
//  - Above E7 on 4' and 2': the doubler coils (DBLR). The tone is taken from the V1 master of
//    the same note an octave (or two) lower, and a 3400 or 4800 cycle coil filters out its
//    fundamental so its second harmonic sounds. Service manual: 4' F5..C6 uses the 3400 coil;
//    2' F4..A#4 uses 3400, B4..E5 uses 4800, and F5..C6 repeats F4..C5 all on 3400. (Lowrey key names;
//    the plugin calls these keys F6..C7, F5..A#5, B5..E6.) So 4' starts at F and 2' repeats
//    twice starting from F.
//  - Above E7 on the mutations: the top octave repeats, one octave down.
enum Coil { NoCoil = 0, Coil3400 = 1, Coil4800 = 2 };

struct ToneMap
{
    int tone;      // bank tone that is keyed
    Coil coil;     // doubler coil it goes through, if any
    int octShift;  // sounding pitch minus wanted pitch, in octaves (0 = no foldback)
    int group = -1; // flute collector group of this key for this footage (FluteGroups.h)
};

inline ToneMap mapFootage (int key, Footage f) noexcept
{
    int w = key + kFootageOffset[f];
    int shift = 0;
    while (w < 0) { w += 12; ++shift; }
    if (w < kNumTones) return { w, NoCoil, shift };

    if (f == F4 || f == F2)
    {
        int s = w, m = 0;
        while (s >= kNumTones) { s -= 12; ++m; }
        // 4': always 3400. 2': F..A# 3400, B..E 4800, and the second repetition (keys F6..C7,
        // flute group 7) goes back to 3400 for every key, by design (owner, 2026-12-01).
        const Coil coil = (f == F4 || m >= 2 || s - kFirstMasterTone < 6) ? Coil3400 : Coil4800;
        return { s, coil, -(m - 1) };
    }
    while (w >= kNumTones) { w -= 12; --shift; }
    return { w, NoCoil, shift };
}

struct Settings
{
    float voice[kNumVoices] {};       // target level of each voice tab (0 = off)

    bool sustOn = false, sustLong = false, attackSlow = false;
    bool vibOn = false, vibHeavy = false, vibFast = false;
    bool glideVibrato = false, glideAuto = false;
    bool aocOn = false, aocFull = false;
    bool s2gOn = false, s2gFull = false;
    bool swellTrem = false, swellCancel = false;
    bool swellVolFull = true, greatVolFull = true, organVolSolo = true, brillianceFull = false;
    bool pedBourdon = false, pedStringBass = false, pedSustOn = false, pedSustLong = false;
    int pedLevel = 1; // 0 soft, 1 med, 2 full
    float tuneCents = 0.0f;
    float master = 0.7f;
};

class Engine
{
public:
    enum Division { kUpper = 0, kLower = 1, kPedal = 2 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        gen.prepare (sr);
        for (auto& c : chassis) c.prepare (sr);
        // the two doubler coils stay tuned (resonant); one pair of stages per V1 master tone
        for (int m = 0; m < 12; ++m)
        {
            coilA[0][m].set (3400.0, 2.0, sr); coilB[0][m].set (3400.0, 2.0, sr);
            coilA[1][m].set (4800.0, 2.0, sr); coilB[1][m].set (4800.0, 2.0, sr);
        }

        pedBourdonLP1.set (150.0, 0.7, sr); pedBourdonLP2.set (150.0, 0.6, sr);
        pedStringLP.set (700.0, 0.9, sr);
        pedHP.setLP (25.0, sr);
        brillianceLP.setLP (3000.0, sr);
        bassLP.setLP (180.0, sr);
        dcHP.setLP (12.0, sr);

        cDirectAtk = tauCoef (0.0010, sr);
        cDirectRel = tauCoef (0.0040, sr);
        cFire      = tauCoef (0.0015, sr);
        cRel       = tauCoef (0.0050, sr);
        cAttackRec = tauCoef (0.16, sr);
        cSmooth    = tauCoef (0.004, sr);
        cSlow      = tauCoef (0.030, sr);
        cVibReturn = tauCoef (0.35, sr);
        // Glide (Dwg. 6): the switch pulls the BLUE vibrato line, which biases the C2 diode of all
        // 12 master oscillators, towards B+ through 10K. The line rests on the 47K/47K divider at
        // the D# generator (23.5K) and holds 0.5 uF at the C# generator, plus the 10 MFD vibrato
        // capacitor while the vibrato tab is on (off, that capacitor is parked on 330K/100K).
        //  drop:   (10K || 23.5K) x C   74 ms with vibrato on, 3.5 ms off
        //  return:  23.5K x C          250 ms with vibrato on,  12 ms off
        //  AUTO:   the switch feeds the line through the 10 MFD glide capacitor and 1K, so the drive
        //          fades while the switch is held: 10 MFD x (10K + 1K + 23.5K) = 0.35 s.
        cGlideDown[1] = tauCoef (0.074, sr);  cGlideUp[1] = tauCoef (0.25, sr);
        cGlideDown[0] = tauCoef (0.0035, sr); cGlideUp[0] = tauCoef (0.012, sr);
        cGlideAuto    = (float) std::exp (-1.0 / (0.345 * sr));
        cPedAtk    = tauCoef (0.004, sr);
        cPedRel    = tauCoef (0.025, sr);
        updateSustainCoefs();
        reset();
    }

    void reset()
    {
        gen.reset();
        std::memset (upperHeld, 0, sizeof (upperHeld));
        std::memset (lowerHeld, 0, sizeof (lowerHeld));
        std::memset (pedalHeld, 0, sizeof (pedalHeld));
        std::memset (envUpper, 0, sizeof (envUpper));
        std::memset (envLower, 0, sizeof (envLower));
        for (auto& n : neon) n = Neon {};
        for (auto& v : voiceLevel) v = 0.0f;
        for (auto& c : chassis) c.reset();
        for (auto& row : coilA) for (auto& f : row) f.reset();
        for (auto& row : coilB) for (auto& f : row) f.reset();
        for (auto& row : coilTone) for (auto& v : row) v = 0.0f;
        pedEnv = 0.0f; pedTone = -1; pedLit = false;
        attackBus = 1.0f; tremGain = 1.0f; cancelGain = 1.0f;
        vibPhase = 0.0; vibAmt = 0.0f; glideAmt = 0.0f; glideDrive = 0.0f; glideSwitch = false;
        pedBourdonLP1.reset(); pedBourdonLP2.reset(); pedStringLP.reset(); pedHP.reset();
        brillianceLP.reset(); bassLP.reset(); dcHP.reset();
        brillianceMix = settings.brillianceFull ? 1.0f : 0.0f;
        expression = expressionTarget;
        firingDirty = true;
    }

    void setSettings (const Settings& panel)
    {
        const Settings s = withEffectKeying (panel);
        const bool firingChanged = s.s2gOn != settings.s2gOn || s.s2gFull != settings.s2gFull
                                || s.aocOn != settings.aocOn || s.aocFull != settings.aocFull
                                || (s.voice[kVoiceChimes] > 0) != (settings.voice[kVoiceChimes] > 0);
        const bool susChanged = s.sustLong != settings.sustLong || s.pedSustLong != settings.pedSustLong;
        settings = s;
        gen.setTuneCents (s.tuneCents);
        if (firingChanged) firingDirty = true;
        if (susChanged) updateSustainCoefs();
    }

    // The special effect tabs switch the sustain, attack and vibrato circuits printed on them
    // while they are down. The panel's own rockers still work; the longer sustain wins.
    static Settings withEffectKeying (Settings s) noexcept
    {
        for (int e = 0; e < kNumEffectVoices; ++e)
        {
            if (s.voice[kVoiceEffectBase + e] <= 0.0f) continue;
            const EffectKeying& k = kEffectKeying[e];
            if (k.slowAttack) s.attackSlow = true;
            if (k.sustain > 0)
            {
                if (! s.sustOn) s.sustLong = k.sustain == 2;   // sustain was off: take the tab's length
                else if (k.sustain == 2) s.sustLong = true;     // both on: the longer one wins
                s.sustOn = true;
            }
            if (k.vibSlowHeavy) { s.vibOn = true; s.vibHeavy = true; s.vibFast = false; }
        }
        return s;
    }

    void noteOn (int division, int key)
    {
        if (division == kUpper && key >= 0 && key < kNumKeys)  { upperHeld[key] = true; firingDirty = true; }
        if (division == kLower && key >= 0 && key < kNumKeys)  { lowerHeld[key] = true; firingDirty = true; }
        if (division == kPedal && key >= 0 && key < kNumPedals) pedalHeld[key] = true;
    }

    void noteOff (int division, int key)
    {
        if (division == kUpper && key >= 0 && key < kNumKeys)  { upperHeld[key] = false; firingDirty = true; }
        if (division == kLower && key >= 0 && key < kNumKeys)  { lowerHeld[key] = false; firingDirty = true; }
        if (division == kPedal && key >= 0 && key < kNumPedals) pedalHeld[key] = false;
    }

    void allNotesOff()
    {
        std::memset (upperHeld, 0, sizeof (upperHeld));
        std::memset (lowerHeld, 0, sizeof (lowerHeld));
        std::memset (pedalHeld, 0, sizeof (pedalHeld));
        firingDirty = true;
    }

    void setGlideSwitch (bool on)
    {
        if (on && ! glideSwitch) glideDrive = 1.0f; // AUTO: the 10 MFD glide capacitor starts charging
        glideSwitch = on;
    }

    void setExpression (float e) { expressionTarget = std::clamp (e, 0.0f, 1.0f); }

    // Mono render; the caller copies to as many channels as it likes.
    void render (float* out, int numSamples)
    {
        if (firingDirty) updateFiring();

        const double vibRate = settings.vibFast ? 7.0 : 5.6;
        const float vibDepthCents = settings.vibHeavy ? 20.0f : 9.0f;
        const float susDecay = cSusDecay;
        const float pedSusDecay = cPedSusDecay;

        unsigned footMask[3] = { 0, 0, 0 };
        computeFootageMasks (footMask);

        for (int n = 0; n < numSamples; ++n)
        {
            // ---------------- vibrato oscillator (V67B), glide (vibrato line)
            vibPhase += vibRate / sr;
            if (vibPhase >= 1.0) vibPhase -= 1.0;
            const float vibSin = (float) std::sin (6.283185307179586 * vibPhase);

            // CONT: the switch drives the line directly. AUTO: through the 10 MFD, so it fades.
            if (! glideSwitch)         glideDrive = 0.0f;
            else if (settings.glideAuto) glideDrive *= cGlideAuto;
            else                       glideDrive = 1.0f;
            const bool glideActive = glideDrive > 0.5f;

            const float vibTarget = (settings.vibOn && ! glideActive) ? 1.0f : 0.0f;
            vibAmt += (vibTarget - vibAmt) * (vibTarget > vibAmt ? cVibReturn : cSmooth);

            const float glideTarget = settings.glideVibrato ? 0.0f : glideDrive;
            const int lineCap = settings.vibOn ? 1 : 0; // the 10 MFD vibrato capacitor is on the line
            glideAmt += (glideTarget - glideAmt) * (glideTarget > glideAmt ? cGlideDown[lineCap] : cGlideUp[lineCap]);

            const double cents = vibAmt * vibDepthCents * vibSin - glideAmt * 100.0;
            gen.tick (std::pow (2.0, cents / 1200.0));

            // ---------------- doubler coils (DBLR): tuned on the V1 master tones themselves, so
            // what leaves a coil is just another tone. It is keyed and collected like any other
            // tone, and therefore also goes through the flute low-pass groups and the triode filters.
            for (int c = 0; c < 2; ++c)
                for (int m = 0; m < 12; ++m)
                    coilTone[c][m] = kDoublerGain * coilB[c][m].bp (coilA[c][m].bp (gen.sq[kFirstMasterTone + m]));

            // ---------------- keying
            for (int k = 0; k < kNumKeys; ++k)
            {
                envUpper[k] += ((upperHeld[k] ? 1.0f : 0.0f) - envUpper[k]) * (upperHeld[k] ? cDirectAtk : cDirectRel);
                envLower[k] += ((lowerHeld[k] ? 1.0f : 0.0f) - envLower[k]) * (lowerHeld[k] ? cDirectAtk : cDirectRel);

                Neon& ne = neon[k];
                if (ne.keyed)                        { ne.v += (ne.target - ne.v) * cFire; ne.lit = true; }
                else if (ne.lit && settings.sustOn)  { ne.v *= susDecay; if (ne.v < 0.06f) ne.lit = false; }
                else                                 { ne.lit = false; ne.v -= ne.v * cRel; }
            }

            // attack tube: every new firing pulls the whole 8'-4'-2' firing buss down, then it recovers
            attackBus += (1.0f - attackBus) * cAttackRec;
            if (! settings.attackSlow) attackBus = 1.0f;

            tremGain += ((settings.swellTrem ? 1.0f - 0.32f * (0.5f + 0.5f * vibSin) : 1.0f) - tremGain) * cSmooth;
            cancelGain += ((settings.swellCancel ? 0.0f : 1.0f) - cancelGain) * cSmooth;
            const float susSection = attackBus * tremGain * cancelGain;

            // ---------------- collectors
            clearProjections();
            project (envUpper, nullptr, footMask[0], projUD);
            project (nullptr, neon, footMask[1], projUS);
            project (envLower, nullptr, footMask[2], projLD);

            // ---------------- tabs -> quality control chassis
            chassis[0].clearInputs();
            chassis[1].clearInputs();
            for (int v = 0; v < kNumVoices; ++v)
                voiceLevel[v] += (settings.voice[v] - voiceLevel[v]) * cSmooth;
            float familyGain[kNumFamilies];
            for (int f = 0; f < kNumFamilies; ++f)
                familyGain[f] = 1.0f + (kSoloBoost - 1.0f) * voiceLevel[kFamilySolo[f]];

            for (int v = 0; v < kNumVoices; ++v)
            {
                float lv = voiceLevel[v];
                if (v == kVoiceToneColor) lv *= voiceLevel[kVoiceQuint]; // Tone Color only plays with Quint on
                if (lv < 1.0e-5f) continue;
                if (kVoiceFamily[v] != NoFamily) lv *= familyGain[kVoiceFamily[v]];

                const VoiceDef& vd = kVoices[v];
                Chassis& ch = chassis[vd.manual];
                for (int c = 0; c < vd.numComps; ++c)
                {
                    const Comp& cp = vd.comps[c];
                    const Proj* p;
                    float g = cp.gain * lv;
                    if (vd.manual == Upper)
                    {
                        if (isDirectFootage (cp.foot)) p = &projUD[cp.foot];
                        else { p = &projUS[cp.foot]; g *= susSection; }
                    }
                    else p = &projLD[cp.foot];

                    const int numGroups = kFluteGroups[cp.foot].numGroups;
                    if (cp.dest == Flute)
                    {
                        for (int gI = 0; gI < numGroups; ++gI)
                            if ((cp.groups >> gI) & 1u)
                                ch.flute[cp.foot][cp.into > 0 ? cp.into - 1 : gI] += g * p->grp[gI];
                    }
                    else
                    {
                        float s = p->sq;
                        if (cp.groups != kAllGroups)
                        {
                            s = 0.0f;
                            for (int gI = 0; gI < numGroups; ++gI)
                                if ((cp.groups >> gI) & 1u) s += p->grp[gI];
                        }
                        const float x = g * s;
                        if (cp.dest == StrAmp) ch.str += x;
                        else ch.form[cp.dest - Form212] += x;
                    }
                }
            }

            const float upperOut = chassis[0].process();
            const float lowerOut = chassis[1].process();

            // ---------------- pedal
            const float pedalOut = renderPedal (pedSusDecay);

            // ---------------- volume tabs, Brilliance, expression shoe, power amp
            const float organVol = settings.organVolSolo ? 1.0f : 0.7f;
            float x = upperOut * (settings.swellVolFull ? 1.0f : 0.6f) * organVol
                    + lowerOut * (settings.greatVolFull ? 1.0f : 0.6f) * organVol
                    + pedalOut;

            brillianceMix += ((settings.brillianceFull ? 1.0f : 0.0f) - brillianceMix) * cSlow;
            const float dark = brillianceLP.lp (x);
            x = dark + (x - dark) * brillianceMix;

            expression += (expressionTarget - expression) * cSlow;
            const float eGain = 0.05f + 0.95f * std::pow (expression, 1.7f);
            x += bassLP.lp (x) * (1.0f - expression) * 1.2f; // bass boost network of the expression shoe
            x *= eGain;

            x = dcHP.hp (x);
            x = std::tanh (x * 1.3f) * (1.0f / 1.3f);
            out[n] = x * settings.master;
        }
    }

    // --------------------------------------------------------------- test hooks
    float firingLevel (int key) const { return neon[key].v; }
    float glideCents() const { return glideAmt * 100.0f; } // how far the glide has pulled the pitch down

private:
    struct Proj { float sq = 0; float grp[kMaxFluteGroups] {}; };

    struct Neon { float v = 0.0f; float target = 0.0f; bool keyed = false; bool lit = false; };

    struct Chassis
    {
        void prepare (double sr)
        {
            for (int f = 0; f < kNumFootages; ++f)
                for (int i = 0; i < kFluteGroups[f].numGroups; ++i)
                {
                    const FluteGroup& fg = kFluteGroups[f].g[i];
                    fl1[f][i].set (fg.fc, fg.q1, sr);
                    fl2[f][i].set (fg.fc, fg.q2, sr);
                }
            // Triode tone filters. In the organ the flute collector groups feed these same eight
            // filters (service text p.314, Dwg. 5), so a triode filter is the same RC network as the
            // flute group filter of that frequency: four real poles (two stages at Q 0.5), no
            // resonance. Same filter, same phase, so a flute and a reed on one filter add up.
            for (int i = 0; i < kNumFormants; ++i) { form1[i].set (kFormantHz[i], 0.5, sr); form2[i].set (kFormantHz[i], 0.5, sr); }
            strHP.setLP (90.0, sr);
            strLP.setLP (7000.0, sr);
        }
        void reset()
        {
            for (auto& row : fl1) for (auto& f : row) f.reset();
            for (auto& row : fl2) for (auto& f : row) f.reset();
            for (auto& f : form1) f.reset();
            for (auto& f : form2) f.reset();
            strHP.reset(); strLP.reset();
            clearInputs();
        }
        void clearInputs()
        {
            for (auto& row : flute) for (auto& f : row) f = 0.0f;
            for (auto& f : form) f = 0.0f;
            str = 0.0f;
        }
        float process() noexcept
        {
            float y = 0.0f;
            // flute collector groups: one 4-pole low-pass per group of each footage
            for (int f = 0; f < kNumFootages; ++f)
                for (int i = 0; i < kFluteGroups[f].numGroups; ++i)
                {
                    SVF& a = fl1[f][i];
                    SVF& b = fl2[f][i];
                    const float in = flute[f][i];
                    if (std::fabs (in) < kSilent && std::fabs (a.ic1) + std::fabs (a.ic2) + std::fabs (b.ic1) + std::fabs (b.ic2) < 1.0e-7f)
                    {
                        a.reset(); b.reset();
                        continue;
                    }
                    y += b.lp (a.lp (in)) * kFluteGroups[f].g[i].gain;
                }
            for (int i = 0; i < kNumFormants; ++i)
            {
                SVF& a = form1[i];
                SVF& b = form2[i];
                if (std::fabs (form[i]) < kSilent && std::fabs (a.ic1) + std::fabs (a.ic2) + std::fabs (b.ic1) + std::fabs (b.ic2) < 1.0e-7f)
                {
                    a.reset(); b.reset();
                    continue;
                }
                y += b.lp (a.lp (form[i]));
            }
            y += strLP.lp (strHP.hp (str));
            return y;
        }

        static constexpr float kSilent = 1.0e-12f; // below this a collector carries no key
        float flute[kNumFootages][kMaxFluteGroups] {}, form[kNumFormants] {}, str = 0.0f;
        SVF fl1[kNumFootages][kMaxFluteGroups], fl2[kNumFootages][kMaxFluteGroups], form1[kNumFormants], form2[kNumFormants];
        OnePole strHP, strLP;
    };

    static bool isDirectFootage (Footage f) noexcept { return f == F16 || f == F513 || f == F223; }

    void clearProjections()
    {
        for (auto& p : projUD) p = Proj {};
        for (auto& p : projUS) p = Proj {};
        for (auto& p : projLD) p = Proj {};
    }

    // Sum the keyed tones of one keying system into its footage collectors.
    void project (const float* env, const Neon* ne, unsigned mask, Proj* proj) noexcept
    {
        if (mask == 0) return;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const float e = env != nullptr ? env[k] : ne[k].v;
            if (e < 1.0e-5f) continue;
            for (int f = 0; f < kNumFootages; ++f)
            {
                if ((mask & (1u << f)) == 0) continue;
                const ToneMap& tm = keyMap[f][k];
                Proj& p = proj[f];
                // a coil tone takes the same path as every other tone (flute groups, triode filters, string amp)
                const float tone = tm.coil != NoCoil ? coilTone[tm.coil - 1][tm.tone - kFirstMasterTone] : gen.sq[tm.tone];
                const float s = tone * e;
                p.sq += s;
                if (tm.group >= 0) p.grp[tm.group] += s;
            }
        }
    }

    void computeFootageMasks (unsigned* mask)
    {
        for (int v = 0; v < kNumVoices; ++v)
        {
            if (settings.voice[v] <= 0.0f && voiceLevel[v] < 1.0e-5f) continue;
            const VoiceDef& vd = kVoices[v];
            for (int c = 0; c < vd.numComps; ++c)
            {
                const Footage f = vd.comps[c].foot;
                const int sec = vd.manual == Lower ? 2 : (isDirectFootage (f) ? 0 : 1);
                mask[sec] |= 1u << f;
            }
        }
    }

    // Decide which firing points (one per key position) are keyed and at what voltage.
    void updateFiring()
    {
        firingDirty = false;
        float target[kNumKeys] {};

        for (int k = 0; k < kNumKeys; ++k)
        {
            if (upperHeld[k]) target[k] = 1.0f;
            // Swell to Great 8'-4'-2': lower keys fire the same points through their own neons,
            // at 330 V (Soft) or 430 V (Full).
            if (settings.s2gOn && lowerHeld[k]) target[k] = std::max (target[k], settings.s2gFull ? kFire430V : kFire330V);
        }

        // Chimes: the keys kChimeFirst..kChimeLast also fire three sub-tones each (Chimes chart,
        // Drawing 3A): key C fires G (a fourth below), C (an octave below) and E (an octave and a
        // minor sixth below).
        if (settings.voice[kVoiceChimes] > 0.0f)
            for (int k = kChimeFirst; k <= kChimeLast; ++k)
                if (upperHeld[k])
                    for (int off : { -5, -12, -20 })
                        if (k + off >= 0) target[k + off] = std::max (target[k + off], kFireChime);

        // Automatic Orchestra (service manual Dwg. 4, "Automatic Orchestra schematic", and the
        // DSO/DSL service manual text and Dwg. 3, which use the same switch geometry):
        //  - Lower Manual Intelligence: lower keys C1..C4 (Lowrey names; key 0..36 here) each put
        //    the AOC voltage (330 V Soft / 430 V Full) through 33K on one of 12 note-name buses.
        //  - Each bus feeds one neon pair per octave, which can fire the upper 8'-4'-2' points
        //    F2..A5 (Lowrey names; key 17..57 here). The neon of note n reaches spring n only
        //    through the AOC contacts of the upper keys 3 to 11 semitones above it (upper keys
        //    C3..C6, key 24..60 here). DSO text: "its tone is available for 9 keys of the AOC in
        //    the upper manual. Omitted are the same key and the two immediately following it.
        //    Play A in the lower manual: A, A# and B in the upper manual must not produce this A,
        //    but the following nine keys (C-G#) will." The bars F2..A2 all start at C3, so they
        //    have 5 to 9 contacts, and the top bar A5 has one, at C6.
        //  So every held upper key in C3..C6 gets the lower chord tones that lie 3 to 11 semitones
        //  below it, sounding through the firing system (sustain, attack, trem, cancel).
        if (settings.aocOn)
        {
            bool pc[12] {};
            bool anyChord = false;
            for (int k = 0; k <= kAocLowerLast; ++k) if (lowerHeld[k]) { pc[k % 12] = true; anyChord = true; }
            if (anyChord)
                for (int m = kAocMelodyFirst; m <= kAocMelodyLast; ++m)
                    if (upperHeld[m])
                        for (int n = std::max (kAocFirst, m - 11); n <= std::min (kAocLast, m - 3); ++n)
                            if (pc[n % 12]) target[n] = std::max (target[n], settings.aocFull ? kFire430V : kFire330V);
        }

        for (int k = 0; k < kNumKeys; ++k)
        {
            const bool keyed = target[k] > 0.0f;
            if (keyed && ! neon[k].keyed) attackBus = std::min (attackBus, 0.03f);
            neon[k].keyed = keyed;
            neon[k].target = target[k];
        }
    }

    // Firing levels, relative to an upper key held down (1.0)
    static constexpr float kFire430V  = 0.8f;  // Swell to Great and AOC, Full
    static constexpr float kFire330V  = 0.55f; // Swell to Great and AOC, Soft
    static constexpr float kFireChime = 0.7f;  // the chime sub-tones

    // Key ranges (key indices, key 0 = C2 = Lowrey C1; note names below are Lowrey names)
    static constexpr int kChimeFirst     = 36; // keys with chime sub-tones: C4..F5
    static constexpr int kChimeLast      = 53;
    static constexpr int kAocLowerLast   = 36; // AOC lower manual intelligence: C1..C4
    static constexpr int kAocFirst       = 17; // AOC harmony firing points F2..A5
    static constexpr int kAocLast        = 57;
    static constexpr int kAocMelodyFirst = 24; // upper keys with AOC contacts: C3..C6
    static constexpr int kAocMelodyLast  = 60;

    void updateSustainCoefs()
    {
        cSusDecay    = (float) std::exp (-1.0 / ((settings.sustLong ? 1.4 : 0.5) * sr));
        cPedSusDecay = (float) std::exp (-1.0 / ((settings.pedSustLong ? 1.3 : 0.45) * sr));
    }

    float renderPedal (float pedSusDecay) noexcept
    {
        // Lowest note takes precedence (the "C" switch chain); a new pedal discharges the old one.
        int lowest = -1;
        for (int p = 0; p < kNumPedals; ++p) if (pedalHeld[p]) { lowest = p; break; }
        if (lowest >= 0)
        {
            pedTone = lowest;
            pedEnv += (1.0f - pedEnv) * cPedAtk;
            pedLit = true;
        }
        else if (pedLit && settings.pedSustOn) { pedEnv *= pedSusDecay; if (pedEnv < 0.05f) pedLit = false; }
        else { pedLit = false; pedEnv -= pedEnv * cPedRel; }

        if (pedTone < 0 || pedEnv < 1.0e-5f || (! settings.pedBourdon && ! settings.pedStringBass))
        {
            // keep the filters ticking towards silence
            pedBourdonLP2.lp (pedBourdonLP1.lp (0.0f));
            pedStringLP.lp (0.0f);
            return 0.0f;
        }

        // Pedal C = 32.7 Hz at 16'. The 16' and 8' signals come from the pedal dividers,
        // which count a generator tone further down.
        const int midi16 = 24 + pedTone;
        const float s16 = gen.squareForMidi (midi16);
        const float s8  = gen.squareForMidi (midi16 + 12);
        const float s4  = gen.squareForMidi (midi16 + 24);

        float y = 0.0f;
        const float bIn = settings.pedBourdon ? s16 * pedEnv : 0.0f;
        y += pedBourdonLP2.lp (pedBourdonLP1.lp (bIn)) * 1.4f;
        const float sIn = settings.pedStringBass ? (s8 + 0.5f * s4) * pedEnv : 0.0f;
        y += pedStringLP.lp (sIn) * 0.55f;

        static constexpr float levels[3] = { 0.45f, 0.7f, 1.0f };
        return pedHP.hp (y) * 0.5f * levels[std::clamp (settings.pedLevel, 0, 2)];
    }

    struct KeyMapTable
    {
        KeyMapTable()
        {
            for (int f = 0; f < kNumFootages; ++f)
                for (int k = 0; k < kNumKeys; ++k)
                {
                    m[f][k] = mapFootage (k, (Footage) f);
                    m[f][k].group = fluteGroupOfKey ((Footage) f, k);
                }
        }
        const ToneMap* operator[] (int f) const { return m[f]; }
        ToneMap m[kNumFootages][kNumKeys] {};
    };
    const KeyMapTable keyMap;

    double sr = 48000.0;
    ToneGenerator gen;
    Settings settings;
    Chassis chassis[2];
    static constexpr float kDoublerGain = 0.55f;
    SVF coilA[2][12], coilB[2][12];
    float coilTone[2][12] {};

    bool upperHeld[kNumKeys] {}, lowerHeld[kNumKeys] {}, pedalHeld[kNumPedals] {};
    float envUpper[kNumKeys] {}, envLower[kNumKeys] {};
    Neon neon[kNumKeys];
    float voiceLevel[kNumVoices] {};
    Proj projUD[kNumFootages], projUS[kNumFootages], projLD[kNumFootages];
    bool firingDirty = true;

    float attackBus = 1.0f, tremGain = 1.0f, cancelGain = 1.0f;
    double vibPhase = 0.0;
    float vibAmt = 0.0f, glideAmt = 0.0f, glideDrive = 0.0f;
    bool glideSwitch = false;

    int pedTone = -1;
    float pedEnv = 0.0f;
    bool pedLit = false;
    SVF pedBourdonLP1, pedBourdonLP2, pedStringLP;
    OnePole pedHP;

    OnePole brillianceLP, bassLP, dcHP;
    float brillianceMix = 0.0f;
    float expression = 1.0f, expressionTarget = 1.0f;

    float cDirectAtk = 0, cDirectRel = 0, cFire = 0, cRel = 0, cAttackRec = 0, cSmooth = 0, cSlow = 0;
    float cVibReturn = 0, cGlideDown[2] {}, cGlideUp[2] {}, cGlideAuto = 0, cPedAtk = 0, cPedRel = 0;
    float cSusDecay = 0, cPedSusDecay = 0;
};
} // namespace lowrey
