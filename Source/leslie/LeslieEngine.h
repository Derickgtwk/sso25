#pragma once
// The Festival's built-in Leslie: a separate engine after the organ (owner, 2026-12-05: the Leslie
// and the speaker simulation are their own motor, switched on or off, apart from the organ's
// structure). It reads the organ's mono output and writes left/right; it uses nothing of the
// organ's DSP (Source/dsp) and the organ uses nothing of it. Switched off (LESLIE EXTERNAL) both
// channels are the organ's output, bit for bit.
//
// What the manuals say (service manual pp. 320-324, Dwg. 7/7A/7B; owner's manual p. 3):
//  - the Leslie amplifier feeds a stationary speaker and a rotating midrange driver through a
//    crossover. The Festival manual mostly says 12" stationary + 10" Leslie; the Heritage (DSO)
//    Dwg. 7B, its text and the Festival manual once say 10" stationary + 8" Leslie, and the units
//    the owner has seen carry an 8" Jensen C8R: 10" + 8" here. The Leslie 10L-2S: the 8" stays
//    still and fires into a belt-driven rotor (curved baffle). No horn, no bass rotor: in use it
//    behaves like a Leslie 16.
//    Since 2026-12-28 this one is called by its own name, 10L-2S, and the owner's photos of the labels add the two
//    Lincolnwoods' units: the SSO-25's 17L-2S, the same kind of rotor with a 10" speaker and a 12" that stays still, and the
//    TSO-25's 14L-2S, whose speaker turns inside its drum (Rotosonic.h). Since 2026-12-30 the 17L-2S and the 10L-2S with its
//    own speaker (Jensen ideal) play in a drum computed from its shape (FoamRotor.h); the drum "chosen by ear" below is what
//    the 10L-2S's other cones keep.
//  - two AC motors: the slow one (chorus) and the fast one (tremolo). LESLIE TREM picks the fast.
//    The plugin's LESLIE TREM rocker has a third position in the middle, STOP (owner, 2026-12-11):
//    both motors off. The drum coasts down as it does from fast to slow and comes to rest with its
//    window facing the grille (see Speed::Stop below).
//  - LESLIE INT./EXT. sends the Leslie signal to the socket of an external Leslie cabinet instead
//    of the built-in speakers. Here External means: the organ's output without this engine.
//
// The loudspeakers' curves: LeslieSpeakers.h. This file: the rotor, the console around it and the
// microphones.
//
// Rotor speeds and run-up: no data was found for the Festival's own unit (Leslie "tremolo unit"
// 10L-2S, Jensen speaker, two motors: only sale listings). Taken from the Leslie 16 / Fender
// Vibratone (one speaker into a Styrofoam drum with a chute): chorale about 40 rpm, tremolo about
// 340 rpm, 6-8 s to wind down (nmia.com/~vrbass/vibratone); slow -> fast in about 1.5 s (owner).
// After trying the plugin the owner raised the fast speed to 6 Hz (360 rpm) and the slow one in
// proportion (about 42 rpm).
//
// Chosen by ear, not in the manuals:
//  - the drum: radius 16 cm; the microphones 75 cm from its axis, in the near field: the level and
//    the Doppler follow the true distance to the window (as in setBfree's whirl, after Smith et al.,
//    "Doppler simulation and the Leslie", DAFx-02), so each pass by the grille is a short, sharp
//    swell and the trip round the back a long, soft dip; on top the beam is -1.9 dB and dark
//    (6 kHz -> 1.2 kHz) facing away. Depth: -18 dB hid the Doppler; after trying the plugin the
//    owner asked for less level tremolo again, so the microphones moved out and the beam widened.
//  - the console: the rotor sits in a wooden box with one way out, the slotted grille on the side
//    panel (owner, photo). Besides the direct sound the grille passes the rotor's sound off four
//    walls (image sources). Each comes from another direction, so each has its own Doppler and its
//    own swell at another moment of the turn, longer and darker the farther it travels: together
//    they make the moving comb/chorus that a single path lacks (owner: "sem vida").
//  - the motors are not perfect: the drum runs a little faster on one side of the turn than the
//    other (imbalance, +-1.5% once per turn) and its speed drifts (+-1.2%, a few times a second),
//    so no two turns are the same.
//  - the microphones: both at the grille, 10 degrees either side of its axis (owner: the console
//    has one place to mic it from), so the stereo is narrow.

