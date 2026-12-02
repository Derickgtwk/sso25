#pragma once
// Voice table: what each tab does to the collectors.
//
// In the organ a tab is a switch. It connects one or more footage collectors to one or
// more of the eight triode tone filters (212, 300, 425, 600, 850, 1200, 1700, 2400 cycles),
// to the flute filters fed by key-range collector groups, or to the "string doubler"
// amplifier. Routing follows the voice chart on Drawing 1, Figure B of the service manual
// as far as it is legible; where it is not, the routing is an informed guess (marked).
//
// A tab is therefore NOT a voice in the polyphony sense: it adds gain to a fixed routing
// matrix. Turning on more tabs never costs more notes.
//
// Owner rules (2026-12-01):
//  - Solo tabs have no tone of their own: each one raises its family of tabs by 8 dB
//    (kVoiceFamily / kFamilySolo below).
//  - Tone Color only sounds while Quint 5 1/3' is on. It is the same pitch as the Quint and
//    differs only in its filters (2026-12-02).
//  - No voice has a waveform of its own: every component carries the raw tone (divider square,
//    V1 pulse at the top), and the voice comes from its footages and filters (2026-12-02).
//  - String 8' takes the 8' and the 4' collectors into the string amp; Guitar's 8' goes to
//    the string amp. Accordion and Harpsichord have the same routing as String 8' in the
//    voice chart (4' + 8' collectors, string amp): what sets them apart is the keying their
//    effect tab switches on (see kEffectKeying).

