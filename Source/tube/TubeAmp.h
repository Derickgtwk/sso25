#pragma once
// TubeAmp: the tube distortion of the SSO-25 as its own DSP, apart from the organ (dsp/) and the
// Leslie (leslie/). It depends on nothing else in the plugin.
//
// It holds the two tube stages that can distort (TubeStages.h): the manuals' pre-amp (12AX7) and
// the power amplifier (7591 push-pull), the Drive and Clean controls and the oversampling. On the
// organ the pre-amp sits inside the console, before Brilliance and the expression shoe, and the
// power amp after them, so the organ calls it at three points of its signal, once per sample and
// in this order:
//      manuals (x)  the manuals' sum after the volume tabs: Drive gain, the pre-amp, then down
//                   by half the Drive (in dB): the power tubes get only half of it
//      pedal (p)    the pedal, which skips the pre-amp but follows the same net gain
//      power (x)    after Brilliance and the expression shoe: the power amp
// So Drive pushes the pre-amp tube by its full amount and the power tubes by half, and the clean
// part of the sound gets louder by half the Drive (owner, 2026-12-08: the pre-amp tube should be
// what Drive mostly plays; before, the whole Drive reached the power tubes too and they clipped
// first, so the pre-amp tube hardly mattered).
// manuals() advances the Drive and Clean glides; pedal() and power() use that sample's values.
//
// Drive is a control of the plugin, not of the organ: gain at the pre-amp's grid, 0..+24 dB.
// Clean bypasses both stages and ignores Drive, crossfading (30 ms) so the switch does not click.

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
        preamp.prepare (sampleRate, oversampling, preTube);
        amp.prepare (sampleRate, oversampling, powerTube);
        reset();
    }

    // stages cleared; Drive and Clean jump to their targets
    void reset()
    {
        preamp.reset();
        amp.reset();
        cleanMix = clean ? 1.0f : 0.0f;
        drive = driveTarget;
        dIn = 1.0f + (drive - 1.0f) * (1.0f - cleanMix);
        dOut = 1.0f / std::sqrt (dIn);
    }

    void setDriveDb (float dB) noexcept { driveTarget = std::pow (10.0f, dB * 0.05f); }
    void setClean (bool on) noexcept    { clean = on; }

    // 1, 2, 4, 8 or 16 at 44.1/48 kHz (less at higher rates). Audio thread or before prepare;
    // a change crossfades in 10 ms.
    void setOversampling (int factorAt48k) noexcept
    {
        oversampling = factorAt48k;
        preamp.setOversampling (factorAt48k);
        amp.setOversampling (factorAt48k);
    }

    // The tubes (owner, 2026-12-08): index into preampTubeName() / powerTubeName(); 0 = the organ's
    // own (12AX7, 7591). Audio thread or before prepare; a change crossfades in 10 ms.
    void setPreampTube (int index) noexcept
    {
        preTube = index < 0 || index >= kNumTriodes ? 0 : index;
        preamp.setTube (preTube);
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

    inline float manuals (float x) noexcept
    {
        cleanMix += ((clean ? 1.0f : 0.0f) - cleanMix) * cSlow;
        drive += (driveTarget - drive) * cSlow;
        dIn = 1.0f + (drive - 1.0f) * (1.0f - cleanMix);
        dOut = 1.0f / std::sqrt (dIn);
        x *= dIn;
        if (cleanMix < 1.0f)
        {
            const float pre = preamp.process (x);
            x = pre + (x - pre) * cleanMix;
        }
        return x * dOut;
    }

    inline float pedal (float p) const noexcept { return p * dIn * dOut; }

    inline float power (float x) noexcept
    {
        if (cleanMix < 1.0f)
        {
            const float sat = amp.process (x);
            x = sat + (x - sat) * cleanMix;
        }
        return x;
    }

private:
    ManualPreamp preamp;
    PowerAmp amp;
    int oversampling = kDefaultAmpOversampling, preTube = 0, powerTube = 0;
    bool clean = false;
    float cSlow = 1.0f, cleanMix = 0.0f, drive = 1.0f, driveTarget = 1.0f, dIn = 1.0f, dOut = 1.0f;
};
} // namespace lowrey::tube