#include "LeslieSpeakers.h"
#include "Rotosonic.h"
#include "MultiRank.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace lowrey::leslie
{
class LeslieEngine
{
public:
    static constexpr double kSlowHz      = 40.0 / 60.0 * 360.0 / 340.0;   // about 42 rpm
    static constexpr double kFastHz      = 6.0;   // 360 rpm (owner, after trying the plugin)
    static constexpr double kRunUpTau    = 0.5;    // s: slow -> fast settles in about 1.5 s
    static constexpr double kRunDownTau  = 2.5;    // s: fast -> slow coasts 6-8 s
    // The 17L-2S's label: a well set belt brings the rotor "up to full speed in about 5 seconds" (three time constants). It
    // gives no time to slow down: the 10L-2S's
    static constexpr double kRunUpTau17  = 5.0 / 3.0;
    static constexpr double kRadius      = 0.16;   // m, axis to the drum's window
    static constexpr double kMicDist     = 0.75;   // m, rotor axis to the microphones, about 45 cm out from the grille
    static constexpr double kBaseDelay   = 0.0010; // s, latency of the nearest approach (keeps the reads safe)
    static constexpr float  kAmFloor     = 0.80f;  // beam facing away: -1.9 dB (the distance adds the rest)
    static constexpr double kNearHz      = 6000.0; // beam at its brightest facing the microphone (the drum caps it)
    static constexpr double kFarHz       = 1200.0; // dark facing away
    static constexpr double kMicAngle    = 0.1745; // rad, the two microphones 10 degrees off axis
    static constexpr double kWobble      = 0.015;  // drum imbalance, once per turn
    static constexpr double kDrift       = 0.012;  // motor speed drift
    static constexpr float  kMakeup      = 1.02f;  // rotor band level matched to the dry band
    // STOP: the drum coasts (kRunDownTau) until it turns no faster than the slow motor, then runs out
    // its last turn at an even deceleration that ends with the window facing the grille (angle 0,
    // the brightest and fullest place: a stopped Leslie is wanted for its plain, open sound, and a
    // drum stopping at random would give each stop another tone). It always turns at least
    // kParkMinTurn more, so the last stretch is never abrupt: from the slow speed it rests within
    // 0.7-3.5 s; from fast about 5 s more of coasting first, 6-9 s in all, like the real wind-down.
    static constexpr double kParkMinTurn = 0.25;   // of a turn
    // The Main amplifier's stationary speakers against the Leslie (owner, 2026-12-21: with the rotor
    // stopped the two summed into a comb). The microphones hear the rotor's window kBaseDelay late
    // (plus its speaker's own response), the stationary pair at once: 1.15 ms apart, a comb with its
    // first notch near 430 Hz. The pair is delayed by the lag that best lines it up with the stopped
    // Leslie (window at the grille), measured per rotor speaker as the peak of the two responses'
    // cross-correlation over 150 Hz - 6 kHz at 48 kHz (the same within 0.01 ms at 44.1 and 96 kHz).
    // Indexed by Speakers::Voicing.
    static constexpr double kStatAlign[Speakers::kNumVoicings] = {
        0.0009510,   // Festival ("Jensen legacy")
        0.0009042,   // Lucy
        0.0010257,   // Jensen ideal
        0.0009646,   // Celestion Eight 15
        0.0009906,   // Radio/PA 50s
        0.0009188,   // JBL LE8T
        0.0009354,   // Altec 403A
        0.0008937,   // 14L-2S
        0.0010540,   // 17L-2S
        0.0008937,   // 102/103: the 14L-2S's drum
    };

    enum Speed { Slow = 0, Fast = 1, Stop = 2 };   // the LESLIE TREM parameter's values

    // the paths out of the grille: direction from the rotor (0 = the grille), extra travel, level,
    // what the wall leaves of the treble
    struct Path { double dir, extra; float gain; double wallHz; };
    static constexpr int kNumPaths = 5;
    static constexpr Path kPaths[kNumPaths] = {
        { 0.0,    0.0,     1.00f, 20000.0 },   // straight out of the grille
        { 3.1416, 0.0013,  0.20f,  4500.0 },   // back wall
        { 1.5708, 0.0007,  0.25f,  6000.0 },   // front panel
        { -1.5708, 0.0018, 0.18f,  3500.0 },   // the inner partition
        { 2.5,    0.0029,  0.15f,  2500.0 },   // floor and top, two bounces
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        double maxExtra = 0.0;
        for (auto& p : kPaths) maxExtra = std::fmax (maxExtra, p.extra);
        double maxAlign = 0.0;
        for (double a : kStatAlign) maxAlign = std::fmax (maxAlign, a);
        const double maxDelay = std::fmax (kBaseDelay + maxExtra + 2.0 * kRadius / kSoundSpeed, maxAlign) + 0.001;
        size = 1;
        while (size < (int) std::ceil (maxDelay * sr) + 8) size <<= 1;
        rotorLine.assign ((size_t) size, 0.0f);
        wooferLine.assign ((size_t) size, 0.0f);
        statLine.assign ((size_t) size, 0.0f);
        speakers.prepare (sr);
        stationary.prepare (sr);
        for (int c = 0; c < 2; ++c) { chorusLine[c].assign ((size_t) size, 0.0f); chorus[c].prepare (sr); }
        std::vector<Rotosonic::Way> ways ((size_t) kNumPaths);
        for (int k = 0; k < kNumPaths; ++k)
        {
            aNear[k] = OnePole::coef (std::fmin (kNearHz, kPaths[k].wallHz), sr);
            aFar[k]  = OnePole::coef (std::fmin (kFarHz, kPaths[k].wallHz), sr);
            ways[(size_t) k] = { kPaths[k].dir, kPaths[k].extra, kPaths[k].gain, kPaths[k].wallHz };
            for (int m = 0; m < 2; ++m)
            {
                const double mic = m == 0 ? -kMicAngle : kMicAngle;
                pathCos[m][k] = std::cos (mic - kPaths[k].dir);
                pathSin[m][k] = std::sin (mic - kPaths[k].dir);
            }
        }
        for (auto& d : drums) d.prepare (sr, kMicDist, kBaseDelay, ways, kMicAngle);
        multi.prepare (sr, drums[0], kMicDist, kBaseDelay, ways, kStatAlign[Speakers::Unit102]);
        cRun102 = tauCoef (MultiRank::kRunTau, sr);
        cUp    = tauCoef (kRunUpTau, sr);
        cUp17  = tauCoef (kRunUpTau17, sr);
        cUpHeavy   = tauCoef (Rotosonic::kRunUpTau, sr);
        cDownHeavy = tauCoef (Rotosonic::kRunDownTau, sr);
        cDown  = tauCoef (kRunDownTau, sr);
        cMix   = tauCoef (0.030, sr);
        cDrift = tauCoef (0.15, sr);
        driftEvery = (int) (0.25 * sr);
        earStep = std::max (1, (int) (sr / 6000.0));
        reset();
    }

    void reset()
    {
        std::fill (rotorLine.begin(), rotorLine.end(), 0.0f);
        std::fill (wooferLine.begin(), wooferLine.end(), 0.0f);
        std::fill (statLine.begin(), statLine.end(), 0.0f);
        statDelay = statAlignSamples();
        speakers.reset();
        for (auto& d : drums) d.reset();
        drumNow = drumBefore = drumWanted(); drumMix = 1.0f; earCount = -1;
        multi.reset(); multiAtRest = true; multiMix = isMulti ? 1.0f : 0.0f; splitMix = split ? 1.0f : 0.0f;
        stationary.reset();
        for (int c = 0; c < 2; ++c) { std::fill (chorusLine[c].begin(), chorusLine[c].end(), 0.0f); chorus[c].reset(); }
        for (auto& m : dir) for (auto& z : m) z = 0.0f;
        pos = 0;
        angle = 0.0;
        speedHz = speed == Fast ? kFastHz : (speed == Slow ? kSlowHz : 0.0);
        parking = false; parkLeft = parkDecel = 0.0;   // stopped: at rest facing the grille (angle 0)
        mix = internal ? 1.0f : 0.0f;
        rng = 0x2545F491u; drift = driftTarget = 0.0; driftCount = 0;
    }

    void setInternal (bool on) noexcept { internal = on; }
    void setSpeed (int s) noexcept      { speed = s == Fast ? Fast : (s == Stop ? Stop : Slow); }
    void setFast (bool on) noexcept     { setSpeed (on ? Fast : Slow); }
    // Speakers::Voicing. The 102 and 103 leave the speakers before as they were, so that the change fades
    void setSpeakerVoicing (int v) noexcept { isMulti = v == Speakers::Unit102; if (! isMulti) speakers.setVoicing (v); }
    int speakerVoicing() const noexcept     { return isMulti ? (int) Speakers::Unit102 : speakers.getVoicing(); }
    // The 102 and 103: the Multi-Rank Celeste, and whether the organ feeds them apart (the Leslie amplifier the 102, the Main the
    // 103; the STEREO rockers) or both with the same sound
    void setCeleste (bool on) noexcept      { celeste = on; }
    void setApart (bool on) noexcept        { split = on; }
    // the 14L-2S turns the whole sound: the pedal is for its still speakers only
    bool pedalStandsStill() const noexcept  { return internal && ! isMulti && turning(); }
    double rotorHz() const noexcept     { return speedHz; }   // the motor's speed, without the wobble
    double rotorAngle() const noexcept  { return angle; }     // rad, 0 = the window facing the grille

    // in -> left/right. While External (and after its crossfade) the output is the input itself.
    void process (const float* in, float* left, float* right, int n) noexcept { process (in, nullptr, left, right, n); }

    // The two amplifiers (2026-12-20): 'leslieAmp' and, when mainAmp is given, 'mainAmp'. Internal:
    // the Leslie amplifier plays the built-in Leslie and the Main amplifier the stationary speakers
    // (centred). External: Main left, Leslie right
    // (as the GAK's stereo headphone jack); without mainAmp both sides are the Leslie amplifier.
    // 'chorusL' and 'chorusR', when given, are the organ's chorus channels (the Ensemble's). Internal: they play
    // stationary speakers too, a pair at each side, as the H25-4's chorus amplifiers had speakers of
    // their own beside the Leslie (nothing leaves the console but by a speaker; owner, 2026-12-23).
    // The H25-4's 6x9 speakers have no published response: these are the Main amplifier's. External: added as they are.
    // 'stillPedal', when given, is the pedal taken out of leslieAmp, on an amplifier of its own (the engine's
    // setStillPedal; pedalStandsStill() says when it is wanted).
    void process (const float* leslieAmp, const float* mainAmp, float* left, float* right, int n,
                  const float* chorusL = nullptr, const float* chorusR = nullptr, const float* stillPedal = nullptr) noexcept
    {
        const float target = internal ? 1.0f : 0.0f;
        // near field (as setBfree's whirl and Smith et al. DAFx-02 lay it out): the real distance from
        // the turning window to each microphone (or its image behind a wall), not the far-field
        // cosine. The window passing close to the grille is louder (1/distance) and sharper than it
        // is weak going round the back, and its Doppler is lopsided the same way.
        const double statTarget = statAlignSamples();   // follows the rotor speaker (glides over 30 ms when it changes)
        const bool stop = speed == Stop;
        const double speedTarget = speed == Fast ? kFastHz : (stop ? 0.0 : kSlowHz);
        const bool heavy = turning() && ! isMulti;   // the speaker turns with the drum (Rotosonic)
        const double c = isMulti ? cRun102 : speedTarget > speedHz ? (heavy ? cUpHeavy : speakers.getVoicing() == Speakers::Unit17L ? cUp17 : cUp) : (heavy ? cDownHeavy : cDown);
        if (! stop) parking = false;   // a motor is on again: it takes the drum from where it is

        for (int i = 0; i < n; ++i)
        {
            const float ped = stillPedal != nullptr ? stillPedal[i] : 0.0f;
            const float xa = leslieAmp[i] + ped;   // everything of the Leslie's, for what does not play the pedal apart
            const float xb = mainAmp != nullptr ? mainAmp[i] : 0.0f;
            float dryL = mainAmp != nullptr ? xb : xa, dryR = xa;
            const float side[2] = { chorusL != nullptr ? chorusL[i] : 0.0f, chorusR != nullptr ? chorusR[i] : 0.0f };
            if (chorusL != nullptr) dryL += side[0];
            if (chorusR != nullptr) dryR += side[1];
            // the Leslie amplifier plays the rotor, the Main amplifier the stationary speakers
            const float x = leslieAmp[i], statIn = isMulti ? 0.0f : xb;
            if (--driftCount <= 0) { driftCount = driftEvery; driftTarget = kDrift * (2.0 * random() - 1.0); }
            drift += (driftTarget - drift) * cDrift;
            if (stop && ! parking && speedHz <= kSlowHz)
            {
                // the last turn: from the speed it has now to rest at angle 0, evenly slowing
                const double turns = 1.0 - angle / (2.0 * kPi);   // to the next pass of the grille
                parkLeft = turns < kParkMinTurn ? turns + 1.0 : turns;
                parkDecel = speedHz * speedHz / (2.0 * parkLeft);   // turns/s^2
                parking = speedHz > 0.0;
                if (! parking) angle = 0.0;
            }
            if (parking)
            {
                // even deceleration, by the distance left (so it lands exactly): v = sqrt (2 a s)
                speedHz = std::sqrt (2.0 * parkDecel * parkLeft);
                const double step = std::fmin (parkLeft, speedHz / sr);
                parkLeft -= step;
                angle += 2.0 * kPi * step;
                if (parkLeft <= 1.0e-9)
                {
                    parking = false; parkLeft = 0.0; speedHz = 0.0; angle = 0.0;
                }
            }
            else
            {
                speedHz += (speedTarget - speedHz) * c;
                angle += 2.0 * kPi * speedHz * (1.0 + kWobble * wobble (angle) + drift) / sr;
            }
            if (angle >= 2.0 * kPi) angle -= 2.0 * kPi;

            // the 102 and 103 once they have faded in: nothing of the built-in units runs
            const bool onlyMulti = isMulti && multiMix == 1.0f;
            float rot = 0.0f, woof = 0.0f;
            if (! onlyMulti) speakers.process (x, rot, woof, ped);
            rotorLine[(size_t) pos] = rot;
            wooferLine[(size_t) pos] = woof;
            if (! onlyMulti) for (auto& d : drums) d.push (rot);

            if (mix == 0.0f && target == 0.0f)
            {
                // External: the rotor keeps turning and the lines stay filled, but nothing is heard of them
                // (the stationary speakers are not played: nothing stale in them later)
                statLine[(size_t) pos] = chorusLine[0][(size_t) pos] = chorusLine[1][(size_t) pos] = 0.0f;
                for (auto& d : drums) d.rest();
                drumNow = drumBefore = drumWanted(); drumMix = 1.0f; earCount = -1;
                stationary.rest(); chorus[0].rest(); chorus[1].rest();
                if (! multiAtRest) { multi.reset(); multiAtRest = true; }
                multiMix = isMulti ? 1.0f : 0.0f; splitMix = split ? 1.0f : 0.0f;
                pos = (pos + 1) & (size - 1);
                left[i] = dryL; right[i] = dryR;
                continue;
            }

            float out[2];
            if (! onlyMulti) builtIn (out, speedHz);
            if (isMulti || multiMix > 0.0f)
            {
                splitMix = nearly (splitMix + ((split ? 1.0f : 0.0f) - splitMix) * cMix, split);
                multiMix = nearly (multiMix + ((isMulti ? 1.0f : 0.0f) - multiMix) * cMix, isMulti);
                float two[2];
                multi.process (xa, xa + (xb - xa) * splitMix, splitMix, speed == Fast, celeste, angle, 2.0 * kPi * speedHz / sr, drift, two);
                for (int m = 0; m < 2; ++m) out[m] = onlyMulti ? two[m] : out[m] + (two[m] - out[m]) * multiMix;
                multiAtRest = multiMix == 0.0f;
                if (multiAtRest) multi.reset();   // whichever has faded out starts from nothing the next time
                else if (multiMix == 1.0f && ! onlyMulti) { speakers.reset(); for (auto& d : drums) d.reset(); }
            }
            // the stationary speakers, in the middle (nothing while the Main amplifier is silent), lined
            // up with the stopped rotor
            statLine[(size_t) pos] = stationary.process (statIn);
            statDelay += (statTarget - statDelay) * cMix;
            const float stat = read (statLine, statDelay);
            if (stat != 0.0f) { out[0] += stat; out[1] += stat; }
            for (int c = 0; c < 2; ++c)
            {
                chorusLine[c][(size_t) pos] = chorus[c].process (side[c]);
                const float s = read (chorusLine[c], statDelay);
                if (s != 0.0f) out[c] += s;
            }
            pos = (pos + 1) & (size - 1);

            mix += (target - mix) * cMix;
            if (std::abs (target - mix) < 1.0e-5f) mix = target;
            if (mix == 0.0f)      { left[i] = dryL; right[i] = dryR; }
            else if (mix == 1.0f) { left[i] = out[0]; right[i] = out[1]; }
            else
            {
                left[i]  = dryL + (out[0] - dryL) * mix;
                right[i] = dryR + (out[1] - dryR) * mix;
            }
        }
    }

private:
    bool turning() const noexcept { return speakers.getVoicing() == Speakers::Unit14L; }
    int drumWanted() const noexcept
    {
        const int v = speakers.getVoicing();
        return turning() ? 0 : v == Speakers::JensenIdeal ? 1 : v == Speakers::Unit17L ? 2 : kByEar;
    }
    static float nearly (float v, bool on) noexcept { const float t = on ? 1.0f : 0.0f; return std::abs (t - v) < 1.0e-5f ? t : v; }

    // one sample of the three built-in units: the rotor and the still speaker beside it
    void builtIn (float* out, double speedHz) noexcept
    {
        const double wooferDelay = kBaseDelay * sr + kRadius * sr / kSoundSpeed;
        const float lowOut = read (wooferLine, wooferDelay);
        // the computed drums in place of the rotor drawn by ear; changing from one to another fades, one change at a time
        if (drumMix == 1.0f && drumNow != drumWanted()) { drumBefore = drumNow; drumNow = drumWanted(); drumMix = 0.0f; }
        float drum[2] {}, before[2] {};
        for (int d = 0; d < kNumDrums; ++d)
        {
            if (d == drumNow) drums[d].process (angle, 2.0 * kPi * speedHz / sr, drum);
            else if (d == drumBefore && drumMix < 1.0f) drums[d].process (angle, 2.0 * kPi * speedHz / sr, before);
            else drums[d].rest();
        }
        const bool byEar = drumNow == kByEar || (drumBefore == kByEar && drumMix < 1.0f);
        drumMix += (1.0f - drumMix) * cMix;
        if (1.0f - drumMix < 1.0e-4f) drumMix = 1.0f;
        if (byEar) turnEar (speedHz); else earCount = -1;
        for (int m = 0; m < 2; ++m)
        {
            float hi = 0.0f;
            if (byEar) for (int k = 0; k < kNumPaths; ++k)
            {
                auto& w = ear[m][k];
                const float x = read (rotorLine, w.delay);
                float& z = dir[m][k];
                z = atRest (z + w.pole * (x - z));
                hi += z * w.gain;
                w.delay += w.byDelay; w.pole += w.byPole; w.gain += w.byGain;
            }
            hi *= kMakeup;
            const float is = drumNow == kByEar ? hi : drum[m];
            if (drumMix < 1.0f) { const float was = drumBefore == kByEar ? hi : before[m]; hi = was + (is - was) * drumMix; }
            else hi = is;
            out[m] = lowOut + hi;
        }
    }
    // the rotor drawn by ear, as each microphone hears it by each way out: how late, how bright, how loud. Worked out every
    // earStep samples (a sixth of a millisecond, under half a degree) for where the window is about to be; they glide in between
    struct Ear { double delay, byDelay; float pole, byPole, gain, byGain; };
    void turnEar (double speedHz) noexcept
    {
        if (earCount < 0) { aim (angle, 0.0f); earCount = 0; }   // begins to be heard: at once where it is
        if (earCount == 0) { aim (angle + 2.0 * kPi * speedHz / sr * earStep, 1.0f / (float) earStep); earCount = earStep; }
        --earCount;
    }
    // 'part': how much of the way there each sample goes (0: gets ready to jump there)
    void aim (double a, float part) noexcept
    {
        const double toSamples = sr / kSoundSpeed, nearest = kMicDist - kRadius;   // m
        double sinA, cosA;
        sineCosine (a, sinA, cosA);
        for (int m = 0; m < 2; ++m) for (int k = 0; k < kNumPaths; ++k)
        {
            const auto& p = kPaths[k];
            // the cosine of the window's angle to this way out (angle + mic - p.dir), from the one
            // sine and cosine of the rotor and the way's own, which never change
            const double cs = cosA * pathCos[m][k] - sinA * pathSin[m][k];
            const float facing = (float) (0.5 + 0.5 * cs);
            const double D = kMicDist + p.extra * kSoundSpeed;  // the microphone or its image
            const double d = std::sqrt (D * D + kRadius * kRadius - 2.0 * D * kRadius * cs);
            // nearer, louder and brighter while the window faces this way out
            const double delay = kBaseDelay * sr + (d - nearest) * toSamples;
            const float pole = aFar[k] + (aNear[k] - aFar[k]) * facing, gain = p.gain * (float) (D / d) * (kAmFloor + (1.0f - kAmFloor) * facing);
            auto& w = ear[m][k];
            if (part == 0.0f) w = { delay, 0.0, pole, 0.0f, gain, 0.0f };
            else { w.byDelay = (delay - w.delay) * part; w.byPole = (pole - w.pole) * part; w.byGain = (gain - w.gain) * part; }
        }
    }
    static double wobble (double a) noexcept { double s, c; sineCosine (a, s, c); return s; }
    static Rotosonic foam (FoamRotor r) { return Rotosonic (Rotosonic::Drum { r.radius(), r.mouth(), r.wall() }); }

    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kSoundSpeed = 343.0;

    double statAlignSamples() const noexcept { return kStatAlign[Speakers::clampVoicing (speakers.getVoicing())] * sr; }

    double random() noexcept   // xorshift32, 0..1: the same "random" turns every time
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (double) rng / 4294967295.0;
    }

    // 4-point Hermite read 'delay' samples behind the sample just written
    float read (const std::vector<float>& buf, double delay) const noexcept
    {
        const double p = (double) (pos + size) - delay;   // never below nothing: no floor() needed
        const int i = (int) p;
        const float t = (float) (p - i);
        const int mask = size - 1;
        const float y0 = buf[(size_t) ((i - 1) & mask)], y1 = buf[(size_t) (i & mask)];
        const float y2 = buf[(size_t) ((i + 1) & mask)], y3 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    double sr = 48000.0;
    Speakers speakers;
    // the drums computed from their shape: the Rotosonic's, the 10L-2S's and the 17L-2S's; kByEar: the filters above, which
    // the 10L-2S's other cones were matched to
    static constexpr int kNumDrums = 3, kByEar = kNumDrums;
    Rotosonic drums[kNumDrums] { Rotosonic(), foam (FoamRotor::eight()), foam (FoamRotor::ten()) };
    int drumNow = kByEar, drumBefore = kByEar;
    float drumMix = 1.0f;   // from the drum before to the one now
    StationarySpeakers stationary, chorus[2];   // the Main amplifier's and the chorus channels', left and right (Internal)
    std::vector<float> rotorLine, wooferLine, statLine, chorusLine[2];   // statLine, chorusLine: the stationary speakers (kStatAlign)
    double statDelay = 0.0;
    int size = 1, pos = 0;
    float dir[2][kNumPaths] {};
    Ear ear[2][kNumPaths] {};
    int earStep = 8, earCount = -1;   // -1: not heard
    float aNear[kNumPaths] {}, aFar[kNumPaths] {};
    double pathCos[2][kNumPaths] {}, pathSin[2][kNumPaths] {};   // each way out as each microphone hears it
    float cUp = 1.0f, cUp17 = 1.0f, cDown = 1.0f, cMix = 1.0f, cUpHeavy = 1.0f, cDownHeavy = 1.0f;
    double cDrift = 1.0, drift = 0.0, driftTarget = 0.0;
    int driftEvery = 1, driftCount = 0;
    uint32_t rng = 0x2545F491u;
    double angle = 0.0, speedHz = kSlowHz;
    double parkLeft = 0.0, parkDecel = 0.0;   // STOP's last turn: turns to go, deceleration
    float mix = 0.0f;
    MultiRank multi;   // the 102 and 103
    float multiMix = 0.0f, splitMix = 0.0f, cRun102 = 1.0f;
    int speed = Slow;
    bool internal = false, parking = false, isMulti = false, multiAtRest = true, celeste = true, split = false;
};
} // namespace lowrey::leslie
