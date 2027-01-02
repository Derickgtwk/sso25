#pragma once
// Voice table: what each tab does to the collectors.
//
// In the organ a tab is a switch. It connects one or more footage collectors to one or
// more of the eight triode tone filters (212, 300, 425, 600, 850, 1200, 1700, 2400 cycles),
// to the flute filters fed by key-range collector groups, or to the "string doubler"
// amplifier. Routing follows the voice chart on Drawing 1, Figure B of the service manual
// ("Tube, plug + socket chart", Dwg. 1): "chart:" marks a line read from it. Lines without that
// mark are still informed guesses.
//
// A tab is therefore NOT a voice in the polyphony sense: it adds gain to a fixed routing
// matrix. Turning on more tabs never costs more notes.
//
// Owner rules (2026-12-01):
//  - Solo tabs have no tone of their own: each one raises its family of tabs
//    (kVoiceFamily / kFamilySolo / kSoloBoost below).
//  - Tone Color only sounds while Quint 5 1/3' is on. It is keyed from the Quint's
//    tones and differs in its filters (2026-12-02) and, from A#5 up, in the doubler coils (2026-12-22).
//  - Nazard 2 2/3' (an addition, 2026-12-18, not on the Festival) is the true 2 2/3' pitch, an
//    octave and a fifth above 8', on its own tab: see FNazard below.
//  - No voice has a waveform of its own: every component carries the raw tone (divider square,
//    V1 pulse at the top), and the voice comes from its footages and filters (2026-12-02).
//  - String 8' takes the 8' and the 4' collectors into the string amp; Guitar's 8' goes to
//    the string amp. Accordion and Harpsichord have the same routing as String 8' in the
//    voice chart (4' + 8' collectors, string amp): what sets them apart is the keying their
//    effect tab switches on (see kEffectKeying).
//  - Kinura 8' (an addition, 2026-12-19, not on the Festival) is the Lowrey GAK25H's: the upper 8'
//    collector, with the 2' collector tied to it, through one fixed coil (L2) into the string
//    preamp: see KinuraCoil and kVoiceKinura.

