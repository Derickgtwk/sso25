// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "BrassSymphonizer.h"
#include "StringSymphonizer.h"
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
class Symphonizers
{
public:
    static constexpr int kNumKeys = BrassSymphonizer::kNumKeys;

    struct Out
    {
        float brass = 0.0f, strLower = 0.0f, strUpper = 0.0f;
        float strMainLower = 0.0f, strMainUpper = 0.0f;   // of strLower / strUpper, the Ensemble's Channel 1 share (stereo)
    };

    // brassTones[k]: the 8' divider tone of upper key k (the brass keyers' source)
    void prepare (double sr, const int* brassTones) noexcept
    {
        brass.prepare (sr);
        strings.prepare (sr);
        for (int k = 0; k < kNumKeys; ++k) brassTone[k] = brassTones[k];
    }

    void reset() noexcept { brass.reset(); strings.reset(); brassOn = stringsOn = false; }

    template <typename S> void set (const S& s) noexcept
    {
        brass.set (s.brassVoices, s.brassTremSpeed, s.brassTremDepth, s.brassVolume);
        brass.setWow (s.wowMode, s.wowHigh, s.wowAttack, s.wowDecay);
        strings.set (s.stringVoices, s.stringChorus, s.stringSustain, s.stringAnimation, s.stringVolume,
                     s.stringBalance, s.stringBass, s.stringTreble);
        cancelUpper = s.brassCancelUpper;
        cancelLower = s.stringCancelLower && (s.stringVoices & 3u) != 0;   // only while a lower string is lit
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
        if (stringsOn)
            strings.neededTones (upperHeld, lowerHeld, [need] (int t) { need[t >> 6] |= (uint64_t) 1 << (t & 63); });
    }

    // the relays: Cancel Upper's own lamp pulls the common lamp line down, so it works whenever it is
    // lit (GAK25H Schematic 11, checked 2026-12-22), with or without a preset
    float upperCancelTarget() const noexcept { return cancelUpper ? 0.0f : 1.0f; }
    float lowerCancelTarget() const noexcept { return cancelLower ? 0.0f : 1.0f; }

    Out process (const bool* upperHeld, const bool* lowerHeld, const float* sq) noexcept
    {
        Out o;
        if (brassOn) o.brass = brass.process (upperHeld, sq, brassTone);
        if (stringsOn) strings.process (upperHeld, lowerHeld, sq, o.strLower, o.strUpper, &o.strMainLower, &o.strMainUpper);
        return o;
    }

    bool brassRunning() const noexcept { return brassOn; }      // this block
    bool stringsRunning() const noexcept { return stringsOn; }  // this block
    bool brassActive() const noexcept { return brass.active(); }
    bool stringsActive() const noexcept { return strings.active(); }

private:
    BrassSymphonizer brass;
    StringSymphonizer strings;
    int brassTone[kNumKeys] {};
    bool brassOn = false, stringsOn = false, cancelUpper = false, cancelLower = false;
};

} // namespace lowrey
