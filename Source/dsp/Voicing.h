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

namespace lowrey
{
enum Footage { F16 = 0, F8, F4, F2, F513, F223, kNumFootages };

// Semitone offset of each footage from the 8' pitch of the key.
inline constexpr int kFootageOffset[kNumFootages] = { -12, 0, 12, 24, 7, 19 };

enum Wave { Square = 0, Stack };

// Destinations inside one quality control chassis.
enum Dest
{
    Flute = 0,               // flute filters: one low-pass per key-range collector group
    Form212, Form300, Form425, Form600, Form850, Form1200, Form1700, Form2400, // triode tone filters
    StrAmp                   // string doubler amplifier (broadband)
};
inline constexpr int kNumFormants = 8;
inline constexpr double kFormantHz[kNumFormants] = { 212, 300, 425, 600, 850, 1200, 1700, 2400 };

struct Comp
{
    Footage foot;
    Wave wave;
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

inline constexpr VoiceDef kVoices[kNumVoices] = {
    // ------------------------------------------------ Swell
    /* Solo 16'      */ { Upper, 2, { { F16, Stack, StrAmp, .10f }, { F16, Square, Flute, .10f } } },
    /* Flute 16'     */ { Upper, 1, { { F16, Square, Flute, .17f } } },
    /* Trombone 16'  */ { Upper, 2, { { F16, Stack, Form600, .15f }, { F16, Stack, Form850, .10f } } },   // chart: 16' coll (600 + 850)
    /* Cello 16'     */ { Upper, 1, { { F16, Stack, StrAmp, .13f } } },                                    // chart: 16' coll (str. amp)
    /* Solo 8'       */ { Upper, 3, { { F8, Stack, StrAmp, .09f }, { F8, Square, Flute, .10f }, { F8, Stack, Form1200, .06f } } },
    /* Flute 8'      */ { Upper, 1, { { F8, Square, Flute, .17f } } },                                     // chart: groups 1..7
    /* String 8'     */ { Upper, 1, { { F8, Stack, StrAmp, .13f } } },                                     // chart: 8' coll (str. amp)
    /* Clarinet 8'   */ { Upper, 1, { { F8, Square, StrAmp, .09f } } },                                    // chart: 8' coll (str. amp)
    /* Trumpet 8'    */ { Upper, 3, { { F8, Stack, Form1200, .14f }, { F4, Stack, Form1200, .05f }, { F4, Stack, Form1700, .04f } } }, // chart: 8' (1200), 4' (1200 + 1700)
    /* Saxophone 8'  */ { Upper, 3, { { F8, Stack, StrAmp, .05f }, { F8, Stack, Form600, .12f }, { F4, Stack, Form600, .05f } } },       // chart: 8' (str. amp, 600), 4' (600)
    /* Oboe 8'       */ { Upper, 3, { { F8, Stack, Form1700, .13f }, { F4, Stack, Form1700, .05f }, { F4, Stack, Form2400, .04f } } },  // chart: 8' (1700), 4' (1700, 2400)
    /* Solo 4'       */ { Upper, 2, { { F4, Stack, StrAmp, .07f }, { F4, Square, Flute, .08f } } },
    /* Flute 4'      */ { Upper, 1, { { F4, Square, Flute, .14f } } },
    /* String 4'     */ { Upper, 1, { { F4, Stack, StrAmp, .10f } } },
    /* Solo 2'       */ { Upper, 2, { { F2, Stack, StrAmp, .05f }, { F2, Square, Flute, .07f } } },
    /* Piccolo 2'    */ { Upper, 1, { { F2, Square, Flute, .11f } } },
    /* Solo 5 1/3'-2 2/3' */ { Upper, 2, { { F513, Stack, StrAmp, .06f }, { F223, Stack, StrAmp, .045f } } },
    /* Quint 5 1/3'  */ { Upper, 1, { { F513, Square, Flute, .10f } } },
    /* Tone Color 2 2/3' */ { Upper, 1, { { F223, Square, Flute, .09f } } },                             // flute groups (owner's table)

    // ------------------------------------------------ Special effect voices (upper manual, sustain-keyed)
    /* Accordion     */ { Upper, 3, { { F8, Stack, StrAmp, .07f }, { F4, Stack, StrAmp, .05f }, { F8, Stack, Form1200, .05f } } }, // chart: 4' + 8' coll (str. amp)
    /* Harpsichord   */ { Upper, 2, { { F8, Stack, StrAmp, .07f }, { F4, Stack, StrAmp, .08f } } },                                // chart: 4' + 8' coll (str. amp)
    /* Vibra-Harp    */ { Upper, 1, { { F8, Square, Flute, .16f } } },                                                             // chart: flute groups
    /* Guitar        */ { Upper, 2, { { F4, Stack, Form2400, .11f }, { F8, Square, Flute, .05f } } },                               // chart: 4' groups (2400 fil.)
    /* Music Box     */ { Upper, 2, { { F4, Square, Form2400, .07f }, { F2, Square, Flute, .08f } } },                              // chart: 4' groups (2400 fil.); 2' is a guess
    /* Chimes        */ { Upper, 2, { { F8, Square, Flute, .12f }, { F4, Square, Flute, .05f } } },                                 // plus the chime keying (see Engine)

    // ------------------------------------------------ Great
    /* Solo 8'       */ { Lower, 3, { { F8, Stack, StrAmp, .08f }, { F8, Square, Flute, .09f }, { F8, Stack, Form1200, .05f } } },
    /* Melodia 8'    */ { Lower, 1, { { F8, Square, Flute, .16f } } },
    /* Diapason 8'   */ { Lower, 3, { { F8, Square, Flute, .09f }, { F8, Stack, Form600, .08f }, { F8, Stack, Form850, .04f } } },
    /* Viola 8'      */ { Lower, 1, { { F8, Stack, StrAmp, .12f } } },
    /* Clarinet 8'   */ { Lower, 1, { { F8, Square, StrAmp, .09f } } },
    /* Cornet 8'     */ { Lower, 2, { { F8, Stack, Form1200, .10f }, { F8, Stack, Form1700, .06f } } },
    /* Trombone 8'   */ { Lower, 2, { { F8, Stack, Form600, .12f }, { F8, Stack, Form850, .08f } } },
    /* French Horn 8'*/ { Lower, 2, { { F8, Square, Flute, .10f }, { F8, Stack, Form425, .08f } } },
    /* English Horn  */ { Lower, 2, { { F8, Stack, Form1700, .10f }, { F8, Stack, Form1200, .05f } } },
    /* Vox Humana 8' */ { Lower, 2, { { F8, Square, Form600, .08f }, { F8, Stack, Form1700, .05f } } },
    /* Solo 4'       */ { Lower, 2, { { F4, Stack, StrAmp, .07f }, { F4, Square, Flute, .07f } } },
    /* Flute 4'      */ { Lower, 1, { { F4, Square, Flute, .12f } } },
    /* String 4'     */ { Lower, 1, { { F4, Stack, StrAmp, .09f } } },
    /* Accomp 8'     */ { Lower, 2, { { F8, Stack, Form425, .10f }, { F8, Square, Flute, .08f } } },
};
} // namespace lowrey