namespace lowrey
{
enum Footage { F16 = 0, F8, F4, F2, F513, F223, FNazard, F135, F1, F113, kNumFootages };

// Semitone offset of each footage from the 8' pitch of the key.
// F223 is the Tone Color collector. The tab reads 5 1/3'-2 2/3' (the Festival's lettering): it is
// tuned like the Quint (+7) and goes through the 2 2/3' flute filters (owner, 2026-12-02). From A#5 up
// the drawings send it through the doubler coils, an octave higher: a true 2 2/3' (Dwg. 5A, owner
// 2026-12-22; see mapFootage in LowreyEngine.h).
// FNazard is the true 2 2/3' (+19), taken from the Lowrey GAK25H, whose Tibia 2 2/3' has its own 61
// keyswitches (service manual Dwg. 2). It is not on the Festival: added 2026-12-18 (owner). It has the
// Tone Color's flute groups (owner: that table is the right one for it); where the generator runs
// out it folds back through the doubler coils like the 2' (see mapFootage in LowreyEngine.h).
// F135 and F1 are the Tibia 1 3/5' (two octaves and a third) and 1' of the Lowrey H25R (service manual Dwg. 6; owner,
// 2026-12-30). With the Lincolnwood's generator they fold back as its 2' does.
// F113 is a true 1 1/3' (two octaves and a fifth), the plugin's own (owner, 2026-12-31): no Lowrey here has the stop, but the
// tones are the generator's, those the 2 2/3' plays an octave higher up, and the H25R's Chiff sounds at this pitch.
inline constexpr int kFootageOffset[kNumFootages] = { -12, 0, 12, 24, 7, 7, 19, 28, 36, 31 };

// Destinations inside one quality control chassis.
enum Dest
{
    Flute = 0,               // flute filters: each key-range collector group into its rung of the flutes' ladder
    Form212, Form300, Form425, Form600, Form850, Form1200, Form1700, Form2400, // a rung of the reeds' ladder, in the order of kToneFilterHz
    StrAmp,                  // string doubler amplifier (broadband)
    KinuraCoil,              // Kinura 8' (GAK25H): a fixed coil band-pass, then the string amp (see Chassis)
    PianoIn,                 // Piano (H25R): out of the chassis, to its keyer and filters (Piano.h)
    VoxCoupling,             // Vox Humana 8': its own coupling network into the 1700 filter (Heritage Dwg. 5C)
    CelloNet, ClarinetNet, OboeNet, VoxNetH25R,   // the H25R's: a network each before the string amp, 1700, 1200 and 1700 (see Chassis)
    MX1Trombone, MX1Cornet, MX1Clarinet, MX1Kinura, MX1Vox, MX1Cornet16, MX1Clarinet16,   // the MX-1's reeds, a filter each (FiltersMX1.h)
    MX1Diapason,             // and its Diapason's, one for each key group
    MX1Viola, MX1ViolaOctave, MX1Violina,   // its strings, likewise (StringsMX1 in VoicesMX1.h)
    MX1Cello, MX1Accordion, MX1AccordionTop, MX1Guitar, MX1Harpsichord, MX1Oboe, MX1EnglishHorn, MX1Saxophone, MX1FrenchHorn, MX1Trumpet   // and the others there
};

// The ladder of tone filters: 2-pole low-passes, one per figure. In the organ each manual has one
// filter of each figure from 212 to 2400 (packs P-5789-2 to -9, Dwg. 5A to 5C), shared by the flutes
// and the reeds of that manual; 3400 and 4800 are the plugin's (the organ has only the doubler coils
// there). Here each manual has two ladders, the flutes' and the reeds' (as on the GAK25H, Dwg. 5),
// because the Ensemble and the stereo rockers take the two families apart (ToneFilters in
// LowreyEngine.h). RC networks, no resonance: Q 0.5 = two real poles. docs/TECHNICAL.md reads all
// this beside the real organs.
inline constexpr int kNumToneFilters = 12;
inline constexpr float kToneFilterHz[kNumToneFilters] = { 212, 300, 425, 600, 850, 1200, 1700, 2400, 3400, 4800,
                                                          150, 6800 };   // the H25R's two more, out of order so the others keep their places
inline constexpr double kToneFilterQ = 0.5;

// The rung of a figure, or -1 if the ladder has none.
constexpr int toneFilterOf (float hz) noexcept
{
    for (int i = 0; i < kNumToneFilters; ++i)
        if (kToneFilterHz[i] == hz) return i;
    return -1;
}
static_assert (Form2400 - Form212 == toneFilterOf (2400), "Form212 to Form2400 follow the ladder");

// Key groups of a footage (the flute collector groups of FluteGroups.h), as a bit mask:
// Grps (1, 3) = groups 1 to 3. kAllGroups = the whole collector.
inline constexpr unsigned kAllGroups = 0xffffu;
constexpr unsigned Grps (int first, int last) noexcept
{
    unsigned m = 0;
    for (int i = first; i <= last; ++i) m |= 1u << (i - 1);
    return m;
}

// One connection of a tab: a footage collector into a destination, at a gain. What the
// collector carries is the raw tone itself (the divider's square, or the V1 pulse at the top):
// the organ has no other waveform, so the colour of a voice comes only from the footages it
// takes and the filters they go through (owner, 2026-12-02).
//  - groups: only these key groups of the footage take part (the voice chart wires some tabs
//    group by group, e.g. Trombone 8': 8' groups 1-5 to 850, groups 6-7 to 1200).
//  - into (Flute only): every chosen group feeds the flute filter of group `into` (1-based)
//    instead of its own, e.g. Diapason 8': groups 1-3 tied together on the 425 filter.
struct Comp
{
    Footage foot;
    Dest dest;
    float gain;
    unsigned groups = kAllGroups;
    int into = 0; // 0 = each group through its own filter
};

enum Manual { Upper = 0, Lower = 1 };

struct VoiceDef
{
    Manual manual;
    int numComps;
    Comp comps[4];
};

// Index order = kSwellTabs (0..18), the six effect voices (19..24), kGreatTabs[1..13] (25..37), Accomp 8' (38),
// then the voices added later, whose parameters come after every older one: Nazard 2 2/3' (39), Kinura 8' (40),
// Tibia 1 3/5' (41), Tibia 1' (42), and the Great's Tibia 2 2/3' (43) and Tibia 2' (44),
// the Piano (45), an effect voice, the Swell's Tibia 1 1/3' (46) and Diapason 8' (47), the Great's Octave 4' (48),
// the Xylophone (49), an effect voice, and the MX-1's Clarinet 16' (50) and Cornet 16' (51), heard on that organ only.
// TabDefs.h checks these indices against the tabs when the plugin is built.
inline constexpr int kVoiceSwellBase  = 0;
inline constexpr int kVoiceEffectBase = 19;
inline constexpr int kVoiceGreatBase  = 25;
inline constexpr int kVoiceAccomp     = 38;
inline constexpr int kVoiceNazard     = 39;
inline constexpr int kVoiceKinura     = 40;
inline constexpr int kVoiceTibia135   = 41;
inline constexpr int kVoiceTibia1     = 42;
inline constexpr int kVoiceGreatTibia223 = 43;
inline constexpr int kVoiceGreatTibia2 = 44;
inline constexpr int kVoicePiano      = 45;
inline constexpr int kVoiceTibia113   = 46;
inline constexpr int kVoiceSwellDiapason = 47;
inline constexpr int kVoiceOctave     = 48;
inline constexpr int kVoiceXylophone  = 49;
inline constexpr int kVoiceClarinet16 = 50;
inline constexpr int kVoiceCornet16   = 51;
inline constexpr int kNumVoices       = 52;
inline constexpr int kNumEffectVoices = kVoiceGreatBase - kVoiceEffectBase;
inline constexpr int kVoiceChimes     = kVoiceEffectBase + 5;
inline constexpr int kVoiceQuint      = 17;
inline constexpr int kVoiceToneColor  = 18;

// Solo families: a Solo tab raises every tab of its family by its kSoloBoost. The gains come from solving the
// Lincolnwood / Festival tab networks (Dwg. 5, 5A, 5B, 5C) with the generator's series resistors (Dwg. 2A), on the
// flutes: Swell 16' +8.6, 8' +5.0..5.5, 4' +8.4..9.4, 2' +3.5..4.6, Great 8' +2.8..4.3 over Accomp Med., 4' +7.2..7.9.
// The mutations' network gives +15..19, which no recording backs: they take the 16' value, the other Solo that
// lifts a 56K load. Until Dec. 23, 2026 every Solo was +8 dB, measured by the owner on one video.
enum Family { NoFamily = -1, FamSw16 = 0, FamSw8, FamSw4, FamSw2, FamSwMut, FamGr8, FamGr4, kNumFamilies };
inline constexpr float kSoloBoost[kNumFamilies] = {
    2.6607251f,  // Swell 16'       +8.5 dB
    1.7782794f,  // Swell 8'        +5 dB
    2.8183829f,  // Swell 4'        +9 dB
    1.5848932f,  // Swell 2'        +4 dB
    2.6607251f,  // Swell mutations +8.5 dB
    1.5848932f,  // Great 8'        +4 dB over Accomp Med.
    2.5118864f   // Great 4'        +8 dB
};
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
    NoFamily,                                                              // Accomp 8'
    FamSwMut,                                                              // Nazard 2 2/3' (a mutation: Solo 5 1/3'-2 2/3' raises it)
    FamSw8,                                                                // Kinura 8' (a Swell 8' voice: Solo 8' raises it)
    FamSwMut, FamSw2,                                                      // Tibia 1 3/5' (a mutation), Tibia 1' (with the 2')
    NoFamily, NoFamily,                                                    // the Great's Tibia 2 2/3' and 2': no Solo of their pitch there
    NoFamily,                                                              // Piano
    FamSwMut,                                                              // Tibia 1 1/3' (a mutation)
    FamSw8, FamGr4,                                                        // the Swell's Diapason 8', the Great's Octave 4'
    NoFamily,                                                              // Xylophone
    NoFamily, NoFamily                                                     // the MX-1's two 16' reeds: that organ has no Solo
};

