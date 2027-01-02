// The factory presets, unchanged from the JUCE version (Source/PluginProcessor.cpp there).
#include "PluginProcessor.h"

using namespace lowrey;

void LowreyAudioProcessor::loadFactoryPresets()
{
    int n = 0;
    auto make = [this, &n] (const char* name, const char* folder, std::initializer_list<std::pair<const char*, float>> vals)
    {
        jassert (n < kNumFactoryPresets);
        auto& f = factory[(size_t) yup::jmin (n++, kNumFactoryPresets - 1)];
        f.name = name;
        f.folder = folder;
        f.values.clear();
        for (auto& [id, v] : vals) f.values[id] = v;
        // owner, 2026-12-05: every preset taken from a Lowrey method book or songbook plays
        // through the built-in Leslie (Leslie Int.); since 2026-12-11 (owner) with the rotor
        // stopped (Leslie Trem STOP), so the speaker is heard without the rotation
        static const char* const books[] = { "Fun with the Lowrey Organ", "Additional Special Effects", "Sing Along with Mitch",
                                             "Music of Hawaii", "Melody Masterpieces", "Famous Song Hits" };
        for (auto* b : books)
            if (f.folder == b) { f.values[kParamLeslieExt] = (float) kLeslieInternal; f.values[kParamLeslieTrem] = (float) kLeslieStop; }
        // owner, 2026-12-20: the Main/Leslie rockers. The method books were written for the 1950s
        // Lowreys, before any Leslie: all on the Main (the stationary speakers). Records with the
        // Leslie (The Band, Soft Machine) and the Beatles' two (Leslie, rotor stopped): all on the
        // Leslie. Everything else stays neutral (Both), as does the Line, where the rockers do nothing.
        {
            int amp = Settings::kAmpBoth;
            for (auto* b : books)
                if (f.folder == b) amp = Settings::kAmpMain;
            static const char* const leslieOnly[] = { "Chest Fever", "The Shape I'm In", "Before the Flood Strings", "Moon In June" };
            static const char* const leslieStopped[] = { "Mr. Kite Fairground", "Lucy in the Sky" };
            for (auto* nm : leslieOnly) if (f.name == nm) amp = Settings::kAmpLeslie;
            for (auto* nm : leslieStopped)
                if (f.name == nm) { amp = Settings::kAmpLeslie; f.values[kParamLeslieExt] = (float) kLeslieInternal; f.values[kParamLeslieTrem] = (float) kLeslieStop; }
            for (auto* id : { kParamStereoSwell, kParamStereoGreat, kParamStereoTibia, kParamStereoReed })
                if (f.values.find (id) == f.values.end()) f.values[id] = (float) amp;
        }
        // owner, 2026-12-12: every factory preset plays Jensen ideal on Leslie Internal, but "Lucy in
        // the Sky", which holds its own speaker
        if (f.values.find (kPresetSpeaker) == f.values.end()) f.values[kPresetSpeaker] = (float) kDefaultSpeaker;
        // owner, 2026-12-19: presets hold the Drive. Every factory preset sets it, at 0 dB (the amp as it
        // is) unless it gives its own, so going through them never keeps the last one's distortion
        if (f.values.find (kParamDrive) == f.values.end()) f.values[kParamDrive] = 0.0f;
    };
    // The Festival has no memory pistons, so these first 8 do not come from Lowrey literature. They
    // are starting points; the user saves their own registrations as .fxp files.
    make ("Flutes", "",        { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "vib_on", 1 },
                                 { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 } });
    make ("Full Solo", "",     { { "sw_flute16", 1 }, { "sw_solo16", 1 }, { "sw_trumpet8", 1 }, { "sw_string8", 1 }, { "sw_solo8", 1 },
                                 { "sw_flute4", 1 }, { "sw_solo4", 1 }, { "sw_piccolo2", 1 }, { "sw_solo2", 1 },
                                 { "gr_diapason8", 1 }, { "gr_solo8", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 },
                                 { "ped_bourdon16", 1 } });
    make ("Trumpet + AOC", "", { { "sw_trumpet8", 1 }, { "sw_solo8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "gr_melodia8", 1 },
                                 { "gr_viola8", 1 }, { "aoc_on", 1 }, { "vib_on", 1 }, { "glide_vibrato", 1 } });
    make ("Vibra-Harp", "",    { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "fx_vibraharp", 1 }, { "fx_sust_on", 1 },
                                 { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "s2g_on", 1 }, { "s2g_full", 1 }, { "vib_on", 1 } });
    make ("Theatre", "",       { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_piccolo2", 1 },
                                 { "sw_quint513", 1 }, { "sw_tonecolor", 1 }, { kParamAccompLevel, 0 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 },
                                 { "vib_on", 1 }, { "vib_heavy", 1 }, { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 } });
    make ("Hymn", "",          { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_string4", 1 },
                                 { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "s2g_on", 1 },
                                 { "ped_bourdon16", 1 } });
    make ("Guitar", "",        { { "fx_guitar", 1 }, { kParamAccompLevel, 0 }, { "gr_melodia8", 1 },
                                 { "ped_stringbass8", 1 }, { "ped_sust_on", 1 } });
    make ("Chimes", "",        { { "fx_chimes", 1 }, { "sw_flute8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 },
                                 { "ped_bourdon16", 1 } });

    // "Fun with the Lowrey Organ" (Barron Smith, Pointer System, c. 1960; owner's scan
    // 2026-12-03). Each page gives a registration for three models; the Lincolnwood column is
    // the one used here, because the Lincolnwood is the Festival's forerunner and has nearly its
    // tabs. Where the Lincolnwood names a tab the Festival lacks, the Heritage column is used.
    // Book to Festival:
    //   Geigen 8' (lower)        -> Diapason 8' (the Heritage column has Diapason in the same places)
    //   String 8' (lower)        -> Viola 8' (the Great's 8' string)
    //   Pedal 16' / Pedal 8'     -> Pedal Bourdon 16' / Pedal String Bass 8'
    //   Pedal Soft/Medium, Sustain On -> ped_level 0/1, Pedal Sust. On (Med.)
    //   Manual Sustain On, Medium/Long -> Manual Sust. On, Med./Long
    //   Organ Volume Full (Heritage: Solo) -> Organ Volume Solo
    //   8'-4' Upper to Lower On, Soft/Loud -> Swell to Great On, Soft/Full
    //   Staccato (Calliope)      -> no Festival tab; left out
    // Volume tabs and Brilliance the book does not name stay at their defaults, as in the other
    // factory presets. Printed page numbers in the comments.
    const char* fun = "Fun with the Lowrey Organ";
    make ("Clarinet", fun,               // p. 6, Barcarolle
          { { "sw_solo8", 1 }, { "sw_clarinet8", 1 }, { "gr_diapason8", 1 }, { "gr_frenchhorn8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Flute", fun,                  // p. 7, Cielito Lindo
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "gr_voxhumana8", 1 }, { "gr_viola8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("String", fun,                 // p. 8, Merry Widow
          { { "sw_solo8", 1 }, { "sw_string8", 1 }, { "gr_diapason8", 1 }, { "gr_voxhumana8", 1 }, { "gr_viola8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Trombone", fun,               // p. 9, Home on the Range
          { { "sw_trombone16", 1 }, { "gr_trombone8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Trumpet", fun,                // p. 10, Ciribiribin
          { { "sw_solo8", 1 }, { "sw_trumpet8", 1 }, { "gr_diapason8", 1 }, { "gr_frenchhorn8", 1 }, { "fx_attack_slow", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("Cello", fun,                  // p. 11, Largo
          { { "sw_cello16", 1 }, { "gr_diapason8", 1 }, { "gr_viola8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Diapason (lower)", fun,               // p. 12, Rock of Ages; Heritage column (the Lincolnwood has an
                                         // upper Diapason the Festival lacks); both hands on the lower
          { { "gr_solo8", 1 }, { "gr_diapason8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 } });
    make ("Saxophone", fun,              // p. 12, Good Night Ladies
          { { "sw_solo8", 1 }, { "sw_sax8", 1 }, { "gr_trombone8", 1 }, { "gr_englishhorn8", 1 }, { "fx_attack_slow", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Oboe", fun,                   // p. 13, Dark Eyes
          { { "sw_solo8", 1 }, { "sw_oboe8", 1 }, { "gr_frenchhorn8", 1 }, { "gr_englishhorn8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("French Horn (lower)", fun,            // p. 14, Bicycle Built for Two; both hands on the lower
          { { "gr_solo8", 1 }, { "gr_frenchhorn8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("Music Box", fun,              // p. 17, Cradle Song; melody an octave higher, light quick touch
          { { "sw_solo8", 1 }, { "fx_musicbox", 1 }, { "gr_voxhumana8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Guitar (Aloha Oe)", fun,      // p. 17
          { { "sw_solo8", 1 }, { "fx_guitar", 1 }, { "gr_voxhumana8", 1 }, { "gr_viola8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Harpsichord", fun,            // p. 19, Alouette
          { { "sw_solo8", 1 }, { "fx_harpsichord", 1 }, { "gr_diapason8", 1 }, { "fx_sust_on", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Accordion", fun,              // p. 20, Oh, Marie
          { { "sw_solo8", 1 }, { "fx_accordion", 1 }, { "gr_diapason8", 1 }, { "fx_attack_slow", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 } });
    make ("Chimes (Silent Night)", fun,  // p. 21; melody an octave higher
          { { "sw_solo8", 1 }, { "fx_chimes", 1 }, { "gr_viola8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 } });
    make ("Celesta", fun,                // p. 22, For He's a Jolly Good Fellow
          { { "sw_flute4", 1 }, { "gr_voxhumana8", 1 }, { "gr_viola8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("Banjo", fun,                  // p. 23, Polly Wolly Doodle; light quick touch
          { { "sw_solo8", 1 }, { "sw_trumpet8", 1 }, { "sw_quint513", 1 }, { "gr_cornet8", 1 }, { "gr_englishhorn8", 1 }, { "fx_sust_on", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Orchestra Bells", fun,        // p. 24, Under the Double Eagle; Heritage upper (the
                                         // Lincolnwood's has an upper Diapason)
          { { "sw_flute16", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 }, { "gr_trombone8", 1 }, { "gr_englishhorn8", 1 },
            { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Singing Strings", fun,        // p. 25, La Golondrina
          { { "sw_solo8", 1 }, { "sw_string8", 1 }, { "sw_string4", 1 }, { "gr_voxhumana8", 1 }, { "gr_viola8", 1 },
            { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "s2g_on", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 } });
    make ("Harp", fun,                   // p. 26, Down in the Valley
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "gr_frenchhorn8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Theatre Organ", fun,          // p. 27, I've Been Working on the Railroad
          { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "gr_melodia8", 1 }, { "gr_voxhumana8", 1 },
            { "fx_sust_on", 1 }, { "s2g_on", 1 }, { "s2g_full", 1 }, { "organ_vol_solo", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Oriental", fun,               // p. 28, Song of India
          { { "sw_flute4", 1 }, { "sw_string4", 1 }, { "sw_quint513", 1 }, { "gr_frenchhorn8", 1 }, { "gr_englishhorn8", 1 },
            { "organ_vol_solo", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 } });
    make ("Calliope", fun,               // p. 29, Sidewalks of New York; glide held all through
                                         // (Staccato On has no Festival tab)
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "gr_melodia8", 1 }, { "organ_vol_solo", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 } });

    // "Additional Special Effects for the Lowrey Organ", p. 30 of the same book: one registration for
    // all models. Pedal 8' Medium = Pedal String Bass 8', ped_level 1.
    const char* fx = "Additional Special Effects";
    make ("Steel Guitar", fx,
          { { "sw_solo8", 1 }, { "sw_clarinet8", 1 }, { "sw_string8", 1 }, { "gr_melodia8", 1 }, { "gr_frenchhorn8", 1 },
            { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Gypsy Cymbalum", fx,
          { { "sw_solo8", 1 }, { "sw_trumpet8", 1 }, { "gr_melodia8", 1 }, { "fx_sust_on", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 } });
    make ("Marimba", fx,                 // "wiggle chords"
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "fx_sust_on", 1 } });
    make ("Oriental Bells", fx,
          { { "sw_solo4", 1 }, { "sw_flute4", 1 }, { "sw_solo513", 1 }, { "sw_quint513", 1 }, { "gr_melodia8", 1 }, { "gr_frenchhorn8", 1 },
            { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 } });
    make ("Piano Effect", fx,            // both hands on the upper, light quick touch
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_trumpet8", 1 }, { "sw_string8", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 },
            { "fx_sust_on", 1 } });
    make ("Echo Chamber", fx,
          { { "sw_solo16", 1 }, { "sw_flute16", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 },
            { "gr_melodia8", 1 }, { "gr_frenchhorn8", 1 }, { "gr_viola8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });

    // 8 more of my own (owner asked 2026-12-03 for presets in the spirit of the era's Lowrey
    // songbooks, e.g. Mark Laub's Hawaiian ones, whose registrations we could not find). Not from
    // any book. Each uses a Festival feature the book presets leave out: Glide Auto, Glide
    // Vibrato, Swell Trem, AOC, the volume tabs. Glide itself is played (GLIDE button or CC 64).
    const char* hawaii = "Hawaiian";
    make ("Hawaiian Steel", hawaii,      // press GLIDE as each note starts: Auto slides it up into pitch
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "fx_guitar", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "vib_on", 1 }, { "vib_heavy", 1 }, { "glide_auto", 1 }, { "gr_voxhumana8", 1 }, { "gr_viola8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Ukulele Strum", hawaii,       // Swell Trem at the fast rate, without pitch vibrato, as a strum
          { { "sw_flute4", 1 }, { "sw_string4", 1 }, { "fx_harpsichord", 1 }, { "fx_sust_on", 1 }, { "swell_trem", 1 }, { "vib_fast", 1 },
            { "gr_melodia8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Hawaiian Vibes", hawaii,
          { { "sw_solo4", 1 }, { "sw_flute4", 1 }, { "fx_vibraharp", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "vib_on", 1 }, { "vib_heavy", 1 }, { kParamAccompLevel, 0 }, { "gr_voxhumana8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    const char* styles = "Home Organ Styles";
    make ("Moonlight Reeds (AOC)", styles, // clarinet lead over saxes: AOC voices the lower chord under the melody
          { { "sw_solo8", 1 }, { "sw_clarinet8", 1 }, { "sw_sax8", 1 }, { "aoc_on", 1 }, { "vib_on", 1 },
            { "gr_melodia8", 1 }, { "gr_frenchhorn8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Musette", styles,             // fast light vibrato for the beating reeds of a musette accordion
          { { "sw_solo8", 1 }, { "fx_accordion", 1 }, { "sw_flute4", 1 }, { "fx_attack_slow", 1 }, { "vib_on", 1 }, { "vib_fast", 1 },
            { "gr_melodia8", 1 }, { kParamAccompLevel, 0 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 } });
    make ("Flute, Delayed Vibrato", styles, // Glide Vibrato + Auto: press GLIDE with a note, it starts straight and the vibrato blooms
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 },
            { "glide_vibrato", 1 }, { "glide_auto", 1 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Bagpipes", styles,            // hold a drone (A and E) on the lower and the pedal
          { { "sw_oboe8", 1 }, { "sw_quint513", 1 }, { "sw_tonecolor", 1 }, { "brilliance_full", 1 },
            { "gr_trombone8", 1 }, { "gr_englishhorn8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 1 } });
    make ("Full Organ", styles,
          { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_trumpet8", 1 }, { "sw_flute4", 1 },
            { "sw_string4", 1 }, { "sw_piccolo2", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_cornet8", 1 },
            { "gr_flute4", 1 }, { "gr_string4", 1 }, { "s2g_on", 1 }, { "s2g_full", 1 }, { "swell_vol_full", 1 },
            { "great_vol_full", 1 }, { "organ_vol_solo", 1 }, { "brilliance_full", 1 },
            { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 2 } });

    // "Sing Along with Mitch at the Lowrey Organ" (Remick Music, 1961; arranged by Jimmy Carroll,
    // registrations by Mark Laub; owner's scan 2026-12-03). Each song has its own FESTIVAL-CORONATION
    // column, so these are Laub's registrations for this organ, tab for tab. The column also names
    // three tabs only the bigger Coronation has (Swell Geigen 8', Twelfth 2-2/3', Swell to Pedal);
    // a Festival player skips them, and so do these presets. Pedal "Sustain on Medium/Long" is the
    // Festival's own Pedal Sust. rocker; "Sustain on Full" (My Buddy) is read as Long. Of the 12
    // songs, 4 repeat another's registration or nearly so and are left out: Let the Rest of the World
    // Go By (= Till We Meet Again), By the Light of the Silvery Moon and There's a Long, Long Trail
    // (~ If You Were the Only Girl), She Wore a Yellow Ribbon (~ Sweet Adeline). Printed pages.
    const char* mitch = "Sing Along with Mitch";
    make ("Carolina in the Morning", mitch, // p. 2, crisply rhythmic
          { { "sw_solo8", 1 }, { "sw_trumpet8", 1 }, { "sw_sax8", 1 }, { "sw_piccolo2", 1 },
            { "gr_solo8", 1 }, { "gr_frenchhorn8", 1 }, { "gr_solo4", 1 }, { "gr_flute4", 1 },
            { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Till We Meet Again", mitch,   // p. 5, slowly (also p. 31, Let the Rest of the World Go By)
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 },
            { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_diapason8", 1 }, { "gr_frenchhorn8", 1 }, { "gr_flute4", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("Pretty Baby", mitch,          // p. 8, very deliberately
          { { "sw_trombone16", 1 }, { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_trumpet8", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 },
            { "sw_piccolo2", 1 }, { "gr_solo8", 1 }, { "gr_diapason8", 1 }, { "gr_trombone8", 1 }, { "gr_frenchhorn8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 1 } });
    make ("If You Were the Only Girl", mitch, // p. 14, slow waltz
          { { "sw_flute16", 1 }, { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 }, { "sw_solo2", 1 },
            { "sw_piccolo2", 1 }, { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 }, { "gr_voxhumana8", 1 },
            { "gr_solo4", 1 }, { "gr_flute4", 1 }, { "gr_string4", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 },
            { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Don't Fence Me In", mitch,    // p. 18, moderate shuffle
          { { "sw_solo8", 1 }, { "sw_trumpet8", 1 }, { "sw_sax8", 1 },
            { "gr_solo8", 1 }, { "gr_frenchhorn8", 1 }, { "gr_solo4", 1 }, { "gr_flute4", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 } });
    make ("Sweet Adeline", mitch,        // p. 25, a cappella, tempo rubato
          { { "sw_solo16", 1 }, { "sw_flute16", 1 }, { "sw_solo2", 1 }, { "sw_piccolo2", 1 },
            { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "vib_on", 1 } });
    make ("My Buddy", mitch,             // p. 26, very slowly ("Taps")
          { { "sw_solo16", 1 }, { "sw_cello16", 1 }, { "sw_flute8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 },
            { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "ped_sust_long", 1 },
            { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("When Irish Eyes Are Smiling", mitch, // p. 28, moderate, expressive waltz
          { { "sw_solo8", 1 }, { "sw_string8", 1 }, { "sw_solo4", 1 }, { "sw_string4", 1 },
            { "gr_solo8", 1 }, { "gr_viola8", 1 }, { "gr_voxhumana8", 1 }, { "gr_string4", 1 }, { "fx_sust_on", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "vib_on", 1 }, { "vib_fast", 1 } });

    // "Music of Hawaii for Lowrey Organs" (Boston Music Co. 12801, 1961; owner's photos of the book
    // 2026-12-03). Its Lincolnwood-Festival-Coronation column gives one basic Hawaiian Guitar
    // registration for every song (Violeta p. 26, Maunawili p. 32: the same), and page V lists
    // three other Hawaiian combinations. All four use only Festival tabs.
    const char* hawaiiBook = "Music of Hawaii";
    make ("Hawaiian Guitar", hawaiiBook, // the book's basic registration
          { { "fx_guitar", 1 }, { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 },
            { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "swell_vol_full", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Hawaiian Guitar & Strings", hawaiiBook, // p. V, first
          { { "sw_solo8", 1 }, { "sw_string8", 1 }, { "sw_solo4", 1 }, { "sw_string4", 1 }, { "fx_guitar", 1 },
            { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 }, { "gr_flute4", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Hawaiian Flutes", hawaiiBook, // p. V, second
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 }, { "sw_piccolo2", 1 },
            { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_solo4", 1 }, { "gr_flute4", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "swell_vol_full", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Hawaiian Guitar 4'", hawaiiBook, // p. V, third
          { { "fx_guitar", 1 }, { "sw_solo4", 1 }, { "sw_flute4", 1 }, { "sw_piccolo2", 1 },
            { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_voxhumana8", 1 }, { "gr_flute4", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });

    // Two more books from the owner's photos (2026-12-03), with Holiday / Heritage / Lincolnwood
    // columns, read from the Lincolnwood one with the same mapping as Fun with the Lowrey Organ.
    // Pages whose registration repeats a preset above were left out (see the README).
    // "Melody Masterpieces" (arranged by Mark Laub, Elkan-Vogel 1959), light classics:
    const char* masterpieces = "Melody Masterpieces";
    make ("Melodie", masterpieces, // p. 3, Tchaikovsky Op. 42 No. 3
          { { "sw_flute16", 1 }, { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "gr_solo8", 1 }, { "gr_melodia8", 1 },
            { "fx_sust_on", 1 }, { "s2g_on", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Polonaise", masterpieces, // p. 5, Chopin
          { { "sw_trombone16", 1 }, { "sw_solo8", 1 }, { "sw_trumpet8", 1 }, { "gr_solo8", 1 }, { "gr_trombone8", 1 }, { "gr_frenchhorn8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Clair de Lune", masterpieces, // p. 7, Debussy
          { { "sw_solo8", 1 }, { "sw_flute8", 1 }, { "gr_melodia8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "organ_vol_solo", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    // "Famous Song Hits for the Lowrey Organ" (Famous Music standards, Album One):
    const char* famous = "Famous Song Hits";
    make ("Cocktails for Two", famous, // p. 6 (Penthouse Serenade, p. 10, is nearly the same)
          { { "sw_solo8", 1 }, { "sw_clarinet8", 1 }, { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "gr_trombone8", 1 }, { "fx_attack_slow", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("To Each His Own", famous, // p. 8 (Beyond the Blue Horizon, p. 20, is the same without the lower)
          { { "sw_solo8", 1 }, { "fx_vibraharp", 1 }, { "gr_melodia8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "organ_vol_solo", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 } });
    make ("Out of Nowhere", famous, // p. 16
          { { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "gr_solo8", 1 }, { "gr_melodia8", 1 }, { "organ_vol_solo", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    // Owner asked 2026-12-05 for a "Lucy in the Sky" preset among the plain ones. It goes last so
    // the presets before it keep their numbers (projects and MIDI Program Change). The intro was
    // played by Paul McCartney on a Lowrey DSO Heritage Deluxe; Andy Babiuk (Beatles Gear) gives the
    // sound as the organ's harpsichord, vibraharp, guitar and "music box" voices together (Mal Evans
    // and Neil Aspinall heard "a celeste"). The Festival has the same four effect tabs, each with the
    // keying printed on it. Owner's registration (2026-12-06): only Harpsichord and Music Box of
    // the effect tabs, plus Piccolo 2', vibrato fast and light; lower Viola 8', Trombone 8',
    // English Horn 8' and Accomp on Med. (the default). The pedal is my choice. The Leslie was off
    // (External) until 2026-12-11, when the owner asked for the built-in speaker (Leslie Int.)
    // with the Lucy speaker, the only preset that has it, and the rotor stopped (Leslie Trem STOP).
    make ("Lucy in the Sky", "",
          { { "fx_harpsichord", 1 }, { "fx_musicbox", 1 }, { "sw_piccolo2", 1 },
            { "vib_on", 1 }, { "vib_fast", 1 },
            { "gr_viola8", 1 }, { "gr_trombone8", 1 }, { "gr_englishhorn8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieStop },
            { kPresetSpeaker, (float) lowrey::leslie::Speakers::Lucy } });
    // "Harry Stoneham" (owner, 2026-12-10): eleven presets a friend of the owner made on the SSO-25
    // and saved as .fxp files, after the British organist Harry Stoneham (Move In, Michael's Theme,
    // the Parkinson show band). Copied tab by tab from the files (every value that is not the tab's
    // default; Leslie and Pedal Volume written out, since theirs are External and Med.). The files
    // hold no tubes and no MIDI layout, so these play through the organ's own tubes (12AX7 / 7591)
    // and leave the layout as it is. Names as in the files, " HS" on all of them (two lacked it
    // inside the file). After Lucy in the Sky, so no older preset changes its number.
    const char* hs = "Harry Stoneham";
    make ("Call me HS", hs,
          { { "brilliance_full", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 }, { kParamLeslieExt, 0 },
            { kParamPedLevel, 0 }, { "ped_stringbass8", 1 }, { "ped_sust_on", 1 }, { "sw_clarinet8", 1 },
            { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_solo8", 1 } });
    make ("Fly me to the Moon HS", hs,
          { { "brilliance_full", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 },
            { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 }, { "ped_sust_on", 1 },
            { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_quint513", 1 }, { "sw_solo4", 1 },
            { "sw_solo8", 1 }, { "sw_tonecolor", 1 }, { "sw_trumpet8", 1 } });
    make ("Hangover Square HS", hs,
          { { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 }, { kParamPedLevel, 0 },
            { "ped_stringbass8", 1 }, { "ped_sust_long", 1 }, { "sw_clarinet8", 1 }, { "sw_flute4", 1 },
            { "sw_flute8", 1 }, { "sw_trombone16", 1 } });
    make ("Here, there & everywhere HS", hs,
          { { "brilliance_full", 1 }, { "fx_sust_on", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 },
            { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 }, { "ped_sust_on", 1 },
            { "sw_cello16", 1 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_solo8", 1 }, { "sw_string8", 1 } });
    make ("Hey Jude HS", hs,
          { { "brilliance_full", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 },
            { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 }, { "ped_sust_on", 1 },
            { "sw_clarinet8", 1 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_quint513", 1 },
            { "sw_solo513", 1 }, { "sw_trombone16", 1 }, { "sw_trumpet8", 1 } });
    make ("Hold Fire HS", hs,
          { { "brilliance_full", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 },
            { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 }, { "ped_sust_on", 1 },
            { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_oboe8", 1 }, { "sw_solo513", 1 } });
    make ("Lonesome Road HS", hs,
          { { "brilliance_full", 1 }, { "fx_sust_on", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 },
            { "gr_solo8", 1 }, { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 },
            { "ped_sust_on", 1 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_solo16", 1 },
            { "sw_solo4", 1 }, { "sw_solo8", 1 }, { "sw_trumpet8", 1 } });
    make ("Michaels Theme HS", hs,
          { { "brilliance_full", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 }, { kParamPedLevel, 0 },
            { "ped_stringbass8", 1 }, { "ped_sust_on", 1 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 },
            { "sw_quint513", 1 }, { "sw_solo513", 1 }, { "sw_tonecolor", 1 }, { "sw_trombone16", 1 }, { "vib_on", 1 } });
    make ("Move In HS", hs,
          { { "brilliance_full", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 }, { kParamPedLevel, 0 },
            { "ped_stringbass8", 1 }, { "ped_sust_on", 1 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 },
            { "sw_quint513", 1 }, { "sw_solo16", 1 }, { "sw_solo4", 1 }, { "sw_solo8", 1 }, { "sw_tonecolor", 1 },
            { "vib_on", 1 } });
    make ("Norwegian Wood HS", hs,
          { { "brilliance_full", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_solo8", 1 },
            { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 }, { "ped_sust_on", 1 },
            { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_solo16", 1 }, { "sw_solo513", 1 },
            { "sw_string8", 1 } });
    make ("What Now, My love HS", hs,
          { { "brilliance_full", 1 }, { "fx_sust_on", 1 }, { "gr_diapason8", 1 }, { "gr_melodia8", 1 },
            { "gr_solo8", 1 }, { kParamLeslieExt, 0 }, { kParamPedLevel, 0 }, { "ped_stringbass8", 1 },
            { "ped_sust_on", 1 }, { "sw_flute16", 1 }, { "sw_solo16", 1 }, { "sw_solo4", 1 }, { "sw_tonecolor", 1 },
            { "sw_trombone16", 1 } });

    // ---------------------------------------------------------------- 0.8.4.9: three new folders (owner, 2026-12-19)
    // All after "Harry Stoneham", so no older preset changes its number (projects, Program Change).
    // Names of songs are a pointer to a sound, not a claim of how the record was registered: unless a
    // comment says otherwise, the registration is an interpretation on the SSO-25's tabs.
    //
    // "Rock Classics": records known to have a Lowrey on them.
    const char* rock = "Rock Classics";
    // From here to "Why Can't We Live Together", and "Moon In June" at the end: the owner's own
    // registrations (2026-12-19, the owner's .fxp files, copied value for value: every value that is not
    // the default, the inert ones too; tubes 12AX7/7591; the split point and MIDI layout are left out, as
    // in every factory preset). They are the owner's reading of each sound: nothing here says how any of
    // these musicians set an organ. The comments only name the documented gear.
    //
    // A Lowrey (thewho.net names a Berkshire Deluxe TBO-1) on its "marimba repeat" setting, which repeats
    // some notes on the beat and others off it (thewho.net/whotabs/equip-baba.htm). On Leslie LINE (each
    // manual dry on its own output, no Drive, no Leslie), as the file is.
    make ("Baba O'Riley", rock,
          { { "brass_trem_depth", 0.3955811858177185f }, { "brilliance_full", 1 }, { "gr_englishhorn8", 1 },
            { "gr_flute4", 1 }, { "gr_string4", 1 }, { "gr_viola8", 1 }, { "great_vol_full", 1 },
            { "harp_speed", 0.4055471122264862f }, { kParamLeslieExt, (float) kLeslieLine },
            { kParamLeslieTrem, (float) kLeslieFast }, { "marimba_repeat", 1 }, { "organ_vol_solo", 1 },
            { "repeat_speed", 7.15525484085083f }, { "str_animation", 1 }, { "str_chorus", 0 }, { "str_sustain", 0 },
            { "str_volume", 1 }, { "sw_flute4", 1 }, { "sw_kinura8", 1 }, { "sw_nazard223", 1 }, { "sw_string8", 1 },
            { "sw_trombone16", 1 }, { "sw_trumpet8", 1 }, { "swell_vol_full", 1 } });
    // Index 76 was "Fooled Again Pulse" until the owner's files (2026-12-19): that one cannot be made
    // without an LFO the SSO-25 does not have, so it became the owner's "Pure And Easy" in the same
    // place (projects and Program Change that point at 76 get this one). Leslie LINE, as the file is.
    make ("Pure And Easy", rock,
          { { "brass_volume", 0.6000000238418579f }, { "gr_cornet8", 1 }, { "gr_string4", 1 }, { "gr_viola8", 1 },
            { "great_vol_full", 1 }, { kParamLeslieExt, (float) kLeslieLine }, { "organ_vol_solo", 1 },
            { "ped_bourdon16", 1 }, { "str_chorus", 0 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 },
            { "swell_vol_full", 1 }, { "vib_heavy", 1 }, { "wow_attack", 0.699999988079071f },
            { "wow_decay", 0.800000011920929f } });
    // Garth Hudson of The Band played a Lowrey Festival (the organ the SSO-25 comes from) through
    // Leslie cabinets ("The sound on 'Chest Fever', that was a 145 Leslie cabinet", quoted at
    // theband.hiof.no, Garth's Gear) and had its glide changed to bend a whole tone.
    make ("Chest Fever", rock,
          { { "brilliance_full", 1 }, { "glide_whole", 1 }, { "gr_flute4", 1 },
            { "gr_melodia8", 1 }, { "great_vol_full", 1 }, { kParamLeslieExt, (float) kLeslieInternal },
            { "organ_vol_solo", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 2 }, { "ped_stringbass8", 1 },
            { "str_chorus", 0 }, { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_piccolo2", 1 }, { "sw_quint513", 1 },
            { "swell_vol_full", 1 },
            { kParamDrive, 18.0f } });   // owner, 2026-12-19: Drive at 75 % of the fader (0 to +24 dB)
    // Garth's whole-tone glide is heard in his solo on "The Shape I'm In" (The Last Waltz; same page).
    make ("The Shape I'm In", rock,
          { { "glide_whole", 1 }, { "gr_melodia8", 1 }, { "great_vol_full", 1 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieFast },
            { "organ_vol_solo", 1 }, { "ped_stringbass8", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 },
            { "sw_nazard223", 1 }, { "swell_vol_full", 1 } });
    // From 1974 Garth toured a Lowrey Symphonic Theatre Console H25-3 whose string symphonizer is
    // prominent on "Before the Flood" (same page).
    make ("Before the Flood Strings", rock,
          { { "brilliance_full", 1 }, { "fx_attack_slow", 1 }, { "fx_sust_on", 1 }, { "glide_whole", 1 },
            { "gr_melodia8", 1 }, { "great_vol_full", 1 }, { kParamLeslieTrem, (float) kLeslieStop },
            { "multi_chorus", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 },
            { "str_sustain", 0.550000011920929f }, { "str_low", 1 }, { "str_high", 1 },
            { "sw_piccolo2", 1 }, { "sw_string8", 1 }, { "swell_vol_full", 1 } });
    // A Lowrey is one of the organs of the Beatles' "Being for the Benefit of Mr. Kite!" (1967;
    // Wikipedia, Lowrey organ). The owner's file is "Mr.fxp": saving cut the name at its dot (fixed in
    // savePresetFile), so the preset keeps its full name.
    make ("Mr. Kite Fairground", rock,
          { { "brilliance_full", 1 }, { "gr_flute4", 1 }, { "gr_melodia8", 1 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieStop },
            { "organ_vol_solo", 1 }, { "ped_bourdon16", 1 }, { "sw_clarinet8", 1 }, { "sw_nazard223", 1 },
            { "sw_string4", 1 }, { "swell_trem", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 }, { "vib_on", 1 } });
    // Timmy Thomas's "Why Can't We Live Together" (1972) is a Lowrey with its rhythm unit (Wikipedia,
    // Lowrey organ; model not named). The owner's file plays the JBL LE8T speaker.
    make ("Why Can't We Live Together", rock,
          { { "brilliance_full", 1 }, { "gr_flute4", 1 }, { "gr_melodia8", 1 },
            { "great_vol_full", 1 }, { kParamLeslieExt, (float) kLeslieInternal }, { "organ_vol_solo", 1 },
            { "ped_bourdon16", 1 }, { "ped_sust_on", 1 }, { "str_chorus", 0 }, { "sw_flute16", 1 },
            { "sw_flute8", 1 }, { "sw_piccolo2", 1 }, { "sw_solo2", 1 }, { "sw_string4", 1 }, { "swell_vol_full", 1 },
            { "vib_on", 1 }, { "wow_attack", 0 }, { "wow_decay", 0 },
            { kPresetSpeaker, (float) lowrey::leslie::Speakers::JblLE8T } });

    // "New Voices": one preset per feature that came with 0.8.4.9, to show what it does.
    const char* gak = "New Voices";
    make ("Kinura Theatre Solo", gak,    // the buzzy Kinura over theatre flutes, heavy fast vibrato
          { { "sw_kinura8", 1 }, { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 },
            { "vib_on", 1 }, { "vib_heavy", 1 }, { "vib_fast", 1 },
            { "gr_melodia8", 1 }, { "gr_viola8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 1 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });
    make ("Sesquialtera (Nazard)", gak,  // the classical solo combination: 8' + 4' + 2 2/3' + 2', straight
          { { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "sw_nazard223", 1 }, { "sw_piccolo2", 1 }, { "swell_vol_full", 1 },
            { "gr_diapason8", 1 }, { "gr_flute4", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieStop } });
    make ("Golden Harp Sweep", gak,      // hold a chord on the Great and press HARP: it sweeps up the Swell
          { { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "sw_piccolo2", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 },
            { "harp_speed", 0.6f }, { "gr_melodia8", 1 }, { "gr_viola8", 1 }, { "vib_on", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });
    make ("Brass Trumpet Section", gak,  // the synthesizer set as the GAK25H's brass Trumpet, alone on the Swell, Chorus on
          { { "synth_mode", 0.0f }, { kParamSynthWave, 0.0f }, { kParamSynthFilter, 0.0f }, { "synth_cutoff", 0.72f }, { "synth_res", 0.28f }, { "synth_env", 0.0f }, { "synth_kbd", 0.0f },
            { "synth_mix_filter", 0.98f }, { kParamSynthFourPole, 1.0f }, { "synth_oboe", 0.51f }, { "synth_banjo", 0.39f }, { "synth_aa", 0.1f }, { "synth_ad", 0.5f }, { "synth_as", 1.0f }, { "synth_ar", 0.25f }, { "synth_volume", 0.7f }, { kParamSynthCancel, 1.0f }, { "multi_chorus", 1 },
            { "gr_trombone8", 1 }, { "gr_frenchhorn8", 1 }, { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 } });
    make ("Flugel Horn Ballad", gak,     // a Flugel Horn with a gentle tremolo over Flute 8'
          { { "synth_mode", 0.0f }, { kParamSynthWave, 0.0f }, { kParamSynthFilter, 0.0f }, { "synth_cutoff", 0.43f }, { "synth_res", 0.92f }, { "synth_env", 0.0f }, { "synth_kbd", 0.0f },
            { "synth_mix_filter", 0.94f }, { "synth_aa", 0.1f }, { "synth_ad", 0.5f }, { "synth_as", 1.0f }, { "synth_ar", 0.25f }, { "synth_trem_speed", 0.35f }, { "synth_trem_depth", 0.175f }, { "synth_volume", 0.55f }, { "sw_flute8", 1 },
            { "vib_on", 1 }, { "gr_melodia8", 1 }, { "gr_frenchhorn8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 },
            { "ped_sust_on", 1 }, { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });
    make ("Big Band Saxes (AOC)", gak,   // the synthesizer set near its Saxophone; AOC fills the harmony under the melody
          { { "synth_mode", 0.0f }, { kParamSynthWave, 0.0f }, { kParamSynthFilter, 0.0f }, { "synth_cutoff", 0.89f }, { "synth_res", 0.0f }, { "synth_env", 0.0f }, { "synth_kbd", 0.0f },
            { "synth_mix_filter", 0.92f }, { "synth_aa", 0.1f }, { "synth_ad", 0.5f }, { "synth_as", 1.0f }, { "synth_ar", 0.25f }, { "synth_volume", 0.7f }, { "sw_sax8", 1 }, { "sw_clarinet8", 1 }, { "aoc_on", 1 },
            { "gr_trombone8", 1 }, { "gr_englishhorn8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 }, { "ped_sust_on", 1 } });
    make ("Tuba & Trombone", gak,        // the synthesizer set near its Tuba, with Trombone 16': play it low on the Swell
          { { "synth_mode", 0.0f }, { kParamSynthWave, 0.0f }, { kParamSynthFilter, 0.0f }, { "synth_cutoff", 0.64f }, { "synth_res", 0.14f }, { "synth_env", 0.0f }, { "synth_kbd", 0.0f },
            { "synth_mix_filter", 1.0f }, { "synth_aa", 0.1f }, { "synth_ad", 0.5f }, { "synth_as", 1.0f }, { "synth_ar", 0.25f }, { "synth_volume", 0.67f }, { "sw_trombone16", 1 }, { "gr_trombone8", 1 },
            { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 2 } });
    make ("Wow Wow Krumet", gak,         // Krumet Horn through the Wow Wow: it opens on the first key of each phrase
          { { "synth_mode", 0.0f }, { kParamSynthWave, 0.0f }, { kParamSynthFilter, 0.0f }, { "synth_cutoff", 1.0f }, { "synth_res", 0.34f }, { "synth_env", 0.0f }, { "synth_kbd", 0.0f },
            { "synth_mix_filter", 0.74f }, { "synth_aa", 0.1f }, { "synth_ad", 0.5f }, { "synth_as", 1.0f }, { "synth_ar", 0.25f }, { "synth_volume", 0.7f }, { kParamSynthCancel, 1.0f }, { "wow_on", 1 }, { "wow_attack", 0.4f }, { "wow_decay", 0.6f },
            { "gr_cornet8", 1 }, { "gr_englishhorn8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 1 } });
    make ("String Symphonizer", gak,     // strings alone on the upper keyboard, Ensemble on, over a soft lower
          { { "str_low", 1 }, { "str_high", 1 }, { "str_chorus", 1 },
            { "str_animation", 0.6f }, { "str_sustain", 0.5f }, { "gr_melodia8", 1 }, { "gr_diapason8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 },
            { "ped_sust_on", 1 }, { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieStop } });
    make ("Strings & Flutes", gak,       // the upper strings over a flute registration
          { { "str_low", 1 }, { "str_chorus", 1 }, { "str_volume", 0.6f }, { "sw_flute16", 1 }, { "sw_flute8", 1 },
            { "sw_flute4", 1 }, { "vib_on", 1 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });
    make ("Chorus Flutes", gak,          // the Multi-Channel Chorus on the flutes, no vibrato, no Leslie
          { { "multi_chorus", 1 }, { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 },
            { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 } });
    make ("Marimba Repeat Vibes", gak,   // Vibra-Harp with Marimba Repeat: hold a chord and it ripples on and off the beat
          { { "fx_vibraharp", 1 }, { "sw_solo8", 1 }, { "sw_flute4", 1 }, { "sw_solo4", 1 }, { "swell_vol_full", 1 }, { "marimba_repeat", 1 }, { "repeat_speed", 6 },
            { "gr_melodia8", 1 }, { "gr_voxhumana8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });
    make ("Full Orchestra (AOC Full)", gak, // AOC Full, Swell to Great Soft, Pedal Sust. Long and Pedal Full
          { { "sw_flute16", 1 }, { "sw_trumpet8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "aoc_on", 1 }, { "aoc_full", 1 },
            { "s2g_on", 1 }, { "gr_diapason8", 1 }, { "gr_viola8", 1 }, { "gr_cornet8", 1 },
            { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 2 }, { "ped_sust_on", 1 }, { "ped_sust_long", 1 },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });

    // "Modern Synth Layers": parts that sit behind a band (pads, pulses, sweeps) rather than lead it.
    // No Leslie on most (External): the DAW's own effects come after. The repeats with SYNC on follow
    // the DAW's tempo (the Standalone runs at 120 BPM).
    const char* synth = "Modern Synth Layers";
    make ("Sync Pulse Pad", synth,       // a 1/16 pulse in time with the song: hold chords on the Swell
          { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_string4", 1 }, { "marimba_repeat", 1 },
            { "repeat_sync", 1 }, { "repeat_note", 4 }, { "multi_chorus", 1 }, { "brilliance_full", 1 }, { "swell_vol_full", 1 }, { "organ_vol_solo", 1 },
            { "gr_melodia8", 1 }, { "gr_viola8", 1 } });
    make ("Eighth Gate Saw", synth,      // reeds and strings (the most saw-like tones) pulsing in eighths
          { { "sw_trombone16", 1 }, { "sw_string8", 1 }, { "sw_trumpet8", 1 }, { "sw_string4", 1 }, { "marimba_repeat", 1 },
            { "repeat_sync", 1 }, { "repeat_note", 2 }, { "brilliance_full", 1 }, { "swell_vol_full", 1 }, { "organ_vol_solo", 1 }, { "gr_viola8", 1 }, { "gr_string4", 1 } });
    make ("Pluck Sequence", synth,       // harpsichord plucks on dotted eighths: an echo-like pattern from one chord
          { { "fx_harpsichord", 1 }, { "sw_nazard223", 1 }, { "marimba_repeat", 1 }, { "repeat_sync", 1 }, { "repeat_note", 1 },
            { "multi_chorus", 1 }, { "swell_vol_full", 1 }, { "organ_vol_solo", 1 }, { "gr_melodia8", 1 } });
    make ("Glass Bell Arp", synth,       // music box and Nazard in 1/16 triplets, bright and small
          { { "fx_musicbox", 1 }, { "sw_nazard223", 1 }, { "sw_piccolo2", 1 }, { "marimba_repeat", 1 }, { "repeat_sync", 1 },
            { "repeat_note", 5 }, { "multi_chorus", 1 }, { "swell_vol_full", 1 }, { "organ_vol_solo", 1 }, { "gr_flute4", 1 } });
    make ("Chime Ostinato", synth,       // chimes on quarter notes: a slow bell bed
          { { "fx_chimes", 1 }, { "sw_flute4", 1 }, { "marimba_repeat", 1 }, { "repeat_sync", 1 }, { "repeat_note", 0 }, { "swell_vol_full", 1 }, { "organ_vol_solo", 1 },
            { "gr_melodia8", 1 } });
    make ("Wide Saw Pad", synth,         // strings of the organ and of the Symphonizer, Chorus, slow attack, long release
          { { "sw_cello16", 1 }, { "sw_string8", 1 }, { "sw_string4", 1 }, { "str_low", 1 }, { "str_chorus", 1 },
            { "str_animation", 0.7f }, { "str_sustain", 0.7f }, { "str_volume", 0.6f }, { "multi_chorus", 1 },
            { "fx_attack_slow", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "gr_viola8", 1 }, { "gr_string4", 1 } });
    make ("Ambient String Wash", synth,  // Symphonizer strings only, deep animation, long sustain
          { { "str_manual", 0 }, { "str_low", 1 }, { "str_high", 1 }, { "str_cancel_lower", 1 }, { "str_chorus", 1 },
            { "str_animation", 0.75f }, { "str_sustain", 0.9f }, { "str_treble", 0.35f },
            { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieSlow } });
    make ("Dark Drone Pad", synth,       // low, dark and still: 16' flutes and cello, lower strings, Leslie stopped
          { { "sw_flute16", 1 }, { "sw_cello16", 1 }, { "sw_flute8", 1 }, { "str_manual", 0 }, { "str_low", 1 }, { "str_chorus", 1 },
            { "str_animation", 0.65f }, { "str_sustain", 0.8f }, { "str_treble", 0.3f }, { "fx_attack_slow", 1 },
            { "gr_melodia8", 1 }, { "gr_viola8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 },
            { "ped_sust_long", 1 }, { kParamLeslieExt, (float) kLeslieInternal }, { kParamLeslieTrem, (float) kLeslieStop } });
    make ("Filter Sweep Brass", synth,   // the synthesizer as a Trumpet through Wow Wow Full, High range: a slow sweep on each phrase
          { { "synth_mode", 0.0f }, { kParamSynthWave, 0.0f }, { kParamSynthFilter, 0.0f }, { "synth_cutoff", 0.72f }, { "synth_res", 0.28f }, { "synth_env", 0.0f }, { "synth_kbd", 0.0f },
            { "synth_mix_filter", 0.98f }, { kParamSynthFourPole, 1.0f }, { "synth_oboe", 0.51f }, { "synth_banjo", 0.39f }, { "synth_aa", 0.1f }, { "synth_ad", 0.5f }, { "synth_as", 1.0f }, { "synth_ar", 0.25f }, { "synth_volume", 0.6f }, { kParamSynthCancel, 1.0f }, { "wow_on", 1 }, { "wow_full", 1 },
            { "wow_high", 1 }, { "wow_attack", 0.85f }, { "wow_decay", 0.85f }, { "brass_volume", 0.6f }, { "multi_chorus", 1 },
            { "gr_viola8", 1 }, { "gr_string4", 1 } });
    make ("Tremolo Keys", synth,         // Vibra-Harp with Swell Trem: a tremolo electric-piano bed
          { { "fx_vibraharp", 1 }, { "sw_flute8", 1 }, { "swell_trem", 1 }, { "multi_chorus", 1 }, { "swell_vol_full", 1 }, { "organ_vol_solo", 1 },
            { "gr_melodia8", 1 }, { "gr_flute4", 1 } });
    make ("Square Lead", synth,          // hollow clarinet square with Glide Whole: a lead that cuts
          { { "sw_solo8", 1 }, { "sw_clarinet8", 1 }, { "sw_flute4", 1 }, { "brilliance_full", 1 }, { "glide_whole", 1 },
            { "glide_auto", 1 }, { "organ_vol_solo", 1 }, { "gr_melodia8", 1 } });
    make ("Kinura Buzz Lead", synth,     // Kinura, Trumpet and Nazard, bright and nasal, cuts through guitars
          { { "sw_kinura8", 1 }, { "sw_trumpet8", 1 }, { "sw_nazard223", 1 }, { "sw_solo8", 1 }, { "brilliance_full", 1 },
            { "glide_whole", 1 }, { "gr_cornet8", 1 } });
    // The owner's own registration (2026-12-19, the owner's .fxp "Moon In June", copied value for value: every
    // value that is not the default, the inert ones too; the split point and MIDI layout are left out, as in
    // every factory preset). In "Rock Classics" but last of all, so no older preset changes its number. Mike
    // Ratledge of Soft Machine played Lowrey organs (Wikipedia, "Lowrey organ"); nothing here says how he set
    // his organ on the record. Leslie Internal, Slow, on the Radio/PA 50s speaker; tubes 12AX7/7591 (the default).
    make ("Moon In June", rock,
          { { "aoc_full", 1 }, { "brass_trem_depth", 0.3955811858177185f },
            { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "harp_speed", 0.4055471122264862f },
            { kParamLeslieExt, (float) kLeslieInternal }, { "organ_vol_solo", 1 },
            { "repeat_speed", 7.15525484085083f }, { "str_animation", 1 }, { "str_chorus", 0 }, { "str_sustain", 0 },
            { "str_volume", 1 }, { "sw_flute16", 1 }, { "sw_flute4", 1 }, { "sw_flute8", 1 }, { "sw_nazard223", 1 },
            { "swell_vol_full", 1 }, { kPresetSpeaker, (float) lowrey::leslie::Speakers::RadioPA50s },
            { kParamDrive, 14.4f } });   // owner, 2026-12-19: Drive at 60 % of the fader (0 to +24 dB)
    jassert (n == kNumFactoryPresets);

    // Left out of the list and the arrows (owner, 2026-12-26): of the presets that came from no book and no player, those
    // that repeated another one or imitated a synthesizer with the organ's tabs. They keep their numbers and still load
    // for the projects, the DAWs and the MIDI Program Changes that ask for them.
    for (const char* name : { "Full Solo", "Guitar", "Chimes", "Ukulele Strum", "Hawaiian Vibes", "Moonlight Reeds (AOC)", "Chorus Flutes",
                              "Full Orchestra (AOC Full)", "Eighth Gate Saw", "Chime Ostinato", "Ambient String Wash", "Square Lead" })
    {
        const auto f = std::find_if (factory.begin(), factory.end(), [name] (const Factory& x) { return x.name == name; });
        jassert (f != factory.end());
        if (f != factory.end()) f->listed = false;
    }
}

