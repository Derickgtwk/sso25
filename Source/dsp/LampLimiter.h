#pragma once
// LampLimiter: the H25R's optical limiter (owner, 2027-01-01).
//
// Lowrey H25R-1 service manual, Dwg. 9 ("Main Limiter", "Leslie Limiter"): a lamp across the amplifier's output, through 47 ohm, shines on a
// photocell across the amplifier's input. The louder it plays the brighter the lamp, the lower the photocell's resistance, the less goes in:
// the amplifier is held below the level where its transistors would clip. A feedback compressor, slow as lamps and photocells are.
//
// Here it stands before the pre-amps and their Drive (owner: a lot of tabs should not push the tubes into distortion, and the Drive, when it
// is moved, should not be held back). So it hears the organ as it is at Drive 0, before the expression shoe, and one gain holds the manuals,
// the pedal and the rest together, so that the balance stays.
//
// The drawing prints no times and no curve. They are estimates: a small lamp's filament follows the power in about 25 ms; a cadmium
// sulphide cell darkens fast at first and then slowly.
#include <cmath>

namespace lowrey
{
class LampLimiter
{
public:
    static constexpr float kLevel = 0.30f;             // level (RMS) at which the photocell takes half the signal away
    static constexpr double kLampTau = 0.025;          // the filament warms and cools
    static constexpr double kFastTau = 0.10, kSlowTau = 0.6;   // the cell in the dark, its two parts
    static constexpr float kSlowPart = 0.35f;

    void prepare (double sampleRate) noexcept
    {
        cLamp = coef (kLampTau, sampleRate);
        cFast = coef (kFastTau, sampleRate);
        cSlow = coef (kSlowTau, sampleRate);
        cSwitch = coef (0.02, sampleRate);
        reset();
    }
    void reset() noexcept { heat = fast = slow = 0.0f; gain = 1.0f; amount = target; }
    void setOn (bool on) noexcept { target = on ? 1.0f : 0.0f; }
    bool active() const noexcept { return target != 0.0f || amount != 0.0f; }

    // in: the whole organ before the limiter; the gain for everything that makes it up
    float next (float in) noexcept
    {
        amount += (target - amount) * cSwitch;
        if (std::fabs (target - amount) < 1.0e-5f) { amount = target; if (amount == 0.0f) { heat = fast = slow = 0.0f; gain = 1.0f; return 1.0f; } }
        const float out = in * gain;   // what the amplifier got with the gain of the sample before
        heat += (out * out * (1.0f / (kLevel * kLevel)) - heat) * cLamp;
        if (heat < 1.0e-12f) heat = 0.0f;
        const float light = heat * heat;   // a filament's light grows faster than its power
        fast = light > fast ? light : fast + (light - fast) * cFast;
        slow = light > slow ? slow + (light - slow) * cFast : slow + (light - slow) * cSlow;
        if (fast < 1.0e-12f) fast = 0.0f;
        if (slow < 1.0e-12f) slow = 0.0f;
        gain = 1.0f / (1.0f + amount * (fast * (1.0f - kSlowPart) + slow * kSlowPart));
        return gain;
    }

private:
    static float coef (double tau, double sr) noexcept { return (float) (1.0 - std::exp (-1.0 / (tau * sr))); }
    float cLamp = 1.0f, cFast = 1.0f, cSlow = 1.0f, cSwitch = 1.0f;
    float heat = 0.0f, fast = 0.0f, slow = 0.0f, gain = 1.0f, amount = 0.0f, target = 0.0f;
};
} // namespace lowrey
