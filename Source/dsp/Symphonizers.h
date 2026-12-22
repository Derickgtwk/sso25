// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "BrassSymphonizer.h"
#include "StringSymphonizer.h"
#include "SymphonizersH25.h"
#include "ChoirD575.h"
#include <cstdint>

namespace lowrey
{

// The two "Symphonizer" boards that are not on the Festival (owner, 2026-12-19): the GAK25H's Brass
// Symphonizer with its Wow Wow, and the Freeman String Symphonizer. Both take the organ's own divider
// tones, both come in after the manuals' pre-amp (with the pedal), and each has a Cancel that silences
// one manual's own voices. This is the one place the engine talks to them:
//   prepareBlock  - once per block: which tones they need, which keys are live
//   process       - once per sample: their outputs (brass, lower strings, upper strings)
//   upper/lowerCancelTarget - the Cancel Upper (brass) and Cancel Lower (strings) relays
// Off and faded, neither runs, so the organ is untouched (bit-identical).
// The model selector (owner, 2026-12-22): these two, or the Lowrey H25-4's Orchestral Symphonizer and
// Symphonic Strings (SymphonizersH25.h). Only the chosen set is keyed; the other fades out.
class Symphonizers
{
public:
    static constexpr int kNumKeys = BrassSymphonizer::kNumKeys;

    struct Out
    {
        float brass = 0.0f, strLower = 0.0f, strUpper = 0.0f;
        float strMainLower = 0.0f, strMainUpper = 0.0f;   // of strLower / strUpper, the Ensemble's Channel 1 share (stereo)
        // H25-4: its Symphonic Strings (only into the Ensemble) and the Orchestral chorus channel (the
        // chorus speakers); the Orchestral main channel is in brass
        float ensStrings = 0.0f, side = 0.0f;
    };

    // brassTones[k]: the 8' divider tone of upper key k (the brass keyers' source)
    void prepare (double sr, const int* brassTones) noexcept
    {
        brass.prepare (sr);
        strings.prepare (sr);
        orch.prepare (sr);
        h25Strings.prepare (sr);
        choir.prepare (sr);
        for (int k = 0; k < kNumKeys; ++k) brassTone[k] = brassTones[k];
    }

    void reset() noexcept
    {
        brass.reset(); strings.reset(); orch.reset(); h25Strings.reset(); choir.reset();
        brassOn = stringsOn = orchOn = h25On = choirOn = false;
    }

    template <typename S> void set (const S& s) noexcept
    {
        // the whole section can be switched off (owner, 2026-12-22): then nothing of it plays, not even
        // its cancel relays, and the organ is exactly as without it
        const bool on = s.symphOn, h25 = on && s.symphModel == 1, gak = on && ! h25;
        brass.set (gak ? s.brassVoices : 0u, s.brassTremSpeed, s.brassTremDepth, s.brassVolume);
        brass.setWow (gak ? s.wowMode : 0, s.wowHigh, s.wowAttack, s.wowDecay);
        strings.set (gak ? s.stringVoices : 0u, s.stringManual, s.stringChorus, s.stringTouchVibrato, s.stringSustain,
                     s.stringAnimation, s.stringVolume, s.stringBalance, s.stringBass, s.stringTreble, s.stringReverb);
        orch.set (h25 ? s.orchPreset : 0, s.orchOctave, s.orchToLower, s.brassVolume);
        h25Strings.set (h25 ? s.h25Strings : 0u, s.stringSustain, s.stringVolume, s.stringBalance);
        choir.set (on ? s.choirMask : 0u, s.stringSustain, s.choirVolume);   // the D575 Choir, with either model
        // the strings' Cancel silences the organ on the manual they play, only while a string voice is lit
        cancelUpper = on && (s.brassCancelUpper || (gak && s.stringCancelLower && strings.lit (1)));
        cancelLower = on && s.stringCancelLower && (h25 ? h25Strings.lowerLit() : strings.lit (0));
    }

