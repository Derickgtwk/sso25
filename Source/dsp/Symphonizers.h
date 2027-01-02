// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "SynthSymphonizer.h"
#include "StringSymphonizer.h"
#include "SymphonizersH25.h"
#include "ChoirD575.h"
#include "WowWow.h"
#include <cmath>
#include <cstdint>

namespace lowrey
{

// The Symphonizer section (owner, 2026-12-22): the strings, the Choir and the synthesizer. This is the one
// place the engine talks to them:
//   prepareBlock  - once per block: which divider tones they need, which keys are live
//   process       - once per sample: their outputs
//   upper/lowerCancelTarget - the Cancel relays (the strings' and the synthesizer's)
// Off and faded, none of them runs, so the organ is untouched (bit-identical).
//   - the strings: the Freeman String Symphonizer (StringSymphonizer.h) or the Symphonic Strings of the
//     Lowrey H25-4 and D575 (SymphonizersH25.h), the strings' own model switch
//   - the D575 Choir (ChoirD575.h)
//   - the synthesizer (SynthSymphonizer.h), which took the place of the GAK25H Brass Symphonizer (its four voicing
//     networks are in the synthesizer's mixer), the D575 Solo Symphonizer and Double Bass, and the H25-4 and D575 Orchestral Symphonizers
//   - the GAK25H's Wow Wow (WowWow.h) on the upper manual: an organ tab, not part of the section, so it plays with the
//     section switched off too (owner, 2026-12-24)
class Symphonizers
{
public:
    static constexpr int kNumKeys = 61;

    struct Out
    {
        float brass = 0.0f, wow = 0.0f, strLower = 0.0f, strUpper = 0.0f;
        float strMainLower = 0.0f, strMainUpper = 0.0f;   // of strLower / strUpper, the Ensemble's Channel 1 share (stereo)
        // what goes only through the Ensemble: the Symphonic Strings, the Choir, the synthesizer's send. All of it in
        // ensStrings, or, when each keyboard has its own output (Line), what the lower manual and the pedal play apart
        float ensStrings = 0.0f, ensLower = 0.0f, ensPedal = 0.0f;
        float parts[3] {};   // the Solo and the Double Bass on the brass line, by keyboard: 0 lower, 1 upper, 2 pedals
    };

    void prepare (double sr) noexcept
    {
        synth.prepare (sr);
        solo.prepare (sr);
        bass.prepare (sr);
        strings.prepare (sr);
        h25Strings.prepare (sr);
        choir.prepare (sr);
        wow.prepare (sr);
        generator.prepare (sr);
        cShare = (float) (1.0 - std::exp (-1.0 / (0.004 * sr)));
    }

    void reset() noexcept
    {
        synth.reset(); solo.reset(); bass.reset(); strings.reset(); h25Strings.reset(); choir.reset(); wow.reset();
        synthOn = soloOn = bassOn = stringsOn = h25On = choirOn = wowOn = false;
    }

    void syncSynth (double repeatPhase, double tremPhase) noexcept { synth.sync (repeatPhase, tremPhase); }

