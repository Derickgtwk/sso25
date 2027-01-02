#pragma once
// LowreyEngine: the whole organ, independent of any plugin framework.
//
// Signal path (after the service manual, Lowrey SSO-25 / FLO / CHO):
//
//   ToneGenerator (12 masters + dividers -> 65 locked tones C2..E7, always running)
//        |
//        +-- direct keying (key contacts)      upper 16', 5 1/3', 2 2/3'   lower 8', 4'
//        +-- sustain keying ("firing", neons) upper 8'-4'-2', also fired from the lower
//        |                                     manual by Swell to Great, by Chimes and by AOC
//        v
//   footage collectors (key k -> tone fold(k + footage offset))
//        v
//   quality control chassis, one per manual: a ladder of tone filters for the flutes, one for
//   the reeds, string doubler amp. Tabs only set routing gains into this fixed network.
//        v
//   volume tabs -> manuals' pre-amp (12AX7, Drive) + pedal -> Brilliance -> expression shoe (with bass boost) -> power amp
//
//   Marimba Repeat (not on the Festival; the Lowrey GAK25H's, service manual Dwg. 1): the upper
//   manual's keys are keyed by two alternating pulse trains, every other group of three note
//   names on each, so half the notes strike on the beat and the others off it (see tickRepeat).
//   The plain Repeat strikes every held note together.
//   Percussion (the GAK25H's too, Dwg. 5): the upper manual
//   struck at each key press and dying away over a soft bass that stays (see Percussion.h).
//
//   Pedal: monophonic, lowest note priority, drive taken from the generator and counted
//   down by its own dividers (V81..V83), 150 cycle filter.
//
// Polyphony is unlimited: every key of both manuals can be held with every tab on and the
// cost does not change, because nothing is allocated per note or per tab.