namespace lowrey
{
enum Footage { F16 = 0, F8, F4, F2, F513, F223, kNumFootages };

// Semitone offset of each footage from the 8' pitch of the key.
// F223 is the Tone Color collector. The tab reads 2 2/3', but it is tuned like the Quint
// (+7): the two differ only in their flute filters (owner, 2026-12-02).
inline constexpr int kFootageOffset[kNumFootages] = { -12, 0, 12, 24, 7, 7 };

// Destinations inside one quality control chassis.
enum Dest
{
    Flute = 0,               // flute filters: one low-pass per key-range collector group
    Form212, Form300, Form425, Form600, Form850, Form1200, Form1700, Form2400, // triode tone filters
    StrAmp                   // string doubler amplifier (broadband)
};
inline constexpr int kNumFormants = 8;
inline constexpr double kFormantHz[kNumFormants] = { 212, 300, 425, 600, 850, 1200, 1700, 2400 };

// One connection of a tab: a footage collector into a destination, at a gain. What the
// collector carries is the raw tone itself (the divider's square, or the V1 pulse at the top):
// the organ has no other waveform, so the colour of a voice comes only from the footages it
// takes and the filters they go through (owner, 2026-12-02).
struct Comp
{
    Footage foot;
    Dest dest;
    float gain;
};

enum Manual { Upper = 0, Lower = 1 };

struct VoiceDef
{
    Manual manual;
    int numComps;
    Comp comps[4];
};

// Index order = kSwellTabs (0..18), the six effect voices (19..24), kGreatTabs[1..13] (25..37), Accomp 8' (38).
inline constexpr int kVoiceSwellBase  = 0;
inline constexpr int kVoiceEffectBase = 19;
inline constexpr int kVoiceGreatBase  = 25;
inline constexpr int kVoiceAccomp     = 38;
inline constexpr int kNumVoices       = 39;
inline constexpr int kVoiceChimes     = kVoiceEffectBase + 5;
inline constexpr int kVoiceQuint      = 17;
inline constexpr int kVoiceToneColor  = 18;

// Solo families: a Solo tab raises every tab of its family by kSoloBoost (8 dB).
enum Family { NoFamily = -1, FamSw16 = 0, FamSw8, FamSw4, FamSw2, FamSwMut, FamGr8, FamGr4, kNumFamilies };
inline constexpr float kSoloBoost = 2.5118864f; // +8 dB
inline constexpr int kFamilySolo[kNumFamilies] = { 0, 4, 11, 14, 16, 25, 35 };
inline constexpr Family kVoiceFamily[kNumVoices] = {
    NoFamily, FamSw16, FamSw16, FamSw16,                                   // Solo 16', Flute, Trombone, Cello
    NoFamily, FamSw8, FamSw8, FamSw8, FamSw8, FamSw8, FamSw8,              // Solo 8', Flute .. Oboe
    NoFamily, FamSw4, FamSw4,                                              // Solo 4', Flute 4', String 4'
    NoFamily, FamSw2,                                                      // Solo 2', Piccolo
    NoFamily, FamSwMut, FamSwMut,                                          // Solo 5 1/3'-2 2/3', Quint, Tone Color
    NoFamily, NoFamily, NoFamily, NoFamily, NoFamily, NoFamily,            // effect voices
    NoFamily, FamGr8, FamGr8, FamGr8, FamGr8, FamGr8, FamGr8, FamGr8, FamGr8, FamGr8, // Great Solo 8', Melodia .. Vox Humana
    NoFamily, FamGr4, FamGr4,                                              // Great Solo 4', Flute 4', String 4'
    NoFamily                                                               // Accomp 8'
};

// Keying that each special effect tab switches on while it is down, as printed on the tab
// ("Attack S.", "Sust. M", "Vib S-H Sust. L", ...). Index: effect voice 0..5.
struct EffectKeying { bool slowAttack; int sustain; bool vibSlowHeavy; }; // sustain: 0 none, 1 medium, 2 long
inline constexpr EffectKeying kEffectKeying[6] = {
    { true,  0, false },  // Accordion:   Attack S.
    { false, 1, false },  // Harpsichord: Sust. M
    { false, 2, true  },  // Vibra-Harp:  Vib S-H, Sust. L
    { false, 2, true  },  // Guitar:      Vib S-H, Sust. L
    { false, 2, false },  // Music Box:   Sust. L
    { false, 2, false },  // Chimes:      Sust. L
};

inline constexpr VoiceDef kVoices[kNumVoices] = {
    // ------------------------------------------------ Swell
    /* Solo 16'      */ { Upper, 0, {} },                                                                 // +8 dB on the 16' family (owner)
    /* Flute 16'     */ { Upper, 1, { { F16, Flute, .17f } } },
    /* Trombone 16'  */ { Upper, 2, { { F16, Form600, .093f }, { F16, Form850, .062f } } },   // chart: 16' coll (600 + 850)
    /* Cello 16'     */ { Upper, 1, { { F16, StrAmp, .086f } } },                                    // chart: 16' coll (str. amp)
    /* Solo 8'       */ { Upper, 0, {} },                                                                 // +8 dB on the 8' family (owner)
    /* Flute 8'      */ { Upper, 1, { { F8, Flute, .17f } } },                                     // chart: groups 1..7
    /* String 8'     */ { Upper, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },   // 8' + 4' collectors in the string amp (owner)
    /* Clarinet 8'   */ { Upper, 1, { { F8, StrAmp, .09f } } },                                    // chart: 8' coll (str. amp)
    /* Trumpet 8'    */ { Upper, 3, { { F8, Form1200, .098f }, { F4, Form1200, .035f }, { F4, Form1700, .028f } } }, // chart: 8' (1200), 4' (1200 + 1700)
    /* Saxophone 8'  */ { Upper, 3, { { F8, StrAmp, .032f }, { F8, Form600, .076f }, { F4, Form600, .032f } } },       // chart: 8' (str. amp, 600), 4' (600)
    /* Oboe 8'       */ { Upper, 3, { { F8, Form1700, .092f }, { F4, Form1700, .036f }, { F4, Form2400, .028f } } },  // chart: 8' (1700), 4' (1700, 2400)
    /* Solo 4'       */ { Upper, 0, {} },                                                                 // +8 dB on the 4' family (owner)
    /* Flute 4'      */ { Upper, 1, { { F4, Flute, .14f } } },
    /* String 4'     */ { Upper, 1, { { F4, StrAmp, .062f } } },
    /* Solo 2'       */ { Upper, 0, {} },                                                                 // +8 dB on the 2' family (owner)
    /* Piccolo 2'    */ { Upper, 1, { { F2, Flute, .11f } } },
    /* Solo 5 1/3'-2 2/3' */ { Upper, 0, {} },                                                            // +8 dB on the mutations (owner)
    /* Quint 5 1/3'  */ { Upper, 1, { { F513, Flute, .1f } } },
    /* Tone Color 2 2/3' */ { Upper, 1, { { F223, Flute, .09f } } },                             // flute groups (owner's table); only with Quint on

    // ------------------------------------------------ Special effect voices (upper manual, sustain-keyed)
    /* Accordion     */ { Upper, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },   // chart: 4' + 8' coll (str. amp); slow attack
    /* Harpsichord   */ { Upper, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },   // chart: 4' + 8' coll (str. amp); medium sustain
    /* Vibra-Harp    */ { Upper, 1, { { F8, Flute, .16f } } },                                                             // chart: flute groups
    /* Guitar        */ { Upper, 2, { { F4, Form2400, .067f }, { F8, StrAmp, .035f } } }, // chart: 4' groups (2400 fil.); 8' in the string amp (owner)
    /* Music Box     */ { Upper, 2, { { F4, Form2400, .07f }, { F2, Flute, .08f } } },                              // chart: 4' groups (2400 fil.); 2' is a guess
    /* Chimes        */ { Upper, 2, { { F8, Flute, .12f }, { F4, Flute, .05f } } },                                 // plus the chime keying (see Engine)

    // ------------------------------------------------ Great
    /* Solo 8'       */ { Lower, 0, {} },                                                                 // +8 dB on the Great 8' family (owner)
    /* Melodia 8'    */ { Lower, 1, { { F8, Flute, .16f } } },
    /* Diapason 8'   */ { Lower, 3, { { F8, Flute, .09f }, { F8, Form600, .049f }, { F8, Form850, .024f } } },
    /* Viola 8'      */ { Lower, 1, { { F8, StrAmp, .076f } } },
    /* Clarinet 8'   */ { Lower, 1, { { F8, StrAmp, .09f } } },
    /* Cornet 8'     */ { Lower, 2, { { F8, Form1200, .062f }, { F8, Form1700, .037f } } },
    /* Trombone 8'   */ { Lower, 2, { { F8, Form600, .073f }, { F8, Form850, .048f } } },
    /* French Horn 8'*/ { Lower, 2, { { F8, Flute, .1f }, { F8, Form425, .048f } } },
    /* English Horn  */ { Lower, 2, { { F8, Form1700, .062f }, { F8, Form1200, .031f } } },
    /* Vox Humana 8' */ { Lower, 2, { { F8, Form600, .08f }, { F8, Form1700, .03f } } },
    /* Solo 4'       */ { Lower, 0, {} },                                                                 // +8 dB on the Great 4' family (owner)
    /* Flute 4'      */ { Lower, 1, { { F4, Flute, .12f } } },
    /* String 4'     */ { Lower, 1, { { F4, StrAmp, .056f } } },
    /* Accomp 8'     */ { Lower, 2, { { F8, Form425, .06f }, { F8, Flute, .08f } } },
};
} // namespace lowrey
