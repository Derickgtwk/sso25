#pragma once
// Trombone 16' and Bass Guitar 8' of the pedals of the Lowrey H25R Theater Console (owner, 2026-12-31; service manual, Dwg. 7,
// read on the R-2's sheet, which is the sharp one). The Lincolnwood's pedals have neither.
#include <algorithm>
#include <cmath>
#include "Filters.h"

namespace lowrey
{

// Trombone: the 16', 8' and 4' collectors, 560 ohm, 1.2K and 2.2K, into Q42 (common base), whose 27K || 220K with .0047 MFD
// passes up to 1410 Hz; then 220K into the 150 filter and 820K into the 850 one.
// Bass Guitar: struck, and it dies away while the pedal is held. The pedal's switch gives a pulse of some 12 ms that charges
// .27 MFD through 4.7K; that feeds .022 MFD through 180K, which Q46 shorts for half of every cycle of the 8' tone: a ramp, as
// high as the charge that is left. A diode, 470K / 33K / .01 MFD and 220K into the 850 filter.
// The filters (packs P-3866: twin T's around a transistor, with a peak) are the network solved node by node, its poles and
// zeros below. Not printed: the resistor that tunes each one, "factory tailored" (here the peak falls on the filter's name), the
// transistors' gain (200) and the length of the pulse.
class PedalH25R
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        // s^2 at the coupling capacitors, the peak, and what is left of the network
        tune (low,  { 10.26, 0.689 }, { 163.7, 1.80 }, 191.84, 175.59, 880.7, 81.53, 0.0, 150.0, 0.02367);
        tune (high, { 7.91, 0.879 },  { 872.2, 2.615 }, 1254.8, 944.2, 987.8, 533.65, 5095.3, 850.0, 0.08609);
        cTone   = timeCoef (24.05e3 * 0.0047e-6, sr);
        cCharge = timeCoef (4.7e3 * 0.27e-6, sr);
        cDie    = timeCoef (kDie, sr);
        cRamp   = timeCoef (180.0e3 * 0.022e-6, sr);
        cGuitar = timeCoef (30.8e3 * 0.01e-6, sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto* f : { &low, &high }) for (auto& b : f->stage) b.reset();
        tone = charge = ramp = guitar = 0.0;
        last = 0.0f; pulse = 0;
    }

    void strike() noexcept { pulse = (int) (kPulse * sr); }

    bool silent() const noexcept
    {
        if (pulse > 0 || charge != 0.0 || tone != 0.0 || guitar != 0.0) return false;
        for (auto* f : { &low, &high }) for (auto& b : f->stage) if (! b.silent()) return false;
        return true;
    }

    // s16, s8, s4: the pedal dividers' tones, +-1; env: how far the pedal's keying is open
    float process (bool trombone, bool bassGuitar, float s16, float s8, float s4, float env) noexcept
    {
        const double in = trombone ? (0.571 * s16 + 0.301 * s8 + 0.173 * s4) * env : 0.0;
        tone = atRest (tone + (in - tone) * cTone);

        // the charge, whichever tab is down: the pedal's switch does not know
        if (pulse > 0) { --pulse; charge += (kSupply - charge) * cCharge; }
        else charge = atRest (charge - charge * cDie);
        // The part of this sample for which the .022 is free to charge. The crossings are taken between the samples, so the
        // edges do not fall on the sample grid (that would put a rough tone under the note).
        const bool was = last > 0.0f, is = s8 > 0.0f;
        const double cross = was == is ? 0.0 : (double) last / ((double) last - (double) s8);
        last = s8;
        const double open = was ? (is ? 1.0 : cross) : (is ? 1.0 - cross : 0.0);
        if (! was) ramp = 0.0;
        ramp += (charge - ramp) * cRamp * open;
        const double plucked = bassGuitar ? std::max (0.0, ramp - kDiode) * open * (33.0 / 503.0) * std::min (1.0f, 4.0f * env) : 0.0;
        if (! is) ramp = 0.0;
        guitar = atRest (guitar + (plucked - guitar) * cGuitar);

        return (float) (kLevel * (low.run (tone) + high.run (guitar + tone * (220.0 / 820.0))));
    }

private:
    static constexpr double kSupply = 19.3, kDiode = 0.6, kPulse = 0.012, kDie = 0.067;
    static constexpr double kLevel = 60.0;   // the Trombone about 1 dB under the Bourdon, as in the network with equal tones

    struct Peak { double f, q; };
    struct Pack
    {
        Biquad stage[3];
        double run (double x) noexcept { for (auto& b : stage) x = b.process (x); return x; }
    };

    // the gain is set where the filter's name is
    void tune (Pack& p, Peak hp, Peak peak, double p1, double p2, double z1, double z2, double z3, double at, double gain) const noexcept
    {
        static constexpr double w = 6.283185307179586;   // static: MSVC will not have it in the lambda otherwise
        const double K = w * at / std::tan (w * at * 0.5 / sr) / (2.0 * sr);   // exact at that frequency
        const double fs = K * sr;
        auto sq = [] (double f) { return w * w * f * f; };
        p.stage[0].setAnalog (1.0, 0.0, 0.0, 1.0, w * hp.f / hp.q, sq (hp.f), fs);
        if (z3 > 0.0) p.stage[1].setAnalog (0.0, 1.0 / (w * z3), 1.0, 1.0 / sq (peak.f), 1.0 / (w * peak.f * peak.q), 1.0, fs);
        else          p.stage[1].setAnalog (0.0, 0.0, 1.0, 1.0 / sq (peak.f), 1.0 / (w * peak.f * peak.q), 1.0, fs);
        p.stage[2].setAnalog (1.0 / (w * w * z1 * z2), (1.0 / z1 + 1.0 / z2) / w, 1.0,
                              1.0 / (w * w * p1 * p2), (1.0 / p1 + 1.0 / p2) / w, 1.0, fs);
        double g = 1.0;
        for (auto& b : p.stage)
        {
            const double c1 = std::cos (w * at / sr), s1 = std::sin (w * at / sr), c2 = 2 * c1 * c1 - 1, s2 = 2 * s1 * c1;
            g *= std::hypot (b.b0 + b.b1 * c1 + b.b2 * c2, b.b1 * s1 + b.b2 * s2) / std::hypot (1.0 + b.a1 * c1 + b.a2 * c2, b.a1 * s1 + b.a2 * s2);
        }
        for (double* b : { &p.stage[2].b0, &p.stage[2].b1, &p.stage[2].b2 }) *b *= gain / g;
    }

    double sr = 48000.0;
    Pack low, high;
    double tone = 0, charge = 0, ramp = 0, guitar = 0;
    double cTone = 0, cCharge = 0, cDie = 0, cRamp = 0, cGuitar = 0;
    float last = 0.0f;
    int pulse = 0;
};
} // namespace lowrey
