#pragma once
// Percussion of the Lowrey GAK25H (service manual Dwg. 5 and its circuit description; not on the Festival).
#include <algorithm>
#include <cmath>
#include "Filters.h"

namespace lowrey
{

// The Percussion takes the organ's two channels, the flutes (Tibia) and the reeds and strings, or only one
// of them (the GAK has one modulator and a tab for which of the two goes through it; both is the plugin's
// default, owner, 2026-12-23), out of its way to the channel's pre-amp (Q50 / Q51) and sends it through two paths that meet again there:
//  - Q53 PERCUSSION MODULATOR and Q54: .047 MFD into about 2.5K, so only what lies above a few hundred
//    Hz. Q53's gain is set by the FET Q59 in its emitter: full at the strike, nothing once it has died.
//  - Q52 BASS BYPASS: 68K into a stage with 500 pF from collector to base, a low-pass near 150 Hz that
//    sounds as long as the key is held (without it "voices percuss completely", troubleshooting chart).
//    One inverting stage against the modulator's two: the bass comes back with its sign turned.
// A channel left out goes straight on.
//
// The strike: any key pressed pulls a pulse across the 10 ohm resistor of the keying supply; Q55/Q56
// detect it and fire Q57/Q58, whose pulse lasts 0.69 x 100K x .12 = 8.3 ms and charges .47 MFD (Short;
// Long adds 1.4 MFD) through D34. After it the capacitor falls quickly through D35 and 47K to about
// 2.4 V, then slowly through 1.5M + 2.2M: 1.74 s (Short) or 6.9 s (Long). The FET sees 2.2/3.7 of that
// voltage and closes when it reaches a level set by VR6. The manual asks for 2.5 to 3 s with VR6:
// 2.75 s for Long here, which makes Short 0.7 s, from the capacitors.
// All notes share the one modulator, so a new key strikes again whatever is being held.
//
// The repeat turns Q57/Q58 from a one-shot into a free running multivibrator, and a key restarts it.
// Its speed is the REPEAT SPEED lever's here, shared with the Marimba Repeat (owner, 2026-12-23).
//
// The two paths' responses were computed from the drawing, relative to the straight way into the
// pre-amp, and fitted with one 2-pole section each (within about 1 dB from 45 Hz to 10 kHz). Not
// printed, so assumed: the FET (2 V of pinch-off, 200 ohm fully open) and the filters' output impedance (10K).
class Percussion
{
public:
    enum Family { Flutes = 0, Reeds = 1 };
    enum Voices { All = 0, OnlyFlutes = 1, OnlyReeds = 2 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        cMix = (float) (1.0 - std::exp (-1.0 / (0.004 * sr)));
        pulseLen = std::max (1, (int) std::lround (kPulse * sr));
        for (int f = 0; f < 2; ++f)
        {
            bass[f].set (kBassHz, kBassQ, sr);
            body[f].set (kBodyHz, kBodyQ, sr);
        }
        setLength (isLong);
        reset();
    }

    void reset()
    {
        volt = 0.0f; pulseLeft = 0; time = 0.0; sinceTick = 1.0e9; running = false;
        for (int f = 0; f < 2; ++f) { mix[f] = 0.0f; bass[f].reset(); body[f].reset(); }
    }

    // mode: 0 Off, 1 Short, 2 Long. period: seconds between two strikes of the repeat. synced: the
    // DAW places the repeat's clock (see sync), so a key strikes at once but leaves the clock alone.
    void set (int mode, Voices voices, bool repeatOn, double period, bool synced)
    {
        on = mode > 0;
        if (on && isLong != (mode > 1)) setLength (mode > 1);
        target = voices;
        repeat = on && repeatOn;
        repeatPeriod = std::max (2.0 * kPulse, period);
        locked = synced;
        if (! repeat) running = false;
    }

    // a key went down
    void strike() noexcept
    {
        if (! on) return;
        pulseLeft = pulseLen;
        if (! locked) { time = 0.0; sinceTick = 0.0; running = repeat; }
    }

    // the repeat's place in its period (0 .. 1), from the DAW's position, once per block
    void sync (double phase) noexcept
    {
        if (! repeat || ! (phase >= 0.0 && phase < 1.0)) return;
        const double t = phase * repeatPeriod;
        if (running && time - t > 0.5 * repeatPeriod) tick();   // the DAW is already past the beat
        time = t;
        running = true;
    }

    // False: the signal goes by untouched and process() need not run.
    bool active() const noexcept { return on || mix[0] != 0.0f || mix[1] != 0.0f; }

    // One sample of the upper manual: its flutes and the rest, replaced by what reaches the pre-amps.
    void process (float& flutes, float& reeds) noexcept
    {
        clock();
        const float open = envelope();
        channel (Flutes, flutes, open);
        channel (Reeds, reeds, open);
    }

