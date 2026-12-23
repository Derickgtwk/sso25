#pragma once
// TubeAmp: the tube distortion of the SSO-25 as its own DSP, apart from the organ (dsp/) and the
// Leslie (leslie/). It depends on nothing else in the plugin.
//
// It holds the tube stages (TubeStages.h): the manuals' pre-amps (12AX7, one per manual: V72A
// and V77 on the Festival) and the power amplifier (7591 push-pull), the Drive control and the oversampling. On the
// organ the pre-amps sit inside the console, before Brilliance and the expression shoe, and the
// power amp after them, so the organ calls it at three points of its signal, once per sample and
// in this order:
//      manuals (u, l)  the upper and the lower manual, before the volume tabs: Drive gain, each
//                   its own pre-amp, then down by half the Drive (in dB): the power tubes get
//                   only half of it
//      pedal (p)    the pedal, which skips the pre-amp but follows the same net gain
//      power (x)    after Brilliance and the expression shoe: the power amp
// So Drive pushes the pre-amp tube by its full amount and the power tubes by half, and the clean
// part of the sound gets louder by half the Drive (owner, 2026-12-08: the pre-amp tube should be
// what Drive mostly plays; before, the whole Drive reached the power tubes too and they clipped
// first, so the pre-amp tube hardly mattered).
// manuals() advances the Drive glide; pedal() and power() use that sample's values.
//
// Drive is a control of the plugin, not of the organ: gain at the pre-amp's grid, 0..+24 dB.
// There is no Clean any more (owner, 2026-12-09): on the organ the power amp always drives a
// speaker, so its tubes are always in the sound; the Leslie rocker's LINE is the clean signal
// (it does not go through this at all). Drive 0 dB is the amp as it is.

#include "TubeFilters.h"
#include "TubeStages.h"
#include <cmath>
#include <cstring>

namespace lowrey::tube
{
class TubeAmp
{
public:
    void prepare (double sampleRate)
    {
        cSlow = tauCoef (0.030, sampleRate);
        for (auto& p : preamp) p.prepare (sampleRate, oversampling, preTube);
        amp.prepare (sampleRate, oversampling, powerTube);
        reset();
    }

    // stages cleared; Drive jumps to its target
    void reset()
    {
        resetPreamps();
        amp.reset();
        drive = driveTarget;
        dIn = drive;
        dOut = 1.0f / std::sqrt (dIn);
    }

    void resetPreamps() { for (auto& p : preamp) p.reset(); }

    void setDriveDb (float dB) noexcept { driveTarget = std::pow (10.0f, dB * 0.05f); }

    // 1, 2, 4, 8 or 16 at 44.1/48 kHz (less at higher rates). Audio thread or before prepare;
    // a change crossfades in 10 ms.
    void setOversampling (int factorAt48k) noexcept
    {
        oversampling = factorAt48k;
        for (auto& p : preamp) p.setOversampling (factorAt48k);
        amp.setOversampling (factorAt48k);
    }

    // The tubes (owner, 2026-12-08): index into preampTubeName() / powerTubeName(); 0 = the organ's
    // own (12AX7, 7591). Audio thread or before prepare; a change crossfades in 10 ms.
    void setPreampTube (int index) noexcept
    {
        preTube = index < 0 || index >= kNumTriodes ? 0 : index;
        for (auto& p : preamp) p.setTube (preTube);
    }
    void setPowerTube (int index) noexcept
    {
        powerTube = index < 0 || index >= kNumPowerTubes ? 0 : index;
        amp.setTube (powerTube);
    }
    static int numPreampTubes() noexcept { return kNumTriodes; }
    static int numPowerTubes() noexcept  { return kNumPowerTubes; }
    static const char* preampTubeName (int i) noexcept { return i <= 0 || i >= kNumTriodes ? "12AX7" : kTriodeSpecs[i - 1].name; }
    // A saved pre-amp tube name -> its index; a removed tube gives the closest one left, an
    // unknown name -1.
    static int preampTubeIndex (const char* name) noexcept
    {
        for (auto& r : kRemovedTriodes) if (std::strcmp (name, r.removed) == 0) name = r.now;
        for (int i = 0; i < kNumTriodes; ++i) if (std::strcmp (name, preampTubeName (i)) == 0) return i;
        return -1;
    }
    static const char* powerTubeName (int i) noexcept  { return i <= 0 || i >= kNumPowerTubes ? "7591" : kPowerTubeSpecs[i].name; }
    // The same for the power tubes (the removed ones give the 7591).
    static int powerTubeIndex (const char* name) noexcept
    {
        for (auto& r : kRemovedPowerTubes) if (std::strcmp (name, r.removed) == 0) name = r.now;
        for (int i = 0; i < kNumPowerTubes; ++i) if (std::strcmp (name, powerTubeName (i)) == 0) return i;
        return -1;
    }

    // The settings of another amp (Drive target, oversampling, tubes), not its state: the second
    // amp of the stereo chorus follows the first with this (nothing is allocated).
    void followSettings (const TubeAmp& o) noexcept
    {
        driveTarget = o.driveTarget;
        if (oversampling != o.oversampling) setOversampling (o.oversampling);
        if (preTube != o.preTube) setPreampTube (o.preTube);
        if (powerTube != o.powerTube) setPowerTube (o.powerTube);
    }

    // upper and lower manual, each through its own pre-amp, in place
    inline void manuals (float& upper, float& lower) noexcept
    {
        drive += (driveTarget - drive) * cSlow;
        dIn = drive;
        dOut = 1.0f / std::sqrt (dIn);
        upper = preamp[0].process (upper * dIn) * dOut;
        lower = preamp[1].process (lower * dIn) * dOut;
    }

    inline float pedal (float p) const noexcept { return p * dIn * dOut; }

    inline float power (float x) noexcept
    {
        return amp.process (x);
    }

private:
    ManualPreamp preamp[2];   // upper, lower
    PowerAmp amp;
    int oversampling = kDefaultAmpOversampling, preTube = 0, powerTube = 0;
    float cSlow = 1.0f, drive = 1.0f, driveTarget = 1.0f, dIn = 1.0f, dOut = 1.0f;
};
} // namespace lowrey::tube