// Keying that each special effect tab switches on while it is down, as printed on the tab
// ("Attack S.", "Sust. M", "Vib S-H Sust. L", ...). Index: effect voice 0..5.
struct EffectKeying { bool slowAttack; int sustain; bool vibSlowHeavy; }; // sustain: 0 none, 1 medium, 2 long
inline constexpr EffectKeying kEffectKeying[kNumEffectVoices] = {
    { true,  0, false },  // Accordion:   Attack S.
    { false, 1, false },  // Harpsichord: Sust. M
    { false, 2, true  },  // Vibra-Harp:  Vib S-H, Sust. L
    { false, 2, true  },  // Guitar:      Vib S-H, Sust. L
    { false, 2, false },  // Music Box:   Sust. L
    { false, 2, false },  // Chimes:      Sust. L
};

inline constexpr EffectKeying kPianoKeying { false, 2, false };  // Piano: Sust. L (it opens the sustain line, Dwg. 2)

inline constexpr VoiceDef kVoices[kNumVoices] = {
    // ------------------------------------------------ Swell
    /* Solo 16'      */ { Upper, 0, {} },                                                                 // +8.5 dB on the 16' family
    /* Flute 16'     */ { Upper, 1, { { F16, Flute, .17f } } },
    /* Trombone 16'  */ { Upper, 2, { { F16, Form600, .093f }, { F16, Form850, .062f } } },   // chart: 16' coll (600 + 850)
    /* Cello 16'     */ { Upper, 1, { { F16, StrAmp, .086f } } },                                    // chart: 16' coll (str. amp)
    /* Solo 8'       */ { Upper, 0, {} },                                                                 // +5 dB on the 8' family
    /* Flute 8'      */ { Upper, 1, { { F8, Flute, .17f } } },                                     // chart: groups 1..7
    /* String 8'     */ { Upper, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },   // 8' + 4' collectors in the string amp (owner)
    /* Clarinet 8'   */ { Upper, 1, { { F8, StrAmp, .09f } } },                                    // chart: 8' coll (str. amp)
    /* Trumpet 8'    */ { Upper, 3, { { F8, Form1200, .098f }, { F4, Form1200, .035f }, { F4, Form1700, .028f } } }, // chart: 8' (1200), 4' (1200 + 1700)
    /* Saxophone 8'  */ { Upper, 3, { { F8, StrAmp, .032f }, { F8, Form600, .076f }, { F4, Form600, .032f } } },       // chart: 8' (str. amp, 600), 4' (600)
    /* Oboe 8'       */ { Upper, 3, { { F8, Form1700, .092f }, { F4, Form1700, .036f }, { F4, Form2400, .028f } } },  // chart: 8' (1700), 4' (1700, 2400)
    /* Solo 4'       */ { Upper, 0, {} },                                                                 // +9 dB on the 4' family
    /* Flute 4'      */ { Upper, 1, { { F4, Flute, .14f } } },
    /* String 4'     */ { Upper, 1, { { F4, StrAmp, .062f } } },
    /* Solo 2'       */ { Upper, 0, {} },                                                                 // +4 dB on the 2' family
    /* Piccolo 2'    */ { Upper, 1, { { F2, Flute, .11f } } },
    /* Solo 5 1/3'-2 2/3' */ { Upper, 0, {} },                                                            // +8.5 dB on the mutations
    /* Quint 5 1/3'  */ { Upper, 1, { { F513, Flute, .1f } } },
    /* Tone Color 5 1/3'-2 2/3' */ { Upper, 1, { { F223, Flute, .09f } } },                             // flute groups (owner's table); only with Quint on

    // ------------------------------------------------ Special effect voices (upper manual, sustain-keyed)
    /* Accordion     */ { Upper, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },   // chart: 4' + 8' coll (str. amp); slow attack
    /* Harpsichord   */ { Upper, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },   // chart: 4' + 8' coll (str. amp); medium sustain
    /* Vibra-Harp    */ { Upper, 1, { { F8, Flute, .16f } } },                                                             // chart: flute groups
    /* Guitar        */ { Upper, 2, { { F4, Form2400, .067f }, { F8, StrAmp, .035f } } }, // chart: 4' groups (2400 fil.); 8' in the string amp (owner)
    /* Music Box     */ { Upper, 2, { { F4, Form2400, .07f }, { F2, Flute, .08f } } },                              // chart: 4' groups (2400 fil.); 2' is a guess
    /* Chimes        */ { Upper, 2, { { F8, Flute, .12f }, { F4, Flute, .05f } } },                                 // plus the chime keying (see Engine)

    // ------------------------------------------------ Great
    /* Solo 8'       */ { Lower, 0, {} },                                                                 // +4 dB on the Great 8' family
    /* Melodia 8'    */ { Lower, 1, { { F8, Flute, .16f } } },   // chart: 8' groups 1..7 (flute)
    /* Diapason 8'   */ { Lower, 4, { { F8, Flute, .09f, Grps (1, 3), 3 }, { F8, Flute, .09f, Grps (4, 7) }, { F8, StrAmp, .038f }, { F4, StrAmp, .038f } } }, // chart: 8' grps 1-3 tied on the 425 filter, 4-7 as flute; 8' & 4' voicing collectors to str. amp
    /* Viola 8'      */ { Lower, 2, { { F8, StrAmp, .06f }, { F4, StrAmp, .06f } } },                     // chart: 8' & 4' coll (str. amp), like String 8' (owner)
    /* Clarinet 8'   */ { Lower, 1, { { F8, Form1200, .102f } } },                                       // chart: 8' coll (1200 grid)
    /* Cornet 8'     */ { Lower, 2, { { F8, Form1700, .089f }, { F4, Form1200, .044f } } },                 // chart: 8' coll (1700), 4' coll (1200 grid)
    /* Trombone 8'   */ { Lower, 3, { { F8, Form850, .106f, Grps (1, 5) }, { F8, Form1200, .106f, Grps (6, 7) }, { F4, Form600, .053f, Grps (1, 5) } } }, // chart: 8' grps 1-5 (850) with the 4' coll (600); grps 6-7 only 8' (1200) (owner, 2026-12-02)
    /* French Horn 8'*/ { Lower, 4, { { F8, Flute, .066f, Grps (1, 3), 3 }, { F8, Flute, .066f, Grps (4, 7) }, { F8, Form425, .029f }, { F4, Form425, .029f } } }, // chart: flute part as Diapason; 8' & 4' voicing collectors to 425
    /* English Horn  */ { Lower, 2, { { F8, Form1700, .084f }, { F4, Form1700, .042f } } },                // chart: 4' & 8' colls (1700 grid)
    /* Vox Humana 8' */ { Lower, 2, { { F8, VoxCoupling, .084f }, { F4, VoxCoupling, .042f } } },          // chart: 4' & 8' colls (1700 grid), as English Horn; coupling from the Heritage (see Chassis)
    /* Solo 4'       */ { Lower, 0, {} },                                                                 // +8 dB on the Great 4' family
    /* Flute 4'      */ { Lower, 1, { { F4, Flute, .12f } } },   // chart: 4' groups 1..7 (flute)
    /* String 4'     */ { Lower, 1, { { F4, StrAmp, .056f } } },   // chart: 4' coll (str. amp)
    /* Accomp 8'     */ { Lower, 2, { { F8, Form425, .06f }, { F8, Flute, .08f } } },

    // ------------------------------------------------ added later (upper manual)
    /* Nazard 2 2/3' */ { Upper, 1, { { FNazard, Flute, .09f } } },   // true 2 2/3' (GAK25H Tibia 2 2/3'), Tone Color's flute groups; sounds on its own
    // Kinura 8' (GAK25H Dwg. 2): the U.M. 8' collector (Q21/Q22), which has the 2' reed/string collector
    // tied to it, into L2. The 2' groups reach the collector through 4K against the 8' groups' 1K
    // (each 2' group also has 1.3K to ground), so the 2' is about a quarter of the 8' (estimate).
    /* Kinura 8'     */ { Upper, 2, { { F8, KinuraCoil, .376f }, { F2, KinuraCoil, .094f } } },
    // The H25R's two high Tibias (Dwg. 6). Each group feeds its filter through 82K on the 1 3/5', as on the 2 2/3',
    // and through 120K on the 1': the first as loud as the Nazard, the second 82/120 of it.
    /* Tibia 1 3/5'  */ { Upper, 1, { { F135, Flute, .09f } } },
    /* Tibia 1'      */ { Upper, 1, { { F1, Flute, .0615f } } },
    // The H25R's two high Tibias of the Great (Dwg. 4): every group feeds its filter through 120K, as the Tibia 8' does
    // there (the 4' through 180K), so they come in as loud as Melodia 8'. The groups' own gains differ: .16 x .54 / .81.
    /* Tibia 2 2/3'  */ { Lower, 1, { { FNazard, Flute, .107f } } },
    /* Tibia 2'      */ { Lower, 1, { { F2, Flute, .16f } } },
    // The H25R's Piano: the upper reed and string collectors as its preamps mix them (Dwg. 6), into Piano.h
    /* Piano         */ { Upper, 3, { { F8, PianoIn, 1.0f }, { F4, PianoIn, .82f }, { F2, PianoIn, .37f } } },
    // The plugin's own (owner, 2026-12-31), wired as the two Tibias beside it; between them in level, which no drawing gives
    /* Tibia 1 1/3'  */ { Upper, 1, { { F113, Flute, .075f } } },
    // The H25R's last three (owner, 2026-12-31). The Diapason and the Octave as the Lincolnwood would wire them: the first like its
    // own Great Diapason, the second its 4' collector on the 1200 and the 1700 grid, where that manual's reeds go (Dwg. 4 has the
    // same two). With the Organ on H25R both take that organ's wiring, below. The Xylophone's groups go through 100K to the
    // filters of the 8' and 4' Tibias (Dwg. 5).
    /* Diapason 8'   */ { Upper, 4, { { F8, Flute, .09f, Grps (1, 3), 3 }, { F8, Flute, .09f, Grps (4, 7) }, { F8, StrAmp, .038f }, { F4, StrAmp, .038f } } },
    /* Octave 4'     */ { Lower, 2, { { F4, Form1200, .055f }, { F4, Form1700, .055f } } },
    /* Xylophone     */ { Upper, 2, { { F8, Flute, .14f }, { F4, Flute, .14f } } },
    /* Clarinet 16'  */ { Upper, 0, {} },                                                                 // the MX-1's (kMX1Comps)
    /* Cornet 16'    */ { Upper, 0, {} }
};