    // The modulator's gain now, relative to fully open (0 .. 1).
    float level() const noexcept
    {
        const float g = std::clamp ((kGateShare * volt - kGateShut) / kPinchOff, 0.0f, 1.0f);
        return g * (1.0f + kFetRatio) / (1.0f + kFetRatio * g);   // the FET in series with Q53's own emitter resistance
    }

    static constexpr double kPulse = 0.0083;   // Q57/Q58: 0.69 x 100K x .12

private:
    struct HighPass : SVF
    {
        void set (double fc, double q, double sampleRate) { SVF::set (fc, q, sampleRate); k = (float) (1.0 / q); }
        float hp (float x) noexcept
        {
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return x - k * v1 - v2;
        }
        float k = 1.0f;
    };

    void setLength (bool nowLong)
    {
        isLong = nowLong;
        const double cap = isLong ? 1.87e-6 : 0.47e-6;
        cCharge = (float) (1.0 - std::exp (-1.0 / (kChargeOhms * cap * sr)));
        cFast   = (float) (1.0 - std::exp (-1.0 / (47.0e3 * cap * sr)));
        cSlow   = (float) std::exp (-1.0 / (3.7e6 * cap * sr));
    }

    void tick() noexcept
    {
        // the DAW's clock may pull ours back over a beat it has just struck: not twice
        if (sinceTick > 0.5 * repeatPeriod) { pulseLeft = pulseLen; sinceTick = 0.0; }
    }

    void clock() noexcept
    {
        const double dt = 1.0 / sr;
        sinceTick += dt;
        if (! repeat) return;
        if (! running) { running = true; time = 0.0; tick(); }   // the repeat goes on: it strikes at once
        time += dt;
        if (time >= repeatPeriod)
        {
            time -= repeatPeriod;
            if (time >= repeatPeriod) time = 0.0;   // the speed went to a shorter period
            tick();
        }
    }

    float envelope() noexcept
    {
        if (pulseLeft > 0) { --pulseLeft; volt += (kChargeVolts - volt) * cCharge; }
        else if (volt != 0.0f)
        {
            if (volt > kKneeVolts) volt -= (volt - kKneeVolts) * cFast;
            volt *= cSlow;
            if (volt < 1.0e-3f) volt = 0.0f;
        }
        return level();
    }

    void channel (Family f, float& x, float open) noexcept
    {
        const float want = on && (target == All || target == (f == Flutes ? OnlyFlutes : OnlyReeds)) ? 1.0f : 0.0f;
        if (mix[f] != want)
        {
            mix[f] += (want - mix[f]) * cMix;
            if (std::fabs (want - mix[f]) < 1.0e-5f) mix[f] = want;
        }
        if (mix[f] == 0.0f)
        {
            if (want == 0.0f) { bass[f].reset(); body[f].reset(); }
            return;
        }
        const float wet = kBodyGain * open * body[f].hp (x) - kBassGain * bass[f].lp (x);
        x += (wet - x) * mix[f];
        flush (bass[f]); flush (body[f]);
    }

    static void flush (SVF& s) noexcept
    {
        if (std::fabs (s.ic1) + std::fabs (s.ic2) < 1.0e-12f) s.reset();
    }

    static constexpr double kBassHz = 247.8, kBassQ = 0.408;   // Q52's path, fitted
    static constexpr float  kBassGain = 1.519f;
    static constexpr double kBodyHz = 367.1, kBodyQ = 0.527;   // Q53/Q54's path, fully open, fitted
    static constexpr float  kBodyGain = 1.654f;
    static constexpr float  kFetRatio = 1.145f;                // Q53's emitter resistance over the open FET, fitted
    static constexpr double kChargeOhms = 1750.0;              // 1.2K + the supply's 1K || 1.2K
    static constexpr float  kChargeVolts = 9.7f;               // the multivibrator's supply under load, less D34
    static constexpr float  kKneeVolts = 2.4f;                 // 21 V x 470 / 5170, plus D35
    static constexpr float  kGateShare = 2.2f / 3.7f;
    static constexpr float  kGateShut = 1.022f;                // VR6: Long lasts 2.75 s
    static constexpr float  kPinchOff = 2.0f;

    double sr = 48000.0, time = 0.0, repeatPeriod = 1.0 / 6.0, sinceTick = 1.0e9;
    float cMix = 0, cCharge = 0, cFast = 0, cSlow = 0;
    float volt = 0.0f;                   // the .47 (+ 1.4) MFD capacitor
    float mix[2] { 0.0f, 0.0f };         // each channel: straight on (0) or through the percussion (1)
    int pulseLen = 1, pulseLeft = 0;
    Voices target = All;
    bool on = false, isLong = false, repeat = false, locked = false, running = false;
    SVF bass[2];
    HighPass body[2];
};

} // namespace lowrey