    template <typename S> void set (const S& s) noexcept
    {
        // the whole section can be switched off (owner, 2026-12-22): then nothing of it plays, not even
        // its cancel relays, and the organ is exactly as without it
        const bool on = s.symphOn;
        // the strings have their own model (owner, 2026-12-22): the Freeman or the Symphonic Strings
        const bool symStr = on && s.stringsModel == 1, freeman = on && ! symStr;
        auto sp = s.synth;
        sp.tuneCents += s.tuneCents;
        sp.own = true;   // from the Symphonizers' generator, not the organ's (owner, 2027-01-02)
        tune = std::pow (2.0, (double) s.tuneCents / 1200.0);
        synthManual = sp.manual;
        if (! on) sp.volume = 0.0f;
        synth.set (sp);
        // the MX-1's Solo Symphonizer (owner, 2027-01-02): a second synthesizer that plays the highest note alone, beside the first
        auto so = s.solo;
        so.tuneCents += s.tuneCents;
        soloManual = so.manual;
        if (! on) so.volume = 0.0f;
        solo.set (so);
        // and its Double Bass 16': a string on the pedals, through the Ensemble (the D575's, as it was set here before: ESTIMATES by ear)
        SynthSymphonizer::Params b;
        b.f16 = 1.0f; b.f8 = 0.0f; b.cutoff = 0.522f; b.kbd = 0.0f; b.res = 0.0f; b.envAmt = 0.0f;
        b.aA = 0.08f; b.aD = 0.4f; b.aS = 1.0f; b.aR = 0.45f; b.manual = 2; b.ensemble = 1.0f; b.tuneCents = s.tuneCents;
        b.volume = on && s.stringsBass ? s.stringsPedalVolume : 0.0f;
        bass.set (b);
        strings.set (freeman ? s.stringVoices : 0u, s.stringManual, s.stringChorus, s.stringTouchVibrato, s.stringSustain,
                     s.stringAnimation, s.stringManual == 0 ? s.stringVolumeLower : s.stringVolume, s.stringBalance, s.stringBass, s.stringTreble, s.stringReverb);
        h25Strings.set (symStr ? s.h25Strings : 0u, s.stringSustain, s.stringVolume, s.stringBalance, s.stringsSet, s.stringVolumeLower);
        choir.set (on ? s.choirMask : 0u, s.stringSustain, s.choirVolume, s.choirVowel);
        wow.set (s.wowMode, s.wowHigh, s.wowAttack, s.wowDecay, s.wowVolume);
        // the synthesizer's Cancel silences the organ on its manual while its volume is up (or for the Wow Wow
        // alone, as the GAK's Cancel Upper Manual); the strings'
        // Cancel the organ on the manual they play, only while a string voice is lit
        const bool synthCancel = on && s.synthCancel && (sp.volume > 0.0f || (wow.on() && sp.manual == 1));
        cancelUpper = (synthCancel && sp.manual == 1) || (freeman && s.stringCancelLower && strings.lit (1));
        cancelLower = (synthCancel && sp.manual == 0) || (on && s.stringCancelLower && (symStr ? h25Strings.lowerLit() : strings.lit (0)));
    }

    // Once per block, before the generator: adds the tones their live keys read to need (2 x 64 bits).
    void prepareBlock (const bool* upperHeld, const bool* lowerHeld, uint64_t* need) noexcept
    {
        if (! synthOn) for (int i = 0; i < 3; ++i) share[i] = shareTarget (i);
        synthOn = synth.active();
        if (! soloOn) for (int i = 0; i < 2; ++i) soloShare[i] = i == soloManual ? 1.0f : 0.0f;
        soloOn = solo.active();
        bassOn = bass.active();
        stringsOn = strings.active();
        auto mark = [need] (int t) { need[t >> 6] |= (uint64_t) 1 << (t & 63); };
        if (synthOn) synth.neededTones (upperHeld, lowerHeld, pedal, mark);
        if (soloOn) solo.neededTones (upperHeld, lowerHeld, pedal, mark);
        if (bassOn) bass.neededTones (upperHeld, lowerHeld, pedal, mark);
        synth.common = &generator;
        generator.clearNeeded();
        if (stringsOn) strings.neededTones (upperHeld, lowerHeld, [this] (int t) { generator.need (t); });
        h25On = h25Strings.active();
        if (h25On) h25Strings.neededTones (upperHeld, lowerHeld, mark);
        wowOn = wow.active();
        if (wowOn) wow.prepareBlock (upperHeld, mark);
        choirOn = choir.active();
        if (choirOn) choir.neededTones (upperHeld, lowerHeld, mark);
    }
    // per block: the lowest held pedal key (-1: none), for the synthesizer on the pedals
    void setPedal (int lowestPedal) noexcept { pedal = lowestPedal; }

    // the relays: Cancel Upper's own lamp pulls the common lamp line down, so it works whenever it is
    // lit (GAK25H Schematic 11, checked 2026-12-22), with or without a preset
    float upperCancelTarget() const noexcept { return cancelUpper ? 0.0f : 1.0f; }
    float lowerCancelTarget() const noexcept { return cancelLower ? 0.0f : 1.0f; }