// ---------------------------------------------------------------- the H25R's strings, reeds and diapason
// With the Organ on H25R the tabs that organ has too take its own wiring (R-1, Dwg. 4, 6 and 8; owner, 2026-12-31). Its preamps
// chain the collectors: the 4' one takes 4' (680 ohm), 2' (1.5K) and 1' (3.9K), and goes through 33K into the 8' one, and that
// through 39K into the 16' one, so a tab brings the octaves above its own: 8' mix = 8' + .82 x 4' + .37 x 2' + .14 x 1'. The 2'
// collector ends at Lowrey's C5 and the 1' at C4 (above, those stops play from coils that never reach the collectors); the Cello and
// the Trombone leave the 1' grounded. Written with the ratios of the drawings; how loud each tab is as a whole is the plugin's,
// the level of its Lincolnwood wiring on average over the keys.
// The sheet has the Great Diapason's third group on 1700 and the fourth on 600, in both revisions; here they go up in order, as on
// the Swell's (Dwg. 5). The Trumpet's resistor to 1200 has no value printed: 680K, the one beside it.
// Not on the H25R, so as on the Lincolnwood: Saxophone, the Great's Clarinet, Trombone and English Horn, and the effect voices. Kinura
// keeps the GAK25H's coil: the H25R's has no value printed.
struct H25RComp { int voice; Footage foot; Dest dest; float gain; unsigned groups = kAllGroups; };   // groups: the H25R's own
inline constexpr H25RComp kH25RComps[] = {
    // Trombone 16': 220K, 270K, 220K + 220K
    { 2, F16, Form425, 0.0609f }, { 2, F8, Form425, 0.0420f }, { 2, F4, Form425, 0.0345f }, { 2, F2, Form425, 0.0155f, Grps (1, 6) },
    { 2, F16, Form600, 0.0496f }, { 2, F8, Form600, 0.0342f }, { 2, F4, Form600, 0.0281f }, { 2, F2, Form600, 0.0126f, Grps (1, 6) },
    { 2, F16, Form850, 0.0305f }, { 2, F8, Form850, 0.0210f }, { 2, F4, Form850, 0.0172f }, { 2, F2, Form850, 0.0078f, Grps (1, 6) },
    // Cello 16': 680K to the string preamp
    { 3, F16, CelloNet, 0.0627f }, { 3, F8, CelloNet, 0.0433f }, { 3, F4, CelloNet, 0.0355f }, { 3, F2, CelloNet, 0.0160f, Grps (1, 6) },
    // String 8' (Salicional): 560K to the string preamp
    { 6, F8, StrAmp, 0.0637f }, { 6, F4, StrAmp, 0.0522f }, { 6, F2, StrAmp, 0.0235f, Grps (1, 6) }, { 6, F1, StrAmp, 0.0091f, Grps (1, 4) },
    // Clarinet 8': 8' alone, 68K and .0033 into 1700
    { 7, F8, ClarinetNet, 0.1330f },
    // Trumpet 8': 8' mix 680K to each, 4' mix 560K
    { 8, F8, Form1200, 0.0360f }, { 8, F4, Form1200, 0.0732f }, { 8, F2, Form1200, 0.0330f, Grps (1, 6) }, { 8, F1, Form1200, 0.0127f, Grps (1, 4) },
    { 8, F8, Form1700, 0.0360f }, { 8, F4, Form1700, 0.0295f }, { 8, F2, Form1700, 0.0133f, Grps (1, 6) }, { 8, F1, Form1700, 0.0051f, Grps (1, 4) },
    // Oboe 8': 800 MMF into 1200
    { 10, F8, OboeNet, 0.4034f }, { 10, F4, OboeNet, 0.3308f }, { 10, F2, OboeNet, 0.1489f, Grps (1, 6) }, { 10, F1, OboeNet, 0.0576f, Grps (1, 4) },
    // String 4' (Violina): 560K to the string preamp
    { 13, F4, StrAmp, 0.0575f }, { 13, F2, StrAmp, 0.0259f, Grps (1, 6) }, { 13, F1, StrAmp, 0.0100f, Grps (1, 4) },
    // Diapason 8': each group's 8' (100K), 4' (270K) and 2' (330K) on one filter
    { kVoiceGreatBase + 2, F8, Form300, 0.0792f, Grps (1, 1) }, { kVoiceGreatBase + 2, F4, Form300, 0.0293f, Grps (1, 1) }, { kVoiceGreatBase + 2, F2, Form300, 0.0240f, Grps (1, 1) },
    { kVoiceGreatBase + 2, F8, Form425, 0.0792f, Grps (2, 2) }, { kVoiceGreatBase + 2, F4, Form425, 0.0293f, Grps (2, 2) }, { kVoiceGreatBase + 2, F2, Form425, 0.0240f, Grps (2, 2) },
    { kVoiceGreatBase + 2, F8, Form600, 0.0792f, Grps (3, 3) }, { kVoiceGreatBase + 2, F4, Form600, 0.0293f, Grps (3, 3) }, { kVoiceGreatBase + 2, F2, Form600, 0.0240f, Grps (3, 3) },
    { kVoiceGreatBase + 2, F8, Form850, 0.0792f, Grps (4, 4) }, { kVoiceGreatBase + 2, F4, Form850, 0.0293f, Grps (4, 4) }, { kVoiceGreatBase + 2, F2, Form850, 0.0240f, Grps (4, 4) },
    { kVoiceGreatBase + 2, F8, Form1200, 0.0792f, Grps (5, 5) }, { kVoiceGreatBase + 2, F4, Form1200, 0.0293f, Grps (5, 5) }, { kVoiceGreatBase + 2, F2, Form1200, 0.0240f, Grps (5, 5) },
    { kVoiceGreatBase + 2, F8, Form1700, 0.0792f, Grps (6, 6) }, { kVoiceGreatBase + 2, F4, Form1700, 0.0293f, Grps (6, 6) }, { kVoiceGreatBase + 2, F2, Form1700, 0.0240f, Grps (6, 6) },
    { kVoiceGreatBase + 2, F8, Form2400, 0.0792f, Grps (7, 7) }, { kVoiceGreatBase + 2, F4, Form2400, 0.0293f, Grps (7, 7) }, { kVoiceGreatBase + 2, F8, Form2400, 0.0792f, Grps (8, 8) },
    { kVoiceGreatBase + 2, F4, Form2400, 0.0293f, Grps (8, 8) },
    // Viola 8' (Dulciana): 560K to the string preamp
    { kVoiceGreatBase + 3, F8, StrAmp, 0.0689f }, { kVoiceGreatBase + 3, F4, StrAmp, 0.0465f }, { kVoiceGreatBase + 3, F2, StrAmp, 0.0209f, Grps (1, 6) },
    // Cornet 8': 8' mix 220K and 560K, 4' mix 680K
    { kVoiceGreatBase + 5, F8, Form1200, 0.0615f }, { kVoiceGreatBase + 5, F4, Form1200, 0.0614f }, { kVoiceGreatBase + 5, F2, Form1200, 0.0276f, Grps (1, 6) }, { kVoiceGreatBase + 5, F8, Form1700, 0.0242f },
    { kVoiceGreatBase + 5, F4, Form1700, 0.0163f }, { kVoiceGreatBase + 5, F2, Form1700, 0.0073f, Grps (1, 6) },
    // French Horn 8': 180K and 330K
    { kVoiceGreatBase + 7, F8, Form425, 0.0532f }, { kVoiceGreatBase + 7, F4, Form425, 0.0359f }, { kVoiceGreatBase + 7, F2, Form425, 0.0162f, Grps (1, 6) }, { kVoiceGreatBase + 7, F8, Form600, 0.0290f },
    { kVoiceGreatBase + 7, F4, Form600, 0.0196f }, { kVoiceGreatBase + 7, F2, Form600, 0.0088f, Grps (1, 6) },
    // Vox Humana 8': 300 MMF and 1M into 1700
    { kVoiceGreatBase + 9, F8, VoxNetH25R, 0.1839f }, { kVoiceGreatBase + 9, F4, VoxNetH25R, 0.1242f }, { kVoiceGreatBase + 9, F2, VoxNetH25R, 0.0559f, Grps (1, 6) },
    // String 4' (Violina): 560K to the string preamp
    { kVoiceGreatBase + 12, F4, StrAmp, 0.0523f }, { kVoiceGreatBase + 12, F2, StrAmp, 0.0235f, Grps (1, 6) },
    // the Swell's Diapason 8' (Dwg. 5): the same resistors and filters
    { kVoiceSwellDiapason, F8, Form300, 0.0792f, Grps (1, 1) }, { kVoiceSwellDiapason, F4, Form300, 0.0293f, Grps (1, 1) }, { kVoiceSwellDiapason, F2, Form300, 0.0240f, Grps (1, 1) },
    { kVoiceSwellDiapason, F8, Form425, 0.0792f, Grps (2, 2) }, { kVoiceSwellDiapason, F4, Form425, 0.0293f, Grps (2, 2) }, { kVoiceSwellDiapason, F2, Form425, 0.0240f, Grps (2, 2) },
    { kVoiceSwellDiapason, F8, Form600, 0.0792f, Grps (3, 3) }, { kVoiceSwellDiapason, F4, Form600, 0.0293f, Grps (3, 3) }, { kVoiceSwellDiapason, F2, Form600, 0.0240f, Grps (3, 3) },
    { kVoiceSwellDiapason, F8, Form850, 0.0792f, Grps (4, 4) }, { kVoiceSwellDiapason, F4, Form850, 0.0293f, Grps (4, 4) }, { kVoiceSwellDiapason, F2, Form850, 0.0240f, Grps (4, 4) },
    { kVoiceSwellDiapason, F8, Form1200, 0.0792f, Grps (5, 5) }, { kVoiceSwellDiapason, F4, Form1200, 0.0293f, Grps (5, 5) }, { kVoiceSwellDiapason, F2, Form1200, 0.0240f, Grps (5, 5) },
    { kVoiceSwellDiapason, F8, Form1700, 0.0792f, Grps (6, 6) }, { kVoiceSwellDiapason, F4, Form1700, 0.0293f, Grps (6, 6) }, { kVoiceSwellDiapason, F2, Form1700, 0.0240f, Grps (6, 6) },
    { kVoiceSwellDiapason, F8, Form2400, 0.0792f, Grps (7, 8) }, { kVoiceSwellDiapason, F4, Form2400, 0.0293f, Grps (7, 8) },
    // Octave 4': 4' mix 420K to each
    { kVoiceOctave, F4, Form1200, 0.0550f }, { kVoiceOctave, F2, Form1200, 0.0248f, Grps (1, 6) },
    { kVoiceOctave, F4, Form1700, 0.0550f }, { kVoiceOctave, F2, Form1700, 0.0248f, Grps (1, 6) },
};