#include "ToneGenerator.h"
#include "Filters.h"
#include "../tube/TubeAmp.h"
#include "LampLimiter.h"
#include "Voicing.h"
#include "FluteGroups.h"
#include "TabPaths.h"
#include "Symphonizers.h"
#include "MultiChannelChorus.h"
#include "PedalH25R.h"
#include "PedalWow.h"
#include "Percussion.h"
#include "HarmonicPercussionMX1.h"
#include "StereophazeMX1.h"
#include "Piano.h"
#include "Chiff.h"
#include "EnsembleBBD.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace lowrey
{
inline constexpr int kNumKeys = 61;
inline constexpr int kNumPedals = 25;
// The console's amplifier input (2026-12-09): Brilliance Normal with the expression shoe open, and
// the manuals' coupling into the switching pre-amp (.01 into 492K: 32.4 Hz; 680K with .02 in the
// pre-amp's feedback: 11.7 Hz), as a shelf of 11.7/32.4 at the bottom.
inline constexpr double kBrillianceHz = 3000.0;
inline constexpr double kManualCouplingHz = 1.0 / (2.0 * 3.14159265358979 * 492.0e3 * 0.01e-6);
inline constexpr float  kManualCouplingCut = (float) (1.0 - (1.0 / (2.0 * 3.14159265358979 * 680.0e3 * 0.02e-6)) / kManualCouplingHz);

// Where a footage on a key takes its tone from.
//  - In range: the bank tone key + offset (8' always is: the bank covers C2..E7).
//  - Below C2 (16'): the lowest octave repeats, one octave up ("REPEAT" in the tubes chart).
//  - Above E7 on 4' and 2': the doubler coils (DBLR). The tone is taken from the V1 master of
//    the same note an octave (or two) lower, and a 3400 or 4800 cycle coil filters out its
//    fundamental so its second harmonic sounds. Service manual: 4' F5..C6 uses the 3400 coil;
//    2' F4..A#4 uses 3400, B4..E5 uses 4800, and F5..C6 repeats F4..C5 all on 3400. (Lowrey key names;
//    the plugin calls these keys F6..C7, F5..A#5, B5..E6.) So 4' starts at F and 2' repeats
//    twice starting from F.
//  - Above E7 on the mutations: the top keys (A#6..C7) repeat, one octave down.
//  - Tone Color (F223, 2026-12-22) shares the Quint's contacts and collectors, so it is keyed from the
//    Quint's tones; but its tab sends the top collectors to the doubler coils, not to a filter (service
//    manual Dwg. 5A, Quint 5 1/3'-2 2/3' table and tab wiring: 500 pF to "3400 DBLR" and "4800 DBLR").
//    Those keys take their tone from the V1 masters: A#5..D#6 (F6..A#6) through the 3400 coil, E6..A6
//    (B6..E7) through the 4800, so there Tone Color sounds an octave above the Quint, a true 2 2/3'.
//    A#6..C7 repeat A#5..C6 on the 3400, as the chart (Dwg. 1) and the owner's group 9 have it; Dwg. 3
//    and 5A leave them on the last collector instead, which goes to the 4800.
//  - Above E7 on the Nazard 2 2/3' (true pitch, from the Lowrey GAK25H, 2026-12-18): like the 2'. The
//    GAK's Tibia 2 2/3' (service manual Dwg. 2 + Dwg. 5) sends the keys past its generator to the
//    2400 and 3400 doublers, and its last group goes back to the lower doubler an octave down. Here
//    the generator ends 4 semitones higher and the coils are 3400 and 4800: keys A#5..D#6 take the
//    second harmonic of the masters F6..A#6 (3400), E6..A6 that of B6..E7 (4800), and A#6..C7
//    repeat A#5..C6 an octave down, all on 3400 (as the 2' does on F6..C7).
enum Coil { NoCoil = 0, Coil3400 = 1, Coil4800 = 2,
            CoilLow = 1, CoilHigh = 2 };   // the H25R's pair: 4800 and 6800
inline constexpr double kCoilHz[kNumGenerators][2] = { { 3400.0, 4800.0 }, { 4800.0, 6800.0 }, { 4800.0, 6800.0 } };   // the MX-1 has none: no key reads them

struct ToneMap
{
    int tone;      // bank tone that is keyed
    Coil coil;     // doubler coil it goes through, if any
    int octShift;  // sounding pitch minus wanted pitch, in octaves (0 = no foldback)
    int groupLower = -1; // the same on the Great
    int group = -1; // flute collector group of this key for this footage (FluteGroups.h)
};

// The H25R's generator (its Dwg. 4 to 6 and the diode charts). It ends at C8, so the 8' and 4' never fold back. Past C8 a
// footage goes through the coils, which double a tone that is keyed an octave lower: the first six masters through 4800,
// the last six through 6800 (the 2 2/3' has only the 4800). The 2' from C#5, the 1' from C#4; from C#5 the 1' has the
// 2' tones again and sounds an octave low. The 1 3/5' has no contacts on the top four keys (Lowrey's key names).
inline ToneMap mapFootageH25R (int key, Footage f) noexcept
{
    constexpr int first = firstMasterOf (GenH25R);
    int w = key + kFootageOffset[f], shift = 0;
    while (w < 0) { w += 12; ++shift; }
    if (f == F135 && key > 56) return { kSilentTone, NoCoil, 0 };
    // Tone Color, which the H25R has not: the Lincolnwood's doubles its tones from A#5 up, here the tones themselves are there
    if (f == F223 && w >= kFirstMasterTone)
    {
        if (w + 12 < kTonesH25R) return { w + 12, NoCoil, 0 };
        return { w, w - first < 6 ? CoilLow : CoilHigh, 0 };
    }
    if (w < kTonesH25R) return { w, NoCoil, shift };
    int m = 0;
    while (w >= kTonesH25R) { w -= 12; ++m; }
    return { w, w - first < 6 || f == FNazard ? CoilLow : CoilHigh, -(m - 1) };
}

// The MX-1's (Dwg. 3): it ends at C9 and has no coils. Only the 1' comes to its end, and repeats its last octave (our 1 3/5' and 1 1/3' too,
// on the last keys). The Tone Color is its 5 1/3', and from A#5 up, as on the others, an octave higher.
inline ToneMap mapFootageMX1 (int key, Footage f) noexcept
{
    int w = key + kFootageOffset[f], shift = 0;
    while (w < 0) { w += 12; ++shift; }
    if (f == F223 && w >= kFirstMasterTone) w += 12;
    while (w >= tonesOf (GenMX1)) { w -= 12; --shift; }
    return { w, NoCoil, shift };
}

inline ToneMap mapFootage (int key, Footage f, int generator = GenLincolnwood) noexcept
{
    if (generator == GenMX1) return mapFootageMX1 (key, f);
    if (generator == GenH25R) return mapFootageH25R (key, f);
    int w = key + kFootageOffset[f];
    int shift = 0;
    while (w < 0) { w += 12; ++shift; }
    if (w < kNumTones)
    {
        if (f == F223 && w >= kFirstMasterTone) return { w, w - kFirstMasterTone < 6 ? Coil3400 : Coil4800, shift };
        return { w, NoCoil, shift };
    }

    if (f == F4 || f == F2 || f == FNazard || f == F135 || f == F1 || f == F113)
    {
        int s = w, m = 0;
        while (s >= kNumTones) { s -= 12; ++m; }
        // 4': always 3400. 2': F..A# 3400, B..E 4800, and the second repetition (keys F6..C7,
        // flute group 7) goes back to 3400 for every key, by design (owner, 2026-12-01).
        // Nazard: the same rule (masters F..A# 3400, B..E 4800, second repetition 3400).
        // The H25R's 1 3/5' and 1', and the 1 1/3' (owner, 2026-12-30: with this generator's foldback) repeat over whole octaves, and
        // the 3400 coil alone would lose the upper half of each: every repetition takes both coils there.
        const bool bothAgain = f == F135 || f == F1 || f == F113;
        const Coil coil = (f == F4 || (m >= 2 && ! bothAgain) || s - kFirstMasterTone < 6) ? Coil3400 : Coil4800;
        return { s, coil, -(m - 1) };
    }
    while (w >= kNumTones) { w -= 12; --shift; }
    return { w, f == F223 ? Coil3400 : NoCoil, shift };
}

struct Settings
{
    float voice[kNumVoices] {};       // target level of each voice tab (0 = off)

    bool sustOn = false, sustLong = false, attackSlow = false;
    bool vibOn = false, vibHeavy = false, vibFast = false;
    bool glideVibrato = false, glideAuto = false;
    bool aocOn = false, aocFull = false;
    bool aocOpen = false;               // the MX-1's AOC Open Harmony, with any organ
    int aocPlays = 0;                   // who plays the added notes: 0 the tabs, 1 the Symphonizers on the Swell, 2 both
    bool s2gOn = false, s2gFull = false;
    bool swellTrem = false, swellCancel = false;
    bool swellVolFull = true, greatVolFull = true, organVolSolo = true, brillianceFull = false;
    bool pedTrombone = false, pedBassGuitar = false;   // the H25R's (dsp/PedalH25R.h)
    bool pedFlute = false;      // the H25R's Flute 8', with the Bourdon
    bool accompSust = false;    // the H25R's Accomp. Sustain: the Great rings on
    bool pedBourdon = false, pedStringBass = false, pedSustOn = false, pedSustLong = false;
    int pedLevel = 1; // 0 soft, 1 med, 2 full
    bool repeatOn = false;              // Repeat (not on the Festival: see tickRepeat)
    bool repeatTogether = false;        // plain: every note at once; otherwise the Marimba's two groups in turn
    double repeatPeriod = 1.0 / 6.0;   // seconds between two strikes of one bus (Pulse #1 or #2)
    int percussion = 0;                 // Percussion (GAK25H, see Percussion.h): 0 Off, 1 Short, 2 Long
    bool pedalWow = false;              // the H25R's Wow Wow on both manuals, its peak set with setWowPedal (see PedalWow.h)
    bool chiff = false;                 // the H25R's Chiff (see Chiff.h): a puff at the start of the Swell's notes
    double strikePeriod = 1.0 / 6.0;   // plain repeat: seconds between two strikes
    bool strikeSynced = false;          // the DAW places its clock: a key strikes at once but does not move it
    float harpSpeed = 0.0f;             // Golden Harp speed, 0 Slow .. 1 Fast (not on the Festival: see tickHarp)
    bool glideWhole = false;            // Glide drops a whole tone (Garth Hudson's mod) instead of the stock half step (kGlideDepth)
    bool accompSoft = false;            // Accomp 8' up: the Great's 8' voices softer (Solo 8' takes it off)
    int generator = GenLincolnwood;     // whose tone generator: how far its tones reach, foldback and flute groups (ToneGenerator.h)
    bool diodeKeying = false;           // both manuals keyed as on the H25R (diodes) instead of the organ's own neons and contacts
    bool keyingMX1 = false;             // with diodeKeying: the MX-1's values (see kMX1Swell)
    bool stereophaze = false;           // the flutes through the MX-1's electronic rotor, with any organ (StereophazeMX1.h)
    int ensembleCircuit = 0;            // the Ensemble's: 0 the H25-4's, 1 the MX-1's, with any organ (EnsembleBBD.h)
    int stereophazeSpeed = 0;           // 0 Stop, 1 Slow, 2 Fast
    float sustainMX1 = 0.28f, percussLevelMX1 = 0.5f;   // its Sustain and Percuss sliders, 0..1: the length while sustLong is off, and its percussion's volume
    bool percussThird = false;          // the MX-1's Percussion: on the 2 2/3' instead of the 4' (HarmonicPercussionMX1.h)
    // the Symphonizer synthesizer (owner, 2026-12-22; in the GAK25H Brass Symphonizer's place: see SynthSymphonizer.h)
    SynthSymphonizer::Params synth;
    SynthSymphonizer::Params solo;     // the MX-1's Solo Symphonizer, beside it; volume 0 is off
    bool synthCancel = false;           // the organ on the synthesizer's manual silenced while it sounds
    // Multi-Channel Chorus (GAK25H, not on the Festival: see MultiChannelChorus.h); chorusFast = the
    // Leslie Trem at Fast (its tabswitch shorts one section of the chorus filter)
    bool chorusOn = false, chorusFast = false;
    float chorusSpeed = 0.5f;            // 0.5 = the circuit's own speed
    // the chorus in stereo (owner, 2026-12-20): Main phaser left, Leslie phaser right, as the GAK's
    // two amplifiers have them; asked for outside the built-in Leslie (External, Line), whose rotor
    // keeps the mono sum. Only acts while the chorus sounds and render() is given right channels.
    // The same switch tells that the 'stereo' rockers below pan (Main left, Leslie right) instead of
    // choosing an amplifier: then the strings, the synthesizer and the Ensemble follow them too.
    bool chorusStereo = false;
    // Ensemble (H25-4 bucket-brigade chorus, see EnsembleBBD.h): 0 off, 1 Ensemble, 2 Celeste
    int ensembleMode = 0;
    int ensembleManual = 1;   // 0 Swell, 1 both, 2 Great: which manual feeds the Ensemble (never the pedal)
    bool ensTibia = true, ensReed = true;   // which family feeds it: the flutes (Tibia), the rest (Reed/String/Diapason)
    // the two amplifiers (2026-12-20, see kParamStereoSwell in TabDefs.h): Main/Leslie Swell, Great,
    // Tibia, Reed/String, each kStereoMain (0), kStereoBoth (1) or kStereoLeslie (2); Both is the neutral and the default
    static constexpr int kAmpMain = 0, kAmpBoth = 1, kAmpLeslie = 2;   // = kStereoMain/Both/Leslie (TabDefs.h)
    int stereo[4] { kAmpBoth, kAmpBoth, kAmpBoth, kAmpBoth };   // all Both = the neutral: the sound before the rockers existed
    // String Symphonizer (the Freeman String Symphonizer, see StringSymphonizer.h), one keyboard: bit 0
    // LOW (8'), bit 1 HIGH (4'); the manual it plays (0 lower, 1 upper); Ensemble (stringChorus), Touch
    // Vibrato; Cancel silences the organ on that manual (stringCancelLower, its old name)
    unsigned stringVoices = 0;
    int stringManual = 1;
    bool stringChorus = false, stringCancelLower = false, stringTouchVibrato = false;
    float stringReverb = 0.0f;
    // the Symphonic Strings of the H25-4 and D575 (SymphonizersH25.h; bits: 0 Cello 16', 1 Viola 8',
    // 2 Violina 4' upper, 3 Viola 8', 4 Violina 4' lower): the volume, sustain, balance and Cancel controls
    // are the Freeman's
    unsigned choirMask = 0;   // the D575 Choir: 1 Upper, 2 Lower, 4 Solo Voice
    float choirVolume = 0.7f;
    int choirVowel = 0;       // 0 the vowels take turns, 1 .. 6 one of them stays (AE AA OH UU EE AH)
    // the GAK25H's Wow Wow (WowWow.h), on the upper manual: 0 Mute, 1 On, 2 Full
    int wowMode = 0;
    bool wowHigh = false;
    float wowAttack = 0.5f, wowDecay = 0.5f, wowVolume = 0.7f;
    bool symphOn = true;   // the whole Symphonizer section (off: none of it plays)
    int stringsModel = 0;   // the strings: 0 the Freeman, 1 the Symphonic Strings
    int stringsSet = 0;        // whose Symphonic Strings: 0 the H25-4's, 1 the TGS's, 2 the D575 Cotillion's
    unsigned h25Strings = 0;
    float stringSustain = 0.4f, stringAnimation = 0.5f, stringVolume = 0.7f, stringBalance = 0.5f;
    float stringBass = 0.5f, stringTreble = 0.5f;
    float stringVolumeLower = 0.7f;    // the strings on the lower manual; stringVolume: on the upper
    bool stringsBass = false;          // the Double Bass 16' on the pedals
    float stringsPedalVolume = 0.7f;   // and its volume
    float tuneCents = 0.0f;
    float master = 0.7f;
    bool limiter = false; // the H25R's lamp and photocell before the pre-amps (LampLimiter.h)
    float driveDb = 0.0f; // power amp drive (owner, 2026-12-05): 0 dB = the 1.0/1.1 power amp
};

// Marimba Repeat: the pulse line of each key, 0: Pulse #1 (F F# G, B C C#), 1: Pulse #2 (G# A A#,
// D D# E); key 0 is C (see Engine::tickRepeat). Also as a table: the collectors look it up for every
// live key on every sample.
constexpr int repeatGroupOfKey (int key) noexcept { return ((key % 12 + 7) % 12 / 3) & 1; }
struct RepeatGroupTable
{
    unsigned char group[kNumKeys] {};
    constexpr RepeatGroupTable() noexcept { for (int k = 0; k < kNumKeys; ++k) group[k] = (unsigned char) repeatGroupOfKey (k); }
};
inline constexpr RepeatGroupTable kRepeatGroupOfKey {};

class Engine
{
public:
    enum Division { kUpper = 0, kLower = 1, kPedal = 2 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        twoPiOverSr = (float) (2.0 * 3.14159265358979 / sr);
        swellKeyer.prepare (sr);
        greatKeyer.prepare (sr);
        gen.prepare (sr);
        ownTube.prepare (sr);
        limiter.prepare (sr);
        for (auto& c : chassis) c.prepare (sr);
        // The two doubler coils stay tuned (resonant); one pair of stages per V1 master tone.
        // Each doubler is a double-tuned transformer (Lowrey GAK25H service manual, Dwg. 5: 3400 and
        // 2400 coils with a capacitor across each winding, .0039 / .0082, 220K loads): two sharp
        // tanks, coupled near critical coupling, give a flat top over the six notes a coil serves and
        // steep sides that cut the fundamental an octave below. Modelled as a stagger-tuned pair of
        // band-passes, Q 5 at 0.84 and 1.16 times the figure (owner approved after A/B, 2026-12-18;
        // was two Q 2 stages on the figure). Coil Q and coupling are not printed: estimates.
        tuneCoils();

        pedBourdonLP1.set (150.0, 0.7, sr); pedBourdonLP2.set (150.0, 0.6, sr);
        pedStringLP.set (700.0, 0.9, sr);
        pedFluteLP1.set (300.0, 0.7, sr); pedFluteLP2.set (300.0, 0.6, sr);   // the Bourdon's, an octave up with the tone
        pedHP.setLP (25.0, sr);
        pedH25R.prepare (sr);
        for (auto& o : outputs) o.prepare (sr);
        brillianceA = outputs[OutMain].brilliance.a;

        cDirectAtk = tauCoef (0.0010, sr);
        cDirectRel = tauCoef (0.0040, sr);
        dt         = (float) (1.0 / sr);
        cPac       = tauCoef (kPacTau, sr);
        cNeon      = tauCoef (kNeonTau, sr);
        cOffDecay  = (float) std::exp (-1.0 / (kNoSustainTau * sr));
        cGrid      = (float) std::exp (-1.0 / (kGridTau * sr));
        cSmooth    = tauCoef (0.004, sr);
        cSlow      = tauCoef (0.030, sr);
        cVibReturn = tauCoef (0.35, sr);
        // Glide in the Vibrato position (Dwg. 6, text p. 315) puts B+ on the grid of the vibrato
        // oscillator V67B through 330K/220K and 3.9M into .039 || 820K, so the oscillator itself
        // stops: about (3.9M || 820K) x .039 = 26 ms.
        cOscStop   = tauCoef (0.026, sr);
        // Glide (Dwg. 6): the switch pulls the BLUE vibrato line, which biases the C2 diode of all
        // 12 master oscillators, towards B+ through 10K. The line rests on the 47K/47K divider at
        // the D# generator (23.5K) and holds 0.5 uF at the C# generator, plus the 10 MFD vibrato
        // capacitor while the vibrato tab is on (off, that capacitor is parked on 330K/100K).
        //  drop:   (10K || 23.5K) x C   74 ms with vibrato on, 3.5 ms off
        //  return:  23.5K x C          250 ms with vibrato on,  12 ms off
        //  AUTO:   the switch feeds the line through the 10 MFD glide capacitor and 1K, so the drive
        //          fades while the switch is held: 10 MFD x (10K + 1K + 23.5K) = 0.35 s.
        //  soft start: the pitch follows the line through one more 12 ms lag, so a glide never starts
        //          with a step. Set by ear (owner, 2026-12-04): with the vibrato off the line alone
        //          drops in a few ms, and each oscillator's diode node (270K and C2, .0018 to .0033 uF)
        //          only adds 0.5 to 0.9 ms.
        cGlideDown[1] = tauCoef (0.074, sr);  cGlideUp[1] = tauCoef (0.25, sr);
        cGlideDown[0] = tauCoef (0.0035, sr); cGlideUp[0] = tauCoef (0.012, sr);
        cGlideAuto    = (float) std::exp (-1.0 / (0.345 * sr));
        cGlideSoft    = tauCoef (kGlideSoftTau, sr);
        perc.prepare (sr);
        percussMX1.prepare (sr);
        stereophaze.prepare (sr);
        flutePair.prepare (sr);
        chiff.prepare (sr);
        piano.prepare (sr);
        pedalWow.prepare (sr);
        cRepeatRise = tauCoef (kRepeatRiseTau, sr);
        cRepeatFall = (float) std::exp (-1.0 / (kRepeatFallTau * sr));
        cPedAtk    = tauCoef (0.004, sr);
        cPedRel    = tauCoef (0.025, sr);
        sym.prepare (sr);
        chorus.prepare (sr);
        ensemble.prepare (sr);
        cWidth = (float) timeCoef (0.020, sr);
        stereoTailLen = (int) (2.0 * sr);
        ensPanTailLen = (int) (0.1 * sr);
        updateSustainCoefs();
        reset();
    }

    void reset()
    {
        gen.reset();
        std::memset (upperHeld, 0, sizeof (upperHeld));
        std::memset (lowerHeld, 0, sizeof (lowerHeld));
        std::memset (pedalHeld, 0, sizeof (pedalHeld));
        std::memset (envUpper, 0, sizeof (envUpper));
        std::memset (envLower, 0, sizeof (envLower));
        std::memset (envMutation, 0, sizeof (envMutation));
        std::memset (swellCap, 0, sizeof (swellCap));
        std::memset (greatCap, 0, sizeof (greatCap));
        repeatTime = 0.0; repeatMix = 0.0f; repeatKick = 0;
        std::memset (marimbaKey, 0, sizeof (marimbaKey)); marimbaOn = marimbaAny = false; marimbaDirty = true; marimbaHalf = 0;
        perc.reset();
        percussMX1.reset();
        stereophaze.reset();
        flutePair.reset();
        chiff.reset();
        piano.reset();
        pedalWow.reset();
        for (int c = 0; c < 2; ++c) { repeatKey[c] = 0.0f; repeatGain[c] = 1.0f; repeatPulse[c] = false; }
        for (auto& p : point) p = FiringPoint {};
        for (auto& a : pointAmp) a = 0.0f;
        supplyV = bussV = 1.0f; barV[0] = barV[1] = 1.0f; attackGrid = 0.0f;
        for (auto& v : voiceLevel) v = 0.0f;
        accompGain = settings.accompSoft ? kAccompSoft : 1.0f;
        pathsMoving = true;
        for (auto& c : chassis) c.reset();
        if (gen.model() != settings.generator) { gen.setModel (settings.generator); tuneCoils(); chiff.setModel (settings.generator); lastGlide = -1.0f; }
        genFade = 1.0f;
        resetCoils();
        pedEnv = 0.0f; pedTone = -1; pedLit = false; pedStruck = false;
        tremGain = 1.0f; cancelGain = 1.0f;
        vibPhase = 0.0; vibAmt = 0.0f; oscAmp = 1.0f; glideAmt = 0.0f; glideSoft = 0.0f; glideDrive = 0.0f; glideSwitch = false;
        harpSwitch = false; harpTime = 0.0; harpMask = 0;
        sym.reset(); upperCancelGain = 1.0f; chorus.reset(); lowerCancelGain = 1.0f;
        width = 0.0f; stereoTail = 0; ensPanTail = 0;
        stillRun = false; stillMix = 0.0f; stillTail = 0;
        mainRun = false; ampDefault = true; mainTail = 0; mainMix = mainTarget = 0.0f; mirrorMix = mirrorTarget = 1.0f;
        for (int i = 0; i < 4; ++i) { gainL[i] = targetL[i] = 1.0f; gainM[i] = targetM[i] = 0.0f; }
        pedBourdonLP1.reset(); pedBourdonLP2.reset(); pedStringLP.reset(); pedFluteLP1.reset(); pedFluteLP2.reset(); pedHP.reset(); pedH25R.reset();
        for (auto& o : outputs) o.reset();
        brillianceMix = settings.brillianceFull ? 1.0f : 0.0f;
        ownTube.setDriveDb (settings.driveDb);
        ownTube.reset();
        limiter.setOn (settings.limiter);
        limiter.reset();
        swellGain = (settings.swellVolFull ? 1.0f : 0.6f) * (settings.organVolSolo ? 1.0f : 0.7f);
        greatGain = (settings.greatVolFull ? 1.0f : 0.6f) * (settings.organVolSolo ? 1.0f : 0.7f);
        masterGain = settings.master;
        pedLevelGain = kPedLevels[std::clamp (settings.pedLevel, 0, 2)];
        expression = expressionTarget;
        firingDirty = true;
    }

    void setSettings (const Settings& panel)
    {
        const Settings s = withEffectKeying (panel);
        const bool firingChanged = s.s2gOn != settings.s2gOn || s.s2gFull != settings.s2gFull
                                || s.aocOn != settings.aocOn || s.aocFull != settings.aocFull || s.aocOpen != settings.aocOpen || s.aocPlays != settings.aocPlays || s.keyingMX1 != settings.keyingMX1
                                || (s.voice[kVoiceChimes] > 0) != (settings.voice[kVoiceChimes] > 0);
        const bool susChanged = s.sustLong != settings.sustLong || s.pedSustLong != settings.pedSustLong;
        if (s.diodeKeying != settings.diodeKeying || s.keyingMX1 != settings.keyingMX1) handOverKeying (s.diodeKeying, s.keyingMX1);
        stereophaze.set (s.stereophaze, s.stereophazeSpeed);
        percussMX1.set (s.percussion, s.percussThird, s.percussLevelMX1);
        settings = s;
        pathsMoving = true;
        limiter.setOn (s.limiter);
        ownTube.setDriveDb (s.driveDb);
        sym.set (s);
        chorus.set (s.chorusOn, s.chorusFast, s.chorusSpeed);
        perc.set (s.percussion, s.repeatOn && s.repeatTogether,
                  std::clamp (s.strikePeriod, kRepeatMinPeriod, kRepeatMaxPeriod), s.strikeSynced);
        gen.setTuneCents (s.tuneCents);
        if (firingChanged) firingDirty = true;
        if (susChanged) updateSustainCoefs();
    }

    // The special effect tabs switch the sustain, attack and vibrato circuits printed on them
    // while they are down. The panel's own rockers still work; the longer sustain wins.
    static Settings withEffectKeying (Settings s) noexcept
    {
        for (int e = 0; e <= kNumEffectVoices; ++e)
        {
            const bool isPiano = e == kNumEffectVoices;
            if (s.voice[isPiano ? kVoicePiano : kVoiceEffectBase + e] <= 0.0f) continue;
            const EffectKeying& k = isPiano ? kPianoKeying : kEffectKeying[e];
            if (k.slowAttack) s.attackSlow = true;
            if (k.sustain > 0)
            {
                if (! s.sustOn) s.sustLong = k.sustain == 2;   // sustain was off: take the tab's length
                else if (k.sustain == 2) s.sustLong = true;     // both on: the longer one wins
                s.sustOn = true;
            }
            if (k.vibSlowHeavy) { s.vibOn = true; s.vibHeavy = true; s.vibFast = false; }
        }
        return s;
    }

    void noteOn (int division, int key)
    {
        // the Percussion's pulse detector hears the upper keys and the lower ones coupled to the Swell tabs
        if (key >= 0 && key < kNumKeys && (division == kUpper || (division == kLower && settings.s2gOn)))
        {
            perc.strike();
            percussMX1.strike();
            piano.strike();
            if (repeatKeying() && settings.repeatTogether)   // so does the plain repeat
            {
                if (settings.strikeSynced) repeatKick = (int) (std::min (kRepeatPulse, 0.5 * repeatClock()) * sr);
                else repeatTime = 0.0;
            }
        }
        if (division == kUpper && key >= 0 && key < kNumKeys)  { upperHeld[key] = true; firingDirty = marimbaDirty = true; }
        if (division == kLower && key >= 0 && key < kNumKeys)
        {
            lowerHeld[key] = true;
            firingDirty = true;
        }
        if (division == kPedal && key >= 0 && key < kNumPedals)
        {
            // the pedal that sounds is struck each time it goes down, also while its last note still rings or ended only now
            if (std::none_of (pedalHeld, pedalHeld + key, [] (bool held) { return held; })) pedStruck = true;
            pedalHeld[key] = true;
        }
    }

    void noteOff (int division, int key)
    {
        if (division == kUpper && key >= 0 && key < kNumKeys)  { upperHeld[key] = false; firingDirty = marimbaDirty = true; }
        if (division == kLower && key >= 0 && key < kNumKeys)
        {
            lowerHeld[key] = false;
            firingDirty = true;
        }
        if (division == kPedal && key >= 0 && key < kNumPedals) pedalHeld[key] = false;
    }

    void allNotesOff()
    {
        for (int division : { kUpper, kLower, kPedal }) allNotesOff (division);
    }

    void allNotesOff (int division)
    {
        if (division == kUpper) { std::memset (upperHeld, 0, sizeof (upperHeld)); marimbaDirty = true; }
        if (division == kLower) std::memset (lowerHeld, 0, sizeof (lowerHeld));
        if (division == kPedal) std::memset (pedalHeld, 0, sizeof (pedalHeld));
        firingDirty = true;
    }

    // Golden Harp footswitch (the GAK25H's, on the expression pedal): held, one sweep up the chord
    void setHarpSwitch (bool on) noexcept
    {
        if (on == harpSwitch) return;
        harpSwitch = on;
        harpTime = 0.0;
        if (! on && harpMask != 0) { harpMask = 0; firingDirty = true; }   // releasing it resets the ramp
    }

    void setGlideSwitch (bool on)
    {
        if (on && ! glideSwitch) glideDrive = 1.0f; // AUTO: the 10 MFD glide capacitor starts charging
        glideSwitch = on;
    }

    // The engine's own tube stages (tube/TubeAmp.h), used by render (out, n): Drive comes from the
    // Settings, the oversampling and the pre-amps' tube from here. The plugin passes its own TubeAmp instead.
    void setAmpOversampling (int factor) noexcept { ownTube.setOversampling (factor); }
    void setPreampTube (int index) noexcept { ownTube.setPreampTube (index); }

    void setWowPedal (float p) { wowPedal = p; }   // 0..1, heard while settings.pedalWow is on
    void setExpression (float e) { expressionTarget = std::clamp (e, 0.0f, 1.0f); }

    // Mono render; the caller copies to as many channels as it likes.
    // The peak of each manual (Swell, Great) since the last call, as heard (after volume tab,
    // expression shoe and master), and start over. Audio thread.
    void takeMeterPeaks (float& upper, float& lower) noexcept
    {
        upper = meterUpper; lower = meterLower;
        meterUpper = meterLower = 0.0f;
    }

    void render (float* out, int numSamples) { render (out, numSamples, ownTube); }

    // The organ, with the tube stages (Drive, oversampling: tube/TubeAmp.h) at their places
    // in the console: the manuals' pre-amp before Brilliance, the power amp at the end.
    //
    // Line mode (lineGreat != nullptr; owner, 2026-12-09): the manuals come out apart, as line
    // signals. 'out' gets the Swell (upper chassis) and 'lineGreat' the Great (lower chassis); the
    // pedal goes to both at -3 dB (on the organ it feeds both amplifiers straight, so the two
    // together are about as loud as before). A line output has no Drive: neither the pre-amp nor
    // the power amp are on it (owner: "line mode has no drive"). Brilliance, the expression
    // shoe and the master act on each line the same way. Without lineGreat nothing changes.
    // With linePedal too (owner, 2026-12-10: "an individual output" for the pedal) the pedal leaves
    // both manual lines and comes out alone on linePedal, at full level (as it sits in the whole
    // organ), through the same Brilliance / shoe / master chain with filters of its own.
    //
    // With lineSymph (owner, 2026-12-26) the Symphonizers (the synthesizer, the strings and the Choir) leave the
    // keyboards that play them and come out there, at the level they have beside them; the Wow Wow, a voice of
    // the Swell, stays. The lines together are the same sound with it or without it.
    //
    // Stereo (owner, 2026-12-20): with outR (and lineGreatR in Line) the right channels are written
    // too. They equal the left ones, bit for bit, except while the Multi-Channel Chorus sounds with
    // settings.chorusStereo: then everything after the chorus (pre-amp, Brilliance, shoe, power amp,
    // or the line chain) runs twice, the left on the Main phaser, the right on the Leslie phaser,
    // like the GAK's two amplifiers. The second chain starts as a copy of the first and runs on
    // for 2 s after the chorus has faded, so the two meet again before it stops.
    void render (float* out, int numSamples, tube::TubeAmp& tube, float* lineGreat = nullptr, float* linePedal = nullptr,
                 float* outR = nullptr, float* lineGreatR = nullptr, float* lineSymph = nullptr)
    {
        if (firingDirty) updateFiring();
        const bool stereoOk = outR != nullptr && (lineGreat == nullptr || lineGreatR != nullptr);
        // the Ensemble: its rocker, or the H25-4's Symphonic Strings, whose only way out it is (the
        // rocker: the whole registration and the GAK strings, only while it is on)
        ensFluteTarget = settings.ensembleMode != 0 ? 1.0f : 0.0f;
        ensUpTarget = settings.ensembleManual != 2 ? 1.0f : 0.0f;
        ensLoTarget = settings.ensembleManual != 0 ? 1.0f : 0.0f;
        ensTibTarget = settings.ensTibia ? 1.0f : 0.0f;
        ensReedTarget = settings.ensReed ? 1.0f : 0.0f;
        if (! ensemble.active()) { ensFluteGain = ensFluteTarget; ensUpGain = ensUpTarget; ensLoGain = ensLoTarget; ensTibGain = ensTibTarget; ensReedGain = ensReedTarget; }   // silent: nothing to fade
        ensemble.setCircuit (settings.ensembleCircuit);
        // on the MX-1 the Flute Chorus takes the flutes through its two-channel chorus as well, at its slow speed (or the Celeste's)
        flutePair.set (settings.ensembleCircuit == 1 && ensemble.currentCircuit() == 1 && settings.ensembleMode != 0 && settings.ensTibia,
                       settings.ensembleMode == 2 ? StereophazeMX1::Celeste : StereophazeMX1::Slow);
        ensemble.setMode (settings.ensembleMode != 0 ? settings.ensembleMode : (sym.h25StringsActive() ? 1 : 0));
        // the Ensemble's speakers this block (written only while they sound; the caller adds them)
        ensBuffers = ensOut[0][0] != nullptr && ensOut[0][1] != nullptr;
        phazeHere = ensBuffers && stereophaze.active();
        ensWrote = ensBuffers && (ensemble.active() || phazeHere || flutePair.active());
        // Line: each keyboard's Ensemble on its own output
        ensApart = ensWrote && lineGreat != nullptr && ensOut[1][0] != nullptr && ensOut[2][0] != nullptr
                   && (lineSymph == nullptr || ensOut[3][0] != nullptr);
        if (stereoTail > 0 || mainRun) tubeR.followSettings (tube);
        stillBlock (lineGreat == nullptr, tube, numSamples);
        symphApart = lineGreat != nullptr && lineSymph != nullptr;
        // the two amplifiers (whole organ only): where each source goes, and whether the Main
        // amplifier's chain runs this block (see ampBlock)
        if (lineGreat == nullptr) ampBlock (stereoOk, tube, numSamples);
        else mainRun = false;
        // External: a panned source keeps only its side of the Ensemble, so what goes left and what goes right pass
        // through it apart; with everything at the centre the two are the same, and one is enough (after a short tail:
        // the two must hold the same again)
        if (! ensWrote || lineGreat != nullptr || ! stereoOk || ! settings.chorusStereo) ensPanTail = 0;
        else if (! (gainsAtDefault() && mirrorMix == 1.0f && mirrorTarget == 1.0f)) ensPanTail = ensPanTailLen;
        else ensPanTail = std::max (0, ensPanTail - numSamples);
        ensPanned = ensPanTail > 0;
        ensemble.setChannels (ensApart ? (symphApart ? 4 : 3) : ensPanned ? 2 : 1, ensPanned);

        const double vibRate = settings.vibFast ? 7.0 : 5.6;
        const float vibDepthCents = settings.vibHeavy ? 20.0f : 9.0f;
        const float pedSusDecay = cPedSusDecay;
        // a key line holds its sustain capacitor only while the Manual Sustain tab is on
        // each key line holds its own sustain capacitor (.33, the top 8 keys .22) while Manual Sustain is on
        // the Golden Harp footswitch also closes the Sustain Med contact (GAK25H Dwg. 1) while it is held
        const bool harpSus = harpSwitch && ! settings.sustOn;
        const bool sus = settings.sustOn || harpSus;
        const float lineDecayLow = harpSus ? cHarpSusDecay : (sus ? cSusDecay : cOffDecay);
        const float lineDecayTop = harpSus ? cHarpSusDecayTop : (sus ? cSusDecayTop : cOffDecay);

        // another generator: the tones have faded out (below), it changes between two blocks, they fade in again
        if (gen.model() != settings.generator && genFade == 0.0f)
        {
            const bool throughMX1 = gen.model() == GenMX1 || settings.generator == GenMX1;
            gen.setModel (settings.generator);
            chiff.setModel (settings.generator);
            tuneCoils();
            resetCoils();
            pathsMoving = true;
            if (throughMX1) { lastGlide = -1.0f; perc.reset(); percussMX1.reset(); }   // another glide (all notes equal) and another percussion
        }
        const int gm = gen.model();
        const float genFadeTo = gen.model() == settings.generator ? 1.0f : 0.0f;
        const float genFadeStep = (float) (1.0 / (kGeneratorFade * sr));

        unsigned footMask[3] = { 0, 0, 0 };
        computeFootageMasks (footMask);
        // the divider tones this block can read (the others are not worked out: see ToneGenerator::tick)
        uint64_t toneNeed[2] = { 0, 0 }, lampNeed[2] = { 0, 0 }, lamp4Need[2] = { 0, 0 };
        if (gen.hasLamps()) computeToneNeed (footMask, toneNeed, lampNeed, lamp4Need);
        else                computeToneNeed (footMask, toneNeed, toneNeed, toneNeed);
        pedalWow.set (settings.pedalWow, wowPedal);
        chiff.prepareBlock (settings.chiff, upperHeld, repeatKeying() || repeatMix != 0.0f, toneNeed);
        // the Symphonizers: only while lit or still fading; their keys need the organ's tones (the pedal
        // first: the synthesizer on the pedals reads the tones of its key)
        {
            int lowest = -1;
            for (int p = 0; p < kNumPedals; ++p) if (pedalHeld[p]) { lowest = p; break; }
            sym.setPedal (lowest);
        }
        sym.prepareBlock (symUpper, lowerHeld, toneNeed);
        const bool brassActive = sym.brassRunning(), stringsActive = sym.stringsRunning();
        const float upperCancelTarget = sym.upperCancelTarget(), lowerCancelTarget = sym.lowerCancelTarget();
        // the keys whose state can change this block (outside them every level is 0 and stays 0)
        const KeyRange upperLive = liveKeys ([this] (int k) { return upperHeld[k] || envUpper[k] != 0.0f; });
        const KeyRange lowerLive = liveKeys ([this] (int k) { return lowerHeld[k] || envLower[k] != 0.0f || greatCap[k] != 0.0f; });
        KeyRange firingLive = liveKeys ([this] (int k) { return ! isParked (k); });
        const bool diode = settings.diodeKeying;
        KeyRange diodeLive = diode ? liveKeys ([this] (int k) { return swellKeyed (k) || swellCap[k] != 0.0f; }) : KeyRange {};
        const bool diodeLong = sus && ! harpSus && settings.sustLong;
        const bool keysMX1 = diode && settings.keyingMX1;
        const float diodeBias = keysMX1 ? 0.0f : diodeLong ? kBiasLong : kBiasLine;
        const float diodeCtl = diodeLong ? (keysMX1 ? kControlLongMX1 : kControlOpen) : sus ? (keysMX1 ? controlMX1 (settings.sustainMX1) : kControlMed) : keysMX1 ? kControlOffMX1 : kControlOff;
        // the MX-1's mutations are keyed straight by the decoder, without the sustain's capacitor
        const unsigned mutations = (1u << F513) | (1u << F223) | (1u << FNazard) | (1u << F135) | (1u << F113);
        const unsigned mutationMask = keysMX1 ? footMask[0] & mutations : 0u;
        // Marimba Repeat: while its tab is on, or until the tab's switch-over has faded; otherwise
        // the upper collectors go straight to the tabs, as on the Festival, and nothing changes
        const bool repeatActive = repeatKeying() || repeatMix != 0.0f;
        const double repeatPeriod = repeatClock();

        for (int n = 0; n < numSamples; ++n)
        {
            // ---------------- vibrato oscillator (V67B), glide (vibrato line)
            vibPhase += vibRate / sr;
            if (vibPhase >= 1.0) vibPhase -= 1.0;
            const float vibSin = (float) std::sin (6.283185307179586 * vibPhase);

            // CONT: the switch drives the line directly. AUTO: through the 10 MFD, so it fades.
            if (! glideSwitch)         glideDrive = 0.0f;
            else if (settings.glideAuto) glideDrive = flushPitchState (glideDrive * cGlideAuto);
            else                       glideDrive = 1.0f;
            const bool glideActive = glideDrive > 0.5f;

            // Glide in the Vibrato position stops V67B itself, and with it the Swell Trem, which is
            // fed from the V67B plate (Dwg. 6: .1 MFD / 1M / 270K, Swell Trem tab, .047 to V69B).
            // In the Normal position V67B keeps running: the line is held at B+, the trem goes on.
            const float oscTarget = (glideActive && settings.glideVibrato) ? 0.0f : 1.0f;
            oscAmp = flushPitchState (oscAmp + (oscTarget - oscAmp) * (oscTarget > oscAmp ? cVibReturn : cOscStop));

            const float vibTarget = settings.vibOn ? 1.0f : 0.0f;
            vibAmt = flushPitchState (vibAmt + (vibTarget - vibAmt) * (vibTarget > vibAmt ? cVibReturn : cSmooth));

            const float glideTarget = settings.glideVibrato ? 0.0f : glideDrive;
            const int lineCap = settings.vibOn ? 1 : 0; // the 10 MFD vibrato capacitor is on the line
            glideAmt = flushPitchState (glideAmt + (glideTarget - glideAmt) * (glideTarget > glideAmt ? cGlideDown[lineCap] : cGlideUp[lineCap]));

            glideSoft = flushPitchState (glideSoft + (glideAmt - glideSoft) * cGlideSoft);
            // The vibrato goes with the glide the way the circuit takes it away (owner chose this by
            // ear, 2026-12-13, over a 4 ms cut): in the Normal position the line moving to B+ takes the
            // C2 diodes out of the vibrato as it goes (74 ms with the vibrato on), in the Vibrato
            // position the vibrato signal is V67B itself, so it dies with the oscillator (26 ms).
            const float vibDepth = vibAmt * oscAmp * (1.0f - glideAmt);
            // The vibrato moves the twelve masters together; the glide drops each one by its own amount
            // (kGlideSpread). lastPitchMul is their middle, for whatever does not come from a master.
            const double cents = vibDepth * vibDepthCents * vibSin - glideSoft * kGlideDepth[settings.glideWhole ? 1 : 0];
            if (cents != lastCents || glideSoft != lastGlide)
            {
                lastCents = cents;
                lastGlide = glideSoft;
                lastPitchMul = std::pow (2.0, cents / 1200.0);
                for (int fam = 0; fam < 12; ++fam)
                    masterMul[fam] = glideSoft == 0.0f || gm == GenMX1 ? lastPitchMul
                                   : lastPitchMul * std::exp2 (-glideSoft * kGlideSpread[settings.glideWhole ? 1 : 0][fam] / 1200.0);
            }
            gen.tick (masterMul, toneNeed, lampNeed, lamp4Need);
            if (genFade != genFadeTo)
                genFade = genFadeTo > genFade ? std::min (1.0f, genFade + genFadeStep) : std::max (0.0f, genFade - genFadeStep);

            // ---------------- doubler coils (DBLR): tuned on the V1 master tones themselves, so
            // what leaves a coil is just another tone. It is keyed and collected like any other
            // tone, and therefore also goes through the flute low-pass groups and the triode filters.
            for (int c = 0; c < 2; ++c)
            {
                float first[12], second[12];
                coilA[c].bp (gen.sq + firstMasterOf (gm), first);
                coilB[c].bp (first, second);
                for (int m = 0; m < 12; ++m) coilTone[c][m] = kDoublerGain * second[m];
            }
            if (genFade != 1.0f)
            {
                for (float& t : gen.sq) t *= genFade;
                for (float& t : gen.lamp) t *= genFade;
                for (float& t : gen.lamp4) t *= genFade;
                for (auto& row : coilTone) for (float& t : row) t *= genFade;
            }

            // ---------------- keying: direct contacts
            if (! diode)
                for (int k = upperLive.lo; k < upperLive.hi; ++k)
                    envUpper[k] = keyEnvelope (envUpper[k], upperHeld[k]);
            if (diode) tickGreatKeying (lowerLive);
            else
                for (int k = lowerLive.lo; k < lowerLive.hi; ++k)
                    envLower[k] = settings.accompSust && ! lowerHeld[k] ? ringOn (envLower[k], k) : keyEnvelope (envLower[k], lowerHeld[k]);
            if (repeatActive) tickRepeat (repeatPeriod);
            if ((marimbaOn || marimbaMX1() || percussRepeatMX1()) && tickRepeatMX1 (repeatPeriod) && diode)
                diodeLive = liveKeys ([this] (int k) { return swellKeyed (k) || swellCap[k] != 0.0f; });

            // Golden Harp: a group of keyers starts or ends its pulse: new drives for the firing points
            if ((harpSwitch || harpMask != 0) && tickHarp())
            {
                updateFiring();
                firingLive = liveKeys ([this] (int k) { return ! isParked (k); });
                if (diode) diodeLive = liveKeys ([this] (int k) { return swellKeyed (k) || swellCap[k] != 0.0f; });
            }

            // ---------------- keying: the 8'-4'-2' firing system (neons)
            // Swell Trem and Swell Cancel work on the upper key buss, so only on the keys held on it.
            tremGain += ((settings.swellTrem ? 1.0f - kTremDepth * oscAmp * (0.5f + 0.5f * vibSin) : 1.0f) - tremGain) * cSmooth;
            cancelGain = atRest (cancelGain + ((settings.swellCancel ? 0.0f : 1.0f) - cancelGain) * cSmooth);
            const float busGain = tremGain * cancelGain;
            tickFiringSupply (busGain);
            // Dwg. 3: every held key ties its line to its bar through its own 10K; S2G (56K + neon),
            // AOC (33K + neon) and the chime contacts feed a line through their own resistor, only
            // while they are above it (the neons pass one way). The bars have next to no capacitance,
            // so each bar's voltage is solved together with the lines on it, one backward Euler step.
            float num[2] { bussV * busGain * kGBar, bussV * busGain * kGBar }, den[2] { kGBar, kGBar };
            for (int k = firingLive.lo; k < firingLive.hi; ++k)
            {
                FiringPoint& p = point[k];
                const int b = k < kBarSplit ? 0 : 1;
                const float cap = ! sus ? kCKeyNoSustain : (k >= kTopKeysFirst ? kCKeyTop : kCKeyLow);
                const float drive = std::max (p.ext, p.chime * barV[b]);
                const float gIn = drive > p.line ? (p.ext >= p.chime * barV[b] ? p.extG : kGChime) : 0.0f;
                const float c = p.c = dt / cap;
                p.n = p.line + c * gIn * drive;
                p.d = 1.0f + c * (gIn + kGKeyLoad + (p.onBar ? kGKey : 0.0f));
                p.drv = drive;
                if (p.onBar) { num[b] += kGKey * p.n / p.d; den[b] += kGKey * (p.d - c * kGKey) / p.d; }
            }
            barV[0] = num[0] / den[0];
            barV[1] = num[1] / den[1];
            for (int k = firingLive.lo; k < firingLive.hi; ++k)
            {
                FiringPoint& p = point[k];
                const float bar = barV[k < kBarSplit ? 0 : 1];
                // a released line that has run down below the neons' voltage is silent: park it
                if (! p.onBar && p.drv <= 0.0f && p.line < kNeonOffset * 0.8f && p.pac < kNeonOffset * 0.8f && p.amp < 1.0e-6f)
                {
                    p.line = p.pac = p.amp = pointAmp[k] = 0.0f;
                    continue;
                }
                if (p.onBar)               p.line = (p.n + p.c * kGKey * bar) / p.d;
                else if (p.drv > p.line)   p.line = p.n / p.d;
                // released, the line runs down on its sustain capacitor (times fitted to recordings)
                else p.line = std::max (p.drv, p.line * (k >= kTopKeysFirst ? lineDecayTop : lineDecayLow));

                // The tone plates swing up to the pac voltage, and the neons pass only what lies above
                // their maintaining voltage, so the tone grows from nothing once the pac is past it.
                p.pac = atRest (p.pac + (p.line - p.pac) * cPac);
                p.amp = atRest (p.amp + (std::max (0.0f, (p.pac - kNeonOffset) * kNeonScale) - p.amp) * cNeon);
                if (! diode) pointAmp[k] = p.amp;   // (else tickSwellKeying's)
            }
            // H25R: every upper key, direct and 8'-4'-2' alike, is keyed by its own capacitor
            if (diode) tickSwellKeying (diodeLive, diodeBias, diodeCtl, busGain);
            if (mutationMask != 0)
                for (int k = diodeLive.lo; k < diodeLive.hi; ++k) envMutation[k] = std::min (envUpper[k], keyEnvelope (envMutation[k], swellKeyed (k)));

            // ---------------- collectors
            for (auto& x : collector) x = 0.0f;
            if (mutationMask != 0) project (envMutation, mutationMask, KeyedDirect, diodeLive, repeatActive ? repeatGain : nullptr);
            project (envUpper, footMask[0] & ~mutationMask, KeyedDirect, diode ? diodeLive : upperLive, repeatActive ? repeatGain : nullptr);
            project (pointAmp, footMask[1], KeyedByNeon, diode ? diodeLive : firingLive, repeatActive ? repeatGain : nullptr);
            project (envLower, footMask[2], KeyedLower, lowerLive);

            // ---------------- tabs -> quality control chassis
            if (pathsMoving) updatePaths();
            chassis[0].clearInputs();
            chassis[1].clearInputs();
            paths[gm].run (collector, [this] (int manual, int input, float x) { chassis[manual].in[input] += x; });

            float upperOut = chassis[0].process (gm == GenMX1);
            if (chiff.active())   // with the flutes: their speakers, Percussion and Ensemble
            {
                const float puff = chiff.process (gen.sq, repeatActive ? repeatGain : nullptr, kRepeatGroupOfKey.group);
                chassis[0].fluteSum += puff;
                upperOut += puff;
            }
            if (perc.active() && gm != GenMX1)
            {
                float reeds = upperOut - chassis[0].fluteSum;
                perc.process (chassis[0].fluteSum, reeds);
                upperOut = chassis[0].fluteSum + reeds;
            }
            if (gm == GenMX1 && percussMX1.active()) upperOut += percussMX1.process (collector);   // with its reeds
            upperOut += piano.process (chassis[0].in[PianoOut], gm == GenMX1);   // with the reeds and strings, past the Percussion: it has its own
            if (upperCancelGain != 1.0f || upperCancelTarget != 1.0f)
            {
                upperCancelGain += (upperCancelTarget - upperCancelGain) * cSmooth;
                if (std::fabs (upperCancelGain - upperCancelTarget) < 1.0e-6f) upperCancelGain = upperCancelTarget;
                upperOut *= upperCancelGain;
            }
            const bool chorusActive = chorus.active();
            if (chorusActive) chorus.tick();
            // the stereo width glides to its target while the chorus sounds (nothing of it is heard otherwise)
            {
                const float target = settings.chorusStereo ? 1.0f : 0.0f;
                if (! chorusActive) width = target;
                else if (width != target)
                {
                    width += (target - width) * cWidth;
                    if (std::fabs (target - width) < 1.0e-5f) width = target;
                }
            }
            const bool st = stereoOk && lineGreat != nullptr && stereoStep (chorusActive, tube);
            float upperFlute = chassis[0].fluteSum * (upperCancelGain != 1.0f || upperCancelTarget != 1.0f ? upperCancelGain : 1.0f);
            float lowerOut = chassis[1].process (gm == GenMX1);
            if (lowerCancelGain != 1.0f || lowerCancelTarget != 1.0f)
            {
                lowerCancelGain += (lowerCancelTarget - lowerCancelGain) * cSmooth;
                if (std::fabs (lowerCancelGain - lowerCancelTarget) < 1.0e-6f) lowerCancelGain = lowerCancelTarget;
                lowerOut *= lowerCancelGain;
            }
            float lowerFlute = chassis[1].fluteSum * (lowerCancelGain != 1.0f || lowerCancelTarget != 1.0f ? lowerCancelGain : 1.0f);
            if (pedalWow.active())
            {
                pedalWow.tick();
                upperOut = pedalWow.process (0, upperOut); upperFlute = pedalWow.process (1, upperFlute);
                lowerOut = pedalWow.process (2, lowerOut); lowerFlute = pedalWow.process (3, lowerFlute);
            }
            sym.setOrganPitch (lastPitchMul);
            const auto ex = sym.process (symUpper, lowerHeld, gen.sq, ensApart || ensPanned, ! ensBuffers);
            // without the speaker channels (no right outputs), what goes only through the Ensemble joins the brass
            const float synthOut = ensBuffers ? ex.brass : ex.brass + ex.ensStrings;
            // the brass line: the synthesizer with the keyboard that plays it, the Wow Wow with the upper one
            const float brassLower = synthOut * sym.synthShare (0) + ex.parts[0], brassUpper = synthOut * sym.synthShare (1) + ex.wow + ex.parts[1],
                        brassPedal = synthOut * sym.synthShare (2) + ex.parts[2];
            const float brassOut = synthOut + ex.wow + (ex.parts[0] + ex.parts[1] + ex.parts[2]);
            const float strLower = ex.strLower, strUpper = ex.strUpper;
            const float strMain = ex.strMainLower + ex.strMainUpper;   // the Ensemble's Channel 1 share

            // ---------------- pedal
            const float pedalOut = renderPedal (pedSusDecay);

            // ---------------- volume tabs, Brilliance, expression shoe, power amp
            // The volume tabs and the master glide to their new gain (4 ms) instead of stepping, so
            // switching them, automating the master or moving it from a MIDI knob does not click.
            const float organVol = settings.organVolSolo ? 1.0f : 0.7f;
            swellGain += ((settings.swellVolFull ? 1.0f : 0.6f) * organVol - swellGain) * cSmooth;
            greatGain += ((settings.greatVolFull ? 1.0f : 0.6f) * organVol - greatGain) * cSmooth;
            masterGain = atRest (masterGain + (settings.master - masterGain) * cSmooth);
            // the VU meters (editor): each manual's peak after its volume tab, the shoe and the
            // master (the shoe's gain of the sample before); only read here, the sound is untouched
            {
                const float m = lastExpressionGain * masterGain;
                meterUpper = std::max (meterUpper, std::fabs (upperOut * swellGain + brassUpper + strUpper) * m);
                meterLower = std::max (meterLower, std::fabs (lowerOut * greatGain + brassLower + strLower) * m);
            }
            // the flutes leave the organ's way here, for the two sides of the MX-1's electronic rotor; the Ensemble still has them
            const float upperAll = upperOut, lowerAll = lowerOut, upperFluteAll = upperFlute, lowerFluteAll = lowerFlute;
            if (phazeHere)
            {
                const float away = stereophaze.tick();
                phazeIn[0] = upperFlute * away * swellGain;
                phazeIn[1] = lowerFlute * away * greatGain;
                upperOut -= upperFlute * away; upperFlute -= upperFlute * away;
                lowerOut -= lowerFlute * away; lowerFlute -= lowerFlute * away;
            }
            if (lineGreat != nullptr)
            {
                // the synthesizer goes with the keyboard that plays it (owner, 2026-12-23: each keyboard on its own
                // output), beside the organ's own sound of that keyboard; on the pedals, wherever the pedal goes
                // (or, with an output of the Symphonizers' own, all of them there and only the Wow Wow here)
                const float synthPed = brassActive && ! symphApart ? brassPedal : 0.0f;
                const float synthSwell = (symphApart ? ex.wow : brassUpper) * kLinePedal, synthGreat = symphApart ? 0.0f : brassLower * kLinePedal;
                const bool stringsHere = stringsActive && ! symphApart;
                const float ped = linePedal != nullptr ? 0.0f : (pedalOut + synthPed) * kLinePedal;
                brillianceMix = atRest (brillianceMix + ((settings.brillianceFull ? 1.0f : 0.0f) - brillianceMix) * cSlow);
                expression = atRest (expression + (expressionTarget - expression) * cSlow);
                const float eGain = expressionGain();
                auto line = [&] (float v, Output o) { return outputs[o].process (v, brillianceA, brillianceMix, expression, eGain) * masterGain; };
                // the chorus works on each manual's line (the flute and reed/string channels only)
                float swellLine, greatLine, swellLineR = 0.0f, greatLineR = 0.0f;
                if (st)
                {
                    chorus.processPair (upperOut * swellGain, 0, width, swellLine, swellLineR);
                    chorus.processPair (lowerOut * greatGain, 1, width, greatLine, greatLineR);
                }
                else
                {
                    swellLine = chorusActive ? chorus.process (upperOut * swellGain, 0) : upperOut * swellGain;
                    greatLine = chorusActive ? chorus.process (lowerOut * greatGain, 1) : lowerOut * greatGain;
                }
                // the strings go with their keyboard's line, at the level the pedal has there
                float swellIn = brassActive ? swellLine + ped + synthSwell : swellLine + ped;
                float greatIn = brassActive ? greatLine + ped + synthGreat : greatLine + ped;
                if (stringsHere) { swellIn += strUpper * kLinePedal; greatIn += strLower * kLinePedal; }
                out[n] = line (swellIn, OutMain);
                lineGreat[n] = line (greatIn, OutGreat);
                if (linePedal != nullptr)
                    linePedal[n] = line (pedalOut + synthPed, OutPedal);
                if (symphApart)
                {
                    float symph = brassActive ? (synthOut * (sym.synthShare (0) + sym.synthShare (1)) + (ex.parts[0] + ex.parts[1])) * kLinePedal + brassPedal : 0.0f;
                    if (stringsActive) symph += (strLower + strUpper) * kLinePedal;
                    lineSymph[n] = line (symph, OutSymph);
                }
                if (st)
                {
                    float swellInR = brassActive ? swellLineR + ped + synthSwell : swellLineR + ped;
                    float greatInR = brassActive ? greatLineR + ped + synthGreat : greatLineR + ped;
                    if (stringsHere) { swellInR += strUpper * kLinePedal; greatInR += strLower * kLinePedal; }
                    outR[n] = line (swellInR, OutMainR);
                    lineGreatR[n] = line (greatInR, OutGreatR);
                }
                else if (stereoOk) { outR[n] = out[n]; lineGreatR[n] = lineGreat[n]; }
                if (ensWrote) ensembleSample (n, upperAll, lowerAll, upperFluteAll, lowerFluteAll, ex, stringsActive, linePedal == nullptr, eGain);
                continue;
            }

            // the manuals' pre-amps (V72A, V77), one per manual, with Drive at their grids; then the
            // volume tabs and the chorus; the pedal joins after them
            float x, xR = 0.0f, extraR = 0.0f;
            float extra = pedalOut;
            float held = 1.0f;   // by the limiter
            if (limiter.active())
                held = limiter.next (upperOut * swellGain + lowerOut * greatGain + pedalOut + (brassActive ? brassOut : 0.0f) + (stringsActive ? strLower + strUpper : 0.0f));
            if (! mainRun && ampDefault)
            {
                // one amplifier, as before the stereo rockers (everything on the Leslie amplifier)
                float u = upperOut * held, l = lowerOut * held;
                tube.manuals (u, l);
                x = u * swellGain + l * greatGain;
                if (chorusActive) x = chorus.process (x, 0);   // Multi-Channel Chorus: on the manuals only
                // the brass comes in with the pedal, at the main mixing pre-amps (GAK25H Schematic 11)
                // the strings likewise (the Freeman's output goes into an amplifier's input, not the manuals')
                if (brassActive) extra += brassOut;
                if (stringsActive) extra += strLower + strUpper;
            }
            else
            {
                // the two amplifiers: each source's share for the Leslie (x) and the Main (xR), each
                // with a pair of pre-amps of its own (a family sent to one amplifier only goes
                // through that one's)
                for (int i = 0; i < 4; ++i)
                {
                    gainL[i] += (targetL[i] - gainL[i]) * cWidth;
                    gainM[i] += (targetM[i] - gainM[i]) * cWidth;
                    if (std::fabs (targetL[i] - gainL[i]) < 1.0e-5f) gainL[i] = targetL[i];
                    if (std::fabs (targetM[i] - gainM[i]) < 1.0e-5f) gainM[i] = targetM[i];
                }
                mainMix += (mainTarget - mainMix) * cWidth;
                if (std::fabs (mainTarget - mainMix) < 1.0e-5f) mainMix = mainTarget;
                mirrorMix += (mirrorTarget - mirrorMix) * cWidth;
                if (std::fabs (mirrorTarget - mirrorMix) < 1.0e-5f) mirrorMix = mirrorTarget;
                ampDefault = ! mainRun && mainMix == 0.0f && mirrorMix == mirrorTarget && gainsAtDefault();
                float uL, lL, uM, lM;
                if (gainL[0] == gainL[1] && gainM[0] == gainM[1] && gainL[2] == gainL[3] && gainM[2] == gainM[3])
                {
                    uL = gainL[0] * upperOut; lL = gainL[2] * lowerOut;   // by manual (the Lincolnwood's rockers)
                    uM = gainM[0] * upperOut; lM = gainM[2] * lowerOut;
                }
                else
                {
                    // by family too (the GAK's): the flutes (Tibia) and the rest (Reed/String/Diapason)
                    const float upperRest = upperOut - upperFlute, lowerRest = lowerOut - lowerFlute;
                    uL = gainL[0] * upperFlute + gainL[1] * upperRest; lL = gainL[2] * lowerFlute + gainL[3] * lowerRest;
                    uM = gainM[0] * upperFlute + gainM[1] * upperRest; lM = gainM[2] * lowerFlute + gainM[3] * lowerRest;
                }
                uL *= held; lL *= held; uM *= held; lM *= held;
                tube.manuals (uL, lL);
                float a = uL * swellGain + lL * greatGain, b = 0.0f;
                if (mainRun)
                {
                    tubeR.manuals (uM, lM);
                    b = uM * swellGain + lM * greatGain;
                }
                const float d = mainMix;
                // outside the built-in Leslie, the Main side plays the Leslie's sound while it has
                // nothing of its own (so the chorus there has its two phasers, and the switch is smooth)
                const float mirror = settings.chorusStereo ? mirrorMix : 0.0f;
                if (mainRun) b += mirror * a;
                if (chorusActive)
                {
                    // each amplifier its own phaser (GAK25H Dwg. 6); one amplifier alone: as before
                    const float w = std::max (width, d);
                    if (mainRun)
                    {
                        float unused;
                        chorus.processPair (a, 0, w, unused, a);
                        chorus.processPair (b, 1, w, b, unused);
                    }
                    else a = chorus.process (a, 0);
                }
                x = a; xR = b;
                const float brass = brassActive ? brassOut : 0.0f;
                if (settings.chorusStereo)
                {
                    // External (owner, 2026-12-24: Left, Centre and Right mean the same for everything): the strings
                    // and the synthesizer sit where the rockers put the reeds and strings of the keyboard that plays
                    // them; the pedal, which has no rocker, always at the centre, and the synthesizer on the pedals with it
                    const float strL = stringsActive ? strLower : 0.0f, strU = stringsActive ? strUpper : 0.0f;
                    const float bU = brassActive ? brassUpper : 0.0f, bL = brassActive ? brassLower : 0.0f, bP = brassActive ? brassPedal : 0.0f;
                    const float lU = leftShare (1), lL = leftShare (3);
                    extra = pedalOut + ((bU * gainL[1] + bL * gainL[3] + bP) + (strL * gainL[3] + strU * gainL[1]));
                    extraR = pedalOut + ((bU * lU + bL * lL + bP) + (strL * lL + strU * lU));
                }
                else
                {
                    // the pedal to both amplifiers (Lincolnwood p. 319); the brass to the Main (GAK25H:
                    // its output goes to the Main pre-amps Q62, Q63); the strings' Ensemble apart, its
                    // Channel 1 on the Main. With the Main amplifier idle, all of them on the Leslie.
                    const float strAll = stringsActive ? strLower + strUpper : 0.0f, strM = stringsActive ? strMain : 0.0f;
                    extra += brass * (1.0f - d) + (strAll - strM * d);
                    extraR = d * (pedalOut + brass + strM);
                }
            }
            extra *= held;
            extraR *= held;
            float still = 0.0f;
            if (stillRun)
            {
                // the pedal leaves the Leslie amplifier for one of its own (setStillPedal)
                stillMix += (stillTarget - stillMix) * cWidth;
                if (std::fabs (stillTarget - stillMix) < 1.0e-5f) stillMix = stillTarget;
                still = pedalOut * held * stillMix;
                extra -= still;
            }
            x = outputs[OutMain].couple (x) + tube.pedal (extra);

            expression = atRest (expression + (expressionTarget - expression) * cSlow);
            const float eGain = expressionGain();

            // Brilliance Normal: 270K in series with the expression shoe, a variable capacitor that
            // makes a capacitive divider with the grid's capacitors; the 270K sees about the two in
            // series, which is the grid's capacitance times the divider ratio, so the corner rises as
            // the shoe closes: 3 kHz with the shoe open, ~10x higher near closed (softer = brighter).
            brillianceMix = atRest (brillianceMix + ((settings.brillianceFull ? 1.0f : 0.0f) - brillianceMix) * cSlow);
            if (eGain != lastBrillianceGain) { lastBrillianceGain = eGain; lastBrillianceA = 1.0f - std::exp (-twoPiOverSr * (float) kBrillianceHz / eGain); }
            x = outputs[OutMain].process (x, lastBrillianceA, brillianceMix, expression, eGain);
            // power amp: the 7591 push-pull with its feedback; the output comes down by half the Drive
            x = tube.power (x);
            out[n] = x * masterGain;
            if (stillRun)
                stillOut[n] = tubeStill.power (outputs[OutStill].process (tubeStill.pedal (still), lastBrillianceA, brillianceMix, expression, eGain)) * masterGain;

            if (mainRun)
            {
                // the Main amplifier: the same chain with states of its own
                xR = outputs[OutMainR].couple (xR) + tubeR.pedal (extraR);
                xR = outputs[OutMainR].process (xR, lastBrillianceA, brillianceMix, expression, eGain);
                outR[n] = tubeR.power (xR) * masterGain;
            }
            else if (stereoOk) outR[n] = out[n];
            if (ensWrote) ensembleSample (n, upperAll, lowerAll, upperFluteAll, lowerFluteAll, ex, stringsActive, false, eGain);
        }
    }

    // The Ensemble (H25-4, see EnsembleBBD.h): render writes its two speaker channels into these, from
    // sample 0 of the block, while it sounds; ensembleWrote() then says so and the caller plays them
    // beside the Leslie (the H25's chorus speakers have amplifiers of their own). In Line, given the
    // Great's and the pedal's too, each keyboard's goes to its own (owner, 2026-12-23: Line keeps every
    // keyboard on its own output); otherwise all of it is in the first two.
    void setEnsembleOutputs (float* l, float* r, float* greatL = nullptr, float* greatR = nullptr,
                             float* pedalL = nullptr, float* pedalR = nullptr, float* symphL = nullptr, float* symphR = nullptr) noexcept
    {
        ensOut[0][0] = l; ensOut[0][1] = r;
        ensOut[1][0] = greatL; ensOut[1][1] = greatR;
        ensOut[2][0] = pedalL; ensOut[2][1] = pedalR;
        ensOut[3][0] = symphL; ensOut[3][1] = symphR;
    }
    bool ensembleWrote() const noexcept { return ensWrote; }
    int choirVowel() const noexcept { return sym.choirVowel(); }   // the D575 Choir's vowel (0 AE .. 5 AH)

    // The Main amplifier's chain runs this block (whole organ): its output is in outR. Otherwise
    // outR is a copy of out and the Main amplifier is silent.
    bool mainAmpRunning() const noexcept { return mainRun; }

    // The pedal on an amplifier of its own, for speakers that stand still beside a Leslie that turns the whole sound (the
    // 14L-2S; H25R-1 Dwg. 8: pedal -> Bass amplifier -> two 12"). While 'apart' (and until it has faded) render writes that
    // amplifier's sound into 'buffer' and stillPedalWrote() says so; the Leslie amplifier then has the rest. The Main
    // amplifier keeps its own pedal. Not in Line.
    void setStillPedal (float* buffer, bool apart) noexcept { stillOut = buffer; stillTarget = buffer != nullptr && apart ? 1.0f : 0.0f; }
    bool stillPedalWrote() const noexcept { return stillRun; }
    bool chorusStereoRunning() const noexcept { return stereoTail > 0 || mainRun; }   // tests

    // Marimba Repeat speed: the GAK's range per bus (VR3), and the periods tempo sync may ask for
    static constexpr double kRepeatHzMin = 4.3, kRepeatHzMax = 10.6;     // the GAK's range, per bus (VR3)
    static constexpr double kRepeatMinPeriod = 0.02, kRepeatMaxPeriod = 4.0; // what tempo sync may ask for

    // The same for the Percussion under the plain repeat (its period is Settings::strikePeriod).
    void syncPercussion (double phase) noexcept { perc.sync (phase); }

    // The same for the synthesizer's Repeat and Tremolo (their periods are in Settings::synth).
    void syncSynth (double repeatPhase, double tremPhase) noexcept { sym.syncSynth (repeatPhase, tremPhase); }

    // Tempo sync: where the repeat clock is in its period (0..1), from the DAW's position. Called
    // before render while the transport plays; the clock then runs on at the period of the settings.
    void syncRepeat (double phase) noexcept
    {
        if (! settings.repeatOn || ! (phase >= 0.0 && phase < 1.0)) return;
        repeatTime = phase * repeatClock();
    }

    // The keying pulses are on the upper manual. Not with the plain repeat and the Percussion together:
    // there the Percussion's own multivibrator repeats, as on the GAK.
    bool repeatKeying() const noexcept { return settings.repeatOn && ! (settings.repeatTogether && settings.percussion > 0) && ! marimbaMX1(); }
    // The MX-1's own (see tickRepeatMX1)
    bool marimbaMX1() const noexcept { return settings.repeatOn && ! settings.repeatTogether && settings.diodeKeying && settings.keyingMX1; }
    bool percussRepeatMX1() const noexcept { return settings.repeatOn && settings.repeatTogether && settings.percussion > 0 && settings.generator == GenMX1; }
    // The period of the keying clock: one strike (plain) or one of each group (Marimba).
    double repeatClock() const noexcept
    {
        return std::clamp (settings.repeatTogether ? settings.strikePeriod : marimbaMX1() ? 2.0 * settings.strikePeriod : settings.repeatPeriod, kRepeatMinPeriod, kRepeatMaxPeriod);
    }

    // --------------------------------------------------------------- test hooks
    float firingLevel (int key) const { return point[key].amp; }
    bool symphonizerKey (int key) const { return symUpper[key]; }   // tests
    float upperKeyLevel (int key) const { return settings.diodeKeying ? pointAmp[key] : point[key].amp; }   // tests
    float lowerKeyLevel (int key) const { return envLower[key]; }                                          // tests
    bool diodeKeyAwake (int key) const { return swellCap[key] != 0.0f || greatCap[key] != 0.0f; }          // tests
    bool brassActive() const noexcept { return sym.brassActive(); }   // tests: the brass still working
    bool stringsActive() const noexcept { return sym.stringsActive(); }
    // keys of the two manuals whose direct keying envelope is not at rest (exactly 0), plus the pedal's
    int envelopesAwake() const noexcept
    {
        int n = pedEnv != 0.0f ? 1 : 0;
        for (int k = 0; k < kNumKeys; ++k) n += (envUpper[k] != 0.0f) + (envLower[k] != 0.0f);
        return n;
    }
    // how far the glide has pulled one master down, in cents (0 = C ... 11 = B)
    float glideCents (int fam = 0) const { return glideSoft * (float) glideDepth (settings.glideWhole, fam); }

    // How far the glide drops each of the twelve masters, C to B, in cents: a semitone on Half (the manual's
    // "approximately a semi tone", p. 315), a whole tone on Whole (the mod Garth Hudson of The Band had on his
    // Lowreys), and on every note a little more or less than that (owner, 2026-12-23, after playing both: the
    // literal depth, with slight variations around it).
    // Which notes go further comes from the parts: the glide switch makes the diode of each master's 6KM8 put its C2
    // into the tank, next to C1 (Dwg. 2A), so the drop goes with C2 / C1, and both come in a few standard values
    // (table in the corner of Dwg. 2B; the scan smears some digits, the Heritage DSO's Drawing 2 has the same table):
    //   C1, uF:  F F# .022 | G G# .018 | A A# B C .015 | C# D .01 | D# E .0082
    //   C2, uF:  F F# G .0033 | G# A A# .0027 | B C C# .0022 | D D# E .0018
    // By those alone the drop would be 600 log2 (1 + 0.506 C2 / C1): 62 to 91 cents, 74 on average. The 0.506 is
    // fitted to a recorded Lincolnwood (Jerry Allen); it hangs on the tap of coil L1, which is not printed.
    // Half: parts were good to 10 %, so no two organs were alike, and this is one that such parts can give, moved to
    // the literal depth. It is not a typical one (those spread about 40 cents, the owner found that too much and 12
    // too little): it spreads 27, and was picked because each master stays within 14 cents of the one a fifth above.
    // The Quint and the Tone Color take their fifth from that other master, so with a big difference there one key
    // alone sounds out of tune while the glide is held.
    // Whole: nobody published the parts of Garth Hudson's mod, so this is a hypothesis: one more standard capacitor in
    // parallel with each C2, the one that comes nearest to a whole tone on that note,
    //   uF:  F F# .0082 | G .0056 | G# .0068 | A A# .0047 | B C .0056 | C# .0027 | D .0033 | D# E .0022
    // which puts the twelve notes within 14 cents of each other (three times every C2 would put them 75 apart, and a
    // C major chord nearly turned minor while the glide was held). Both tables add up to zero.
    static constexpr double kGlideDepth[2] = { 100.0, 200.0 };
    static constexpr double kGlideSpread[2][12] = {
        { -13.7,  3.0, 9.4, 12.7,  5.7, -14.2, 0.6, -3.5, -0.3,  8.6,  0.0, -8.3 },
        {   4.9, -5.5, 1.6, -6.3, -6.3,   5.9, 5.9, -4.0,  7.7, -4.4, -4.4,  4.9 } };
    static constexpr double glideDepth (bool whole, int fam) noexcept { return kGlideDepth[whole ? 1 : 0] + kGlideSpread[whole ? 1 : 0][fam]; }
    float vibOscAmp() const { return oscAmp; }              // V67B (vibrato and Swell Trem) running: 1

private:
    // One sample of the Ensemble: both manuals after their volume tabs, every tab (owner, 2026-12-22: the
    // H25 took only its flutes, through its Flute Chorus tab; here the rocker takes the whole registration,
    // strings and reeds too), and the Symphonizers' strings; its three outputs follow the shoe and the master (the
    // H25's chorus amplifiers are behind the expression regulators): output 1 on the Main (centre, here
    // both sides at -3 dB), outputs 2 and 3 on Chorus I (left) and Chorus II (right).
    // With each keyboard's apart (Line), the same per keyboard: 0 the upper manual, 1 the lower, 2 the pedal
    // (only the synthesizer when the pedals play it), 3 the Symphonizers when they have an output of their own; pedalOnBoth: there is no
    // pedal output, so it goes with both manuals.
    // Panned (External): 0 what goes to the left, 1 what goes to the right, and each side takes only its own, so Left
    // or Right keeps one side of the effect, as with the Multi-Channel Chorus.
    void ensembleSample (int n, float upperManual, float lowerManual, float upperFlute, float lowerFlute,
                         const Symphonizers::Out& ex, bool stringsActive, bool pedalOnBoth, float eGain) noexcept
    {
        ensembleOut (n, upperManual, lowerManual, upperFlute, lowerFlute, ex, stringsActive, pedalOnBoth, eGain);
        if (! phazeHere) return;
        const float g = eGain * masterGain * kStereophazeLevel;
        for (int c = 0; c < StereophazeMX1::kChannels; ++c)
        {
            float left, right;
            stereophaze.process (c, phazeIn[c], left, right);
            auto* const* to = ensOut[ensApart ? c : 0];   // in Line, each keyboard's on its own output
            to[0][n] += left * g;
            to[1][n] += right * g;
        }
    }
    void ensembleOut (int n, float upperManual, float lowerManual, float upperFlute, float lowerFlute,
                         const Symphonizers::Out& ex, bool stringsActive, bool pedalOnBoth, float eGain) noexcept
    {
        const int channels = ensApart ? (symphApart ? 4 : 3) : 1;
        float o[EnsembleBBD::kChannels][EnsembleBBD::kPhases] {};
        if (ensemble.active())
        {
            if (ensFluteGain != ensFluteTarget)
            {
                ensFluteGain += (ensFluteTarget - ensFluteGain) * cSlow;
                if (std::fabs (ensFluteGain - ensFluteTarget) < 1.0e-5f) ensFluteGain = ensFluteTarget;
            }
            if (ensUpGain != ensUpTarget) { ensUpGain += (ensUpTarget - ensUpGain) * cSlow; if (std::fabs (ensUpGain - ensUpTarget) < 1.0e-5f) ensUpGain = ensUpTarget; }
            if (ensLoGain != ensLoTarget) { ensLoGain += (ensLoTarget - ensLoGain) * cSlow; if (std::fabs (ensLoGain - ensLoTarget) < 1.0e-5f) ensLoGain = ensLoTarget; }
            if (ensTibGain != ensTibTarget) { ensTibGain += (ensTibTarget - ensTibGain) * cSlow; if (std::fabs (ensTibGain - ensTibTarget) < 1.0e-5f) ensTibGain = ensTibTarget; }
            if (ensReedGain != ensReedTarget) { ensReedGain += (ensReedTarget - ensReedGain) * cSlow; if (std::fabs (ensReedGain - ensReedTarget) < 1.0e-5f) ensReedGain = ensReedTarget; }
            float upper = upperManual * ensUpGain * swellGain, lower = lowerManual * ensLoGain * greatGain;
            if (ensTibGain != 1.0f || ensReedGain != 1.0f)
            {
                // by family: the flutes (each chassis' flute sum) and the rest of the manual
                const float upperFl = upperFlute * ensUpGain * swellGain, lowerFl = lowerFlute * ensLoGain * greatGain;
                upper = ensTibGain * upperFl + ensReedGain * (upper - upperFl);
                lower = ensTibGain * lowerFl + ensReedGain * (lower - lowerFl);
            }
            const float strLower = stringsActive ? ex.strLower : 0.0f, strUpper = stringsActive ? ex.strUpper : 0.0f;
            float in[EnsembleBBD::kChannels] {};
            if (ensPanned)
            {
                const float upperFl = ensTibGain * upperFlute * ensUpGain * swellGain, lowerFl = ensTibGain * lowerFlute * ensLoGain * greatGain;
                const float source[4] = { upperFl * ensFluteGain, (upper - upperFl + strUpper) * ensFluteGain + ex.ensStrings,
                                          lowerFl * ensFluteGain, (lower - lowerFl + strLower) * ensFluteGain + ex.ensLower };
                in[0] = in[1] = ex.ensPedal;
                for (int i = 0; i < 4; ++i) { in[0] += leftShare (i) * source[i]; in[1] += gainL[i] * source[i]; }
            }
            else if (! ensApart) in[0] = (upper + lower + (strLower + strUpper)) * ensFluteGain + ex.ensStrings;
            else if (symphApart)
            {
                in[0] = upper * ensFluteGain;
                in[1] = lower * ensFluteGain;
                in[3] = (strLower + strUpper) * ensFluteGain + ex.ensStrings + ex.ensLower + ex.ensPedal;
            }
            else
            {
                const float ped = pedalOnBoth ? ex.ensPedal * kLinePedal : 0.0f;
                in[0] = (upper + strUpper) * ensFluteGain + ex.ensStrings + ped;
                in[1] = (lower + strLower) * ensFluteGain + ex.ensLower + ped;
                in[2] = pedalOnBoth ? 0.0f : ex.ensPedal;
            }
            ensemble.process (in, o);
        }
        const float g = eGain * masterGain * kEnsembleLevel;
        if (flutePair.active())
        {
            const float gp = flutePair.tick() * eGain * masterGain * kFlutePair;
            const float up = ensTibGain * upperFlute * ensUpGain * swellGain, low = ensTibGain * lowerFlute * ensLoGain * greatGain;
            float in[2] { up, low }, l[2] {}, r[2] {};
            if (ensPanned) { in[0] = leftShare (0) * up + leftShare (2) * low; in[1] = gainL[0] * up + gainL[2] * low; }
            else if (! ensApart) { in[0] = up + low; in[1] = 0.0f; }
            for (int c = 0; c < 2; ++c) flutePair.copies (c, in[c], l[c], r[c]);
            // each keyboard's on its own output in Line; panned, each side keeps only its own
            pairL[0] = l[0] * gp; pairR[0] = (ensPanned ? r[1] : r[0]) * gp;
            pairL[1] = ensApart ? l[1] * gp : 0.0f; pairR[1] = ensApart ? r[1] * gp : 0.0f;
        }
        else pairL[0] = pairR[0] = pairL[1] = pairR[1] = 0.0f;
        if (ensPanned)
        {
            ensOut[0][0][n] = (o[0][0] * 0.7071f + o[0][1]) * g;
            ensOut[0][1][n] = (o[1][0] * 0.7071f + o[1][2]) * g;
            ensOut[0][0][n] += pairL[0]; ensOut[0][1][n] += pairR[0];
            return;
        }
        for (int c = 0; c < channels; ++c)
        {
            ensOut[c][0][n] = (o[c][0] * 0.7071f + o[c][1]) * g;
            ensOut[c][1][n] = (o[c][0] * 0.7071f + o[c][2]) * g;
            if (c < 2) { ensOut[c][0][n] += pairL[c]; ensOut[c][1][n] += pairR[c]; }
        }
    }

    // Once per block (whole organ): each source's targets for the two amplifiers, from the rockers,
    // and whether the Main amplifier's chain runs. Sources: 0 Swell flutes, 1 Swell reeds (and the
    // rest), 2 Great flutes, 3 Great reeds. A source goes where its manual's rocker and its family's
    // rocker send it: at Both (Centre) a rocker leaves it to the other; Main and Leslie together
    // (Left and Right) give both. The chain starts as a copy of the Leslie amplifier's outside the built-in
    // Leslie (its side plays the same until it has something of its own), from rest inside it; it
    // runs on 2 s after it is no longer needed, so it can fall silent (or meet the Leslie side).
    void ampBlock (bool stereoOk, const tube::TubeAmp& tube, int numSamples) noexcept
    {
        static constexpr int kManualOf[4] = { 0, 0, 1, 1 }, kFamilyOf[4] = { 2, 3, 2, 3 };
        bool anyMain = false;
        // All four rockers on Both is the neutral: the sound as it was before them (both amplifiers
        // hear the same, so outside the built-in Leslie the two sides are equal). Any other setting is
        // strict outside the built-in Leslie: Main on the left, Leslie on the right, Both on both.
        const bool neutral = settings.stereo[0] == Settings::kAmpBoth && settings.stereo[1] == Settings::kAmpBoth
                             && settings.stereo[2] == Settings::kAmpBoth && settings.stereo[3] == Settings::kAmpBoth;
        for (int i = 0; i < 4; ++i)
        {
            const int m = settings.stereo[kManualOf[i]], f = settings.stereo[kFamilyOf[i]];
            // Both (Centre outside the built-in Leslie) leaves the source to the other rocker; two that
            // disagree (Main and Leslie, Left and Right) give both. Until 2026-12-21 Leslie was the one
            // that left it to the other and Both added the Leslie: with Both the default, one rocker moved
            // alone changed nothing (owner: the pan rockers left everything in the centre).
            const int place = m == Settings::kAmpBoth ? f : (f == Settings::kAmpBoth || f == m ? m : Settings::kAmpBoth);
            bool toMain, toLeslie;
            if (neutral) { toMain = false; toLeslie = true; }
            else
            {
                toMain = place != Settings::kAmpLeslie;
                toLeslie = place != Settings::kAmpMain;
            }
            if (! stereoOk) { toMain = false; toLeslie = true; }   // one output: everything on one amplifier
            targetL[i] = toLeslie ? 1.0f : 0.0f;
            targetM[i] = toMain ? 1.0f : 0.0f;
            anyMain = anyMain || toMain;
        }
        mainTarget = anyMain ? 1.0f : 0.0f;
        mirrorTarget = neutral ? 1.0f : 0.0f;
        const bool chorusPair = settings.chorusStereo && chorus.active();
        const bool strictOutside = settings.chorusStereo && ! neutral;   // Leslie alone on the right, the left silent
        const bool need = stereoOk && (anyMain || mainMix != 0.0f || chorusPair || strictOutside || (settings.chorusStereo && mirrorMix != mirrorTarget));
        if (! stereoOk) { mainRun = false; mainTail = 0; }
        else if (need)
        {
            if (! mainRun)
            {
                if (settings.chorusStereo)
                {
                    tubeR = tube;   // a plain copy: the tube models are shared, nothing is allocated
                    tubeR.resetPreamps();   // the Leslie's sound comes in after them; they start with nothing
                    outputs[OutMainR] = outputs[OutMain];
                    chorus.copyChain (0, 1);
                }
                else
                {
                    tubeR = tube; tubeR.reset();
                    outputs[OutMainR].reset();
                }
            }
            mainRun = true;
            mainTail = stereoTailLen;
        }
        else if (mainRun)
        {
            mainTail -= numSamples;
            if (mainTail <= 0) { mainRun = false; mainTail = 0; }
        }
        if (! gainsAtDefault() || mainMix != 0.0f || mainRun) ampDefault = false;
    }

    void stillBlock (bool whole, tube::TubeAmp& tube, int numSamples) noexcept
    {
        if (! whole || stillOut == nullptr) { stillRun = false; stillMix = 0.0f; stillTail = 0; return; }
        if (stillTarget != 0.0f || stillMix != 0.0f)
        {
            if (! stillRun) { tubeStill = tube; tubeStill.reset(); outputs[OutStill].reset(); }   // a plain copy: nothing is allocated
            stillRun = true;
            stillTail = stereoTailLen;
        }
        else if (stillRun && (stillTail -= numSamples) <= 0) stillRun = false;
        if (stillRun) tubeStill.followSettings (tube);
    }

    // External: how much of a source goes to the left (gainL: to the right)
    float leftShare (int source) const noexcept { return gainM[source] + mirrorMix * gainL[source]; }

    bool gainsAtDefault() const noexcept
    {
        for (int i = 0; i < 4; ++i)
            if (gainL[i] != 1.0f || gainM[i] != 0.0f || targetL[i] != 1.0f || targetM[i] != 0.0f) return false;
        return true;
    }

    // Line mode, once per sample: true while the two chains of each line run (the chorus wide, or the
    // 2 s after). Their start copies the left chain's state.
    bool stereoStep (bool chorusActive, const tube::TubeAmp& tube) noexcept
    {
        if (chorusActive && width > 0.0f)
        {
            if (stereoTail == 0)
            {
                tubeR = tube;   // a plain copy: the tube models are shared, nothing is allocated
                outputs[OutMainR] = outputs[OutMain];
                outputs[OutGreatR] = outputs[OutGreat];
            }
            stereoTail = stereoTailLen;
            return true;
        }
        if (stereoTail > 0) { --stereoTail; return true; }
        return false;
    }

    // The way out after the volume tabs, the same for every output: the coupling, the Brilliance rocker, the expression
    // shoe and the DC block. Each output keeps its own (Output), and only the ones in use run.
    struct OutputChain
    {
        void prepare (double sr)
        {
            coupling.setLP (kManualCouplingHz, sr);
            brilliance.setLP (kBrillianceHz, sr);
            bass.setLP (180.0, sr);
            dc.setLP (12.0, sr);
        }
        void reset() { coupling.reset(); brilliance.reset(); bass.reset(); dc.reset(); }

        // the manuals' coupling into the switching pre-amp (Festival p. 319, DSO Dwg. 7A): .01 into
        // 470K + 22K, and the pre-amp's 680K feedback through .02: a bass shelf, down 0.8 dB at
        // 65 Hz and 2.4 dB at 33 Hz (the pedal comes in straight through its 470K, after it)
        float couple (float x) noexcept { return x - coupling.lp (x) * kManualCouplingCut; }

        // brillianceA: the Brilliance filter's coefficient at this moment; mix: Normal (0) to Full (1)
        float process (float x, float brillianceA, float mix, float shoe, float shoeGain) noexcept
        {
            brilliance.a = brillianceA;
            const float dark = brilliance.lp (x);
            x = dark + (x - dark) * mix;
            x += bass.lp (x) * (1.0f - shoe) * 1.2f;   // bass boost network of the expression shoe
            return dc.hp (x * shoeGain);
        }

        OnePole coupling, brilliance, bass, dc;
    };
    // OutMain: the Leslie amplifier, or the Swell's line; OutMainR: the Main amplifier, or that line's right side
    enum Output { OutMain, OutMainR, OutGreat, OutGreatR, OutPedal, OutSymph, OutStill, kNumOutputs };

    struct KeyRange { int lo = 0, hi = 0; };   // keys lo .. hi - 1

    // One firing point (one key position of the upper 8'-4'-2'): the key line with its sustain
    // capacitor, the firing pac node behind 270K, and the neons that pass the tones.
    struct FiringPoint
    {
        float line = 0.0f;   // key line voltage (relative to B+)
        float pac = 0.0f;    // pac node: keys the divider tone plates and the neons
        float amp = 0.0f;    // tone level passed by the neons
        float ext = 0.0f;    // drive from Swell to Great or AOC (their own supplies), 0 = none
        float chime = 0.0f;  // drive from a chime contact, as a fraction of the buss
        float extG = 0.0f;   // conductance of the S2G / AOC feed (1/megohm)
        float n = 0.0f, d = 1.0f, drv = 0.0f, c = 0.0f; // this sample's backward Euler terms (render loop)
        bool onBar = false;  // upper key down: its line sits on the key buss bar
    };

    // One ladder of tone filters (kToneFilterHz): one low-pass per figure, and every collector or key group that needs a
    // figure adds into the same one. They are linear, so this is the same sound as a filter for each group.
    struct ToneFilters
    {
        void prepare (double sr) { for (int i = 0; i < kNumToneFilters; ++i) lp.set (i, kToneFilterHz[i], kToneFilterQ, sr); }
        void reset() { lp.reset(); }
        float process (const float* in) noexcept { return lp.lpSum (in, kSilent); }   // in: one input per figure
        static constexpr float kSilent = 1.0e-12f; // below this a collector carries no key
        SVFBank<kNumToneFilters> lp;
    };

    struct Chassis
    {
        void prepare (double sr)
        {
            flutes.prepare (sr);
            reeds.prepare (sr);
            strHP.setLP (90.0, sr);
            strLP.setLP (7000.0, sr);
            kinHP.setLP (kKinuraHpHz, sr);
            kinBP.set (kKinuraHz, kKinuraQ, sr);
            // Vox Humana coupling relative to the English Horn's (see kVox* below): 0.5 (s + w0) / (s + wm)
            const double w0 = 6.283185307179586 * kVoxZeroHz, wm = 6.283185307179586 * kVoxFloorHz;
            voxNet.setAnalog (0.0, kVoxHfRatio, kVoxHfRatio * w0, 0.0, 1.0, wm, sr);
            for (int i = 0; i < 4; ++i) h25rNet[i].setLP (kH25RNetHz[i], sr);
            flutesMX1.prepare (kFluteFiltersMX1, 4.4e3, sr);
            diapasonMX1.prepare (kDiapasonFiltersMX1, 2.2e3, sr);
            reedsMX1.prepare (sr); stringsMX1.prepare (sr); presetsMX1.prepare (sr);
        }
        void reset()
        {
            flutes.reset(); reeds.reset();
            strHP.reset(); strLP.reset();
            kinHP.reset(); kinBP.reset();
            voxNet.z1 = voxNet.z2 = 0.0;
            for (auto& n : h25rNet) n.reset();
            flutesMX1.reset(); diapasonMX1.reset(); reedsMX1.reset(); stringsMX1.reset(); presetsMX1.reset();
            clearInputs();
        }
        void clearInputs() { for (auto& x : in) x = 0.0f; }
        float process (bool mx1) noexcept   // mx1: on the MX-1's generator its filters are at work too
        {
            fluteSum = flutes.process (in + FluteIn);   // the flutes alone (the GAK's Tibia channel)
            if (mx1) fluteSum += flutesMX1.process (in + MX1FluteIn, kSilent);
            // Vox Humana: its coupling network, then the same 1700 filter grid as the English Horn
            const float vox = in[VoxIn], kin = in[KinuraIn];
            if (std::fabs (vox) >= kSilent || std::fabs (voxNet.z1) + std::fabs (voxNet.z2) >= 1.0e-9)
                in[ReedIn + Form1700 - Form212] += (float) voxNet.process ((double) vox);
            else voxNet.z1 = voxNet.z2 = 0.0;
            // the H25R's networks: Cello and Clarinet lose treble in theirs, Oboe and Vox Humana bass
            for (int i = 0; i < 4; ++i)
            {
                const float x = in[H25RNetIn + i];
                if (std::fabs (x) < kSilent && std::fabs (h25rNet[i].z) < 1.0e-9f) { h25rNet[i].reset(); continue; }
                in[kH25RNetTo[i]] += i < 2 ? h25rNet[i].lp (x) : h25rNet[i].hp (x);
            }
            float y = fluteSum + reeds.process (in + ReedIn);
            // Kinura 8' (GAK25H Dwg. 2): its coil network feeds the string preamp, like Cello and Violin
            float s = in[StringIn];
            if (std::fabs (kin) >= kSilent || std::fabs (kinBP.ic1) + std::fabs (kinBP.ic2) + std::fabs (kinHP.z) >= 1.0e-7f)
                s += kinBP.bp (kinHP.hp (kin)) * (float) (1.0 / kKinuraQ);   // unity gain at the coil's peak
            else { kinHP.reset(); kinBP.reset(); }
            y += strLP.lp (strHP.hp (s));
            if (mx1) y += diapasonMX1.process (in + MX1DiapasonIn, kSilent) + reedsMX1.process (in + MX1ReedIn, kSilent)
                         + stringsMX1.process (in + MX1StringIn, kSilent) + presetsMX1.process (in + MX1PresetIn, kSilent);
            return y;
        }

        // Kinura's coil network (GAK25H Dwg. 2): from the 8' emitter follower Q22 through .033 uF and
        // 6.8K into L2 (100 mH) with .015 uF and 10K to ground, then 390K to the string preamp.
        // Resonance 1/(2 pi sqrt(0.1 H * 15 nF)) = 4.11 kHz; Q = (6.8K || 10K) / (2 pi f L) = 1.57, the
        // most it can be (the coil's own resistance is not printed and would lower it). Below the
        // resonance L2 shorts the node, so .033 uF against 6.8K adds a first-order cut at 709 Hz.
        static constexpr double kKinuraHz   = 4109.0;
        static constexpr double kKinuraQ    = 1.57;
        static constexpr double kKinuraHpHz = 709.0;

        // Vox Humana 8' (Heritage DSO, Dwg. 5C): English Horn and Vox Humana both take the lower 8'
        // collector to the 1700 filter grid, the English Horn through 100 pF, the Vox Humana through
        // 4.7M in parallel with 50 pF. Into the filter's input the two act as currents, so the Vox is
        // the English Horn times Y_vox / Y_eh = 50/100 + 1 / (s 4.7M 100p): half as loud in the treble,
        // rising below 1/(2 pi 4.7M 50p) = 677 Hz, where the 4.7M passes what the capacitors block.
        // Where that rise stops depends on the filter's input impedance, which is not printed: 150 Hz
        // is an estimate (at most +7 dB on the lowest notes). The Festival chart lists both tabs alike.
        static constexpr double kVoxHfRatio = 0.5;
        static constexpr double kVoxZeroHz  = 677.0;
        static constexpr double kVoxFloorHz = 150.0;

        // The H25R's networks (Dwg. 6, 4 and 8), in the order CelloNet .. VoxNetH25R:
        //  - Cello: Q41's 27K || 120K with .0033 MFD to ground.
        //  - Clarinet: 27K || 470K + 68K against the filter's 150K, with .0033 MFD to ground.
        //  - Oboe: 800 MMF into the 1200 filter's 47K || 180K with .0015 MFD: a cut below 1870 Hz.
        //  - Vox Humana: 300 MMF into 1M || 1M.
        static constexpr double kH25RNetHz[4] = { 2190.0, 837.0, 1870.0, 1061.0 };
        static constexpr int kH25RNetTo[4] = { StringIn, ReedIn + Form1700 - Form212, ReedIn + Form1200 - Form212, ReedIn + Form1700 - Form212 };

        static constexpr float kSilent = ToneFilters::kSilent;
        ToneFilters flutes, reeds;
        float in[kNumChassisInputs] {};   // what the tabs' paths feed (ChassisInput)
        float fluteSum = 0.0f;   // last process(): its flute part (the rest are reeds, strings, diapasons)
        SVF kinBP;
        OnePole strHP, strLP, kinHP;
        Biquad voxNet;
        OnePole h25rNet[4];
        FluteBankMX1<kNumFluteFiltersMX1> flutesMX1;
        FluteBankMX1<kNumDiapasonFiltersMX1> diapasonMX1;
        ReedsMX1 reedsMX1;
        StringsMX1 stringsMX1;
        PresetsMX1 presetsMX1;
    };

    // One sample of the tabs' levels (4 ms glides, no click), and the gain of every path. Once no level moves any
    // more the gains stand still, and this is not called again until a tab moves.
    void updatePaths() noexcept
    {
        pathsMoving = false;
        auto glide = [this] (float& x, float target)
        {
            const float was = x;
            x = flushTail (x + (target - x) * cSmooth);
            if (x != was) pathsMoving = true;
        };
        for (int v = 0; v < kNumVoices; ++v) glide (voiceLevel[v], settings.voice[v]);
        float familyGain[kNumFamilies];
        for (int f = 0; f < kNumFamilies; ++f)
            familyGain[f] = 1.0f + (kSoloBoost[f] - 1.0f) * voiceLevel[kFamilySolo[f]];
        // Accomp 8' loads the Great's 8' groups; Solo 8' lifts the load, so with it down Accomp does nothing
        glide (accompGain, settings.accompSoft ? kAccompSoft : 1.0f);
        familyGain[FamGr8] = accompGain + (kSoloBoost[FamGr8] - accompGain) * voiceLevel[kFamilySolo[FamGr8]];

        float level[kNumVoices];
        for (int v = 0; v < kNumVoices; ++v)
        {
            level[v] = voiceLevel[v];
            if (v == kVoiceToneColor) level[v] *= voiceLevel[kVoiceQuint]; // Tone Color only plays with Quint on
            if (level[v] < 1.0e-5f) level[v] = 0.0f;
            else if (kVoiceFamily[v] != NoFamily) level[v] *= familyGain[kVoiceFamily[v]];
        }
        paths[gen.model()].setLevels (level);
    }

    // Sum the keyed tones of one keying system into its footage collectors.
    // (only the keys in 'live': the others have level 0)
    // groupGain (Marimba Repeat, upper manual only): the gain of each key's repeat group, or nullptr.
    void project (const float* env, unsigned mask, KeyingSystem keying, KeyRange live, const float* groupGain = nullptr) noexcept
    {
        if (mask == 0) return;
        const KeyMapTable& map = keyMap[gen.model()];
        const int firstMaster = firstMasterOf (gen.model());
        const bool lamps = keying == KeyedByNeon && gen.hasLamps();
        int keys[kNumKeys], numKeys = 0;   // the keys that sound, and how far each is open
        float open[kNumKeys];
        for (int k = live.lo; k < live.hi; ++k)
        {
            const float e = groupGain != nullptr ? env[k] * groupGain[kRepeatGroupOfKey.group[k]] : env[k];
            if (! (e < 1.0e-5f)) { keys[numKeys] = k; open[numKeys++] = e; }
        }
        // one footage at a time, its sums at hand until the last key: with a full organ this is most of the engine's work
        for (int f = 0; f < kNumFootages; ++f)
        {
            if ((mask & (1u << f)) == 0) continue;
            const ToneMap* const row = map[f];
            const float* const tones = ! lamps ? gen.sq : f == F4 ? gen.lamp4 : gen.lamp;
            float* const c = collector + collectorOf (keying, f, 0);
            float all = c[0], group[kCollectorSlots];   // group[0]: the keys without a flute group, not used
            for (int g = 1; g < kCollectorSlots; ++g) group[g] = c[g];
            group[0] = 0.0f;
            for (int i = 0; i < numKeys; ++i)
            {
                const ToneMap& tm = row[keys[i]];
                // a coil tone takes the same path as every other tone (flute groups, triode filters, string amp)
                const float tone = tm.coil != NoCoil ? coilTone[tm.coil - 1][tm.tone - firstMaster] : tones[tm.tone];
                const float s = tone * open[i];
                all += s;
                group[1 + (keying == KeyedLower ? tm.groupLower : tm.group)] += s;
            }
            c[0] = all;
            for (int g = 1; g < kCollectorSlots; ++g) c[g] = group[g];
        }
    }

    // Keys first..last + 1 for which live (k) holds (lo == hi: none).
    template <typename F> static KeyRange liveKeys (F&& live) noexcept
    {
        KeyRange r;
        int k = 0;
        while (k < kNumKeys && ! live (k)) ++k;
        if (k == kNumKeys) return r;
        r.lo = k;
        for (r.hi = kNumKeys; ! live (r.hi - 1); --r.hi) {}
        return r;
    }

    // A firing point at rest: no drive and nothing left on its line (the render loop parks it so);
    // it stays so until updateFiring gives it a drive.
    bool isParked (int k) const noexcept
    {
        const FiringPoint& p = point[k];
        return ! p.onBar && p.ext <= 0.0f && p.chime <= 0.0f && p.line == 0.0f && p.pac == 0.0f && p.amp == 0.0f && pointAmp[k] == 0.0f;
    }

    // A level that dies away towards zero with x += (0 - x) * c never gets there in float: once
    // x * c is below the smallest float step of x, x stops falling and stays, for good, a few hundred
    // times the smallest float (a denormal, slow to compute where flush-to-zero is off, as in the web
    // build), and its key never goes back to rest. Below kRestLevel it is set to exactly zero. The
    // output does not change by a single bit: the levels are read only from 1e-5 up (project(),
    // computeToneNeed(), the tab loop, renderPedal()), and when the level rises again its first step
    // x + (1 - x) * c rounds to the same float as from zero (x is under half a float step of c for
    // every c here, 1e-4 and up, so up to 400 kHz).
    static float flushTail (float x) noexcept { return std::fabs (x) < kRestLevel ? 0.0f : x; }
    static constexpr float kRestLevel = 1.0e-12f;

    // The vibrato and glide states (vibAmt, oscAmp, glideAmt, glideSoft, the AUTO glideDrive) die
    // away the same way and got stuck too: with flush-to-zero near 1e-35 (x * c is then a denormal,
    // flushed to zero), without it at a denormal. A stuck vibAmt moved the pitch by a few 1e-35 cents
    // every sample, so std::pow ran on every sample, for good, once the vibrato had been used and
    // turned off. They set the pitch of every tone, so they are flushed far lower than the levels:
    // below 1e-20 a state moves the pitch by under 2e-18 cents, a ten-thousandth of the smallest
    // step a double has at 1 (pitchMul), and the output stays the same to the bit (null test).
    static float flushPitchState (float x) noexcept { return std::fabs (x) < kPitchRest ? 0.0f : x; }
    static constexpr float kPitchRest = 1.0e-20f;

    // direct keying (key contacts): 1 ms in, 4 ms out
    // ---------------- H25R keying (owner, 2026-12-31; until then the GAK25H's, a smaller circuit of the same kind)
    // Lowrey H25R service manual, Dwg. 2 ("U.M. & L.M. diode keying"): the key contact puts the +22 V keying supply on
    // its key's capacitor, and that voltage opens the key's diode gates, one for each footage (39K -> diode -> 22K into
    // the collectors), so the tones follow it; 56K pulls the capacitor towards the bias line all the time.
    //   Swell: 56 ohm, 90 + 9 MFD, seven gates. A released key also discharges through 1.2K and its diode into the
    //   Sustain Control Line: -27 V with sustain off (gone in 65 ms, with a clean end), a zener with Med., nothing at all
    //   with Long, which also takes the bias from -27 to -7 V. The zener's voltage is not printed: 10 V is assumed, the
    //   note then falls 20 dB in 0.85 s (Long: 1.5 s, the organ's own keying 1.7 s).
    //   Manual Attack Slow puts 180 ohm in each of the four feeds of the key busses (a buss is three neighbouring keys,
    //   the first two; every fourth buss is on the same feed).
    //   Great: 100 ohm, 40 MFD, four gates, 1K and a diode to ground (its Accomp. Sustain tab opens that way: 20 dB in 0.9 s).
    static constexpr float kKeyingSupply = 22.0f, kGateDiode = 0.6f, kGateG = 1.0f / 61.0e3f, kBiasG = 1.0f / 56.0e3f;
    static constexpr float kBiasLine = -27.0f, kBiasLong = -7.0f, kBiasGreat = -7.0f;
    static constexpr float kControlOff = -27.0f, kControlMed = 10.0f, kControlOpen = 1.0e9f;
    static constexpr float kSlowFeedR = 180.0f;
    static constexpr int kKeyFeeds = 4;
    static constexpr int feedOfKey (int k) noexcept { return ((k + 1) / 3) % kKeyFeeds; }

    // one key's capacitor and what hangs on it, by backward Euler with the conductances that are on at its voltage
    struct DiodeKeyer
    {
        float gKey, gGates, gRelease, cap, bias;   // siemens, farad, the bias line a held key's level is set for
        float supplyV = kKeyingSupply, gBias = kBiasG;
        float h = 0.0f, div[8] {}, scale = 0.0f;   // dt / C; divisors: bit 0 key closed, bit 1 gates open, bit 2 releasing
        void prepare (double rate) noexcept
        {
            h = (float) (1.0 / rate) / cap;
            for (int on = 0; on < 8; ++on)
                div[on] = 1.0f / (1.0f + h * (gBias + ((on & 1) ? gKey : 0.0f) + ((on & 2) ? gGates : 0.0f) + ((on & 4) ? gRelease : 0.0f)));
            const float held = (supplyV * gKey + kGateDiode * gGates + bias * gBias) / (gKey + gGates + gBias);
            scale = 1.0f / (held - kGateDiode);    // a held key's level = 1
        }
        float step (float v, bool keyed, float supply, float line, float control) const noexcept
        {
            float i = line * gBias;
            int on = 0;
            if (keyed) { i += supply * gKey; on |= 1; }
            if (v > kGateDiode) { i += kGateDiode * gGates; on |= 2; }
            if (! keyed && v - kGateDiode > control) { i += (kGateDiode + control) * gRelease; on |= 4; }
            v = (v + h * i) * div[on];
            return ! keyed && v <= kGateDiode ? 0.0f : v;   // below the gates' diode drop it is silent: park it
        }
        float level (float v) const noexcept { return std::max (0.0f, v - kGateDiode) * scale; }
        float voltsFor (float amp) const noexcept { return amp > 0.0f ? amp / scale + kGateDiode : 0.0f; }
    };
    DiodeKeyer swellKeyer { 1.0f / 56.0f, 7.0f * kGateG, 1.0f / 1200.0f, 99.0e-6f, kBiasLine };
    DiodeKeyer greatKeyer { 1.0f / 100.0f, 4.0f * kGateG, 1.0f / 1000.0f, 40.0e-6f, kBiasGreat };
    const DiodeKeyer kH25RSwell = swellKeyer, kH25RGreat = greatKeyer;
    // The MX-1's. Swell (Dwg. 3): a transistor puts +20 V on the key's 47 uF through 82 ohm; the gates of its sustained footages (68K and 47K by
    // turns, 58K here) draw on it, and a released key runs down through 470 ohm and a diode into the Common Sustain Line. Its regulator stands
    // near -4 V with the sustain off, and follows the slider with it on (controlMX1): the key falls to 15 V at once with the slider at its top (Long),
    // to half of that with it in the middle, and from there only the gates empty it.
    // Great (Dwg. 9): 22 uF through 180 ohm, out through that and 1K, to ground, or with the sustain on to a fixed 11.2 V (4.7K and 3.3K across 24 V).
    // The leak to ground is an assumption, so that the last of it ends.
    static constexpr float kGateMX1 = 1.0f / 58.0e3f, kLeakMX1 = 1.0e-6f, kControlOffMX1 = -3.1f, kControlLongMX1 = 14.4f, kControlGreatMX1 = 10.6f;
    // the slider: 10K from +15 V, a diode and 22K to the regulator, 470K from there to -4 V; at its very bottom the diode shuts and the sustain is off
    static float controlMX1 (float slider) noexcept
    {
        constexpr float kShut = 0.05f;
        return slider >= kShut ? 14.35f * slider + 0.05f : kControlOffMX1 + (14.35f * kShut + 0.05f - kControlOffMX1) * slider / kShut;
    }
    const DiodeKeyer kMX1Swell { 1.0f / 82.0f, 5.0f * kGateMX1, 1.0f / 470.0f, 47.0e-6f, 0.0f, 20.0f, kLeakMX1 },
                     kMX1Great { 1.0f / 180.0f, 3.0f * kGateMX1, 1.0f / 1180.0f, 22.0e-6f, 0.0f, 20.0f, kLeakMX1 };

    // a key whose contact (or the Golden Harp / S2G / AOC / chime feed of its firing point) is closed
    bool swellKeyed (int k) const noexcept
    {
        return upperDown (k) || point[k].ext > 0.0f || point[k].chime > 0.0f;
    }

    // Who closed it, which its note keeps after it opens. Swell Trem and Swell Cancel work on the 8'-4'-2' of the Swell's own keys,
    // and Soft on Swell to Great and AOC is as far under Full as on the Lincolnwood (kFire330V, kFire430V).
    enum SwellBy : unsigned char { ByKey, ByBoth, ByFeed, ByFeedSoft };
    static constexpr float kSoftFeed = 0.7f;   // between the lines of the two supplies

    void tickSwellKeying (KeyRange live, float bias, float control, float busGain) noexcept
    {
        // the keying supply: straight +22 V, or behind 180 ohm shared by the closed keys of each feed
        const float volts = swellKeyer.supplyV;
        float supply[kKeyFeeds] { volts, volts, volts, volts };
        if (settings.attackSlow)
        {
            float g[kKeyFeeds], i[kKeyFeeds];
            for (int f = 0; f < kKeyFeeds; ++f) { g[f] = 1.0f / kSlowFeedR; i[f] = volts / kSlowFeedR; }
            for (int k = live.lo; k < live.hi; ++k)
                if (swellKeyed (k)) { const int f = feedOfKey (k); g[f] += swellKeyer.gKey; i[f] += swellCap[k] * swellKeyer.gKey; }
            for (int f = 0; f < kKeyFeeds; ++f) supply[f] = i[f] / g[f];
        }
        for (int k = live.lo; k < live.hi; ++k)
        {
            const bool keyed = swellKeyed (k);
            if (! keyed && swellCap[k] == 0.0f) { envUpper[k] = pointAmp[k] = 0.0f; continue; }
            if (keyed) swellBy[k] = upperDown (k) ? (point[k].ext > 0.0f || point[k].chime > 0.0f ? ByBoth : ByKey)
                                  : point[k].ext > 0.0f && point[k].ext < kSoftFeed ? ByFeedSoft : ByFeed;
            const float feed = swellBy[k] == ByFeedSoft ? kFire330V / kFire430V : 1.0f, bus = swellBy[k] == ByKey ? busGain : 1.0f;
            if (swellCap[k] == 0.0f) { feedGain[k] = feed; keyBus[k] = bus; }   // a new note starts there, a sounding one glides
            else { feedGain[k] += (feed - feedGain[k]) * cSmooth; keyBus[k] += (bus - keyBus[k]) * cSmooth; }
            swellCap[k] = swellKeyer.step (swellCap[k], keyed, supply[feedOfKey (k)], bias, control);
            envUpper[k] = swellKeyer.level (swellCap[k]) * feedGain[k];
            pointAmp[k] = envUpper[k] * keyBus[k];
        }
    }

    void tickGreatKeying (KeyRange live) noexcept
    {
        for (int k = live.lo; k < live.hi; ++k)
        {
            if (! lowerHeld[k] && greatCap[k] == 0.0f) { envLower[k] = 0.0f; continue; }
            greatCap[k] = greatKeyer.step (greatCap[k], lowerHeld[k], greatKeyer.supplyV, greatKeyer.bias, settings.accompSust ? (settings.keyingMX1 ? kControlGreatMX1 : kControlOpen) : 0.0f);
            envLower[k] = greatKeyer.level (greatCap[k]);
        }
    }

    // the organ is changed while notes sound: they go on from the level they have
    void handOverKeying (bool toDiodes, bool toMX1) noexcept
    {
        swellKeyer = toMX1 ? kMX1Swell : kH25RSwell;
        greatKeyer = toMX1 ? kMX1Great : kH25RGreat;
        swellKeyer.prepare (sr); greatKeyer.prepare (sr);
        for (int k = 0; k < kNumKeys; ++k)
        {
            swellCap[k] = toDiodes ? swellKeyer.voltsFor (std::max (envUpper[k], pointAmp[k])) : 0.0f;
            greatCap[k] = toDiodes ? greatKeyer.voltsFor (envLower[k]) : 0.0f;
            envMutation[k] = swellKeyed (k) ? envUpper[k] : 0.0f;
            swellBy[k] = ByKey; feedGain[k] = keyBus[k] = 1.0f;
        }
    }

    // The Great's Sustain on the Lincolnwood, which has none: its Swell's Sustain Med., the line running down on the key's
    // capacitor to where the neon goes out
    float ringOn (float env, int k) const noexcept
    {
        const float line = (env / kNeonScale + kNeonOffset) * (k >= kTopKeysFirst ? cHarpSusDecayTop : cHarpSusDecay);
        return env > 0.0f ? std::max (0.0f, (line - kNeonOffset) * kNeonScale) : 0.0f;
    }
    float keyEnvelope (float env, bool held) const noexcept
    {
        if (held) return env + (1.0f - env) * cDirectAtk;
        return flushTail (env - env * cDirectRel);
    }

    // The expression shoe's gain, worked out again only when the shoe moved (the same value then).
    float expressionGain() noexcept
    {
        if (expression != lastExpression) { lastExpression = expression; lastExpressionGain = 0.05f + 0.95f * std::pow (expression, 1.7f); }
        return lastExpressionGain;
    }

    // Every divider tone that project() can read during this block. A key is read only while its
    // level is at least 1e-5 (direct keying) or its firing point is not parked, and within one
    // block a key is neither pressed nor released: a released direct key only falls, and a parked
    // firing point with no drive stays parked (the drives are set by updateFiring, before the block). The Golden Harp is the
    // exception: its sweep fires the next group inside a block, so while it is held every note it can reach counts.
    void computeToneNeed (const unsigned* mask, uint64_t* need, uint64_t* lampNeed, uint64_t* lamp4Need) const noexcept   // lampNeed, lamp4Need: what the neons read, and those of the 4'
    {
        auto add = [&] (unsigned m, int k, uint64_t* to)
        {
            for (int f = 0; f < kNumFootages; ++f)
                if ((m & (1u << f)) != 0)
                {
                    const ToneMap& tm = keyMap[gen.model()][f][k];
                    if (tm.coil == NoCoil) to[tm.tone >> 6] |= (uint64_t) 1 << (tm.tone & 63);
                }
        };
        bool chord[12] {};
        if (harpSwitch)
            for (int k = 0; k <= kAocLowerLast; ++k) if (lowerHeld[k]) chord[k % 12] = true;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const bool harp = k >= kHarpFirst && k < kHarpFirst + 3 * kHarpGroups && chord[k % 12];
            const bool diodeOn = settings.diodeKeying && (harp || swellKeyed (k) || swellCap[k] != 0.0f || (marimbaMX1() && marimbaNote (k)));
            if (mask[0] != 0 && (settings.diodeKeying ? diodeOn : (upperHeld[k] || envUpper[k] >= 1.0e-5f))) add (mask[0], k, need);
            if (mask[2] != 0 && (lowerHeld[k] || envLower[k] >= 1.0e-5f)) add (mask[2], k, need);
            if (mask[1] != 0 && (settings.diodeKeying ? diodeOn : harp || ! isParked (k))) { add (mask[1] & ~(1u << F4), k, lampNeed); add (mask[1] & (1u << F4), k, lamp4Need); }
        }
    }

    void computeFootageMasks (unsigned* mask)
    {
        if (gen.model() == GenMX1 && percussMX1.active()) mask[percussMX1.third() ? 0 : 1] |= 1u << (percussMX1.third() ? FNazard : F4);
        for (int v = 0; v < kNumVoices; ++v)
        {
            if (settings.voice[v] <= 0.0f && voiceLevel[v] < 1.0e-5f) continue;
            const VoiceDef& vd = kVoices[v];
            if (rewiredOn (gen.model(), v))
            {
                for (const auto& c : ownWiringOf (gen.model()))
                    if (c.voice == v) mask[vd.manual == Lower ? 2 : (isDirectFootage (c.foot) ? 0 : 1)] |= 1u << c.foot;
                continue;
            }
            for (int c = 0; c < vd.numComps; ++c)
            {
                const Footage f = vd.comps[c].foot;
                const int sec = vd.manual == Lower ? 2 : (isDirectFootage (f) ? 0 : 1);
                mask[sec] |= 1u << f;
            }
        }
    }

    // ---------------- Marimba Repeat
    // Not on the Festival: the owner asked for it (2026-12-17) and pointed out that a marimba repeat is
    // not a percussion: some notes strike on the beat and the others off it. Taken from the Lowrey
    // GAK25H service manual (owner's link, Internet Archive "LowreyGAK25HServiceManual"), Dwg. 1
    // "Tone generators, repeat & diode keying", text p. 4 and troubleshooting p. 11:
    //  - Q13/Q14 REPEAT MULTIVIBRATOR, symmetric: 3.3K collectors, 1 MFD cross-coupling, each base
    //    through 68K + the 100K Repeat Speed Adj. VR3 (a dual trimmer): each half lasts
    //    0.69 x (68K .. 168K) x 1 MFD = 47 .. 116 ms. The two halves give "alternate negative pulses":
    //    each pulse train repeats every 94 .. 232 ms (4.3 .. 10.6 strikes a second), the second one
    //    half a period after the first. The Repeat Speed Control VR4 (500 ohm rheostat, 220 ohm) feeds it.
    //    Here the speed fader sets the period (free: the GAK's 4.3 .. 10.6 per bus), or the DAW's tempo
    //    does (sync: a note value between two strikes, and the clock follows the song position).
    //  - Q15/Q16 PULSE SHAPERS: each held on through 1M, kicked off through .068 by its multivibrator
    //    side: a pulse of 0.69 x 1M x .068 = 47 ms, whatever the speed; the collector (22K) rises into
    //    .12 MFD: 22K x .12 = 2.6 ms.
    //  - Q17/Q18 PULSE DRIVERS, Q19/Q20 PULSE KEYERS: the pulse switches the +22 V keying voltage onto
    //    Pulse #1 / Pulse #2, which feed the Upper Manual D.C. keyswitches (the Marimba Repeat tab puts
    //    them there instead of the steady supply). After the pulse, the 500 MFD behind D2/D3 holds the
    //    line and runs down into the 100 ohm 15 W load: 500 MFD x 100 = 50 ms. That fall is the mallet.
    //  - Each bus keys every other group of three notes ("every other group of 3 notes is dead or weak
    //    on upper keyboard" when Q13 or Q14 fails; the keyswitch busses split F F# G / G# A A#), as
    //    players describe it: F F# G and B C C# on one beat, G# A A# and D D# E on the other.
    // The multivibrator runs free while the tab is on (no key restarts it; that is the separate
    // percussion repeat). The keying gain
    // is taken as proportional to the line voltage. Every upper footage and both keying systems of the
    // Swell go through it (the GAK has no neon firing system); the Great and the pedal never do.
    //
    // Plain repeat (owner, 2026-12-23, asked for by a player of a Wandering Genie): the same pulse on both
    // lines at once, every note together, and a key restarts it, as on the later Lowreys (H25-4 Schematic 11,
    // D575 Schematics 6 and 7, whose Harmonic, Banjo and Guitar voices repeat this way).
    // With the Percussion on, the Marimba's pulses strike it too, or it would die away under them.
    void tickRepeat (double period) noexcept
    {
        // the tab moves the keyswitches from the steady supply to the pulse lines over a few ms: no click
        repeatMix = flushTail (repeatMix + ((repeatKeying() ? 1.0f : 0.0f) - repeatMix) * cSmooth);
        bool pulse[2] { false, false };
        if (repeatKeying())
        {
            // Pulse #1 first, as soon as the tab is on; Pulse #2 half a period later
            const double half = 0.5 * period, width = std::min (kRepeatPulse, half);
            pulse[0] = repeatTime < width;
            pulse[1] = repeatTime >= half && repeatTime < half + width;
            if (settings.repeatTogether)
            {
                if (repeatKick > 0) { --repeatKick; pulse[0] = true; }   // a key off the DAW's beat
                pulse[1] = pulse[0];
            }
            else if (settings.percussion > 0 && ((pulse[0] && ! repeatPulse[0]) || (pulse[1] && ! repeatPulse[1]))) { perc.strike(); percussMX1.strike(); }
            repeatTime += 1.0 / sr;
            if (repeatTime >= period) repeatTime -= period;
            if (repeatTime >= period) repeatTime = 0.0;   // the speed changed to a shorter period
        }
        else if (! marimbaMX1() && ! percussRepeatMX1()) { repeatTime = 0.0; repeatKick = 0; }
        for (int c = 0; c < 2; ++c)
        {
            repeatPulse[c] = pulse[c];
            if (pulse[c]) repeatKey[c] += (1.0f - repeatKey[c]) * cRepeatRise;   // the shaper's 2.6 ms
            else          repeatKey[c] = flushTail (repeatKey[c] * cRepeatFall);  // 500 MFD into 100 ohm
            repeatGain[c] = 1.0f + (repeatKey[c] - 1.0f) * repeatMix;
            if (repeatMix == 0.0f) { repeatGain[c] = 1.0f; repeatKey[c] = 0.0f; }  // steady supply again
        }
    }

    // The MX-1's Marimba Repeat (Dwg. 13 and text p. 131): no pulses on the keying lines, but the scanned keyboard itself. Every held key
    // is doubled an octave down, and of that row of notes, from the top, the odd ones are keyed in one half of the clock and the even ones in the
    // other: one held key alternates with its octave. The first key of a hand restarts the clock with the odd ones. Each turn is a new
    // keydown, so it strikes the Percussion too. Repeat Percuss. (here the plain repeat with the Percussion on) strikes that one alone.
    // True when the keyed notes changed.
    bool tickRepeatMX1 (double period) noexcept
    {
        const bool odd = marimbaMX1();
        bool changed = odd != marimbaOn, any = false;
        marimbaOn = odd;
        if (! odd && ! percussRepeatMX1()) return changed;
        if (marimbaDirty) for (int k = 0; k < kNumKeys && ! any; ++k) any = upperHeld[k];
        if (marimbaDirty && any && ! marimbaAny && ! settings.strikeSynced) repeatTime = 0.0;
        if (marimbaDirty) { marimbaAny = any; changed = true; }
        marimbaDirty = false;
        const int half = odd && repeatTime >= 0.5 * period ? 1 : 0;
        const bool turned = odd ? half != marimbaHalf : repeatTime < marimbaLast - 0.25 * period;   // (the DAW's position may nudge it)
        marimbaLast = repeatTime;
        marimbaHalf = half;
        if (turned && marimbaAny) percussMX1.strike();
        changed = changed || (odd && turned);
        if (odd && changed)
            for (int k = kNumKeys - 1, n = 0; k >= 0; --k)
            {
                const bool note = marimbaNote (k);
                marimbaKey[k] = note && (n & 1) == half;
                n += note;
            }
        repeatTime += 1.0 / sr;
        if (repeatTime >= period) repeatTime = 0.0;
        return changed;
    }
    bool marimbaNote (int k) const noexcept { return upperHeld[k] || (k + 12 < kNumKeys && upperHeld[k + 12]); }
    // an upper key's contact as the keyers see it
    bool upperDown (int k) const noexcept { return marimbaOn ? marimbaKey[k] : upperHeld[k]; }

    // 0: Pulse #1 (F F# G, B C C#), 1: Pulse #2 (G# A A#, D D# E). Key 0 is C.
    static constexpr int repeatGroupOfKey (int key) noexcept { return lowrey::repeatGroupOfKey (key); }

    static constexpr double kRepeatPulse = 0.047;                        // 0.69 x 1M x .068 (pulse shaper)
    static constexpr double kRepeatRiseTau = 0.0026;                     // 22K x .12
    static constexpr double kRepeatFallTau = 0.050;                      // 500 MFD x 100 ohm

    // Golden Harp (Lowrey GAK25H service manual, Dwg. 10 p. 26; not on the Festival). 36 keyers,
    // one per upper note F2..E5 (Lowrey names; key 17..52 here), in 12 groups of three semitones in a
    // row (F2 F#2 G2, G#2 A2 A#2 ... D5 D#5 E5). The emitter of every keyer hangs on the AOC
    // intelligence bus of its note name, so it can only key a note of the chord held on the lower
    // manual. The footswitch on the expression pedal starts one rising ramp (speed pot VR11 100K,
    // 3 MFD; Slow / Fast in the specifications), and the ramp switchers I..XII fire the groups in
    // that order, each through 1 MFD: a short pulse on the upper DC keyswitches. One sweep up the
    // chord over three octaves per press; letting go resets the ramp. The sweep and pulse times
    // are not printed (they hang on transistor gains): kHarpSweep* and kHarpPulse are estimates.
    // Here the harp keys the Swell's firing points, as the AOC does. True when the pulsing groups changed.
    bool tickHarp() noexcept
    {
        unsigned mask = 0;
        if (harpSwitch)
        {
            const double step = kHarpSweepSlow * std::pow (kHarpSweepFast / kHarpSweepSlow, (double) std::clamp (settings.harpSpeed, 0.0f, 1.0f)) / kHarpGroups;
            for (int g = 0; g < kHarpGroups; ++g)
                if (harpTime >= g * step && harpTime < g * step + kHarpPulse) mask |= 1u << g;
            if (harpTime < kHarpGroups * step + kHarpPulse) harpTime += 1.0 / sr;   // the ramp tops out
        }
        if (mask == harpMask) return false;
        harpMask = mask;
        return true;
    }

    static constexpr int    kHarpGroups    = 12;
    static constexpr int    kHarpFirst     = 17;    // F2 (Lowrey), the lowest harp keyer
    static constexpr double kHarpSweepSlow = 1.2;   // seconds from group I to group XII (estimate)
    static constexpr double kHarpSweepFast = 0.45;  // (estimate)
    static constexpr double kHarpPulse     = 0.06;  // one group's pulse through its 1 MFD (estimate)

    // Decide which firing points (one per key position) are keyed, and from where.
    void updateFiring()
    {
        firingDirty = false;
        float ext[kNumKeys] {}, chime[kNumKeys] {}, extG[kNumKeys] {};

        // Swell to Great 8'-4'-2': lower keys fire the same points through their own neons, from
        // their own 330 V (Soft) or 430 V (Full) supply, not from the upper key buss. That is why
        // Swell Cancel silences the upper manual's 8'-4'-2' and leaves them playing from the lower.
        if (settings.s2gOn)
            for (int k = 0; k < kNumKeys; ++k)
                if (lowerHeld[k]) { ext[k] = lineFor (settings.s2gFull ? kFire430V : kFire330V); extG[k] = 1.0f / kRS2G; }

        // Chimes: the keys kChimeFirst..kChimeLast also fire three sub-tones each (Chimes chart,
        // Drawing 3A): key C fires G (a fourth below), C (an octave below) and E (an octave and a
        // minor sixth below).
        if (settings.voice[kVoiceChimes] > 0.0f)
            for (int k = kChimeFirst; k <= kChimeLast; ++k)
                if (upperHeld[k])
                    for (int off : { -5, -12, -20 })
                        if (k + off >= 0) chime[k + off] = lineFor (kFireChime);

        // Automatic Orchestra (service manual Dwg. 4, "Automatic Orchestra schematic", and the
        // DSO/DSL service manual text and Dwg. 3, which use the same switch geometry):
        //  - Lower Manual Intelligence: lower keys C1..C4 (Lowrey names; key 0..36 here) each put
        //    the AOC voltage (330 V Soft / 430 V Full) through 33K on one of 12 note-name buses.
        //  - Each bus feeds one neon pair per octave, which can fire the upper 8'-4'-2' points
        //    F2..A5 (Lowrey names; key 17..57 here). The neon of note n reaches spring n only
        //    through the AOC contacts of the upper keys 3 to 11 semitones above it (upper keys
        //    C3..C6, key 24..60 here). DSO text: "its tone is available for 9 keys of the AOC in
        //    the upper manual. Omitted are the same key and the two immediately following it.
        //    Play A in the lower manual: A, A# and B in the upper manual must not produce this A,
        //    but the following nine keys (C-G#) will." The bars F2..A2 all start at C3, so they
        //    have 5 to 9 contacts, and the top bar A5 has one, at C6.
        //  So every held upper key in C3..C6 gets the lower chord tones that lie 3 to 11 semitones
        //  below it, sounding through the firing points (neons, sustain) from the AOC supply.
        //  The MX-1 works it out with shift registers ("AOC data", checkout chart p. 93): the same nine notes, wherever the
        //  melody is. Its Open Harmony lets notes 6 to 11 and 13 to 17 semitones below pass: each chord tone once, those
        //  within five of the melody an octave lower, the melody's own octave left out. Here that one works on every organ
        //  (owner, 2027-01-02), and where the tube organs have no bar for it (below F2) too. Its AOC Symphonic sends the
        //  same notes to the Symphonizers.
        std::memcpy (symUpper, upperHeld, sizeof (symUpper));
        if (settings.aocOn)
        {
            bool pc[12] {};
            for (int k = 0; k <= kAocLowerLast; ++k) if (lowerHeld[k]) pc[k % 12] = true;
            const int nearest = settings.aocOpen ? 6 : 3, farthest = settings.aocOpen ? 17 : 11;
            const int lowest = settings.aocOpen || settings.keyingMX1 ? 0 : kAocFirst;
            const float fire = lineFor (settings.aocFull ? kFire430V : kFire330V);
            for (int m = settings.keyingMX1 ? 0 : kAocMelodyFirst; m <= kAocMelodyLast; ++m)
                if (upperHeld[m])
                    for (int n = std::max (lowest, m - farthest); n <= m - nearest; ++n)
                    {
                        if (! pc[n % 12] || n == m - 12) continue;
                        if (settings.aocPlays != 0) symUpper[n] = true;
                        if (settings.aocPlays != 1 && fire > ext[n]) { ext[n] = fire; extG[n] = 1.0f / kRAoc; }
                    }
        }

        // Golden Harp: the pulsing groups key the chord tones among their three notes (see tickHarp)
        if (harpMask != 0)
        {
            bool pc[12] {};
            for (int k = 0; k <= kAocLowerLast; ++k) if (lowerHeld[k]) pc[k % 12] = true;
            for (int g = 0; g < kHarpGroups; ++g)
                if (harpMask & (1u << g))
                    for (int n = kHarpFirst + 3 * g; n < kHarpFirst + 3 * g + 3; ++n)
                        if (pc[n % 12] && lineFor (kFireHarp) > ext[n]) { ext[n] = lineFor (kFireHarp); extG[n] = 1.0f / kRHarp; }
        }

        for (int k = 0; k < kNumKeys; ++k)
        {
            FiringPoint& p = point[k];
            const bool wasFired = p.onBar || p.ext > 0.0f || p.chime > 0.0f;
            p.onBar = upperHeld[k];
            p.ext = ext[k];
            p.extG = extG[k];
            p.chime = chime[k];
            // A firing point that starts charging sends a pulse down the pacs' common return
            // (pins 3-1-9). With Manual Attack on Slow it reaches the attack tube's grid.
            if (settings.attackSlow && ! wasFired && (p.onBar || p.ext > 0.0f || p.chime > 0.0f))
                attackGrid = 1.0f;
        }
    }

    // The upper 8'-4'-2' key buss (Dwg. 6; service text pp. 311 and 315). B+ (330 V) reaches the
    // plate of the cancel/trem tube V69B through 22K with 2 MFD across it. With Manual Attack on
    // Normal that plate feeds the buss directly; on Slow it goes through 82K (Heritage Dwg. 6A; 330K
    // on the Festival and early Heritage), and the attack tube V55B (V67A on the Festival), whose plate sits on the buss, conducts for a moment after every new key and pulls the
    // buss down. The buss reaches the key bars C1..E2 and F2..C6 through 10K each, and every key
    // held down puts its line, with its sustain capacitor, on its bar. Units: voltages relative to
    // B+, resistances in megohms, capacitances in microfarads, so R x C is in seconds.
    void tickFiringSupply (float busGain) noexcept
    {
        // attack tube (Heritage DSO Dwg. 6A, from serial 381200): the pulse through the 2E4 charges
        // the .022 until the grid passes the grounded cathode and grid current clamps it; the .022
        // then discharges through 5.6M back to the -7.3 V the 1M/390K divider takes from the -26 V
        // attack bias, well below cutoff. Koren's 12AX7 model.
        attackGrid *= cGrid;
        // below 1e-8 the pulse no longer moves the grid voltage by one float step: end it at zero
        if (attackGrid < 1.0e-8f) attackGrid = 0.0f;
        const float va = std::max (1.0f, kBPlusVolts * bussV);
        const float vg = -kCathodeVolts + (kCathodeVolts + kGridPeakVolts) * attackGrid;
        const float e1 = va / kKorenKp * std::log1p (std::exp (kKorenKp * (1.0f / kKorenMu + vg / std::sqrt (kKorenKvb + va * va))));
        const float iTube = 2.0e3f * std::pow (e1, kKorenEx) / kKorenKg1 / kCurrentUnitMa;

        const float gBar = 1.0f / kRBar, gSupply = 1.0f / kRSupply;
        // the bars draw gBar x (busGain x buss - bar) each: Swell Trem and Cancel act on the buss
        const float bars = (barV[0] + barV[1]) * gBar, gLoad = 2.0f * gBar * busGain;
        if (settings.attackSlow)
        {
            const float gSlow = 1.0f / kRSlow;
            implicitStep (supplyV, (gSupply + bussV * gSlow) / (gSupply + gSlow), (gSupply + gSlow) / kCSupply);
            implicitStep (bussV, (supplyV * gSlow + bars - iTube) / (gSlow + gLoad), (gSlow + gLoad) / kCBuss);
        }
        else
        {
            implicitStep (supplyV, (gSupply + bars - iTube) / (gSupply + gLoad), (gSupply + gLoad) / (kCSupply + kCBuss));
            bussV = supplyV;
        }
        bussV = std::max (0.0f, bussV);
    }

    // one backward Euler step of dv/dt = (target - v) * rate (stable for any rate)
    void implicitStep (float& v, float target, float rate) const noexcept
    {
        const float a = dt * rate;
        v = (v + a * target) / (1.0f + a);
    }

    // Key buss (Dwg. 6); see tickFiringSupply
    static constexpr float kBPlusVolts    = 330.0f;
    static constexpr float kCurrentUnitMa = 0.33f;   // B+ through 1 megohm
    static constexpr float kRSupply       = 0.022f;  // 22K 2W, cancel/trem tube plate load
    static constexpr float kCSupply       = 2.0f;    // 2 MFD across it
    static constexpr float kRSlow         = 0.082f;  // 82K, in series with the buss on Slow attack (Heritage Dwg. 6A)
    static constexpr float kCBuss         = 0.02f;   // .02 on the buss
    static constexpr float kRBar          = 0.010f;  // 10K to each key bar
    static constexpr int   kBarSplit      = 17;      // the second bar starts at F2 (Lowrey)
    // Dwg. 3: (53) .33 MFD and, on the top 8 keys, (8) .22 MFD, each with 22M, behind its own 10K
    static constexpr float kCKeyLow       = 0.33f;
    static constexpr float kCKeyTop       = 0.22f;
    static constexpr int   kTopKeysFirst  = kNumKeys - 8;
    static constexpr float kCKeyNoSustain = 0.01f;   // Sustain off: those are disconnected (wiring left, estimate)
    static constexpr float kGKey          = 1.0f / 0.010f; // 10K from the key spring to its line
    static constexpr float kGBar          = 1.0f / kRBar;
    static constexpr float kGKeyLoad      = 1.0f / 10.0f;  // DC one keyed point draws (estimate)
    static constexpr float kRS2G          = 0.056f + 0.0022f; // Dwg. 3: 56K + NE-23 per lower key, 2200 ohm feed
    static constexpr float kRAoc          = 0.033f;  // Dwg. 4: 33K on each note bus
    static constexpr float kGChime        = 1.0f / 0.015f; // chime contacts (estimate, as before)
    // attack tube V55B (12AX7 half, Koren's model), Heritage DSO Dwg. 6A
    static constexpr float kGridTau       = 0.123f;  // .022 uF x 5.6M
    static constexpr float kCathodeVolts  = 7.3f;    // grid rest below the grounded cathode: -26 V x 390K / (1M + 390K)
    static constexpr float kGridPeakVolts = 0.5f;    // the pulse drives the grid past the cathode until grid current clamps it
    static constexpr float kKorenMu = 100.0f, kKorenEx = 1.4f, kKorenKg1 = 1060.0f, kKorenKp = 600.0f, kKorenKvb = 300.0f;
    // firing pac and neons (NE-23)
    static constexpr float kPacTau        = 0.0027f; // 270K x .01 uF
    static constexpr float kNeonOffset    = 0.07f;   // where the neons stop passing tone, fitted to recordings of a real organ
    static constexpr float kNeonScale     = 1.0f / (1.0f - kNeonOffset);
    static constexpr float kNeonTau       = 0.0003f;
    static constexpr float kNoSustainTau  = 0.001f;  // a released line without its sustain capacitor
    // Sustain: the line runs down on its capacitor and the tone fades out as it nears the neons'
    // voltage, where the neons go out. The manual gives no times; these come from the owner's
    // recordings of a real organ (2026-12-03): single notes fade at a steady rate and stop about
    // 0.65 s (Med.) and 2.4 s (Long) after the key is released, the last few dB falling quickly.
    static constexpr float kSustainTauMed  = 0.244f; // 0.65 s / ln (1 / kNeonOffset)
    static constexpr float kSustainTauLong = 0.903f; // 2.4 s / ln (1 / kNeonOffset)
    static constexpr double kGlideSoftTau  = 0.012;  // the glide's soft start, by ear (owner, 2026-12-04)
    // Swell Trem swings the buss; this depth keeps the tone's swing as it was (-3.3 dB)
    static constexpr float kTremDepth     = 0.294f;
    static float lineFor (float level) noexcept { return kNeonOffset + level * (1.0f - kNeonOffset); }

    // Tone levels of the firing points, relative to an upper key held down (1.0)
    static constexpr float kFire430V  = 0.8f;  // Swell to Great and AOC, Full
    static constexpr float kFire330V  = 0.55f; // Swell to Great and AOC, Soft
    static constexpr float kFireChime = 0.7f;  // the chime sub-tones
    static constexpr float kFireHarp  = 1.0f;  // Golden Harp: its keyers drive the keyswitch buses, as a key does
    static constexpr float kRHarp     = 0.033f; // through the keyer (estimate: as the AOC's 33K)

    // Key ranges (key indices, key 0 = C2 = Lowrey C1; note names below are Lowrey names)
    static constexpr int kChimeFirst     = 36; // keys with chime sub-tones: C4..F5
    static constexpr int kChimeLast      = 53;
    static constexpr int kAocLowerLast   = 36; // AOC lower manual intelligence: C1..C4
    static constexpr int kAocFirst       = 17; // AOC harmony firing points F2..A5 (the last one is three under C6)
    static constexpr int kAocMelodyFirst = 24; // upper keys with AOC contacts: C3..C6
    static constexpr int kAocMelodyLast  = 60;

    void updateSustainCoefs()
    {
        const double tau = settings.sustLong ? kSustainTauLong : kSustainTauMed;
        cSusDecay    = (float) std::exp (-1.0 / (tau * sr));
        cSusDecayTop = (float) std::exp (-1.0 / (tau * (kCKeyTop / kCKeyLow) * sr));   // .22 instead of .33
        cHarpSusDecay    = (float) std::exp (-1.0 / (kSustainTauMed * sr));   // Golden Harp: Sustain Med
        cHarpSusDecayTop = (float) std::exp (-1.0 / (kSustainTauMed * (kCKeyTop / kCKeyLow) * sr));
        cPedSusDecay = (float) std::exp (-1.0 / ((settings.pedSustLong ? 1.3 : 0.45) * sr));
    }

    float renderPedal (float pedSusDecay) noexcept
    {
        // Lowest note takes precedence (the "C" switch chain); a new pedal discharges the old one.
        int lowest = -1;
        for (int p = 0; p < kNumPedals; ++p) if (pedalHeld[p]) { lowest = p; break; }
        if (lowest >= 0)
        {
            if (! pedLit || lowest != pedTone) pedStruck = true;
            pedTone = lowest;
            pedEnv += (1.0f - pedEnv) * cPedAtk;
            pedLit = true;
        }
        else if (pedLit && settings.pedSustOn) { pedEnv *= pedSusDecay; if (pedEnv < 0.05f) pedLit = false; }
        else { pedLit = false; pedEnv = flushTail (pedEnv - pedEnv * cPedRel); }

        // (with both pedal tabs off the filters still run, so the last note dies away without a click)
        if (pedTone < 0 || pedEnv < 1.0e-5f)
        {
            // keep the filters ticking towards silence
            pedBourdonLP2.lp (pedBourdonLP1.lp (0.0f));
            pedStringLP.lp (0.0f);
            pedFluteLP2.lp (pedFluteLP1.lp (0.0f));
            if (! pedH25R.silent()) pedH25R.process (false, false, 0.0f, 0.0f, 0.0f, 0.0f);
            return 0.0f;
        }

        // Pedal C = 32.7 Hz at 16'. The 16' and 8' signals come from the pedal dividers,
        // which count a generator tone further down (Dwg. 8/8A: C1-B1 take 8' from V82 and 16' from
        // V83, C2-C3 take 8' from V81 and 16' from V82), so the 16' never folds back.
        const int midi16 = 24 + pedTone;
        const float s16 = gen.squareForMidi (midi16) * genFade;
        const float s8  = gen.squareForMidi (midi16 + 12) * genFade;

        float y = 0.0f;
        const float bIn = settings.pedBourdon ? s16 * pedEnv : 0.0f;
        y += pedBourdonLP2.lp (pedBourdonLP1.lp (bIn)) * 1.4f;
        // String Bass 8' takes only the 8' pedal output (Dwg. 8A); it used to add half of a 4',
        // which the drawing does not have.
        const float sIn = settings.pedStringBass ? s8 * pedEnv : 0.0f;
        y += pedStringLP.lp (sIn) * 0.55f;
        // the H25R's Flute 8' (Dwg. 7): 270K where the Bourdon has 180K, so 2/3 as loud. Its rocker has it only with the Bourdon.
        const float fIn = settings.pedBourdon && settings.pedFlute ? s8 * pedEnv : 0.0f;
        y += pedFluteLP2.lp (pedFluteLP1.lp (fIn)) * 1.4f * (180.0f / 270.0f);
        const bool more = settings.pedTrombone || settings.pedBassGuitar;
        if (more && pedStruck) pedH25R.strike();
        pedStruck = false;
        if (more || ! pedH25R.silent())
            y += pedH25R.process (settings.pedTrombone, settings.pedBassGuitar, s16, s8, gen.squareForMidi (midi16 + 24) * genFade, pedEnv);

        pedLevelGain += (kPedLevels[std::clamp (settings.pedLevel, 0, 2)] - pedLevelGain) * cSmooth;
        return pedHP.hp (y) * 0.5f * pedLevelGain;
    }

    struct KeyMapTable
    {
        explicit KeyMapTable (int generator)
        {
            for (int f = 0; f < kNumFootages; ++f)
                for (int k = 0; k < kNumKeys; ++k)
                {
                    m[f][k] = mapFootage (k, (Footage) f, generator);
                    m[f][k].group = m[f][k].groupLower = fluteGroupOfKey ((Footage) f, k, generator);
                    if (generator == GenH25R && f == F8 && k < kH25RGreat8Group2) m[f][k].groupLower = 0;
                }
        }
        const ToneMap* operator[] (int f) const { return m[f]; }
        ToneMap m[kNumFootages][kNumKeys] {};
    };
    const KeyMapTable keyMap[kNumGenerators] { KeyMapTable (GenLincolnwood), KeyMapTable (GenH25R), KeyMapTable (GenMX1) };

    void tuneCoils() noexcept
    {
        for (int c = 0; c < 2; ++c)
            for (int m = 0; m < 12; ++m)
            {
                const double hz = kCoilHz[gen.model()][c];
                coilA[c].set (m, hz * kCoilStaggerLo, kCoilQ, sr); coilB[c].set (m, hz * kCoilStaggerHi, kCoilQ, sr);
            }
    }
    void resetCoils() noexcept
    {
        for (auto& row : coilA) row.reset();
        for (auto& row : coilB) row.reset();
        for (auto& row : coilTone) for (auto& v : row) v = 0.0f;
    }
    static constexpr double kGeneratorFade = 0.004;   // s: all the tones out, and in again, when the generator changes
    float genFade = 1.0f;

    double sr = 48000.0;
    float twoPiOverSr = 0.0f;
    ToneGenerator gen;
    Settings settings;
    Chassis chassis[2];
    // 0.55 with the old Q 2 pair; times 0.4765 keeps the same mean level over the six second
    // harmonics each coil passes (the coupled pair's peak gain is higher)
    static constexpr float kDoublerGain = 0.55f * 0.4765f;
    static constexpr double kCoilQ = 5.0, kCoilStaggerLo = 0.84, kCoilStaggerHi = 1.16;
    SVFBank<12> coilA[2], coilB[2];
    float coilTone[2][12] {};

    bool upperHeld[kNumKeys] {}, lowerHeld[kNumKeys] {}, pedalHeld[kNumPedals] {};
    bool symUpper[kNumKeys] {};   // the upper keys as the Symphonizers see them: with the AOC's notes when it plays them
    float envUpper[kNumKeys] {}, envLower[kNumKeys] {}, envMutation[kNumKeys] {};
    PedalWow pedalWow;                     // on both manuals, before their volume tabs
    float wowPedal = 0.0f;
    Chiff chiff;                           // on the upper manual's flutes
    Piano piano;                           // on the upper manual's reed and string collectors
    HarmonicPercussionMX1 percussMX1;      // the MX-1's, beside its reeds
    StereophazeMX1 stereophaze;            // and its flutes' rotor
    float phazeIn[StereophazeMX1::kChannels] {};
    bool phazeHere = false;
    float pairL[2] {}, pairR[2] {};
    static constexpr float kStereophazeLevel = 1.29f;   // the flutes as loud through it as without it
    Percussion perc;                       // on the upper manual's filters' output
    double repeatTime = 0.0;               // Marimba Repeat: time in the multivibrator's period, s
    bool marimbaKey[kNumKeys] {}, marimbaOn = false, marimbaAny = false, marimbaDirty = true;   // the MX-1's Marimba Repeat: the notes keyed now
    int marimbaHalf = 0;
    double marimbaLast = 0.0;
    float repeatMix = 0.0f;                // the Marimba Repeat tab, steady supply (0) to pulses (1), smoothed
    float repeatKey[2] { 0.0f, 0.0f };     // Pulse #1 / #2 keying voltage, relative to +22 V
    bool repeatPulse[2] { false, false };  // each line's pulse, the sample before
    int repeatKick = 0;                    // samples left of a key's own strike
    float repeatGain[2] { 1.0f, 1.0f };    // each key group's keying gain
    FiringPoint point[kNumKeys];
    float pointAmp[kNumKeys] {};
    float swellCap[kNumKeys] {}, greatCap[kNumKeys] {};   // H25R keying: each key's keying capacitor (volts)
    unsigned char swellBy[kNumKeys] {};                   // who keys it (SwellBy)
    float feedGain[kNumKeys] {}, keyBus[kNumKeys] {};     // its level by that, and the Swell Trem's and Cancel's on its 8'-4'-2'
    float supplyV = 1.0f, bussV = 1.0f, barV[2] { 1.0f, 1.0f }, attackGrid = 0.0f;
    float voiceLevel[kNumVoices] {};
    // Accomp 8' up, against Med.: 47K joins the 150K across each group's other loads (100K into the voicing
    // collector's 22K). Solved with the generator's 1M per key (Dwg. 2A): -3.5 to -4.9 dB on the flutes.
    static constexpr float kAccompSoft = 0.63f;
    float accompGain = 1.0f;
    float collector[kNumCollectors] {};
    TabPaths paths[kNumGenerators] { TabPaths (GenLincolnwood), TabPaths (GenH25R), TabPaths (GenMX1) };             // from the collectors to the chassis' inputs
    bool pathsMoving = true;    // a tab, a Solo or Accomp is on its way to its new level
    bool firingDirty = true;

    float tremGain = 1.0f, cancelGain = 1.0f;
    double vibPhase = 0.0;
    float oscAmp = 1.0f; // V67B running (1) or stopped by the glide in the Vibrato position (0)
    float vibAmt = 0.0f, glideAmt = 0.0f, glideDrive = 0.0f, glideSoft = 0.0f;
    bool glideSwitch = false;
    bool harpSwitch = false;     // Golden Harp footswitch held
    Symphonizers sym;            // Brass (with Wow Wow) and String Symphonizers
    MultiChannelChorus chorus;
    EnsembleBBD ensemble;
    StereophazeMX1 flutePair;              // beside it with the MX-1's circuit, for the flutes
    static constexpr float kFlutePair = 0.6f;   // as loud then as the H25-4's (ESTIMATE)
    bool ensBuffers = false;
    float ensFluteGain = 0.0f, ensFluteTarget = 0.0f;
    float ensUpGain = 1.0f, ensUpTarget = 1.0f, ensLoGain = 1.0f, ensLoTarget = 1.0f;
    float ensTibGain = 1.0f, ensTibTarget = 1.0f, ensReedGain = 1.0f, ensReedTarget = 1.0f;
    float* ensOut[EnsembleBBD::kChannels][2] {};   // where render writes the Ensemble's speakers (may be null): all or the Swell's, the Great's, the pedal's, the Symphonizers'
    bool symphApart = false;   // this block: the Symphonizers on their own Line output
    bool ensWrote = false, ensApart = false, ensPanned = false;   // apart by keyboard (Line), by side (External)
    int ensPanTail = 0, ensPanTailLen = 4800;
    float lowerCancelGain = 1.0f; // Cancel Lower (String Symphonizer), smoothed
    float upperCancelGain = 1.0f; // Cancel Upper Manual (Brass Symphonizer), smoothed
    double harpTime = 0.0;       // since it was pressed
    unsigned harpMask = 0;       // harp groups pulsing now (bit g: group g, F2 + 3g)

    int pedTone = -1;
    bool pedStruck = false;
    PedalH25R pedH25R;
    float pedEnv = 0.0f;
    bool pedLit = false;
    SVF pedBourdonLP1, pedBourdonLP2, pedStringLP, pedFluteLP1, pedFluteLP2;
    OnePole pedHP;

    OutputChain outputs[kNumOutputs];
    float brillianceA = 0.0f;   // the fixed 3 kHz of the line outputs
    static constexpr float kLinePedal = 0.70710678f;  // -3 dB: the pedal goes to both lines
    static constexpr float kEnsembleLevel = 0.7f;     // the Ensemble's speakers: each side about 4 dB under the organ (a Flute 8' chord)
    float brillianceMix = 0.0f;
    tube::TubeAmp ownTube;
    LampLimiter limiter;
    // the Main amplifier, or the stereo chorus's right channel (its filters: OutMainR, OutGreatR)
    tube::TubeAmp tubeR;
    // the still pedal's amplifier (setStillPedal)
    tube::TubeAmp tubeStill;
    float* stillOut = nullptr;
    float stillMix = 0.0f, stillTarget = 0.0f;
    int stillTail = 0;
    bool stillRun = false;
    float width = 0.0f, cWidth = 0.0f;
    int stereoTail = 0, stereoTailLen = 96000;
    // the two amplifiers: each source's gain into the Leslie (L) and Main (M) amplifier, their
    // targets, how far the Main amplifier is in use (pedal, brass, strings follow it), its chain
    bool mainRun = false, ampDefault = true;
    int mainTail = 0;
    float gainL[4] { 1, 1, 1, 1 }, gainM[4] {}, targetL[4] { 1, 1, 1, 1 }, targetM[4] {}, mainMix = 0.0f, mainTarget = 0.0f;
    float mirrorMix = 1.0f, mirrorTarget = 1.0f;   // outside the built-in Leslie: the Main side repeats the Leslie's (the neutral)
    float swellGain = 1.0f, greatGain = 1.0f, masterGain = 0.7f, pedLevelGain = 0.7f; // smoothed volume tabs and master
    static constexpr float kPedLevels[3] = { 0.45f, 0.7f, 1.0f }; // Pedal Volume Soft / Med. / Full
    float expression = 1.0f, expressionTarget = 1.0f;
    // last values of the per-sample curves, so that each is worked out only when its input changed
    double lastCents = 0.0, lastPitchMul = 1.0;
    double masterMul[12] { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 };   // pitch ratio of each master, C to B
    float lastGlide = 0.0f;
    float lastExpression = -1.0f, lastExpressionGain = 0.0f, lastBrillianceGain = -1.0f, lastBrillianceA = 0.0f;
    float meterUpper = 0.0f, meterLower = 0.0f; // peaks since the last takeMeterPeaks()

    float dt = 0, cDirectAtk = 0, cDirectRel = 0, cPac = 0, cNeon = 0, cOffDecay = 0, cGrid = 0, cSmooth = 0, cSlow = 0;
    float cVibReturn = 0, cOscStop = 0, cGlideDown[2] {}, cGlideUp[2] {}, cGlideAuto = 0, cGlideSoft = 0, cPedAtk = 0, cPedRel = 0;
    float cSusDecay = 0, cSusDecayTop = 0, cPedSusDecay = 0, cHarpSusDecay = 0, cHarpSusDecayTop = 0;
    float cRepeatRise = 0, cRepeatFall = 0;
};
} // namespace lowrey
