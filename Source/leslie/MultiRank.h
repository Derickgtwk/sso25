#pragma once
// The Leslie 102 and 103 together, Electro Music's "Multi-Rank Speaker System" (owner, 2026-12-30), from its owner's manual
// (installation, service and both schematics). Two cabinets the organ plugs into, not a unit built into a Lowrey.
//
// What the manual says:
//  - the 102 plays the Tibia (the flutes): a 6x9" speaker turning in its own drum with the tremolo on, the same speaker
//    standing still at the centre with it off; a still 15" plays the pedal;
//  - the 103 plays the Main (the rest of the organ), six more of the same 6x9": two that stand still, two back to back in the lower drum,
//    which always turns fast, two back to back in the upper drum, which has a slow and a fast motor. What sounds:
//        celeste off, tremolo off: the still pair            celeste on, tremolo off: the still pair and the upper drum, slow
//        celeste off, tremolo on:  the lower drum            celeste on, tremolo on:  both drums, fast
//  - the celeste is the upper drum's sound going through two Space Generators first. "The volume controls balance the channels";
//  - "adjust the belt so that full speed is attained in about 15 seconds": three time constants of 5 s for the upper drum. The
//    others never stop: relays switch their sound, so the tremolo itself starts at once.
//
// The Space Generator (013201, V1 to V4, C15 to C29). A 12AU7 splits the signal into two opposite ones, P and -P. Each of four RC
// branches takes them both:
//        P -- 1M || Cp --+-- 166K + Cs -- -P          Cs 600p, Cp 100p, Cg 200p (tap A) or
//                        +-- 500K || Cg -- ground      Cs 2700p, Cp 450p, Cg 900p (tap B); the other two are -A and -B
// Solved below: each is an all-pass of gain 1/3, and B stays about 90 degrees from A (within 5 from 200 Hz to 3 kHz; 65 at 80 Hz
// and 78 at 5 kHz). A capacitor C29 with four fixed plates, A, B, -A, -B round the circle, and one that turns picks them up one
// after the other: A cos t - B sin t, the signal with all its frequencies moved by the turns per second (outside that band a
// little of the opposite side is left, as in the unit). It is not a vibrato: the beat against the straight sound never swings back.
//
// Not in the manual, so estimated:
//  - how fast the capacitors turn: a belt from the lower drum's shaft drives both, on pulleys of two sizes. Read off the parts
//    drawing (16 to 18 and 26), which may not be to scale: 0.89 and 0.62 turns for each of the drum's. The drive pulley is eccentric
//    ("continuously, and in a random pattern"): +-20% once per turn of the drum;
//  - which way they turn (here the sound goes sharp, as celeste ranks are tuned) and the moving plate's shape (here a sine);
//  - the 6x9" cone, a character as in the 14L-2S; the 15" cone; the drums, the 14L-2S's; where the microphones stand.
//
// Left out: the C and C# halves of an "isomonic" organ (a Lowrey has one Main, and "supplies the same signal into both
// channels"), the 102's own Space Generator (for the pedal and the piano, which come here mixed with the manuals), and the
// amplifiers (the sound comes from the organ's own, with their Drive).

#include "Rotosonic.h"

namespace lowrey::leslie
{
class SpaceGenerator
{
public:
    void prepare (double sampleRate)
    {
        tap (a, 600.0e-12, 100.0e-12, 200.0e-12, sampleRate);
        tap (b, 2700.0e-12, 450.0e-12, 900.0e-12, sampleRate);
        reset();
    }
    void reset() noexcept { a.reset(); b.reset(); }
    // 'turn': where the capacitor is, rad; 'heard': its speakers play
    float process (float x, double turn, bool heard) noexcept
    {
        const float p = a.process (x), q = b.process (x);
        if (! heard) return 0.0f;
        double sine, cosine;
        sineCosine (turn, sine, cosine);
        return p * (float) cosine - q * (float) sine;
    }

private:
    // (yp - ys) / (ys + yp + yg), times 3: yp = 1/Rp + s Cp, ys = s Cs / (1 + s Rs Cs), yg = 1/Rg + s Cg
    static void tap (Biquad& f, double Cs, double Cp, double Cg, double sr)
    {
        constexpr double Rs = 166.0e3, Rp = 1.0e6, Rg = 500.0e3;
        const double t = Rs * Cs, g = 1.0 / Rp + 1.0 / Rg, c = Cp + Cg;
        f.setAnalog (3.0 / Rp, 3.0 * (Cp + t / Rp - Cs), 3.0 * Cp * t, g, c + g * t + Cs, c * t, 800.0, sr);
    }
    Biquad a, b;
};

class MultiRank
{
public:
    static constexpr double kRunTau     = 5.0;           // s, the upper drum's
    static constexpr double kFast102    = 6.05, kFast103 = 5.9;   // turns/s: the plugin's fast; no two belts are alike
    static constexpr double kRatio[2]   = { 16.0 / 18.0, 16.0 / 26.0 };   // turns of each capacitor for one of the lower drum
    static constexpr double kEccentric  = 0.20;
    static constexpr double kMicAngle   = 0.6109;        // rad: 35 degrees to each side, in front of the two cabinets
    static constexpr double kConeHz = 105.0, kLowHz = 95.0;       // the 6x9" on its cabinet's air; the 15" under it