// ---------------------------------------------------------------- the MX-1's
// With the Organ on MX-1 (D-600; owner, 2027-01-02). Every flute reaches the mixer through 47K, the 16' through 24K (Dwg. 4). The reeds
// are fed by mixers that add the octaves above: 8' mix = 8' (10K) + 4' (20K), 16' mix = 16' (10K) + 8' (20K) + 4' (39K) (Dwg. 7).
// On that organ: the seven flutes of the Swell but the 1 3/5' and 1 1/3', the Great's at 8', 4' and 2', Trombone 16', Kinura 8', the Great's Diapason and
// Vox Humana 8'. Its Clarinet and its Cornet are 16' stops of the upper manual, tabs of their own that stand where the Solo tabs are on
// the others; the 8' tabs of those names have that mix and filter an octave up, so that no tab changes its pitch with the organ (owner). The other reeds and strings
// come from its strings, its Percussion and its Symphonizers, the Trumpet's from the H25-4 (VoicesMX1.h). Each reed as loud as before on
// average over the keys.
inline constexpr H25RComp kMX1Comps[] = {
    { 1, F16, Flute, .09f * 47 / 24 }, { 5, F8, Flute, .09f }, { 12, F4, Flute, .09f }, { 15, F2, Flute, .09f }, { kVoiceQuint, F513, Flute, .09f },
    { kVoiceNazard, FNazard, Flute, .09f }, { kVoiceTibia135, F135, Flute, .09f }, { kVoiceTibia113, F113, Flute, .09f }, { kVoiceTibia1, F1, Flute, .09f },
    { kVoiceGreatBase + 1, F8, Flute, .085f }, { kVoiceGreatBase + 11, F4, Flute, .085f }, { kVoiceGreatTibia223, FNazard, Flute, .085f }, { kVoiceGreatTibia2, F2, Flute, .085f },
    { 2, F16, MX1Trombone, .084f }, { 2, F8, MX1Trombone, .084f * 10 / 20 }, { 2, F4, MX1Trombone, .084f * 10 / 39 },
    { kVoiceClarinet16, F16, MX1Clarinet16, .078f },
    { kVoiceCornet16, F16, MX1Cornet16, .08f }, { kVoiceCornet16, F8, MX1Cornet16, .08f * 10 / 20 }, { kVoiceCornet16, F4, MX1Cornet16, .08f * 10 / 39 },
    { 7, F8, MX1Clarinet, .078f }, { kVoiceGreatBase + 4, F8, MX1Clarinet, .065f },
    { kVoiceGreatBase + 5, F8, MX1Cornet, .08f }, { kVoiceGreatBase + 5, F4, MX1Cornet, .08f * 10 / 20 }, { kVoiceGreatBase + 5, F2, MX1Cornet, .08f * 10 / 39 },
    { kVoiceKinura, F8, MX1Kinura, .082f }, { kVoiceKinura, F4, MX1Kinura, .082f * 10 / 20 },
    { kVoiceGreatBase + 9, F8, MX1Vox, .06f }, { kVoiceGreatBase + 9, F4, MX1Vox, .06f * 10 / 20 },
    { kVoiceGreatBase + 2, F8, MX1Diapason, .05f }, { kVoiceGreatBase + 2, F4, MX1Diapason, .05f * 27 / 47 },
    { kVoiceSwellDiapason, F8, MX1Diapason, .05f }, { kVoiceSwellDiapason, F4, MX1Diapason, .05f * 27 / 47 },
    // not on that organ: the Lincolnwood's wiring, lower, because these flute filters let more through (owner: no surprise in going from one organ to another)
    { kVoiceEffectBase + 2, F8, Flute, .08f }, { kVoiceChimes, F8, Flute, .054f }, { kVoiceChimes, F4, Flute, .0225f },   // Vibra-Harp, Chimes
    { kVoiceXylophone, F8, Flute, .068f }, { kVoiceXylophone, F4, Flute, .068f },
    // tabs that the organ has not: from its strings, its Percussion and its Symphonizers (VoicesMX1.h), fed by mixers like its own
    { 3, F16, MX1Cello, .204f }, { 3, F8, MX1Cello, .204f * 10 / 20 }, { 3, F4, MX1Cello, .204f * 10 / 39 },
    { 6, F8, MX1Viola, .1f }, { 6, F4, MX1ViolaOctave, .1f }, { kVoiceGreatBase + 3, F8, MX1Viola, .1f }, { kVoiceGreatBase + 3, F4, MX1ViolaOctave, .1f },
    { 13, F4, MX1Violina, .112f }, { kVoiceGreatBase + 12, F4, MX1Violina, .1f },
    { kVoiceEffectBase, F8, MX1Accordion, .195f }, { kVoiceEffectBase, F4, MX1Accordion, .195f * 22 / 100 }, { kVoiceEffectBase, F2, MX1Accordion, .195f * 11 / 100 },
    { kVoiceEffectBase, F4, MX1AccordionTop, .195f }, { kVoiceEffectBase, F2, MX1AccordionTop, .195f * 10 / 20 },
    { kVoiceEffectBase + 1, F8, MX1Harpsichord, .313f }, { kVoiceEffectBase + 1, F4, MX1Harpsichord, .313f * 10 / 20 }, { kVoiceEffectBase + 1, F2, MX1Harpsichord, .313f * 10 / 39 },
    { kVoiceEffectBase + 3, F8, MX1Guitar, .157f }, { kVoiceEffectBase + 3, F4, MX1Guitar, .157f * 10 / 20 },
    { kVoicePiano, F8, PianoIn, 1.0f }, { kVoicePiano, F4, PianoIn, .5f },
    { 8, F8, MX1Trumpet, .0072f }, { 8, F4, MX1Trumpet, .0072f * 10 / 20 },
    { 9, F8, MX1Saxophone, .0376f }, { 9, F4, MX1Saxophone, .0376f * 10 / 20 }, { 9, F2, MX1Saxophone, .0376f * 10 / 39 },
    { 10, F8, MX1Oboe, .0339f }, { 10, F4, MX1Oboe, .0339f * 10 / 20 }, { 10, F2, MX1Oboe, .0339f * 10 / 39 },
    { kVoiceGreatBase + 6, F8, MX1Trombone, .0537f }, { kVoiceGreatBase + 6, F4, MX1Trombone, .0537f * 10 / 20 }, { kVoiceGreatBase + 6, F2, MX1Trombone, .0537f * 10 / 39 },
    { kVoiceGreatBase + 7, F8, MX1FrenchHorn, .136f }, { kVoiceGreatBase + 7, F4, MX1FrenchHorn, .136f * 10 / 20 },
    { kVoiceGreatBase + 8, F8, MX1EnglishHorn, .08f }, { kVoiceGreatBase + 8, F4, MX1EnglishHorn, .08f * 10 / 20 }, { kVoiceGreatBase + 8, F2, MX1EnglishHorn, .08f * 10 / 39 },
};

// The tabs that an organ (ToneGenerator.h) wires in its own way.
struct OwnWiring
{
    const H25RComp* first; int count;
    constexpr const H25RComp* begin() const noexcept { return first; }
    constexpr const H25RComp* end() const noexcept { return first + count; }
};
constexpr OwnWiring ownWiringOf (int generator) noexcept
{
    return generator == 1 ? OwnWiring { kH25RComps, (int) (sizeof (kH25RComps) / sizeof (H25RComp)) }
         : generator == 2 ? OwnWiring { kMX1Comps, (int) (sizeof (kMX1Comps) / sizeof (H25RComp)) } : OwnWiring { kH25RComps, 0 };
}
constexpr bool rewiredOn (int generator, int voice) noexcept
{
    for (const auto& c : ownWiringOf (generator)) if (c.voice == voice) return true;
    return false;
}
} // namespace lowrey
