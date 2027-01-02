#pragma once
// The Chiff of the Lowrey H25R Theater Console (service manual, Dwg. 1, 2, 5 and 8; not on the Festival; owner, 2026-12-30):
// the puff at the start of a pipe's note, on the upper manual only.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Filters.h"
#include "ToneGenerator.h"

namespace lowrey
{

// Every key from the second F up (F2..C6, Lowrey's names: 44 keys) has a keyer of its own. Its tone is two octaves and a fifth over the
// key: the Chiff Chart gives the fifth, and the filters of its six key groups the octave.
//  - The key puts the +22 V of the keying line through 10K on .22 MFD (68K across it). From there .1 MFD and 68K lead to the
//    keyer's node, which has .05 MFD and 68K to ground, and which the tone reaches through 22K and .02 MFD. The two series
//    capacitors let only the change through: a pulse that peaks some 7 ms after the key and has gone 20 to 30 ms later.
//  - A diode passes the part of (pulse + tone) that rises above a bias. The drawing prints +6 V there, which this pulse of
//    about 5 V would never reach, so something in the print is wrong: 2 V is assumed.
//  - The groups go to the Tibias' high filters: 1200, 1700, 2400, 3400 and the doubler coils 4800 and 6800.
//  - The keying line is the one the Repeat pulses, so with a repeat on the chiff comes back at every strike.
// Not printed: the level (chosen by the owner by ear out of three, kLevel) and the coils' Q. The limits of the key groups are
// blurred in the only drawing: partly read, partly put where the other Tibias' groups change.
// With the Lincolnwood's generator the tones end at E7 and the coils are 3400 and 4800, so it folds back sooner.
class Chiff
{
public:
    static constexpr int kFirstKey = 17;          // F2 (Lowrey)
    static constexpr int kKeys = 61 - kFirstKey;
    static constexpr int kInterval = 31;          // two octaves and a fifth
    static constexpr int kGroups = 6;

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        h = 1.0 / sr;
        wakeLen = (int) std::lround (kAwake * sr);
        cLevel = tauCoef (0.004, sr);
        setModel (model);
        reset();
    }

    void reset() noexcept
    {
        for (auto& k : keys) k = {};
        level = 0.0f;
        lo = kKeys; hi = 0;
        resetFilters();
    }

    // whose tone generator: the tones there are, and the filters
    void setModel (int generator) noexcept
    {
        model = generator;
        static constexpr double kHz[kNumGenerators][kGroups] = { { 1200, 1700, 2400, 3400, 4800, 0 }, { 1200, 1700, 2400, 3400, 4800, 6800 }, { 1200, 1700, 2400, 3400, 4800, 6800 } };
        const int firstCoil = generator == GenMX1 ? kGroups : generator == GenH25R ? 4 : 3;   // the MX-1 has no Chiff: the H25R's keys on its tones, without coils
        for (int g = 0; g < kGroups; ++g)
        {
            const double hz = kHz[generator][g];
            coil[g] = g >= firstCoil && hz > 0.0;
            if (coil[g])
            {
                analog (low[g], hz * 0.84, 5.0, false);     // two tuned stages: the octave above the tone, not the tone
                analog (high[g], hz, 2.5, true);
            }
            else if (hz > 0.0) lp[g].set (hz, 0.5, sr);      // the flutes' filter
        }
        for (int k = 0; k < kKeys; ++k)
        {
            int t = kFirstKey + k + kInterval, g;
            if (generator != GenLincolnwood)
            {
                const int key = kFirstKey + k;
                g = key <= 23 ? 0 : key <= 29 ? 1 : key <= 35 ? 2 : key <= 41 ? 3 : key <= 47 ? 4 : 5;
                while (t >= tonesOf (generator)) t -= 12;
            }
            else
            {
                const bool folded = t >= kNumTones;
                while (t >= kNumTones) t -= 12;
                g = folded ? (t - kFirstMasterTone < 6 ? 3 : 4) : t < 55 ? 0 : t < 60 ? 1 : 2;
            }
            tone[k] = (unsigned char) t;
            group[k] = (unsigned char) g;
        }
        resetFilters();
    }

