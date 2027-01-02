#pragma once
// The harmonic percussion of the Lowrey MX-1 (service manual Dwg. 3, 4 and 7; owner, 2027-01-02).
//
// Its two buttons, Harmonic 4' and Harmonic 2 2/3', take the flute of that footage after its filters, whatever tabs are on, through one
// transconductance amplifier (CA3080) for all the notes: near a Hammond's percussion in its sound, but a new key strikes again
// everything that is held. The printed envelope: 10 V at the strike, 2 V after .25 s, and after .5 s with Percuss Long. It reaches the
// mixer beside the reeds, at a volume of its own, the Percuss slider: 10K over 330 ohm. Its middle is somewhat over a Flute 8' here, an estimate.
// On the mode's panel the Percussion rocker has Short and Long, and the menu the harmonic.
#include "TabPaths.h"

namespace lowrey
{
class HarmonicPercussionMX1
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        cAttack = tauCoef (0.0012, sr);
        cTail = (float) std::exp (-1.0 / (5.6 * sr));
        for (int l = 0; l < 2; ++l) cFall[l] = (float) std::exp (-1.0 / (kFall[l] * sr));
        for (int h = 0; h < 2; ++h)
        {
            PartsMX1 parts[kGroups];
            const FluteGroupSet& groups = kFluteGroups[GenMX1][h == 0 ? F4 : FNazard];
            for (int g = 0; g < kGroups; ++g) parts[g] = kFluteFiltersMX1[groups.g[g].filter];
            bank[h].prepare (parts, 4.4e3, sr);
        }
        reset();
    }
    void reset() noexcept
    {
        fast = tail = gain = 0.0f;
        for (auto& b : bank) b.reset();
        now = wantThird;
    }

    void set (int mode, bool onThird, float slider) noexcept   // mode: 0 Off, 1 Short, 2 Long
    {
        on = mode > 0;
        if (on) length = mode > 1 ? 1 : 0;
        wantThird = onThird;
        wantLevel = kLevel * (slider + kFoot) / (0.5f + kFoot);
    }
    void strike() noexcept { if (on) { fast = kStrike; tail = kSettle; } }

    bool active() const noexcept { return on || gain != 0.0f; }
    bool third() const noexcept { return now; }   // the footage it reads

    // one sample, from the keyed tones (TabPaths.h)
    float process (const float (&collector)[kNumCollectors]) noexcept
    {
        fast *= cFall[length];
        tail *= cTail;
        // the amplifier's control input: a diode drop below the capacitor; off (or the other harmonic chosen), it closes
        const float open = on && now == wantThird ? std::max (0.0f, fast + tail - 0.6f) * (1.0f / 9.4f) : 0.0f;
        gain += (open - gain) * cAttack;
        level += (wantLevel - level) * cAttack;
        if (open == 0.0f && gain < 1.0e-6f)
        {
            gain = 0.0f;
            bank[now ? 1 : 0].reset();
            now = wantThird;
            return 0.0f;
        }
        const float* const in = collector + (now ? collectorOf (KeyedDirect, FNazard, 1) : collectorOf (KeyedByNeon, F4, 1));
        return bank[now ? 1 : 0].process (in, 1.0e-12f) * gain * level;
    }

private:
    static constexpr int kGroups = 8;
    static_assert (kFluteGroups[GenMX1][F4].numGroups == kGroups && kFluteGroups[GenMX1][FNazard].numGroups == kGroups, "a filter for each group");
    static constexpr double kFall[2] = { 0.096, 0.263 };
    static constexpr float kStrike = 8.8f, kSettle = 1.2f;
    static constexpr float kLevel = 1.6f * 0.09f * 0.54f;   // the slider in the middle: 1.6 times a flute tab
    static constexpr float kFoot = 0.033f;

    double sr = 48000.0;
    float fast = 0.0f, tail = 0.0f, gain = 0.0f, cAttack = 0.0f, cTail = 0.0f, cFall[2] {};
    float level = kLevel, wantLevel = kLevel;
    int length = 0;
    bool on = false, wantThird = false, now = false;
    FluteBankMX1<kGroups> bank[2];
};
} // namespace lowrey