    // Once per block, before the generator: adds the tones their live keys read to need (2 x 64 bits).
    void prepareBlock (const bool* upperHeld, const bool* lowerHeld, uint64_t* need) noexcept
    {
        brassOn = brass.active();
        if (brassOn)
        {
            int blo = 0, bhi = 0;
            brass.liveRange (upperHeld, blo, bhi);
            for (int k = blo; k < bhi; ++k) need[brassTone[k] >> 6] |= (uint64_t) 1 << (brassTone[k] & 63);
        }
        stringsOn = strings.active();
        auto mark = [need] (int t) { need[t >> 6] |= (uint64_t) 1 << (t & 63); };
        if (stringsOn) strings.neededTones (upperHeld, lowerHeld, mark);
        orchOn = orch.active();
        if (orchOn) orch.neededTones (upperHeld, lowerHeld, mark);
        h25On = h25Strings.active();
        if (h25On) h25Strings.neededTones (upperHeld, lowerHeld, mark);
        choirOn = choir.active();
        if (choirOn) choir.neededTones (upperHeld, lowerHeld, mark);
    }
    // per block: what the Orchestral Symphonizer takes from the organ (Repeat, the glide switch)
    void setModulation (bool repeatTab, double repeatPeriod, bool glideSwitch) noexcept
    {
        orch.setModulation (repeatTab, repeatPeriod, glideSwitch);
    }

    // the relays: Cancel Upper's own lamp pulls the common lamp line down, so it works whenever it is
    // lit (GAK25H Schematic 11, checked 2026-12-22), with or without a preset
    float upperCancelTarget() const noexcept { return cancelUpper ? 0.0f : 1.0f; }
    float lowerCancelTarget() const noexcept { return cancelLower ? 0.0f : 1.0f; }

    // vib: the organ's vibrato of the moment (0 with its tab off), for the H25's brass tremolo
    Out process (const bool* upperHeld, const bool* lowerHeld, const float* sq, float vib = 0.0f) noexcept
    {
        Out o;
        if (brassOn) o.brass = brass.process (upperHeld, sq, brassTone);
        if (stringsOn) strings.process (upperHeld, lowerHeld, sq, o.strLower, o.strUpper, &o.strMainLower, &o.strMainUpper);
        if (orchOn)
        {
            const auto r = orch.process (upperHeld, lowerHeld, sq, vib);
            o.brass += r.main;
            o.side = r.side;
        }
        if (h25On)
        {
            float lo = 0.0f, up = 0.0f;
            h25Strings.process (upperHeld, lowerHeld, sq, lo, up);
            o.ensStrings = lo + up;
        }
        if (choirOn) o.ensStrings += choir.process (upperHeld, lowerHeld, sq);
        return o;
    }

    // this block: the brass output (GAK brass or the H25's orchestral main channel) to be mixed
    bool brassRunning() const noexcept { return brassOn || orchOn; }
    bool h25StringsRunning() const noexcept { return h25On || choirOn; }   // the Ensemble must run for them (and the Choir)
    bool sideRunning() const noexcept { return orchOn; }        // the chorus speakers have something
    bool stringsRunning() const noexcept { return stringsOn; }  // this block
    bool brassActive() const noexcept { return brass.active() || orch.active(); }
    bool stringsActive() const noexcept { return strings.active(); }
    bool h25StringsActive() const noexcept { return h25Strings.active() || choir.active(); }
    int choirVowel() const noexcept { return choir.currentVowel(); }
    bool sideActive() const noexcept { return orch.active(); }

private:
    BrassSymphonizer brass;
    StringSymphonizer strings;
    OrchestralSymphonizerH25 orch;
    SymphonicStringsH25 h25Strings;
    ChoirD575 choir;
    int brassTone[kNumKeys] {};
    bool brassOn = false, stringsOn = false, orchOn = false, h25On = false, choirOn = false, cancelUpper = false, cancelLower = false;
};

} // namespace lowrey