    // Before a block: the keys as they are, whether a repeat pulses their line, and the tones that will be read.
    void prepareBlock (bool tabOn, const bool* held, bool repeating, uint64_t* need) noexcept
    {
        target = tabOn ? kLevel : 0.0f;
        lo = kKeys; hi = 0;
        if (! tabOn && level == 0.0f)
        {
            if (! idle) reset();
            idle = true;
            // a key already down when the tab comes on has had its puff
            for (int k = 0; k < kKeys; ++k) keys[k].down = held[kFirstKey + k];
            return;
        }
        idle = false;
        for (int k = 0; k < kKeys; ++k)
        {
            Key& s = keys[k];
            const bool down = held[kFirstKey + k];
            if (down != s.down) { s.down = down; s.awake = wakeLen; }
            else if (down && repeating) s.awake = wakeLen;
            if (s.awake <= 0) continue;
            lo = std::min (lo, k); hi = k + 1;
            need[tone[k] >> 6] |= (uint64_t) 1 << (tone[k] & 63);
        }
        // no key awake: the last puff ended a quarter of a second ago, so the filters rest as well
        if (hi == 0 && filtersRun) resetFilters();
        filtersRun = hi != 0;
    }

    bool active() const noexcept { return ! idle; }

    // line: each key group's keying voltage relative to +22 V (the Repeat's two busses), nullptr: steady
    float process (const float* sq, const float* line, const unsigned char* lineOfKey) noexcept
    {
        level += (target - level) * cLevel;
        if (std::fabs (level - target) < 1.0e-6f) level = target;
        if (! filtersRun) return 0.0f;
        double sum[kGroups] {};
        for (int k = lo; k < hi; ++k)
        {
            Key& s = keys[k];
            if (s.awake <= 0) continue;
            const double volts = 22.0 * (line != nullptr ? (double) line[lineOfKey[kFirstKey + k]] : 1.0);
            const double in = s.down ? (volts - s.v1) / 10.0e3 : 0.0;
            const double through = (s.v1 - s.vc - s.vx) / 68.0e3;
            const double fromTone = (5.0 * (double) sq[tone[k]] - s.vt - s.vx) / 22.0e3;
            s.v1 += h * (in - s.v1 / 68.0e3 - through) / 0.22e-6;
            s.vc += h * through / 0.1e-6;
            s.vt += h * fromTone / 0.02e-6;
            s.vx += h * (through + fromTone - s.vx / 68.0e3) / 0.05e-6;
            if (s.vx > kBias) sum[group[k]] += s.vx - kBias;
            if (--s.awake == 0 && ! s.down) s.v1 = s.vc = s.vt = s.vx = 0.0;   // run down long ago
        }
        float out = 0.0f;
        for (int g = 0; g < kGroups; ++g)
        {
            // the coupling capacitor: what the diode passes has a mean, the filters get only its movement
            dc[g] = atRest (dc[g] + (sum[g] - dc[g]) * cDc());
            const double x = sum[g] - dc[g];
            if (coil[g]) out += (float) (kCoilGain * high[g].process (low[g].process (x)));
            else         out += lp[g].lp ((float) x);
        }
        return out * level;
    }

private:
    struct Key { double v1 = 0.0, vc = 0.0, vx = 0.0, vt = 0.0; bool down = false; int awake = 0; };

    double cDc() const noexcept { return kDcHz * 6.283185307179586 * h; }
    void resetFilters() noexcept
    {
        for (int g = 0; g < kGroups; ++g) { lp[g].reset(); low[g].reset(); high[g].reset(); dc[g] = 0.0; }
    }
    void analog (Biquad& f, double hz, double q, bool highPass) noexcept   // 2-pole, tuned exactly at hz
    {
        const double w = 2.0 * sr * std::tan (3.141592653589793 * std::min (hz, 0.45 * sr) / sr), w2 = w * w;
        f.setAnalog (highPass ? 1.0 : 0.0, 0.0, highPass ? 0.0 : w2, 1.0, w / q, w2, sr);
    }

    static constexpr double kBias = 2.0;          // V, see above
    static constexpr double kAwake = 0.3;         // s: ten times the pulse; after it a key's circuit rests
    static constexpr double kDcHz = 153.0;
    static constexpr double kCoilGain = 0.55;
    static constexpr float  kLevel = 0.083f;

    double sr = 48000.0, h = 1.0 / 48000.0;
    int wakeLen = 14400, model = GenLincolnwood, lo = kKeys, hi = 0;
    bool idle = true, filtersRun = false;
    float level = 0.0f, target = 0.0f, cLevel = 0.005f;
    Key keys[kKeys];
    unsigned char tone[kKeys] {}, group[kKeys] {};
    bool coil[kGroups] {};
    SVF lp[kGroups];
    Biquad low[kGroups], high[kGroups];
    double dc[kGroups] {};
};
} // namespace lowrey