    // apart: each keyboard's share of what goes to the Ensemble by itself (Line); joined: there is no Ensemble output, what
    // the Solo and the Double Bass send there stays with them on the brass line
    Out process (const bool* upperHeld, const bool* lowerHeld, const float* sq, bool apart = false, bool joined = false) noexcept
    {
        Out o;
        if (synthOn || stringsOn) generator.tick (organPitch * tune);
        if (stringsOn) generator.squares();
        if (synthOn)
        {
            float toEns = 0.0f;
            synth.process (upperHeld, lowerHeld, pedal, sq, o.brass, toEns);
            // where it is played moves smoothly (4 ms), so changing it while it sounds does not click
            for (int i = 0; i < 3; ++i)
                if (share[i] != shareTarget (i))
                {
                    share[i] += (shareTarget (i) - share[i]) * cShare;
                    if (std::fabs (share[i] - shareTarget (i)) < 1.0e-5f) share[i] = shareTarget (i);
                }
            if (! apart) o.ensStrings += toEns;
            else { o.ensStrings += toEns * share[1]; o.ensLower += toEns * share[0]; o.ensPedal += toEns * share[2]; }
        }
        auto send = [&] (int keyboard, float main, float toEns)
        {
            o.parts[keyboard] += joined ? main + toEns : main;
            if (! joined) (! apart || keyboard == 1 ? o.ensStrings : keyboard == 0 ? o.ensLower : o.ensPedal) += toEns;
        };
        if (soloOn)
        {
            float main = 0.0f, toEns = 0.0f;
            solo.process (upperHeld, lowerHeld, pedal, sq, main, toEns);
            for (int i = 0; i < 2; ++i)
            {
                const float to = i == soloManual ? 1.0f : 0.0f;
                if (soloShare[i] != to) { soloShare[i] += (to - soloShare[i]) * cShare; if (std::fabs (soloShare[i] - to) < 1.0e-5f) soloShare[i] = to; }
                send (i, main * soloShare[i], toEns * soloShare[i]);
            }
        }
        if (bassOn) { float main = 0.0f, toEns = 0.0f; bass.process (upperHeld, lowerHeld, pedal, sq, main, toEns); send (2, main, toEns); }
        if (wowOn) o.wow = wow.process (upperHeld, sq);
        if (stringsOn) strings.process (upperHeld, lowerHeld, generator.sq, o.strLower, o.strUpper, &o.strMainLower, &o.strMainUpper);
        float low = 0.0f;
        if (h25On)   { o.ensStrings += h25Strings.process (upperHeld, lowerHeld, sq, apart ? &low : nullptr); o.ensLower += low; low = 0.0f; }
        if (choirOn) { o.ensStrings += choir.process (upperHeld, lowerHeld, sq, apart ? &low : nullptr); o.ensLower += low; }
        return o;
    }
    // the part of the synthesizer's sound that each keyboard plays: 0 lower, 1 upper, 2 pedals
    float synthShare (int keyboard) const noexcept { return share[keyboard]; }

    // this block: the synthesizer's main output or the Wow Wow to be mixed
    bool brassRunning() const noexcept { return synthOn || soloOn || bassOn || wowOn; }
    bool h25StringsRunning() const noexcept { return h25On || choirOn || synthOn || soloOn || bassOn; }   // the Ensemble must run for them
    bool stringsRunning() const noexcept { return stringsOn; }  // this block
    bool brassActive() const noexcept { return synth.active() || solo.active() || bass.active() || wow.active(); }
    bool stringsActive() const noexcept { return strings.active(); }
    bool h25StringsActive() const noexcept { return h25Strings.active() || choir.active() || synth.active() || solo.active() || bass.active(); }
    int choirVowel() const noexcept { return choir.currentVowel(); }
    void setOrganPitch (double ratio) noexcept { organPitch = synth.organPitch = solo.organPitch = bass.organPitch = ratio; }   // the organ's vibrato/glide

private:
    float shareTarget (int keyboard) const noexcept { return keyboard == synthManual ? 1.0f : 0.0f; }

    SymphonizerGenerator generator;   // the synthesizer's and the Freeman's strings'
    double organPitch = 1.0, tune = 1.0;
    SynthSymphonizer synth, solo, bass;
    int synthManual = 1, soloManual = 1;
    float soloShare[2] { 0.0f, 1.0f };
    float share[3] { 0.0f, 1.0f, 0.0f }, cShare = 1.0f;
    StringSymphonizer strings;
    SymphonicStringsH25 h25Strings;
    ChoirD575 choir;
    WowWow wow;
    int pedal = -1;
    bool synthOn = false, soloOn = false, bassOn = false, stringsOn = false, h25On = false, choirOn = false, wowOn = false, cancelUpper = false, cancelLower = false;
};

} // namespace lowrey