    // 'like': a drum already made for this sample rate and these ways out, whose tables these share
    void prepare (double sr, const Rotosonic& like, double micDistance, double nearest, const std::vector<Rotosonic::Way>& ways, double still)
    {
        drums[0] = like;
        drums[0].prepare (sr, micDistance, nearest, ways, kMicAngle);
        for (int i = 1; i < kNumDrums; ++i) drums[i] = drums[0];
        drums[Lower].setTwin (true);
        for (auto& g : generators) g.prepare (sr);
        for (auto& c : cones)
        {
            c[0].set (Biquad::HP, kConeHz, 1.0, 0.0, sr);      // as the 14L-2S's cone (LeslieSpeakers.h)
            c[1].set (Biquad::Peak, 2800.0, 1.0, 2.0, sr);
            c[2].set (Biquad::LP, 7500.0, 0.8, 0.0, sr);
        }
        low[0].set (Biquad::LP, kLowHz, 0.7071, 0.0, sr);
        low[1].set (Biquad::HP, 40.0, 0.8, 0.0, sr);
        cRelay = tauCoef (0.012, sr);
        rate = sr;
        size = 1;
        while (size < (int) (still * sr) + 8) size <<= 1;
        line.assign ((size_t) size, 0.0f);
        delay = (int) std::lround (still * sr);
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : drums) d.reset();
        for (auto& g : generators) g.reset();
        for (auto& c : cones) for (auto& f : c) f.reset();
        for (auto& f : low) f.reset();
        std::fill (line.begin(), line.end(), 0.0f);
        pos = 0; tibia = 0.0; lower = 1.0; turn[0] = 0.0; turn[1] = 2.0;
        fresh = true;
    }

    // One sample. 'x102' and 'x103': what each cabinet is given; 'apart': 1 if they are two sounds, 0 if the same one; 'angle': the upper drum's, 'perSample' its speed; 'drift': how far
    // the motors are off their speed at this moment
    void process (float x102, float x103, float apart, bool tremolo, bool celeste, double angle, double perSample, double drift, float* out) noexcept
    {
        const float on[4] = { tremolo ? 1.0f : 0.0f, tremolo ? 1.0f : 0.0f, celeste ? 1.0f : 0.0f, tremolo ? 0.0f : 1.0f };   // 102's drum, lower, upper, still
        for (int i = 0; i < 4; ++i)
        {
            relay[i] = fresh ? on[i] : relay[i] + (on[i] - relay[i]) * cRelay;
            if (std::abs (on[i] - relay[i]) < 1.0e-5f) relay[i] = on[i];
        }
        fresh = false;

        const double stepLower = 2.0 * kPi * kFast103 * (1.0 + drift) / rate;
        advance (tibia, 2.0 * kPi * kFast102 * (1.0 - 0.7 * drift) / rate);
        double wheel, across;
        sineCosine (lower, wheel, across);
        const double belt = stepLower * (1.0 + kEccentric * wheel);
        advance (lower, stepLower);

        float flutes = x102, rest = x103;
        for (auto& f : cones[0]) flutes = f.process (flutes);
        for (auto& f : cones[1]) rest = f.process (rest);
        const float bass = low[1].process (low[0].process (x102));

        // fed the same, the two cabinets' straight sounds together are as loud as one: halves for the still speakers, which add up,
        // and half the power for the drums, which don't. The celeste keeps its level, or it would drown
        const float same = 0.5f + 0.5f * apart, turning = 0.70710678f + 0.29289322f * apart;

        out[0] = out[1] = 0.0f;
        play (drums[Tibia], flutes, relay[0] * kTibiaGain * turning, tibia, 2.0 * kPi * kFast102 / rate, out);
        play (drums[Lower], rest, relay[1] * kLowerGain * turning, lower, stepLower, out);
        for (int g = 0; g < 2; ++g)
        {
            advance (turn[g], belt * kRatio[g]);
            // the speakers are back to back: the second one's drum is half a turn on
            const float moved = generators[g].process (rest, turn[g], relay[2] != 0.0f);
            play (drums[Upper + g], moved, relay[2] * kUpperGain, angle + g * kPi, perSample, out);
        }
        line[(size_t) pos] = bass * kBassGain + (flutes + rest) * same * kStillGain * relay[3];
        const float still = line[(size_t) ((pos - delay) & (size - 1))];
        out[0] += still; out[1] += still;
        pos = (pos + 1) & (size - 1);
    }

private:
    enum { Tibia, Lower, Upper, kNumDrums = Upper + 2 };
    static constexpr double kPi = 3.14159265358979323846;
    // The channels' volume controls: on organ-like noise every channel plays as loud as the still speakers, and all of it with the
    // celeste on as loud as the built-in units. The two drums' pairs add up in front, hence less. The 15" is wired the other way
    // round, so that it adds to the cones where they meet
    static constexpr float kAll = 0.62f;
    static constexpr float kTibiaGain = 0.89f * kAll, kLowerGain = 0.655f * kAll, kUpperGain = 0.655f * kAll, kStillGain = kAll, kBassGain = -0.8f * kAll;

    static void advance (double& angle, double by) noexcept { angle += by; if (angle >= 2.0 * kPi) angle -= 2.0 * kPi; }
    static void play (Rotosonic& d, float x, float gain, double angle, double perSample, float* out) noexcept
    {
        d.push (x * gain);
        if (gain == 0.0f) { d.rest(); return; }   // its relay is open
        float o[2];
        d.process (angle, perSample, o);
        out[0] += o[0]; out[1] += o[1];
    }

    Rotosonic drums[kNumDrums];
    SpaceGenerator generators[2];
    Biquad cones[2][3], low[2];
    std::vector<float> line;   // the speakers that stand still, as late as the drums' nearest pass
    double rate = 48000.0, tibia = 0.0, lower = 0.0, turn[2] {};
    float relay[4] {}, cRelay = 1.0f;
    int size = 1, pos = 0, delay = 0;
    bool fresh = true;
};
} // namespace lowrey::leslie
