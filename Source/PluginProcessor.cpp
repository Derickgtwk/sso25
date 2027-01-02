#include "PluginProcessor.h"
#include <cstring>
#include "PluginEditor.h"
#include "DiagLog.h"

static_assert (lowrey::kLeslieSlow == lowrey::leslie::LeslieEngine::Slow && lowrey::kLeslieFast == lowrey::leslie::LeslieEngine::Fast
               && lowrey::kLeslieStop == lowrey::leslie::LeslieEngine::Stop, "Leslie Trem values = the engine's speeds");

using namespace lowrey;

namespace
{
// the parameter name: a two-label tab adds its labels, "Vibrato (Light/Heavy)"
yup::String prettyName (const TabDef& t)
{
    auto n = tabName (t);
    if (*t.up != 0) n << " (" << t.up << "/" << t.dn << ")";
    return n;
}

// Two stereo outputs (owner, 2026-12-09): the main one carries the whole organ, as always; the
// second one is only used when the Leslie's MODE is on LINE: then the main output carries the Swell
// and the second one the Great, each with the pedal (a multi-output instrument, like a drum
// plugin's: one organ, computed once, two buses). Outside LINE the second output is silent.
// A third stereo output (owner, 2026-12-10) carries the pedal alone in LINE; then the pedal leaves
// the other two. A host that does not give the third one buffers keeps the pedal mixed into the
// manual lines as before. Outside LINE it is silent too: the pedal plays in the whole organ.
// A fourth (owner, 2026-12-26) carries the Symphonizers in LINE: the synthesizer, the strings and the Choir,
// whichever keyboard plays them. Without it they go out with that keyboard, as before.
// The extra outputs start switched off (owner, 2026-12-11): the DAW shows one stereo
// output until the user switches the others on; until then Line plays everything on the main one.
yup::AudioBusLayout makeBusLayout()
{
    using B = yup::AudioBus;
    return yup::AudioBusLayout ({}, { B ("Main / Swell", B::Type::Audio, B::Direction::Output, 2),
                                      B ("Great (Line)", B::Type::Audio, B::Direction::Output, 2, B::Role::Auxiliary, false),
                                      B ("Pedal (Line)", B::Type::Audio, B::Direction::Output, 2, B::Role::Auxiliary, false),
                                      B ("Symphonizer (Line)", B::Type::Audio, B::Direction::Output, 2, B::Role::Auxiliary, false) });
}

// Writes 'l' and 'r' to the channels of an output bus (left to the even ones, right to the odd).
// A bus the host left without buffers is skipped.
void writeBus (const yup::AudioBusBufferView<float>& bus, int pos, const float* l, const float* r, int n)
{
    for (int c = 0; c < bus.getNumChannels(); ++c)
        if (auto* d = bus.getWritePointer (c))
        {
            const float* src = (c % 2) == 0 ? l : r;
            if (src != nullptr) std::memcpy (d + pos, src, sizeof (float) * (size_t) n);
            else                std::memset (d + pos, 0, sizeof (float) * (size_t) n);
        }
}
} // namespace

// ------------------------------------------------------------------------- parameters

// The VST3 parameter number JUCE gives a parameter: the hash of its ID (juce::String::hashCode,
// over the code points) without the top bit (JUCE_USE_STUDIO_ONE_COMPATIBLE_PARAMETERS).
yup::uint32 LowreyAudioProcessor::juceHostParameterID (const yup::String& id)
{
    yup::uint32 h = 0;
    for (auto p = id.getCharPointer(); ! p.isEmpty();)
        h = 31u * h + (yup::uint32) p.getAndAdvance();
    return h & 0x7fffffffu;
}

void LowreyAudioProcessor::addParameters()
{
    // Same IDs and the same order as the JUCE version (1.0.0), grouped the same way (module path).
    // The number the DAW knows a parameter by is the one JUCE gave it (its hash of the ID), so
    // automation saved in a project made with 1.0.0 still drives the same control.
    auto add = [this] (yup::AudioParameterBuilder b, const char* group)
    {
        const auto id = yup::AudioParameterBuilder (b).build()->getID();
        auto p = b.withHostID (juceHostParameterID (id)).withModulePath (group).build();
        paramIndexById[p->getID()] = (int) paramList.size();
        paramList.push_back (p);
        addParameter (p);
    };
    auto choice = [] (const yup::String& id, const yup::String& name, yup::StringArray names, int def)
    {
        return yup::AudioParameterBuilder {}
            .withID (id).withName (name)
            .withRange (yup::NormalisableRange<float> (0.0f, (float) (names.size() - 1), 1.0f))
            .withDefault ((float) def).withStepped (true).withEnum (true)
            .withValueToString ([names] (float v) { return names[yup::jlimit (0, names.size() - 1, yup::roundToInt (v))]; })
            .withStringToValue ([names] (const yup::String& s) { return (float) yup::jmax (0, names.indexOf (s.trim(), true)); });
    };
    auto tab = [&] (const TabDef& t, const yup::String& prefix)
    {
        // a two-label tab shows its labels as values (Light / Heavy), a plain tab shows Off / On
        const yup::String up (*t.up != 0 ? t.up : "Off"), dn (*t.dn != 0 ? t.dn : "On");
        return choice (t.id, prefix + prettyName (t), { up, dn }, 0);
    };

    for (auto& t : kSwellTabs) add (tab (t, "Swell "), "Swell");
    for (auto& t : kEffectTabs) add (tab (t, "Effect "), "Special Effects");
    for (auto& t : kGreatTabs)
    {
        if (isOldAccomp (t.id)) add (choice (t.id, "Great Accomp 8'", { "Off", "Soft", "Med." }, 0), "Great");
        else                    add (tab (t, "Great "), "Great");
    }
    for (int i = 0; i < kNumRockerTabs; ++i)
    {
        const auto& t = kRockerTabs[i];
        if (pedalLevelOfTab (t.id) >= 0) continue;
        add (tab (t, ""), i < kFirstControlRocker ? "Vibrato - Glide" : (i < kFirstPedalRocker ? "Controls" : "Pedal"));
    }
    add (choice (kParamPedLevel, "Pedal Volume", { "Soft", "Med.", "Full" }, 1), "Pedal");

    auto plain = [] (const char* id, const char* name, float lo, float hi, float def)
    {
        return yup::AudioParameterBuilder {}.withID (id).withName (name).withRange (lo, hi).withDefault (def);
    };
    add (choice (kParamGlide, "Glide Switch", { "Off", "On" }, 0), "Global");
    add (plain (kParamExpression, "Expression", 0.0f, 1.0f, 1.0f), "Global");
    add (plain (kParamMaster, "Master Volume", 0.0f, 1.0f, 0.7f), "Global");
    add (plain (kParamTune, "Tuning (cents)", -50.0f, 50.0f, 0.0f), "Global");
    add (choice (kParamMidiLayout, "MIDI Layout", { "Ch 1 Swell / Ch 2 Great / Ch 3 Pedal", "One channel, split at C4" }, 0), "Global");
    add (choice (kParamClean, "Clean (unused)", { "Off", "On" }, 0), "Global");
    // added in 0.8.0 (once called 1.2.0), after every 1.0/1.1 parameter so none of those changes its place
    {
        // Leslie Trem: Slow / Fast as before (values 0 and 1), Stop added as 2 (2026-12-11). The host
        // sees the three in the rocker's order, Slow, Stop, Fast (normalized 0, 0.5, 1): automation
        // recorded with the old Off/On (0 and 1) still means Slow and Fast, and a CC sweeps
        // Slow -> Stop -> Fast. The plain values stay those saved projects and presets hold.
        using Range = yup::NormalisableRange<float>;
        Range range (0.0f, 2.0f,
                     [] (float, float, float norm) { return norm < 0.25f ? (float) kLeslieSlow : (norm > 0.75f ? (float) kLeslieFast : (float) kLeslieStop); },
                     [] (float, float, float v)    { const int i = yup::jlimit (0, 2, (int) std::lround (v));
                                                     return i == kLeslieSlow ? 0.0f : (i == kLeslieFast ? 1.0f : 0.5f); },
                     [] (float, float, float v)    { return (float) yup::jlimit (0, 2, (int) std::lround (v)); });
        range.interval = 1.0f;   // three steps
        const yup::StringArray names { "Slow", "Fast", "Stop" };   // by value
        add (yup::AudioParameterBuilder {}
                 .withID (kParamLeslieTrem).withName ("Leslie Trem (Slow/Stop/Fast)")
                 .withRange (range).withDefault ((float) kLeslieSlow).withStepped (true).withEnum (true)
                 .withValueToString ([names] (float v) { return names[yup::jlimit (0, 2, yup::roundToInt (v))]; })
                 .withStringToValue ([names] (const yup::String& s)
                 {
                     const auto t = s.trim();
                     if (t.equalsIgnoreCase ("On")) return (float) kLeslieFast;   // the old names
                     if (t.equalsIgnoreCase ("Off")) return (float) kLeslieSlow;
                     return (float) yup::jmax (0, names.indexOf (t, true));
                 }),
             "Leslie");
    }
    // Internal / Stereo (External until 0.8.5) / Line (Line added 2026-12-09 as a third value after the two old ones,
    // so a project or preset saved with Internal (0) or Stereo (1) opens as it was)
    add (choice (kParamLeslieExt, "Leslie (Internal/Stereo/Line)", { kLeslieTabs[1].up, kLeslieTabs[1].dn, kLeslieLineLabel }, 1), "Leslie");
    add (plain (kParamDrive, "Power Amp Drive (dB)", 0.0f, 24.0f, 0.0f), "Global");
    // added 2026-12-17, after every older parameter
    add (tab (kMarimbaRepeatTab, "Effect "), "Special Effects");
    add (plain (kParamRepeatSpeed, "Marimba Repeat Speed (strikes/s)", (float) Engine::kRepeatHzMin, (float) Engine::kRepeatHzMax, 6.0f), "Special Effects");
    add (choice (kParamRepeatSync, "Marimba Repeat Tempo Sync", { "Off", "On" }, 0), "Special Effects");
    {
        yup::StringArray notes;
        for (auto* n : kRepeatNoteNames) notes.add (n);
        add (choice (kParamRepeatNote, "Marimba Repeat Note Value", notes, kRepeatNoteDefault), "Special Effects");
    }
    // added 2026-12-18, after every older parameter
    add (tab (kNazardTab, "Swell "), "Swell");
    // added 2026-12-19, after every older parameter
    add (tab (kKinuraTab, "Swell "), "Swell");
    // Golden Harp, added 2026-12-19 after every older parameter
    add (choice (kParamHarp, "Golden Harp Switch", { "Off", "On" }, 0), "Global");
    add (plain (kParamHarpSpeed, "Golden Harp Speed", 0.0f, 1.0f, 0.0f), "Brass Symphonizer");
    // Glide depth, added 2026-12-19 after every older parameter
    add (choice (kParamGlideWhole, "Glide Depth", { "Half Step", "Whole Tone" }, 0), "Vibrato - Glide");
    // split point of the one-channel layout, added 2026-12-19 after every older parameter
    {
        yup::StringArray notes;
        for (int n = kSplitFirstMidi; n <= kSplitLastMidi; ++n) notes.add (midiNoteName (n));
        add (choice (kParamSplitNote, "Split Point", notes, kSplitDefaultMidi - kSplitFirstMidi), "Global");
    }
    // Brass Symphonizer, added 2026-12-19 after every older parameter
    for (int i = 0; i < 4; ++i)
        add (choice (kParamBrassVoiceIds[i], yup::String ("Brass ") + kBrassVoiceNames[i + 1], { "Off", "On" }, 0), "Brass Symphonizer");
    add (choice (kParamBrassCancel, "Brass Cancel Upper Manual", { "Off", "On" }, 0), "Brass Symphonizer");
    add (plain (kParamBrassSpeed, "Brass Tremolo Speed", 0.0f, 1.0f, 0.5f), "Brass Symphonizer");
    add (plain (kParamBrassDepth, "Brass Tremolo Depth", 0.0f, 1.0f, 0.0f), "Brass Symphonizer");
    add (plain (kParamBrassVolume, "Wow Wow Volume", 0.0f, 1.0f, 0.7f), "Brass Symphonizer");   // the brass's, before the synthesizer
    add (choice (kParamChorus, "Opto-Phase", { "Off", "On" }, 0), "Vibrato - Glide");
    add (plain (kParamChorusSpeed, "Opto-Phase Speed", 0.0f, 1.0f, 0.5f), "Vibrato - Glide");
    // String Symphonizer, added 2026-12-19 after every older parameter
    for (int i = 0; i < 3; ++i)
        add (choice (kParamStringVoiceIds[i], yup::String ("Strings (old) ") + kStringVoiceNames[i], { "Off", "On" }, 0), "String Symphonizer");
    add (choice (kParamStringChorus, "Strings Ensemble", { "Off", "On" }, 1), "String Symphonizer");
    add (choice (kParamStringCancel, "Strings Cancel (their manual)", { "Off", "On" }, 0), "String Symphonizer");
    add (plain (kParamStringSustain, "Strings Sustain Length", 0.0f, 1.0f, 0.4f), "String Symphonizer");
    add (plain (kParamStringAnim, "Strings Animation", 0.0f, 1.0f, 0.5f), "String Symphonizer");
    add (plain (kParamStringVolume, "String Volume", 0.0f, 1.0f, 0.7f), "String Symphonizer");
    add (plain (kParamStringBalance, "Strings Keyboard Balance", 0.0f, 1.0f, 0.5f), "String Symphonizer");
    add (plain (kParamStringBass, "Strings Bass", 0.0f, 1.0f, 0.5f), "String Symphonizer");
    add (plain (kParamStringTreble, "Strings Treble", 0.0f, 1.0f, 0.5f), "String Symphonizer");
    // Wow Wow, added 2026-12-19 after every older parameter
    add (choice (kParamWowOn, "Wow Wow", { "Mute", "On" }, 0), "Brass Symphonizer");
    add (choice (kParamWowFull, "Wow Wow Full", { "Off", "On" }, 0), "Brass Symphonizer");
    add (choice (kParamWowHigh, "Wow Wow Range", { "Low", "High" }, 0), "Brass Symphonizer");
    add (plain (kParamWowAttack, "Wow Wow Attack", 0.0f, 1.0f, 0.5f), "Brass Symphonizer");
    add (plain (kParamWowDecay, "Wow Wow Decay", 0.0f, 1.0f, 0.5f), "Brass Symphonizer");
    // the two amplifiers (stereo), added 2026-12-20 after every older parameter: Both by default (the neutral)
    add (choice (kParamStereoSwell, "Main/Leslie Swell", { "Main", "Both", "Leslie" }, kStereoBoth), "Leslie");
    add (choice (kParamStereoGreat, "Main/Leslie Great", { "Main", "Both", "Leslie" }, kStereoBoth), "Leslie");
    add (choice (kParamStereoTibia, "Tibia Main/Leslie", { "Main", "Both", "Leslie" }, kStereoBoth), "Leslie");
    add (choice (kParamStereoReed, "Reed/String Main/Leslie", { "Main", "Both", "Leslie" }, kStereoBoth), "Leslie");
    // the same four rockers outside the built-in Leslie (External): pan, Left / Centre / Right
    add (choice (kParamPanSwell, "Pan Swell", { "Left", "Centre", "Right" }, kStereoBoth), "Leslie");
    add (choice (kParamPanGreat, "Pan Great", { "Left", "Centre", "Right" }, kStereoBoth), "Leslie");
    add (choice (kParamPanTibia, "Pan Tibia", { "Left", "Centre", "Right" }, kStereoBoth), "Leslie");
    add (choice (kParamPanReed, "Pan Reeds", { "Left", "Centre", "Right" }, kStereoBoth), "Leslie");
    // Ensemble (owner, 2026-12-22): the H25-4's bucket-brigade chorus, after every other parameter
    add (choice (kParamEnsemble, "Ensemble", { "Off", "Ensemble", "Celeste" }, 0), "Vibrato - Glide");
    // the Symphonizer model and the H25-4's own controls (owner, 2026-12-22), after every other parameter
    add (choice (kParamSymphModel, "Symphonizer Model", { "H25-4", "H25-4", "D575" }, 0), "Orchestral Symphonizer");
    {
        yup::StringArray names;
        for (auto* n : kOrchPresetNames) names.add (n);
        add (choice (kParamOrchPreset, "Orchestral Symphonizer (H25-4)", names, 0), "Brass Symphonizer");
    }
    add (choice (kParamOrchOctave, "Orchestral Octave (H25-4)", { "8'", "16'", "8' + 16'" }, 0), "Brass Symphonizer");
    add (choice (kParamOrchToLower, "Orchestral to Lower (H25-4)", { "Off", "On" }, 0), "Brass Symphonizer");
    for (int i = 0; i < 5; ++i)
        add (choice (kParamH25StringIds[i], yup::String ("Symphonic Strings ") + kH25StringNames[i] + " (H25-4)", { "Off", "On" }, 0), "String Symphonizer");
    add (choice (kParamSymphOn, "Symphonizers", { "Off", "On" }, 0), "Brass Symphonizer");   // Off since 2026-12-23 (owner)
    for (int i = 0; i < 3; ++i)
        add (choice (kParamChoirIds[i], yup::String ("Choir: ") + kChoirNames[i] + " (D575)", { "Off", "On" }, 0), "Choir");
    add (plain (kParamChoirVolume, "Choir Volume (D575)", 0.0f, 1.0f, 0.7f), "Choir");
    // the Freeman's own controls (2026-12-22), after every older parameter
    add (choice (kParamStringLow, "Strings Low", { "Off", "On" }, 0), "String Symphonizer");
    add (choice (kParamStringHigh, "Strings High", { "Off", "On" }, 0), "String Symphonizer");
    add (choice (kParamStringTouchVib, "Strings Touch Vibrato", { "Off", "On" }, 0), "String Symphonizer");
    add (choice (kParamStringManual, "Strings Manual", { "Lower", "Upper" }, 1), "String Symphonizer");
    add (plain (kParamStringReverb, "Strings Reverberation", 0.0f, 1.0f, 0.0f), "String Symphonizer");
    // the D575 model's own (2026-12-22), after every older parameter
    {
        yup::StringArray orch, solo;
        for (auto* n : kD575OrchNames) orch.add (n);
        for (auto* n : kD575SoloNames) solo.add (n);
        add (choice (kParamD575Orch, "D575 Orchestral Preset", orch, 0), "Symphonizer D575");
        add (choice (kParamD575Repeat, "D575 Repeat", { "Off", "On" }, 0), "Symphonizer D575");
        add (choice (kParamD575OrchChorus, "D575 Orch. Chorus", { "Off", "On" }, 0), "Symphonizer D575");
        add (plain (kParamD575Sustain, "D575 Symphonizer Sustain", 0.0f, 1.0f, 0.5f), "Symphonizer D575");
        add (plain (kParamD575Vibrato, "D575 Symphonizer Vibrato", 0.0f, 1.0f, 0.3f), "Symphonizer D575");
        add (choice (kParamD575Solo, "D575 Solo Preset", solo, 0), "Symphonizer D575");
        add (plain (kParamD575SoloTuning, "D575 Solo Tuning", 0.0f, 1.0f, 0.5f), "Symphonizer D575");
        add (plain (kParamD575SoloTremDepth, "D575 Solo Tremolo Depth", 0.0f, 1.0f, 0.3f), "Symphonizer D575");
        add (plain (kParamD575SoloTremSpeed, "D575 Solo Tremolo Speed", 0.0f, 1.0f, 0.5f), "Symphonizer D575");
        add (plain (kParamD575SoloVolume, "D575 Solo Volume", 0.0f, 1.0f, 0.7f), "Symphonizer D575");
        add (choice (kParamD575DoubleBass, "D575 Double Bass", { "Off", "On" }, 0), "Symphonizer D575");
    }
    {
        add (choice (kParamStringsModel, "Strings Model", { "Freeman", "Symphonic Strings" }, 0), "String Symphonizer");
        // the Symphonizer synthesizer (owner, 2026-12-22): appended last
        for (auto& f : kSynthFaders) add (plain (f.id, f.name, 0.0f, 1.0f, f.def), "Symphonizer Synth");
        add (choice (kParamSynthWave, "Synth Wave", { "Square", "Saw", "Pulse" }, 1), "Symphonizer Synth");
        add (choice (kParamSynthFilter, "Synth Filter", { "Low Pass", "Band Pass", "High Pass" }, 0), "Symphonizer Synth");
        add (choice (kParamSynthMode, "Synth Mode", { "Poly", "Solo" }, 0), "Symphonizer Synth");
        add (choice (kParamSynthManual, "Synth Manual", { "Lower", "Upper", "Pedals" }, 1), "Symphonizer Synth");
        add (choice (kParamSynthCancel, "Synth Cancel Organ", { "Off", "On" }, 0), "Symphonizer Synth");
    }
    // the Ensemble's manual (owner, 2026-12-22), after every other parameter
    add (choice (kParamEnsembleManual, "Ensemble Manual", { "Swell", "Both", "Great" }, 1), "Vibrato - Glide");
    // the Ensemble by family (owner, 2026-12-22)
    add (choice (kParamEnsTibia, "Ensemble Tibia", { "Off", "On" }, 1), "Vibrato - Glide");
    add (choice (kParamEnsReed, "Ensemble Reed/String/Diapason", { "Off", "On" }, 1), "Vibrato - Glide");
    // Percussion (owner, 2026-12-23), after every other parameter
    add (choice (kParamPercussion, "Percussion", { "Off", "Short", "Long" }, 0), "Special Effects");
    add (choice (kParamPlainRepeat, "Percussion Repeat", { "Off", "On" }, 0), "Special Effects");
    // Accomp 8' as on the organ (owner, 2026-12-23): the level of the Great's 8' voices
    add (choice (kParamAccompLevel, "Great Accomp Level", { "Soft", "Med." }, 1), "Great");
    // the synthesizer's mixer (owner, 2026-12-24)
    for (auto& f : kSynthMixFaders) add (plain (f.id, f.name, 0.0f, 1.0f, f.def), "Symphonizer Synth");
    // the Choir's vowel (owner, 2026-12-26), after every other parameter
    {
        yup::StringArray vowels { "Cycle" };
        for (auto* v : ChoirD575::kVowelNames) vowels.add (v);
        add (choice (kParamChoirVowel, "Choir Vowel (D575)", vowels, 0), "Choir");
    }
    // the MIDI channel of each division (owner, 2026-12-26), after every other parameter
    {
        yup::StringArray channels;
        for (int c = 1; c <= 16; ++c) channels.add ("Channel " + yup::String (c));
        const char* names[] = { "Swell MIDI Channel", "Great MIDI Channel", "Pedal MIDI Channel" };
        for (int i = 0; i < 3; ++i) add (choice (kParamMidiChannels[i], names[i], channels, i), "Global");
    }
    add (choice (kParamStringsSet, "Symphonic Strings Filters", { "H25-4", "TGS", "Cotillion" }, 0), "String Symphonizer");
    // the Leslie 102 and 103's (owner, 2026-12-30), after every other parameter
    add (choice (kParamLeslieCeleste, "Leslie 102/103 Multi-Rank Celeste", { "Off", "On" }, 1), "Leslie");
    // the H25R's two high Tibias (owner, 2026-12-30), after every other parameter
    add (tab (kTibia135Tab, "Swell "), "Swell");
    add (tab (kTibia1Tab, "Swell "), "Swell");
    // and its Chiff
    add (choice (kParamChiff, "Chiff", { "Off", "On" }, 0), "Special Effects");
    // and the Wow Wow it plays with the foot
    add (choice (kParamPedalWow, "Pedal Wow Wow", { "Off", "On" }, 0), "Special Effects");
    add (plain (kParamPedalWowFoot, "Pedal Wow Wow Position", 0.0f, 1.0f, 0.0f), "Special Effects");
    // the H25R's two high Tibias of the Great (owner, 2026-12-31), after every other parameter
    add (tab (kGreatTibia223Tab, "Great "), "Great");
    add (tab (kGreatTibia2Tab, "Great "), "Great");
    // and its Piano
    add (tab (kPianoTab, "Effect "), "Special Effects");
    // the ninth flute and the nine drawbars (owner, 2026-12-31), after every other parameter
    add (tab (kTibia113Tab, "Swell "), "Swell");
    for (auto& d : kDrawbars) add (choice (d.id, d.name, { "1", "2", "3", "4", "5", "6", "7", "8" }, kDrawbarSteps - 1), "Swell");
    // the H25R's two pedal voices (owner, 2026-12-31), after every other parameter
    add (tab (kPedTromboneTab, ""), "Pedal");
    add (tab (kPedGuitarTab, ""), "Pedal");
    // and its last tabs
    add (tab (kSwellDiapasonTab, "Swell "), "Swell");
    add (tab (kOctaveTab, "Great "), "Great");
    add (choice (kParamXylophone, "Effect Xylophone", { "Off", "On" }, 0), "Special Effects");
    add (choice (kParamAccompSust, "Great Sustain", { "Off", "On" }, 0), "Great");
    add (tab (kPedFluteTab, ""), "Pedal");
    // the MX-1's electronic tremolo and which harmonic its percussion plays (owner, 2027-01-02)
    add (choice (kParamMX1Trem, "MX-1 Electronic Tremolo (Stereo)", { "Off", "On" }, 0), "Leslie");
    add (choice (kParamPercHarmonic, "MX-1 Percussion Harmonic", { "4'", "2 2/3'" }, 0), "Special Effects");
    // and its two sliders
    add (plain (kParamMX1Sustain, "MX-1 Sustain Length", 0.0f, 1.0f, 0.28f), "Special Effects");
    add (plain (kParamMX1Percuss, "MX-1 Percussion Volume", 0.0f, 1.0f, 0.5f), "Special Effects");
    // and its two 16' reeds
    add (tab (kClarinet16Tab, "MX-1 Swell "), "Swell");
    add (tab (kCornet16Tab, "MX-1 Swell "), "Swell");
    // the MX-1's kinds of AOC, for the three organs
    add (choice (kParamAocOpen, "AOC Harmony", { "Close", "Open" }, 0), "Vibrato - Glide");
    add (choice (kParamAocPlays, "AOC Plays", { "Tabs", "Symphonizer", "Both" }, 0), "Vibrato - Glide");
    // the MX-1's Symphonizers (owner, 2027-01-02), after every other parameter
    add (choice (kParamSynthFourPole, "Synth Low Pass 24 dB", { "Off", "On" }, 0), "Symphonizer Synth");
    add (choice (kParamSoloOn, "Solo Symphonizer", { "Off", "On" }, 0), "Solo Symphonizer");
    add (choice (kParamSoloWave, "Solo Wave", { "Square", "Saw", "Pulse" }, 1), "Solo Symphonizer");
    add (choice (kParamSoloManual, "Solo Manual", { "Lower", "Upper" }, 1), "Solo Symphonizer");
    for (auto& f : kSoloFaders) add (plain (f.id, f.name, 0.0f, 1.0f, f.def), "Solo Symphonizer");
    add (plain (kParamStringVolumeLower, "String Volume Lower", 0.0f, 1.0f, 0.7f), "String Symphonizer");
    add (choice (kParamStringsBass, "Strings Double Bass 16'", { "Off", "On" }, 0), "String Symphonizer");
    add (plain (kParamStringsPedalVolume, "String Volume Pedal", 0.0f, 1.0f, 0.7f), "String Symphonizer");
    for (auto& f : kSynthExtraFaders) add (plain (f.id, f.name, 0.0f, 1.0f, f.def), "Symphonizer Synth");
    add (choice (kParamEnsembleCircuit, "Ensemble Circuit", { "H25-4", "MX-1" }, 0), "Vibrato - Glide");
    add (plain (kSynthBreathFader.id, kSynthBreathFader.name, 0.0f, 1.0f, kSynthBreathFader.def), "Symphonizer Synth");
}

yup::AudioParameter* LowreyAudioProcessor::param (const yup::String& id) const
{
    const auto it = paramIndexById.find (id);
    return it != paramIndexById.end() ? paramList[(size_t) it->second].get() : nullptr;
}

int LowreyAudioProcessor::paramIndex (const yup::String& id) const
{
    const auto it = paramIndexById.find (id);
    return it != paramIndexById.end() ? it->second : -1;
}

float LowreyAudioProcessor::getPlain (const yup::String& id) const
{
    if (auto* p = param (id)) return p->getValue();
    return 0.0f;
}

void LowreyAudioProcessor::setPlain (const yup::String& id, float plain)
{
    if (auto* p = param (id))
    {
        if (p->getValue() == plain) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (plain);
        p->endChangeGesture();
    }
}

LowreyAudioProcessor::LowreyAudioProcessor()
    : yup::AudioProcessor (YupPlugin_Name, makeBusLayout())
{
    addParameters();
    for (auto& p : paramList) paramRole.push_back (inPreset (p->getID()));
    learnedMoved = std::vector<std::atomic<bool>> (paramList.size());
    learnGestureUntil.assign (paramList.size(), 0.0);

    auto P = [this] (const char* id)
    {
        auto* v = param (id);
        jassert (v != nullptr); // every id used here must exist in addParameters()
        return v;
    };
    for (int v = 0; v < kNumVoices; ++v) ap.voice[v] = P (voiceTabId (v));
    for (int i = 0; i < kNumDrawbars; ++i) { ap.bar[i] = P (kDrawbars[i].id); barParam[i] = paramIndex (kDrawbars[i].id); barTab[i] = paramIndex (kDrawbars[i].tab); }
    ap.sustOn = P ("fx_sust_on");          ap.sustLong = P ("fx_sust_long");     ap.attackSlow = P ("fx_attack_slow");
    ap.vibOn = P ("vib_on");               ap.vibHeavy = P ("vib_heavy");        ap.vibFast = P ("vib_fast");
    ap.glideVibrato = P ("glide_vibrato"); ap.glideAuto = P ("glide_auto");
    ap.aocOn = P ("aoc_on");               ap.aocFull = P ("aoc_full");
    ap.s2gOn = P ("s2g_on");               ap.s2gFull = P ("s2g_full");
    ap.swellTrem = P ("swell_trem");       ap.swellCancel = P ("swell_cancel");
    ap.swellVolFull = P ("swell_vol_full"); ap.greatVolFull = P ("great_vol_full");
    ap.organVolSolo = P ("organ_vol_solo"); ap.brillianceFull = P ("brilliance_full");
    ap.pedBourdon = P ("ped_bourdon16");   ap.pedStringBass = P ("ped_stringbass8");
    ap.pedTrombone = P (kParamPedTrombone); ap.pedBassGuitar = P (kParamPedGuitar); ap.pedFlute = P (kParamPedFlute); ap.accompSust = P (kParamAccompSust);
    ap.pedSustOn = P ("ped_sust_on");      ap.pedSustLong = P ("ped_sust_long");
    ap.pedLevel = P (kParamPedLevel);      ap.glide = P (kParamGlide);           ap.expression = P (kParamExpression);
    ap.master = P (kParamMaster);          ap.tune = P (kParamTune);             ap.midiLayout = P (kParamMidiLayout);
    ap.leslieTrem = P (kParamLeslieTrem); ap.leslieExt = P (kParamLeslieExt); ap.drive = P (kParamDrive);
    ap.marimbaRepeat = P (kParamMarimbaRepeat); ap.repeatSpeed = P (kParamRepeatSpeed);
    ap.repeatSync = P (kParamRepeatSync);        ap.repeatNote = P (kParamRepeatNote);
    ap.harp = P (kParamHarp);                    ap.harpSpeed = P (kParamHarpSpeed);
    ap.glideWhole = P (kParamGlideWhole);         ap.splitNote = P (kParamSplitNote);
    for (int i = 0; i < 3; ++i) ap.midiChannel[i] = P (kParamMidiChannels[i]);
    ap.chiff = P (kParamChiff);
    wowFootIndex = paramIndex (kParamPedalWowFoot);
    ap.pedalWow = P (kParamPedalWow);      ap.pedalWowFoot = P (kParamPedalWowFoot);
    ap.chorus = P (kParamChorus);          ap.chorusSpeed = P (kParamChorusSpeed);
    ap.strChorus = P (kParamStringChorus);   ap.strCancel = P (kParamStringCancel);   ap.strSustain = P (kParamStringSustain);
    ap.strAnim = P (kParamStringAnim);       ap.strVolume = P (kParamStringVolume);   ap.strBalance = P (kParamStringBalance);
    ap.strBass = P (kParamStringBass);       ap.strTreble = P (kParamStringTreble);
    ap.stereo[0] = P (kParamStereoSwell); ap.stereo[1] = P (kParamStereoGreat);
    ap.stereo[2] = P (kParamStereoTibia); ap.stereo[3] = P (kParamStereoReed);
    ap.pan[0] = P (kParamPanSwell); ap.pan[1] = P (kParamPanGreat);
    ap.pan[2] = P (kParamPanTibia); ap.pan[3] = P (kParamPanReed);
    ap.ensemble = P (kParamEnsemble); ap.ensembleCircuit = P (kParamEnsembleCircuit);
    ap.stringsModel = P (kParamStringsModel); ap.stringsSet = P (kParamStringsSet); ap.leslieCeleste = P (kParamLeslieCeleste);
    for (int i = 0; i < kNumSoloFaders; ++i) ap.soloF[i] = P (kSoloFaders[i].id);
    ap.synthBreath = P (kSynthBreathFader.id);
    ap.synthFourPole = P (kParamSynthFourPole); ap.soloOn = P (kParamSoloOn); ap.soloWave = P (kParamSoloWave); ap.soloManual = P (kParamSoloManual);
    ap.strVolumeLower = P (kParamStringVolumeLower); ap.stringsBass = P (kParamStringsBass); ap.strVolumePedal = P (kParamStringsPedalVolume);
    ap.aocOpen = P (kParamAocOpen); ap.aocPlays = P (kParamAocPlays);
    ap.mx1Trem = P (kParamMX1Trem); ap.percHarmonic = P (kParamPercHarmonic); ap.mx1Sustain = P (kParamMX1Sustain); ap.mx1Percuss = P (kParamMX1Percuss);
    for (int i = 0; i < 5; ++i) ap.h25Strings[i] = P (kParamH25StringIds[i]);
    ap.symphOn = P (kParamSymphOn);
    for (int i = 0; i < 3; ++i) ap.choir[i] = P (kParamChoirIds[i]);
    ap.choirVolume = P (kParamChoirVolume);   ap.choirVowel = P (kParamChoirVowel);
    ap.strLow = P (kParamStringLow);   ap.strHigh = P (kParamStringHigh);   ap.strTouchVib = P (kParamStringTouchVib);
    ap.strManual = P (kParamStringManual);   ap.strReverb = P (kParamStringReverb);
    for (int i = 0; i < kNumSynthFaders; ++i) ap.synthF[i] = P (kSynthFaders[i].id);
    ap.synthWave = P (kParamSynthWave);   ap.synthFilter = P (kParamSynthFilter);
    ap.synthMode = P (kParamSynthMode);   ap.synthManual = P (kParamSynthManual);   ap.synthCancel = P (kParamSynthCancel);
    ap.ensembleManual = P (kParamEnsembleManual);
    ap.ensTibia = P (kParamEnsTibia); ap.ensReed = P (kParamEnsReed);
    ap.percussion = P (kParamPercussion); ap.plainRepeat = P (kParamPlainRepeat); ap.accompLevel = P (kParamAccompLevel);
    for (int i = 0; i < kNumSynthMixFaders; ++i) ap.synthMix[i] = P (kSynthMixFaders[i].id);
    for (int i = 0; i < kNumSynthExtraFaders; ++i) ap.synthExtra[i] = P (kSynthExtraFaders[i].id);
    ap.wowOn = P (kParamWowOn);   ap.wowFull = P (kParamWowFull);   ap.wowHigh = P (kParamWowHigh);
    ap.wowAttack = P (kParamWowAttack);   ap.wowDecay = P (kParamWowDecay);   ap.wowVolume = P (kParamBrassVolume);

    for (auto& m : midiMap) m = -1;
    lowrey::UserSettings::getAmpOversampling();   // reads the user's settings file here, never on the audio thread
    loadFactoryPresets();
    // a new instance starts on Init; a saved project or preset replaces it in loadStateFromMemory
    for (auto& [id, v] : initRegistration())
        if (auto* p = param (id)) p->setValue (v);
    current.values = captureRegistration();
    refreshPresetList();
    startTimerHz (30);

    const char* format = "(no wrapper)";
    switch (getWrapperType())
    {
        case yup::AudioPluginWrapperType::vst3:       format = "VST3"; break;
        case yup::AudioPluginWrapperType::clap:       format = "CLAP"; break;
        case yup::AudioPluginWrapperType::standalone: format = "Standalone"; break;
        default: break;
    }
    lowrey::diagLogStart (YupPlugin_Version, format);
}

LowreyAudioProcessor::~LowreyAudioProcessor()
{
    stopTimer();
    for (size_t i = 0; i < paramList.size(); ++i)
        if (learnGestureUntil[i] != 0.0) paramList[i]->endChangeGesture();
}

void LowreyAudioProcessor::prepareToPlay (const yup::AudioSpec& spec)
{
    const Turn turn (organBusy, 1000);   // a block takes milliseconds: after a second it is never coming back
    if (spec.sampleRate != loggedSampleRate || spec.maxBlockSize != loggedBlockSize)
    {
        loggedSampleRate = spec.sampleRate;
        loggedBlockSize = spec.maxBlockSize;
        lowrey::diagLog ("prepare: %.0f Hz, up to %d samples per block", (double) spec.sampleRate, spec.maxBlockSize);
    }
    // A host that activates the plugin before telling it the sample rate (or tells it 0, or
    // nonsense) gets silence until it prepares it properly: the filters and the Leslie's delay
    // lines computed for such a rate read outside their memory and crashed the DAW.
    if (! (spec.sampleRate >= kMinSampleRate && spec.sampleRate <= kMaxSampleRate))
    {
        mono.clear(); monoR.clear(); stillPedal.clear(); left.clear(); right.clear(); lineGreat.clear(); lineGreatR.clear(); linePedal.clear(); linePedalR.clear(); lineSymph.clear(); lineSymphR.clear();
        for (auto* c : { &ensL, &ensR, &ensGreatL, &ensGreatR, &ensPedalL, &ensPedalR, &ensSymphL, &ensSymphR }) c->clear();
        engine.setEnsembleOutputs (nullptr, nullptr);
        return;
    }
    tailTold = tailSeconds();   // the DAW asks for it now
    engine.prepare (spec.sampleRate);
    tube.setOversampling (lowrey::UserSettings::ampOversamplingNow());
    tube.setPreampTube (preampTube.load());
    tube.prepare (spec.sampleRate);   // Drive starts where it was, then glide to the parameters
    // The work buffers hold at most kMaxChunk samples: longer blocks are rendered in pieces, so
    // a host that announces an enormous (or garbage) block size costs no memory and cannot make
    // this allocation fail.
    mono.assign ((size_t) yup::jlimit (64, kMaxChunk, spec.maxBlockSize), 0.0f);
    left.assign (mono.size(), 0.0f);
    right.assign (mono.size(), 0.0f);
    monoR.assign (mono.size(), 0.0f);
    stillPedal.assign (mono.size(), 0.0f);
    lineGreat.assign (mono.size(), 0.0f);
    lineGreatR.assign (mono.size(), 0.0f);
    linePedal.assign (mono.size(), 0.0f);
    linePedalR.assign (mono.size(), 0.0f);
    lineSymph.assign (mono.size(), 0.0f);
    lineSymphR.assign (mono.size(), 0.0f);
    for (auto* c : { &ensL, &ensR, &ensGreatL, &ensGreatR, &ensPedalL, &ensPedalR, &ensSymphL, &ensSymphR }) c->assign (mono.size(), 0.0f);
    engine.setEnsembleOutputs (ensL.data(), ensR.data(), ensGreatL.data(), ensGreatR.data(), ensPedalL.data(), ensPedalR.data(), ensSymphL.data(), ensSymphR.data());
    leslie.setInternal (leslieMode() == kLeslieInternal);
    leslie.setSpeed (leslieSpeed());
    leslie.setSpeakerVoicing (leslieSpeaker.load());
    setLeslieFeeds();
    leslie.prepare (spec.sampleRate);
    Settings s; buildSettings (s); engine.setSettings (s);
}

bool LowreyAudioProcessor::anyBarLowered() const noexcept
{
    for (auto* b : ap.bar) if (val (b) < (float) kDrawbarSteps - 1.5f) return true;
    return false;
}

void LowreyAudioProcessor::buildSettings (Settings& s) const
{
    for (int v = 0; v < kNumVoices; ++v) s.voice[v] = on (ap.voice[v]) ? 1.0f : 0.0f;
    static constexpr float barGain[kDrawbarSteps] = { .0891251f, .1258925f, .1778279f, .2511886f, .3548134f, .5011872f, .7079458f, 1.0f };   // 3 dB a step
    if (barsCount.load())
        for (int i = 0; i < kNumDrawbars; ++i) s.voice[kDrawbars[i].voice] *= barGain[yup::jlimit (0, kDrawbarSteps - 1, (int) std::lround (val (ap.bar[i])))];
    const int accomp = (int) std::lround (val (ap.voice[kVoiceAccomp])); // the old voice: Off / Soft / Med.
    s.voice[kVoiceAccomp] = accomp == 0 ? 0.0f : (accomp == 1 ? 0.6f : 1.0f);
    // The MX-1 has no Solo tab, and two 16' reeds the others have not (owner, 2027-01-02): what is off the panel plays no part
    if (getOrgan() == 2) for (int solo : kFamilySolo) s.voice[solo] = 0.0f;
    else s.voice[kVoiceClarinet16] = s.voice[kVoiceCornet16] = 0.0f;
    s.accompSoft = ap.accompLevel != nullptr && ! on (ap.accompLevel);

    s.sustOn = on (ap.sustOn);         s.sustLong = on (ap.sustLong);      s.attackSlow = on (ap.attackSlow);
    s.vibOn = on (ap.vibOn);           s.vibHeavy = on (ap.vibHeavy);      s.vibFast = on (ap.vibFast);
    s.glideVibrato = on (ap.glideVibrato); s.glideAuto = on (ap.glideAuto);
    s.aocOn = on (ap.aocOn);           s.aocFull = on (ap.aocFull);
    s.aocOpen = on (ap.aocOpen);       s.aocPlays = on (ap.symphOn) ? yup::jlimit (0, 2, (int) std::lround (val (ap.aocPlays))) : 0;   // no Symphonizer: the tabs
    s.s2gOn = on (ap.s2gOn);           s.s2gFull = on (ap.s2gFull);
    s.swellTrem = on (ap.swellTrem);   s.swellCancel = on (ap.swellCancel);
    s.swellVolFull = on (ap.swellVolFull); s.greatVolFull = on (ap.greatVolFull);
    s.organVolSolo = on (ap.organVolSolo); s.brillianceFull = on (ap.brillianceFull);
    s.pedBourdon = on (ap.pedBourdon); s.pedStringBass = on (ap.pedStringBass);
    s.pedTrombone = on (ap.pedTrombone); s.pedBassGuitar = on (ap.pedBassGuitar); s.pedFlute = on (ap.pedFlute); s.accompSust = on (ap.accompSust);
    s.pedSustOn = on (ap.pedSustOn);   s.pedSustLong = on (ap.pedSustLong);
    s.pedLevel = (int) std::lround (val (ap.pedLevel));
    s.tuneCents = val (ap.tune);
    s.master = val (ap.master);
    s.driveDb = val (ap.drive);
    s.limiter = limiter.load();
    s.repeatTogether = on (ap.plainRepeat); s.repeatOn = s.repeatTogether || on (ap.marimbaRepeat);
    s.percussion = yup::jlimit (0, 2, (int) std::lround (val (ap.percussion)));
    s.harpSpeed = val (ap.harpSpeed);
    s.chiff = on (ap.chiff);
    s.pedalWow = on (ap.pedalWow);
    s.glideWhole = on (ap.glideWhole);
    s.diodeKeying = keying.load() != 0; s.keyingMX1 = keying.load() == 2;
    s.generator = generator.load();   // the same numbers as in ToneGenerator.h
    s.percussThird = on (ap.percHarmonic);
    s.sustainMX1 = val (ap.mx1Sustain);
    s.percussLevelMX1 = val (ap.mx1Percuss);
    s.stereophaze = on (ap.mx1Trem) && leslieMode() == kLeslieStereo;   // a line of the MODE menu, in the others' place
    s.stereophazeSpeed = ((int) std::lround (val (ap.leslieTrem)) == kLeslieFast ? 2 : (int) std::lround (val (ap.leslieTrem)) == kLeslieStop ? 0 : 1);
    {
        auto& y = s.synth;
        float f[kNumSynthFaders];
        for (int i = 0; i < kNumSynthFaders; ++i) f[i] = val (ap.synthF[i]);
        y.f16 = f[0]; y.f8 = f[1]; y.f4 = f[2]; y.pw = f[3]; y.pwm = f[4];
        y.cutoff = f[5]; y.res = f[6]; y.envAmt = f[7]; y.kbd = f[8];
        y.fA = f[9]; y.fD = f[10]; y.fS = f[11]; y.fR = f[12];
        y.aA = f[13]; y.aD = f[14]; y.aS = f[15]; y.aR = f[16];
        y.tremSpeed = f[17]; y.tremDepth = f[18]; y.repeat = f[19]; y.vibDelay = f[20]; y.vibDepth = f[21];
        y.volume = f[22]; y.ensemble = f[23];
        y.wave = yup::jlimit (0, 2, (int) std::lround (val (ap.synthWave)));
        y.ftype = yup::jlimit (0, 2, (int) std::lround (val (ap.synthFilter)));
        y.solo = on (ap.synthMode);
        y.manual = yup::jlimit (0, 2, (int) std::lround (val (ap.synthManual)));
        y.mixFilter = val (ap.synthMix[0]);
        for (int i = 0; i < BrassNetworks::kNum; ++i) y.mixBrass[i] = val (ap.synthMix[i + 1]);
        y.fourPole = on (ap.synthFourPole);
        y.breath = val (ap.synthBreath);
        y.oboe = val (ap.synthExtra[0]); y.banjo = val (ap.synthExtra[1]); y.strike = val (ap.synthExtra[2]);
        const float off = val (ap.synthExtra[3]) - 0.5f;
        y.tuneCents = std::abs (off) < 0.01f ? 0.0f : 200.0f * off;   // a semitone down .. up, in tune near the middle
    }
    {
        auto& y = s.solo;
        float f[kNumSoloFaders];
        for (int i = 0; i < kNumSoloFaders; ++i) f[i] = val (ap.soloF[i]);
        y.f16 = f[0]; y.f8 = f[1]; y.f4 = f[2];
        y.tuneCents = 200.0f * (f[3] - 0.5f);   // a semitone down .. up
        y.cutoff = f[4]; y.res = f[5]; y.envAmt = f[6]; y.kbd = f[7];
        y.fA = y.aA = f[8]; y.fD = y.aD = f[9]; y.fS = y.aS = f[10]; y.fR = y.aR = f[11];
        y.tremDepth = f[12]; y.tremSpeed = f[13]; y.vibDepth = f[14]; y.vibDelay = 0.15f;
        y.volume = on (ap.soloOn) ? f[15] : 0.0f;
        y.wave = yup::jlimit (0, 2, (int) std::lround (val (ap.soloWave)));
        y.manual = on (ap.soloManual) ? 1 : 0;
        y.pw = 0.45f;   // the Pulse: a narrow one, about a quarter
        y.solo = y.own = y.fourPole = true;
    }
    s.chorusOn = on (ap.chorus);
    s.chorusSpeed = val (ap.chorusSpeed);
    s.chorusFast = (int) std::lround (val (ap.leslieTrem)) == kLeslieFast;
    s.chorusStereo = leslieMode() != kLeslieInternal;
    s.ensembleMode = yup::jlimit (0, 2, (int) std::lround (val (ap.ensemble)));
    s.ensembleCircuit = on (ap.ensembleCircuit) ? 1 : 0;
    s.ensembleManual = yup::jlimit (0, 2, (int) std::lround (val (ap.ensembleManual)));
    s.ensTibia = on (ap.ensTibia); s.ensReed = on (ap.ensReed);
    s.symphOn = on (ap.symphOn);
    s.wowMode = ! on (ap.wowOn) ? 0 : on (ap.wowFull) ? 2 : 1;
    s.wowHigh = on (ap.wowHigh);
    s.wowAttack = val (ap.wowAttack);   s.wowDecay = val (ap.wowDecay);   s.wowVolume = val (ap.wowVolume);
    s.choirMask = 0;
    for (int i = 0; i < 3; ++i) if (on (ap.choir[i])) s.choirMask |= 1u << i;
    s.choirVolume = val (ap.choirVolume);
    s.choirVowel = (int) std::lround (val (ap.choirVowel));
    s.stringsModel = val (ap.stringsModel) >= 0.5f ? 1 : 0;
    s.stringsSet = (int) std::lround (val (ap.stringsSet));
    s.h25Strings = 0;
    for (int i = 0; i < 5; ++i) if (on (ap.h25Strings[i])) s.h25Strings |= 1u << i;   // stereo where no built-in rotor takes it in mono
    // the rockers have two sets of values: Main/Both/Leslie inside the built-in Leslie, Left/Centre/Right
    // (the same three places, 0/1/2) outside it; the mode picks the set, each keeps its own
    for (int i = 0; i < 4; ++i)
        s.stereo[i] = yup::jlimit (0, 2, (int) std::lround (val (leslieMode() == kLeslieInternal ? ap.stereo[i] : ap.pan[i])));
    if (s.stereophaze) s.stereo[2] = 1;   // the flutes turn on both sides: their rocker rests, for their Ensemble too
    s.synthCancel = on (ap.synthCancel);
    s.stringVoices = (on (ap.strLow) ? 1u : 0u) | (on (ap.strHigh) ? 2u : 0u);
    s.stringManual = on (ap.strManual) ? 1 : 0;
    s.stringTouchVibrato = on (ap.strTouchVib);
    s.stringReverb = val (ap.strReverb);
    s.stringChorus = on (ap.strChorus);
    s.stringCancelLower = on (ap.strCancel);
    s.stringSustain = val (ap.strSustain);
    s.stringAnimation = val (ap.strAnim);
    s.stringVolume = val (ap.strVolume);
    s.stringBalance = val (ap.strBalance);
    s.stringVolumeLower = val (ap.strVolumeLower);
    s.stringsBass = on (ap.stringsBass);
    s.stringsPedalVolume = val (ap.strVolumePedal);
    s.stringBass = val (ap.strBass);
    s.stringTreble = val (ap.strTreble);
    s.repeatPeriod = 1.0 / yup::jlimit (Engine::kRepeatHzMin, Engine::kRepeatHzMax, (double) val (ap.repeatSpeed));
    s.strikePeriod = s.repeatPeriod;
}

// ------------------------------------------------------------------------- MIDI learn

yup::String LowreyAudioProcessor::midiKeyName (int key)
{
    const int ch = key / 256 + 1, n = key % 128;
    const bool note = (key % 256) >= 128;
    return (note ? "Note " + yup::MidiMessage::getMidiNoteName (n, true, true, 4) : "CC " + yup::String (n))
           + " ch " + yup::String (ch);
}

void LowreyAudioProcessor::setMidiToggle (int key, bool toggle) noexcept
{
    const int v = midiMap[(size_t) key].load();
    if (v >= 0) midiMap[(size_t) key] = (v & 0xffff) | (toggle ? kToggleFlag : 0);
}

std::vector<int> LowreyAudioProcessor::getMidiKeys (int paramIdx) const
{
    std::vector<int> keys;
    for (int k = 0; k < kMidiKeys; ++k)
    {
        const int p = getMidiMapParam (k);
        if (p >= 0 && (paramIdx < 0 || p == paramIdx)) keys.push_back (k);
    }
    return keys;
}

// A learned CC or note moves its parameter. Runs on the audio thread: setValue() is lock-free,
// and YUP passes the change on to the host and the editor.
bool LowreyAudioProcessor::applyLearned (int key, int value, bool isCc, bool noteOn)
{
    const int map = midiMap[(size_t) key].load();
    if (map < 0) return false;
    auto* p = paramAt (map & 0xffff);
    if (p == nullptr) return true;
    for (int i = 0; i < kNumDrawbars; ++i) if ((map & 0xffff) == barParam[i]) return applyLearnedBar (i, key, value, isCc, noteOn);

    const bool toggle = (map & kToggleFlag) != 0;
    const int prev = lastMidiValue[(size_t) key];
    lastMidiValue[(size_t) key] = (yup::uint8) value;
    const bool stepped = p->isStepped();
    const int steps = stepped ? yup::jmax (2, p->getNumSteps() + 1) : 2;

    float norm = p->getNormalizedValue();
    if (toggle)
    {
        const bool press = isCc ? (value >= 64 && prev < 64) : noteOn;
        if (! press) return true;
        if (stepped)
        {
            const int cur = yup::roundToInt (norm * (float) (steps - 1));
            norm = (float) ((cur + 1) % steps) / (float) (steps - 1);
        }
        else norm = norm > 0.5f ? 0.0f : 1.0f;
    }
    else if (isCc) norm = (steps == 2 && stepped) ? (value >= 64 ? 1.0f : 0.0f) : (float) value / 127.0f;
    else           norm = noteOn ? 1.0f : 0.0f;

    if (stepped) norm = (float) yup::roundToInt (norm * (float) (steps - 1)) / (float) (steps - 1);
    p->setNormalizedValue (norm);
    if (p == ap.symphOn) symphByHand = norm >= 0.5f;
    learnedMoved[(size_t) (map & 0xffff)].store (true, std::memory_order_relaxed);
    anyLearnedMoved.store (true, std::memory_order_release);   // the message thread tells the host
    return true;
}

// A learned control on a drawbar moves it over its nine places, pushed in to 8: pushed in is its tab Off, the others the tab On
// at a level. A pad or a footswitch pushes it in and draws it out again to where it stood.
bool LowreyAudioProcessor::applyLearnedBar (int bar, int key, int value, bool isCc, bool noteOn)
{
    const bool toggle = (midiMap[(size_t) key].load() & kToggleFlag) != 0;
    const int prev = lastMidiValue[(size_t) key];
    lastMidiValue[(size_t) key] = (yup::uint8) value;
    auto move = [this] (int index, float plain)
    {
        auto* p = paramAt (index);
        if (p->getValue() == plain) return;
        p->setValue (plain);
        learnedMoved[(size_t) index].store (true, std::memory_order_relaxed);
    };
    if (toggle)
    {
        if (! (isCc ? (value >= 64 && prev < 64) : noteOn)) return true;
        move (barTab[bar], on (paramAt (barTab[bar])) ? 0.0f : 1.0f);
    }
    else if (! isCc) move (barTab[bar], noteOn ? 1.0f : 0.0f);
    else
    {
        const int place = (value * kDrawbarSteps + 63) / 127;
        if (place > 0) move (barParam[bar], (float) (place - 1));
        move (barTab[bar], place > 0 ? 1.0f : 0.0f);
    }
    anyLearnedMoved.store (true, std::memory_order_release);
    return true;
}

// What the audio thread leaves for the message thread. It only sets a flag: waking this thread from there would lock,
// and may allocate.
// A learned control changed a parameter on the audio thread, where the host cannot be told. Here,
// on the message thread, the host gets the new value inside a gesture, as if the control on screen
// had been moved: the DAW shows it, records it as automation, and does not send its own older value
// back while the control keeps moving. The gesture ends 300 ms after the last move.
void LowreyAudioProcessor::timerCallback()
{
    // another process's instance may have changed the user's settings (every 2 s is enough)
    if (--settingsPoll <= 0) { settingsPoll = 60; lowrey::UserSettings::poll(); }

    if (const int p = pendingProgram.exchange (-1); p >= 0) loadPreset (p);
    if (justLearned.exchange (false)) changedByHand();
    if (tailMoved.exchange (false)) updateHostDisplay (ChangeDetails().withTailChanged (true));

    const double now = yup::Time::getMillisecondCounterHiRes();
    if (anyLearnedMoved.exchange (false, std::memory_order_acquire))
        for (size_t i = 0; i < paramList.size(); ++i)
            if (learnedMoved[i].exchange (false, std::memory_order_relaxed))
            {
                auto& p = paramList[i];
                if (learnGestureUntil[i] == 0.0) p->beginChangeGesture();
                learnGestureUntil[i] = now + 300.0;
                p->setValueNotifyingHost (p->getValue());
            }
    for (size_t i = 0; i < paramList.size(); ++i)
        if (learnGestureUntil[i] != 0.0 && now >= learnGestureUntil[i])
        {
            learnGestureUntil[i] = 0.0;
            paramList[i]->endChangeGesture();
        }
}

void LowreyAudioProcessor::queueUiNote (int division, int key, bool isOn) noexcept
{
    uiNotes.push (division, key, isOn);   // when full, the audio thread releases the editor's notes
}

int LowreyAudioProcessor::splitNote() const
{
    return yup::jlimit (kSplitFirstMidi, kSplitLastMidi, kSplitFirstMidi + (int) std::lround (val (ap.splitNote)));
}

int LowreyAudioProcessor::midiChannel (int part) const
{
    return yup::jlimit (1, 16, 1 + (int) std::lround (val (ap.midiChannel[part])));
}

// The player's expression pedal (CC 11) is one pedal with two uses, as on the H25R (owner, 2026-12-31): with WOW on it plays the
// wah and the volume stays where it was. Back on the volume it waits until the foot passes that place, so nothing jumps.
// A player with a second pedal learns it for the wah, and CC 11 then stays with the volume. Audio thread.
void LowreyAudioProcessor::pedalMoved (float to) noexcept
{
    followWowSwitch();
    pedalAt = to;
    if (wowHasPedal && ! wowHasOwnControl()) { moveWowFoot (to); return; }
    // near is enough: many pedals never send the last few values at either end
    if (pickUpFrom != 0 && (to - ccExpression) * (float) pickUpFrom > 4.5f / 127.0f) return;
    pickUpFrom = 0;
    ccExpression = to;
}

void LowreyAudioProcessor::followWowSwitch() noexcept
{
    const bool now = on (ap.pedalWow);
    if (now == wowHasPedal) return;
    wowHasPedal = now;
    if (pedalAt < 0.0f) return;   // no pedal so far
    if (! now) pickUpFrom = pedalAt > ccExpression ? 1 : pedalAt < ccExpression ? -1 : 0;
    else if (! wowHasOwnControl()) moveWowFoot (pedalAt);
}

bool LowreyAudioProcessor::wowHasOwnControl() const noexcept
{
    for (auto& m : midiMap)
        if (const int v = m.load (std::memory_order_relaxed); v >= 0 && (v & 0xffff) == wowFootIndex) return true;
    return false;
}

void LowreyAudioProcessor::moveWowFoot (float to) noexcept
{
    if (ap.pedalWowFoot == nullptr || ap.pedalWowFoot->getValue() == to) return;
    ap.pedalWowFoot->setValue (to);
    learnedMoved[(size_t) wowFootIndex].store (true, std::memory_order_relaxed);
    anyLearnedMoved.store (true, std::memory_order_release);   // the message thread tells the host
}

void LowreyAudioProcessor::handleMidi (const yup::MidiMessage& m)
{
    const bool split = on (ap.midiLayout);
    const int ch = m.getChannel();

    // MIDI learn first: the next CC (not a channel mode message) or note on is taken by the
    // parameter waiting for it. Learned controls never reach the organ.
    {
        const bool isCc = m.isController() && m.getControllerNumber() < 120;
        const bool noteOn = m.isNoteOn(), noteOff = m.isNoteOff();
        if (ch >= 1 && ch <= 16 && (isCc || noteOn || noteOff))
        {
            const int key = midiKey (ch, ! isCc, isCc ? m.getControllerNumber() : m.getNoteNumber());
            const int value = isCc ? m.getControllerValue() : (noteOn ? 127 : 0);
            int learn = learnParam.load();
            if (learn >= 0 && (isCc || noteOn) && learnParam.compare_exchange_strong (learn, -1))
            {
                midiMap[(size_t) key] = learn | (isCc ? 0 : kToggleFlag); // a pad or a footswitch note toggles
                lastMidiValue[(size_t) key] = (yup::uint8) value;
                learnedKey = key;
                justLearned = true;
                return;
            }
            if (applyLearned (key, value, isCc, noteOn)) return;
        }
    }

    if (m.isNoteOnOrOff())
    {
        const int note = m.getNoteNumber();
        auto play = [&] (int division, int key)
        {
            if (m.isNoteOn()) engine.noteOn (division, key); else engine.noteOff (division, key);
        };
        if (split)
        {
            if (note < 36)               play (Engine::kPedal, note - 24);
            else if (note < splitNote()) play (Engine::kLower, note - kBaseMidi);
            else                         play (Engine::kUpper, note - kBaseMidi);
            return;
        }
        // divisions given the same channel play together, like a coupler
        if (ch == midiChannel (0)) play (Engine::kUpper, note - kBaseMidi);
        if (ch == midiChannel (1)) play (Engine::kLower, note - kBaseMidi);
        if (ch == midiChannel (2)) play (Engine::kPedal, note - 36);
    }
    else if (m.isController())
    {
        if (m.getControllerNumber() == 11) pedalMoved ((float) m.getControllerValue() / 127.0f);
        else if (m.getControllerNumber() == 64) ccGlide = m.getControllerValue() >= 64;
        else if (m.getControllerNumber() == 121) { ccExpression = 1.0f; pickUpFrom = 0; ccGlide = false; } // reset all controllers
        // All Sound Off is a panic button and stops the whole organ. All Notes Off is about its own channel: some keyboards
        // send it each time their last key goes up, and it cut what the other manual was holding.
        else if (m.getControllerNumber() == 120 || (m.getControllerNumber() == 123 && split)) engine.allNotesOff();
        else if (m.getControllerNumber() == 123)
        {
            const int divisions[] = { Engine::kUpper, Engine::kLower, Engine::kPedal };
            for (int part = 0; part < 3; ++part)
                if (ch == midiChannel (part)) engine.allNotesOff (divisions[part]);
        }
    }
    else if (m.isProgramChange())
    {
        pendingProgram = m.getProgramChangeNumber(); // the list lives on the message thread
    }
}

// How long the organ can go on after the last key is up. A DAW renders and freezes that much after the last note, and
// may stop a plugin that has had nothing to play for as long (Cubase and Nuendo do). The organ's own sustains, the
// percussions and the Leslie end within 4.1 s. What is slower are the Symphonizers, which fall by a time constant their
// levers set: the Freeman's strings (StringSymphonizer), the H25-4's strings and the choir (SymphonizersH25, ChoirD575),
// the synthesizer's release (SynthSymphonizer). Nine of them are 78 dB. Vst3Zoo's tail measures what is left.
int LowreyAudioProcessor::tailSeconds() const noexcept
{
    double seconds = 4.5;
    if (on (ap.symphOn))
    {
        auto falls = [&seconds] (double least, double most, const yup::AudioParameter* lever)
        { seconds = std::max (seconds, 9.0 * least * std::pow (most / least, (double) yup::jlimit (0.0f, 1.0f, val (lever)))); };

        const bool freeman = val (ap.stringsModel) < 0.5f;
        bool slower = false;   // the H25-4's strings, the choir
        for (auto* c : ap.choir) slower = slower || on (c);
        if (! freeman) for (auto* v : ap.h25Strings) slower = slower || on (v);
        if (slower) falls (0.05, 2.0, ap.strSustain);
        if (freeman && (on (ap.strLow) || on (ap.strHigh))) falls (0.05, 4.0, ap.strSustain);
        if (val (ap.synthF[22]) > 0.0f) falls (0.005, 5.0, ap.synthF[16]);
        if (on (ap.soloOn) && val (ap.soloF[15]) > 0.0f) falls (0.005, 5.0, ap.soloF[11]);
    }
    return (int) std::ceil (seconds);
}

void LowreyAudioProcessor::processBlock (yup::AudioProcessContext<float>& context)
{
    yup::ScopedNoDenormals noDenormals;
    auto& buffer = context.audio;
    const int numSamples = buffer.getNumSamples();
    const Turn turn (organBusy, 0);
    if (! turn.mine || mono.empty()) { buffer.clear(); return; } // being prepared, or not prepared yet
    if (resetAsked.exchange (false)) engine.allNotesOff();   // before this block's own notes

    if (const int tail = tailSeconds(); tailTold.exchange (tail) != tail) tailMoved = true;
    Settings s; buildSettings (s);
    // The repeats in time with the DAW: the period from its tempo, the phase from its
    // position. The lever's note value is the time from one strike to the next: the Marimba Repeat's two
    // pulse trains take turns, so each has twice that period; the plain repeat strikes every time.
    // The synthesizer's Repeat and Tremolo have note values of their own.
    double repeatPhase = -1.0, strikePhase = -1.0, synthRepeatPhase = -1.0, synthTremPhase = -1.0;
    if (on (ap.repeatSync))
    {
        double bpm = 120.0, position = 0.0;
        bool playing = false;
        if (context.playHead != nullptr)
            if (const auto pos = context.playHead->getPosition())
            {
                if (const auto b = pos->getBpm(); b && *b >= 20.0 && *b <= 999.0) bpm = *b;
                if (const auto ppq = pos->getPpqPosition(); ppq && pos->getIsPlaying()) { position = *ppq; playing = true; }
            }
        // where the DAW is in a period of that many quarter notes, 0..1; -1 when it is stopped
        auto phaseIn = [&] (double quarters)
        {
            if (! playing) return -1.0;
            const double q = std::fmod (position, quarters);
            return (q < 0.0 ? q + quarters : q) / quarters;
        };
        if (s.repeatOn)
        {
            const int note = yup::jlimit (0, kNumRepeatNotes - 1, (int) std::lround (val (ap.repeatNote)));
            const double busQuarters = 2.0 * kRepeatNoteQuarters[note];   // Pulse #1 to Pulse #1
            repeatPhase = phaseIn (busQuarters);
            if (playing) strikePhase = std::fmod (2.0 * repeatPhase, 1.0);
            s.repeatPeriod = busQuarters * 60.0 / bpm;
            s.strikePeriod = 0.5 * s.repeatPeriod;
            s.strikeSynced = playing;
        }
        if (const int note = synthRepeatNote (s.synth.repeat); note >= 0)
        {
            s.synth.repeatPeriod = kRepeatNoteQuarters[note] * 60.0 / bpm;
            synthRepeatPhase = phaseIn (kRepeatNoteQuarters[note]);
        }
        const double tremQuarters = kTremNoteQuarters[synthTremNote (s.synth.tremSpeed)];
        s.synth.tremPeriod = tremQuarters * 60.0 / bpm;
        synthTremPhase = phaseIn (tremQuarters);
    }
    engine.setSettings (s);
    if (repeatPhase >= 0.0) engine.syncRepeat (s.repeatTogether ? strikePhase : repeatPhase);
    if (strikePhase >= 0.0) engine.syncPercussion (strikePhase);
    engine.syncSynth (synthRepeatPhase, synthTremPhase);
    tube.setDriveDb (s.driveDb);
    tube.setOversampling (lowrey::UserSettings::ampOversamplingNow());
    tube.setPreampTube (preampTube.load());
    const int mode = leslieMode();
    const bool line = mode == kLeslieLine;
    leslie.setInternal (mode == kLeslieInternal);
    leslie.setSpeed (leslieSpeed());
    leslie.setSpeakerVoicing (leslieSpeaker.load());   // new coefficients only when it changed
    setLeslieFeeds();

    const int layout = on (ap.midiLayout) ? 1 : 0;
    if (layout != lastMidiLayout) { if (lastMidiLayout >= 0) engine.allNotesOff(); lastMidiLayout = layout; }
    // a new split point: a note held across it would get its note off on the other manual
    const int splitAt = splitNote();
    if (splitAt != lastSplitNote) { if (lastSplitNote >= 0 && layout == 1) engine.allNotesOff(); lastSplitNote = splitAt; }
    // and a division given another channel
    const int channels = midiChannel (0) | midiChannel (1) << 8 | midiChannel (2) << 16;
    if (channels != lastChannels) { if (lastChannels >= 0 && layout == 0) engine.allNotesOff(); lastChannels = channels; }

    // notes played on the computer keyboard in the editor
    uiNotes.drain ([this] (int division, int key) { engine.noteOn (division, key); },
                   [this] (int division, int key) { engine.noteOff (division, key); });

    auto applyControls = [&]
    {
        followWowSwitch();
        engine.setExpression (val (ap.expression) * ccExpression);
        engine.setWowPedal (val (ap.pedalWowFoot));
        engine.setGlideSwitch (on (ap.glide) || ccGlide);
        engine.setHarpSwitch (on (ap.harp));
    };
    applyControls();

    // The outputs: the main bus and, in Line mode, the Great's. Without a second bus from the host
    // (or one without buffers) Line plays both manuals on the main output, so nothing goes missing.
    static const yup::AudioBusBufferView<float> noBus;
    const bool haveBuses = ! context.outputs.empty();
    const auto& mainBus  = haveBuses ? context.outputs[0] : noBus;
    const auto& greatBus = context.outputs.size() > 1 ? context.outputs[1] : noBus;
    const auto& pedalBus = context.outputs.size() > 2 ? context.outputs[2] : noBus;
    const auto& symphBus = context.outputs.size() > 3 ? context.outputs[3] : noBus;
    // The standalone app has all the outputs too: it sends each one to the sound card outputs the
    // user picked, and adds together those sent to the same place (by default all on outputs 1 + 2,
    // the whole organ there; cmake/sso25_standalone_routing.inl). The Symphonizers' comes without buffers
    // until the user sends it somewhere, so that they go with their keyboards.
    const bool greatOut = greatBus.getWritePointer (0) != nullptr;
    const bool pedalOut = pedalBus.getWritePointer (0) != nullptr;
    const bool symphOut = symphBus.getWritePointer (0) != nullptr;

    // Render up to sample 'end' in pieces that fit the mono buffer (nothing is allocated here).
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        while (pos < end)
        {
            const int n = yup::jmin (end - pos, (int) mono.size());
            if (! line)
            {
                // the organ, with the tube stages at their places: the Leslie amplifier in mono, the
                // Main amplifier in monoR when it runs (stereo rockers, stereo chorus)
                // (the 14L-2S: the pedal apart, on an amplifier of its own, for the speakers that stand still)
                engine.setStillPedal (stillPedal.data(), leslie.pedalStandsStill());
                engine.render (mono.data(), n, tube, nullptr, nullptr, monoR.data());
                // the built-in rotating speaker (Leslie Int.) and the Main's stationary speakers; on
                // External the amplifiers pass through, Main left and Leslie right. The Ensemble's channels
                // play stationary speakers beside the Leslie (H25-4), or are added as they are on External
                const bool ens = engine.ensembleWrote();
                leslie.process (mono.data(), engine.mainAmpRunning() ? monoR.data() : nullptr, left.data(), right.data(), n,
                                ens ? ensL.data() : nullptr, ens ? ensR.data() : nullptr, engine.stillPedalWrote() ? stillPedal.data() : nullptr);
                if (haveBuses)
                {
                    writeBus (mainBus, pos, left.data(), right.data(), n);
                    writeBus (greatBus, pos, nullptr, nullptr, n);
                    writeBus (pedalBus, pos, nullptr, nullptr, n);
                    writeBus (symphBus, pos, nullptr, nullptr, n);
                }
                else
                    for (int c = 0; c < buffer.getNumChannels(); ++c)
                        buffer.copyFrom (c, pos, (c % 2) == 0 ? left.data() : right.data(), n);
            }
            else
            {
                // Line: the Swell in mono, the Great in lineGreat, the pedal in linePedal when its
                // output is there (else on the two manual lines); no Drive and no Leslie on a line
                // (with neither of the other outputs, everything is summed on the main one: the pedal
                // is then taken apart and added once, not at -3 dB on both manual lines, which
                // summed would make it 3 dB louder than outside Line)
                const bool pedalApart = pedalOut || ! greatOut;
                engine.render (mono.data(), n, tube, lineGreat.data(), pedalApart ? linePedal.data() : nullptr,
                               monoR.data(), lineGreatR.data(), symphOut ? lineSymph.data() : nullptr);
                // the pedal is mono until something of it goes through the Ensemble
                const bool ens = engine.ensembleWrote();
                if (pedalApart) std::copy_n (linePedal.begin(), n, linePedalR.begin());
                if (symphOut) std::copy_n (lineSymph.begin(), n, lineSymphR.begin());   // and so are the Symphonizers
                // the Ensemble in stereo, each keyboard's on its own line (owner, 2026-12-23)
                if (ens)
                    for (size_t i = 0; i < (size_t) n; ++i)
                    {
                        mono[i] += ensL[i];           monoR[i] += ensR[i];
                        lineGreat[i] += ensGreatL[i]; lineGreatR[i] += ensGreatR[i];
                        if (pedalApart) { linePedal[i] += ensPedalL[i]; linePedalR[i] += ensPedalR[i]; }
                        if (symphOut) { lineSymph[i] += ensSymphL[i]; lineSymphR[i] += ensSymphR[i]; }
                    }
                if (symphOut) writeBus (symphBus, pos, lineSymph.data(), lineSymphR.data(), n);
                else          writeBus (symphBus, pos, nullptr, nullptr, n);
                if (pedalOut) writeBus (pedalBus, pos, linePedal.data(), linePedalR.data(), n);
                else          writeBus (pedalBus, pos, nullptr, nullptr, n);
                if (greatOut) writeBus (greatBus, pos, lineGreat.data(), lineGreatR.data(), n);
                else
                {
                    writeBus (greatBus, pos, nullptr, nullptr, n);
                    for (int i = 0; i < n; ++i)
                    {
                        mono[(size_t) i] += lineGreat[(size_t) i] + (pedalOut ? 0.0f : linePedal[(size_t) i]);
                        monoR[(size_t) i] += lineGreatR[(size_t) i] + (pedalOut ? 0.0f : linePedalR[(size_t) i]);
                    }
                }
                if (haveBuses) writeBus (mainBus, pos, mono.data(), monoR.data(), n);
                else
                    for (int c = 0; c < buffer.getNumChannels(); ++c)
                        buffer.copyFrom (c, pos, (c % 2) == 0 ? mono.data() : monoR.data(), n);
            }
            pos += n;
        }
    };

    for (const auto meta : context.midi)
    {
        // The organ knows only the channel messages, and their data bytes go up to 127: the Audio Unit wrapper
        // passes on whatever the host sends, and a larger one would point outside the table of learned
        // controls. A SysEx is not even made into a message, which would take memory while the organ plays.
        if (meta.numBytes > 3 || (meta.numBytes > 1 && meta.data[1] > 127) || (meta.numBytes > 2 && meta.data[2] > 127)) continue;
        renderTo (yup::jlimit (0, numSamples, meta.samplePosition));
        handleMidi (meta.getMessage());
        applyControls();
    }
    renderTo (numSamples);
    choirVowelNow.store (engine.choirVowel(), std::memory_order_relaxed);

    // VU meters: keep the highest peak until the editor takes it (it may miss one block when the
    // two meet, harmless for a meter)
    float pu = 0.0f, pl = 0.0f;
    engine.takeMeterPeaks (pu, pl);
    if (pu > meterUpper.load (std::memory_order_relaxed)) meterUpper.store (pu, std::memory_order_relaxed);
    if (pl > meterLower.load (std::memory_order_relaxed)) meterLower.store (pl, std::memory_order_relaxed);
}

// Bypassed by the host: silent, but the organ keeps following the MIDI, so a key released while
// bypassed does not sound again (held) when the bypass is switched off. An instrument has no input
// to pass through, and the host's output buffer may hold anything, so it is cleared.
void LowreyAudioProcessor::processBlockBypassed (yup::AudioProcessContext<float>& context)
{
    processBlock (context);
    // every bus the host gave buffers to (an inactive one may have none)
    for (auto& bus : context.outputs)
        for (int c = 0; c < bus.getNumChannels(); ++c)
            if (auto* d = bus.getWritePointer (c)) std::memset (d, 0, sizeof (float) * (size_t) context.audio.getNumSamples());
    if (context.outputs.empty()) context.audio.clear();
}

// ------------------------------------------------------------------------- presets

// What a preset does with a parameter. Every one is kept, so a new control is in the presets from the
// day it is declared; only the exceptions are written down.
LowreyAudioProcessor::InPreset LowreyAudioProcessor::inPreset (const yup::String& id)
{
    // played, or the player's own room, tuning and keyboards: a preset never touches them. The keyboard split
    // was in the presets saved from 2026-12-08 to 25: one saved with it on divided the keyboard again each time
    // it was loaded, after the player had switched the split off. What those hold of it is skipped.
    for (auto* no : { kParamGlide, kParamHarp, kParamExpression, kParamPedalWowFoot, kParamMaster, kParamTune, kParamClean, kParamMidiLayout, kParamSplitNote })
        if (id == no) return InPreset::no;
    for (auto* channel : kParamMidiChannels)
        if (id == channel) return InPreset::no;
    // held by the presets saved since they are, left as they stand by an older one
    if (id == kParamDrive) return InPreset::asIs;
    return InPreset::yes;
}

// The organ's choices that are not parameters. Presets and projects hold them by name, as their numbers
// change when a tube or speaker is added or taken out; one saved without a choice gets whenMissing.
const std::array<LowreyAudioProcessor::Choice, 4>& LowreyAudioProcessor::choices()
{
    using lowrey::tube::TubeAmp;
    using Me = LowreyAudioProcessor;
    static const std::array<Choice, 4> all { {
        { kPresetPreampTube, &TubeAmp::preampTubeName, [] (const yup::String& n) { return TubeAmp::preampTubeIndex (n.toRawUTF8()); },   // removed: the closest
          &Me::getPreampTube, &Me::setPreampTube, 0 },
        { kPresetSpeaker, &Me::speakerName, [] (const yup::String& n) { return speakerIndex (n); },
          &Me::getLeslieSpeaker, &Me::setLeslieSpeaker, kSpeakerWhenMissing },   // saved before 0.8.4: Jensen legacy
        { kPresetKeying, &Me::keyingName, [] (const yup::String& n) { return keyingIndex (n); },
          &Me::getKeying, &Me::setKeying, 0 },
        { kPresetGenerator, &Me::generatorName, [] (const yup::String& n) { return generatorIndex (n); },
          &Me::getGenerator, &Me::setGenerator, 0 },
    } };
    return all;
}

const LowreyAudioProcessor::Choice* LowreyAudioProcessor::choice (const yup::String& key)
{
    for (auto& c : choices()) if (key == c.key) return &c;
    return nullptr;
}

LowreyAudioProcessor::Registration LowreyAudioProcessor::captureRegistration() const
{
    Registration r;
    for (size_t i = 0; i < paramList.size(); ++i)
        if (paramRole[i] != InPreset::no) r[paramList[i]->getID()] = paramList[i]->getValue();
    for (auto& c : choices()) r[c.key] = (float) (this->*c.get)();
    return r;
}

// Message thread. The tubes change on the audio thread with a 10 ms crossfade (TubeAmp), as from
// the menu, so a preset with other tubes does not click.
void LowreyAudioProcessor::applyRegistration (const Registration& values)
{
    for (size_t i = 0; i < paramList.size(); ++i)
        if (const auto& p = paramList[i]; paramRole[i] == InPreset::yes && p->getID() != kParamSymphOn)   // the Symphonizers' switch: below
        {
            const auto it = values.find (p->getID());
            setPlain (p->getID(), it != values.end() ? it->second : p->getDefaultValue());
        }
    for (auto& c : choices())
    {
        const auto it = values.find (c.key);
        (this->*c.set) (it != values.end() ? (int) std::lround (it->second) : c.whenMissing);
    }
    // Drive (owner, 2026-12-19): held by the presets saved since then, by every factory preset and by
    // Init; a user preset saved before it leaves the Drive as it is
    if (const auto it = values.find (kParamDrive); it != values.end()) setPlain (kParamDrive, it->second);
    auto held = [&values] (const char* id) { return values.find (id) != values.end(); };
    migrateOldTabs (held);
    // The Symphonizers' switch (owner, 2026-12-23 and 24): a preset that plays one of them turns it on, unless it was
    // saved with it off. Any other one leaves the plate as the player's hand left it: there the switch changes no sound.
    const auto sw = values.find (kParamSymphOn);
    setPlain (kParamSymphOn, (usesSymphonizers() ? sw == values.end() || sw->second >= 0.5f : symphByHand.load()) ? 1.0f : 0.0f);
}

// A voice of the Symphonizer section is lit: the strings of the model that plays, the Choir, or the
// synthesizer with its volume up, or its CANCEL, which silences the Swell's tabs under the Wow Wow too.
// Without one the section's switch changes no sound.
bool LowreyAudioProcessor::usesSymphonizers() const
{
    auto lit = [this] (const char* id) { return on (param (id)); };
    if (getPlain (kParamStringsModel) >= 0.5f) { for (auto* id : kParamH25StringIds) if (lit (id)) return true; }
    else if (lit (kParamStringLow) || lit (kParamStringHigh)) return true;
    for (auto* id : kParamChoirIds) if (lit (id)) return true;
    if ((lit (kParamSoloOn) && getPlain ("solo_volume") > 0.0f) || (lit (kParamStringsBass) && getPlain (kParamStringsPedalVolume) > 0.0f)) return true;
    return getPlain ("synth_volume") > 0.0f
        || (lit (kParamWowOn) && lit (kParamSynthCancel) && getPlain (kParamSynthManual) == 1.0f);
}

// What a preset or a project saved by an older version holds of the tabs that are gone, turned into the
// ones that took their place. held tells whether it holds a parameter.
void LowreyAudioProcessor::migrateOldTabs (const std::function<bool (const char*)>& held)
{
    if (! held (kParamStringLow)) migrateLegacyStrings();
    migrateStringsModel (held (kParamStringsModel));
    if (! held (kParamSynthMode)) migrateLegacyBrass();
    // one volume for the strings of both manuals before 2027-01-02
    if (! held (kParamStringVolumeLower)) setPlain (kParamStringVolumeLower, getPlain (kParamStringVolume));
}

// The strings got their own model on 2026-12-22; before, the H25-4 and D575 models brought their Symphonic
// Strings and the GAK25H model the Freeman. A preset or project saved before keeps the strings it had.
void LowreyAudioProcessor::migrateStringsModel (bool held)
{
    if (held) return;
    setPlain (kParamStringsModel, getPlain (kParamSymphModel) >= 0.5f ? 1.0f : 0.0f);
}

// The String Symphonizer had three voice buttons before 2026-12-22: Viola and Violin on the lower manual,
// Viola on the upper. A preset or project that holds them gets the Freeman's one keyboard instead: the
// lower one when only lower voices were lit or the Cancel Lower was on (the strings were there to replace
// the lower organ), else the upper one; LOW for a Viola, HIGH for the Violin. The old buttons are then
// cleared. Only for a preset or project saved before the one keyboard: a newer one can hold an old button
// too (an old automation lane still moves it), and its own strings must open as they were saved.
void LowreyAudioProcessor::migrateLegacyStrings()
{
    bool v[3];
    for (int i = 0; i < 3; ++i) v[i] = on (param (kParamStringVoiceIds[i]));
    if (! (v[0] || v[1] || v[2])) return;
    const bool lower = (v[0] || v[1]) && (! v[2] || on (param (kParamStringCancel)));
    setPlain (kParamStringManual, lower ? 0.0f : 1.0f);
    setPlain (kParamStringLow, v[0] || v[2] ? 1.0f : 0.0f);
    setPlain (kParamStringHigh, v[1] ? 1.0f : 0.0f);
    for (auto* id : kParamStringVoiceIds) setPlain (id, 0.0f);
}

// The Orchestral Symphonizers in the synthesizer (owner, 2026-12-22): one preset as a set of faders.
// ESTIMATES, from the manuals' descriptions of each preset (source, footage, keying) and by ear.
namespace
{
struct OrchPatch
{
    const char* name;
    int wave;               // 0 square, 1 saw, 2 pulse
    float f16, f8, f4, pw;
    double cutoffHz;        // at C5, with the patch's key tracking
    float res, kbd, env, fa, fd, fs;
    float aa, ad, as, ar;
    int ftype;              // 0 low, 1 band, 2 high
    float tremDepth, vibDepth, ens;
    bool perc, vibOk;       // percussive (Repeat applies), vibrato allowed (the D575 holds it off for some)
};
//                                   name              w   16    8    4   pw    Hz     res  kbd  env   fa   fd   fs    aa    ad   as   ar  ft trem  vib  ens  perc  vib
constexpr OrchPatch kH25Patches[17] = {
    { "Off",               1, 0.f, 1.f, 0.f, .5f,  2000., .2f, .5f, .3f, .1f, .4f, .5f,  .05f, .4f, .8f, .3f, 0, 0.f, 0.f, 0.f, false, true },
    { "Grand Piano",       1, 0.f, 1.f, 0.f, .5f,  2500., .1f, .6f, .3f, .0f, .5f, .2f,  .0f, .65f, .0f, .35f, 0, 0.f, 0.f, .3f, true, false },
    { "Honky Tonk",        1, 0.f, 1.f, 0.f, .5f,  2800., .1f, .6f, .3f, .0f, .5f, .2f,  .0f, .6f, .0f, .35f, 0, 0.f, 0.f, .7f, true, false },
    { "Harpsichord",       2, 0.f, 1.f, 0.f, .3f,  4500., .1f, .5f, .2f, .0f, .4f, .3f,  .0f, .5f, .0f, .2f, 0, 0.f, 0.f, .3f, true, false },
    { "Clavecin",          2, 0.f, 1.f, 0.f, .2f,  3500., .2f, .5f, .2f, .0f, .35f, .2f, .0f, .45f, .0f, .2f, 0, 0.f, 0.f, .3f, true, false },
    { "Classic Guitar",    1, 0.f, 1.f, 0.f, .5f,  1500., .1f, .6f, .3f, .0f, .45f, .2f, .0f, .6f, .0f, .3f, 0, 0.f, 0.f, .4f, true, false },
    { "Electric Guitar",   0, 0.f, 1.f, 0.f, .5f,  1800., .3f, .5f, .3f, .0f, .5f, .3f,  .0f, .7f, .2f, .3f, 0, 0.f, 0.f, .3f, true, false },
    { "French Horn",       1, 0.f, 1.f, 0.f, .5f,   700., .1f, .4f, .2f, .3f, .5f, .6f,  .3f, .4f, .9f, .3f, 0, .2f, 0.f, .5f, false, true },
    { "Trombone",          1, 0.f, 1.f, 0.f, .5f,  1000., .2f, .3f, .35f, .25f, .5f, .5f, .2f, .4f, 1.f, .25f, 0, .25f, 0.f, 0.f, false, true },
    { "Post Horn",         2, 0.f, 1.f, 0.f, .7f,  3000., .2f, .3f, .3f, .15f, .4f, .6f, .12f, .4f, 1.f, .25f, 0, .25f, 0.f, 0.f, false, true },
    { "Trumpet",           1, 0.f, 1.f, 0.f, .5f,  1600., .2f, .3f, .4f, .15f, .4f, .5f, .15f, .4f, 1.f, .25f, 0, .25f, 0.f, 0.f, false, true },
    { "Trumpet Mute",      1, 0.f, 1.f, 0.f, .5f,  1200., .5f, .3f, .2f, .15f, .4f, .5f, .15f, .4f, 1.f, .25f, 1, .25f, 0.f, 0.f, false, true },
    { "Saxophone",         2, 0.f, 1.f, 0.f, .75f, 1400., .3f, .3f, .3f, .3f, .5f, .5f,  .2f, .4f, .9f, .3f, 0, .2f, .3f, 0.f, false, true },
    { "Krumet Horn",       0, 0.f, 1.f, 0.f, .5f,  5000., .1f, .3f, .1f, .1f, .4f, .8f,  .12f, .4f, 1.f, .25f, 0, .25f, 0.f, 0.f, false, true },
    { "Oboe",              2, 0.f, 1.f, 0.f, .3f,  2000., .35f, .3f, .2f, .2f, .4f, .6f, .15f, .4f, .95f, .25f, 1, .2f, .2f, 0.f, false, true },
    { "Mandolin",          1, 0.f, 1.f, 0.f, .5f,  2500., .1f, .5f, .3f, .0f, .4f, .2f,  .0f, .4f, .0f, .25f, 0, 0.f, 0.f, .2f, true, false },
    { "Banjo",             2, 0.f, 1.f, 0.f, .3f,  3500., .2f, .5f, .3f, .0f, .35f, .2f, .0f, .35f, .0f, .2f, 0, 0.f, 0.f, 0.f, true, false },
};
constexpr OrchPatch kD575Patches[20] = {
    { "Off",               1, 0.f, 1.f, 0.f, .5f,  2000., .2f, .5f, .3f, .1f, .4f, .5f,  .05f, .4f, .8f, .3f, 0, 0.f, 0.f, 0.f, false, true },
    { "Hawaiian Guitar",   1, 0.f, 1.f, 0.f, .5f,  1800., .2f, .5f, .2f, .0f, .5f, .4f,  .0f, .7f, .3f, .4f, 0, 0.f, .5f, 0.f, true, true },
    { "Harpsichord",       1, 1.f, 0.f, 0.f, .5f,  4500., .1f, .5f, .2f, .0f, .4f, .3f,  .0f, .5f, .0f, .2f, 0, 0.f, 0.f, 0.f, true, false },
    { "Piano",             1, 1.f, 0.f, 0.f, .5f,  2500., .1f, .6f, .3f, .0f, .5f, .2f,  .0f, .65f, .0f, .35f, 0, 0.f, 0.f, 0.f, true, false },
    { "Clavecin",          2, 1.f, 0.f, 0.f, .25f, 3500., .2f, .5f, .2f, .0f, .35f, .2f, .0f, .45f, .0f, .2f, 0, 0.f, 0.f, 0.f, true, false },
    { "Banjo",             1, 1.f, 0.f, 0.f, .5f,  3500., .2f, .5f, .3f, .0f, .35f, .2f, .0f, .35f, .0f, .2f, 0, 0.f, 0.f, 0.f, true, false },
    { "Xylophone/Bells",   0, 0.f, 0.f, 1.f, .5f,  1300., .0f, 1.f, .0f, .0f, .4f, .0f,  .0f, .4f, .0f, .3f, 0, 0.f, 0.f, 0.f, true, false },
    { "Guitar",            2, 1.f, 0.f, 0.f, .4f,  1500., .35f, .5f, .4f, .0f, .45f, .2f, .0f, .6f, .1f, .3f, 0, 0.f, 0.f, 0.f, true, true },
    { "Mandolin",          1, 0.f, 1.f, 0.f, .5f,  2500., .1f, .5f, .3f, .0f, .4f, .2f,  .0f, .4f, .0f, .25f, 0, 0.f, 0.f, 0.f, true, true },
    { "Harmonic 2 2/3",    0, 0.f, 0.f, 1.f, .5f,  1300., .0f, 1.f, .0f, .0f, .4f, .0f,  .0f, .55f, .0f, .35f, 0, 0.f, 0.f, 0.f, true, true },
    { "Harmonic 4",        0, 0.f, 0.f, 1.f, .5f,  1300., .0f, 1.f, .0f, .0f, .4f, .0f,  .0f, .55f, .0f, .35f, 0, 0.f, 0.f, 0.f, true, true },
    { "Vibes/Marimba",     0, .6f, 0.f, 1.f, .5f,  1300., .0f, 1.f, .0f, .0f, .4f, .0f,  .0f, .6f, .0f, .45f, 0, .4f, 0.f, 0.f, true, true },
    { "Trombone",          2, 1.f, 0.f, 0.f, .6f,   900., .35f, .2f, .45f, .25f, .5f, .4f, .2f, .4f, 1.f, .25f, 0, .2f, 0.f, 0.f, false, true },
    { "Post Horn",         2, 1.f, 0.f, 0.f, .7f,  3000., .2f, .3f, .3f, .15f, .4f, .6f, .12f, .4f, 1.f, .25f, 0, .2f, 0.f, 0.f, false, true },
    { "Trumpet",           2, 1.f, 0.f, 0.f, .6f,  1400., .35f, .2f, .5f, .15f, .45f, .4f, .15f, .4f, 1.f, .25f, 0, .2f, 0.f, 0.f, false, true },
    { "Clarinet",          0, 1.f, 0.f, 0.f, .5f,  2000., .1f, .3f, .1f, .1f, .4f, .8f,  .1f, .4f, 1.f, .25f, 0, 0.f, 0.f, 0.f, false, true },
    { "Wow",               2, 1.f, 0.f, 0.f, .6f,   500., .55f, .2f, .7f, .35f, .55f, .1f, .1f, .4f, 1.f, .3f, 0, 0.f, 0.f, 0.f, false, true },
    { "Bassoon",           2, 1.f, 0.f, 0.f, .7f,   900., .3f, .3f, .2f, .2f, .4f, .6f,  .15f, .4f, 1.f, .25f, 1, 0.f, 0.f, 0.f, false, true },
    { "Accordion",         0, 1.f, .7f, 0.f, .5f,  3000., .1f, .3f, .0f, .1f, .4f, .8f,  .35f, .4f, 1.f, .25f, 0, 0.f, 0.f, 0.f, false, true },
    { "French Accordion",  0, 0.f, 1.f, 0.f, .5f,  3500., .1f, .3f, .0f, .1f, .4f, .8f,  .35f, .4f, 1.f, .25f, 0, 0.f, 0.f, .5f, false, true },
};
} // namespace

// The GAK25H Brass Symphonizer (with its Wow Wow), the D575 Solo Symphonizer and Double Bass, and the H25-4 and
// D575 Orchestral Symphonizers gave their place to the synthesizer on 2026-12-22 (owner). A preset or project
// that holds one of them gets the synthesizer set as near that sound as its faders go (ESTIMATES, by ear and
// from the manuals: the GAK voicing nets' corners Flugel ~530 Hz peak, Cornet ~1.6 kHz, Krumet flat, Post
// 3.4 kHz; the Orchestral tables above), and the old controls are cleared. Only for one saved before the
// synthesizer: a newer one can hold an old control too (an old automation lane still moves it), and the
// synthesizer must open with the faders it was saved with. Only the
// model that was playing counts: the GAK25H's brass (Symphonizer model 0), the H25-4's Orchestral (1), the
// D575's Orchestral, Solo and Double Bass (2).
void LowreyAudioProcessor::migrateLegacyBrass()
{
    const int model = yup::jlimit (0, 2, (int) std::lround (getPlain (kParamSymphModel)));
    unsigned brass = 0;
    for (int i = 0; i < 4; ++i) if (on (param (kParamBrassVoiceIds[i]))) brass |= 1u << i;
    const bool wow = model == 0 && on (param (kParamWowOn));
    const int h25 = model == 1 ? yup::jlimit (0, 16, (int) std::lround (getPlain (kParamOrchPreset))) : 0;
    const int d575 = model == 2 ? yup::jlimit (0, 19, (int) std::lround (getPlain (kParamD575Orch))) : 0;
    const int solo = model == 2 ? yup::jlimit (0, 9, (int) std::lround (getPlain (kParamD575Solo))) : 0;
    const bool bass = model == 2 && on (param (kParamD575DoubleBass));
    if (model != 0) brass = 0;
    const bool cancel = on (param (kParamBrassCancel));
    auto clearOld = [this]
    {
        for (auto* id : kParamBrassVoiceIds) setPlain (id, 0.0f);
        for (auto* id : { kParamBrassCancel, kParamOrchPreset, kParamOrchToLower, kParamD575Orch,
                          kParamD575Repeat, kParamD575OrchChorus, kParamD575Solo, kParamD575DoubleBass }) setPlain (id, 0.0f);
    };
    // the Wow Wow is a voice of its own again (owner, 2026-12-24) and stays as it was saved: it sounded with no
    // preset lit too, and only with the GAK25H's model
    if (! wow) { setPlain (kParamWowOn, 0.0f); setPlain (kParamWowFull, 0.0f); }
    if (wow && brass == 0) { setPlain (kParamSynthCancel, cancel ? 1.0f : 0.0f); setPlain (kParamSynthManual, 1.0f); }
    if (brass == 0 && h25 == 0 && d575 == 0 && solo == 0 && ! bass) { clearOld(); return; }
    auto set = [this] (const char* id, float v) { setPlain (id, v); };
    // the corner (Hz at C5) to the Cutoff fader: 40 Hz * 2^(8.6 x)
    auto cut = [] (double hz) { return (float) std::clamp (std::log2 (hz / 40.0) / 8.6, 0.0, 1.0); };
    for (auto& f : kSynthFaders) set (f.id, f.def);
    for (auto& f : kSynthMixFaders) set (f.id, f.def);
    set ("synth_kbd", 0.3f);
    set (kParamSynthCancel, cancel ? 1.0f : 0.0f);
    if (h25 != 0 || d575 != 0)
    {
        const auto& q = h25 != 0 ? kH25Patches[h25] : kD575Patches[d575];
        set (kParamSynthWave, (float) q.wave);
        float f16 = q.f16, f8 = q.f8;
        if (h25 != 0)
        {
            const int oct = yup::jlimit (0, 2, (int) std::lround (getPlain (kParamOrchOctave)));   // 0 8', 1 16', 2 both
            f16 = oct >= 1 ? 1.0f : 0.0f; f8 = oct != 1 ? 1.0f : 0.0f;
        }
        set ("synth_16", f16); set ("synth_8", f8); set ("synth_4", q.f4); set ("synth_pw", q.pw);
        set ("synth_cutoff", cut (q.cutoffHz)); set ("synth_res", q.res); set ("synth_kbd", q.kbd); set ("synth_env", q.env);
        set ("synth_fa", q.fa); set ("synth_fd", q.fd); set ("synth_fs", q.fs); set ("synth_fr", 0.3f);
        set ("synth_aa", q.aa); set ("synth_ad", q.ad); set ("synth_as", q.as); set ("synth_ar", q.ar);
        set (kParamSynthFilter, (float) q.ftype);
        set ("synth_trem_depth", q.tremDepth);
        float ens = q.ens, vib = q.vibDepth, repeat = 0.0f;
        if (d575 != 0)
        {
            // the D575's Sustain lengthens the percussion; its Vibrato (delayed) where the preset takes it;
            // Orch. Chorus into the three channel chorus; Repeat on the percussive presets
            if (q.perc) { set ("synth_ad", q.ad + 0.3f * (getPlain (kParamD575Sustain) - 0.5f)); set ("synth_ar", q.ar + 0.3f * (getPlain (kParamD575Sustain) - 0.5f)); }
            if (q.vibOk) vib = std::max (vib, 0.6f * getPlain (kParamD575Vibrato));
            if (on (param (kParamD575OrchChorus))) ens = std::max (ens, 0.5f);
            if (q.perc && on (param (kParamD575Repeat))) repeat = 0.5f;
        }
        else if (q.perc && (h25 == 15 || h25 == 16) && on (param (kParamMarimbaRepeat))) repeat = 0.5f;   // the H25's Repeat on Mandolin, Banjo
        set ("synth_vib_depth", vib); set ("synth_vib_delay", 0.3f);
        set ("synth_ensemble", ens); set ("synth_repeat", repeat);
        set ("synth_volume", getPlain (kParamBrassVolume));
        set (kParamSynthMode, 0.0f);
        set (kParamSynthManual, h25 != 0 && on (param (kParamOrchToLower)) ? 0.0f : 1.0f);
    }
    else if (brass != 0)
    {
        // the same networks, in the strip's mixer, without its own filter; the flat Krumet pulled the GAK's
        // common line down by 13 dB, so the others stood that much lower beside it
        set ("synth_mix_filter", 0.0f);
        for (int i = 0; i < 4; ++i)
            set (kSynthMixFaders[i + 1].id, (brass & (1u << i)) == 0 ? 0.0f : (brass & 4u) != 0 && i != 2 ? 0.47f : 1.0f);
        set (kParamSynthWave, 0.0f);   // the GAK's divider squares
        set ("synth_aa", 0.1f); set ("synth_ad", 0.5f); set ("synth_as", 1.0f); set ("synth_ar", 0.25f);
        set ("synth_trem_speed", getPlain (kParamBrassSpeed));
        set ("synth_trem_depth", 0.5f * getPlain (kParamBrassDepth));
        set ("synth_volume", getPlain (kParamBrassVolume));
        set (kParamSynthMode, 0.0f); set (kParamSynthManual, 1.0f);
    }
    else if (solo != 0)
    {
        // the D575 Solo: 1 Jazz Guitar, 2 Piano, 3 Vibes, 4 Sax, 5 Oboe, 6 Jazz Flute, 7 Clarinet, 8 Trombone, 9 Trumpet
        const bool perc = solo <= 3, reed = solo == 4 || solo == 5 || solo >= 8;
        set (kParamSynthWave, solo == 2 ? 1.0f : 2.0f);
        set ("synth_pw", solo == 7 ? 1.0f : solo == 1 ? 0.6f : 0.85f);
        set ("synth_16", solo == 6 ? 0.0f : 1.0f); set ("synth_8", solo == 6 ? 1.0f : 0.0f);
        set ("synth_cutoff", cut (solo == 6 ? 3000.0 : reed ? 1800.0 : 1200.0));
        set ("synth_res", 0.3f); set ("synth_env", reed ? 0.4f : 0.2f);
        set ("synth_fa", reed ? 0.35f : 0.05f); set ("synth_fd", 0.5f); set ("synth_fs", 0.3f);
        set ("synth_aa", perc ? 0.0f : 0.15f); set ("synth_ad", perc ? 0.55f : 0.4f); set ("synth_as", perc ? 0.0f : 0.9f);
        set ("synth_ar", perc ? 0.45f : 0.25f);
        set ("synth_trem_speed", getPlain (kParamD575SoloTremSpeed));
        set ("synth_vib_delay", 0.15f); set ("synth_vib_depth", solo == 2 ? 0.0f : 0.6f * getPlain (kParamD575SoloTremDepth));
        set ("synth_volume", getPlain (kParamD575SoloVolume));
        set (kParamSynthMode, 1.0f); set (kParamSynthManual, 1.0f);
    }
    else
    {
        // the D575's Double Bass: the pedal's 16' as a sawtooth through a gentle low-pass, into the chorus
        set (kParamSynthWave, 1.0f);
        set ("synth_16", 1.0f); set ("synth_8", 0.0f);
        set ("synth_cutoff", cut (900.0)); set ("synth_kbd", 0.0f); set ("synth_res", 0.0f); set ("synth_env", 0.0f);
        set ("synth_aa", 0.08f); set ("synth_ad", 0.4f); set ("synth_as", 1.0f); set ("synth_ar", 0.45f);
        set ("synth_ensemble", 1.0f);
        set ("synth_volume", getPlain (kParamStringVolume));
        set (kParamSynthMode, 0.0f); set (kParamSynthManual, 2.0f);
    }
    clearOld();
}

void LowreyAudioProcessor::setCurrent (const yup::String& name, int factoryIndex, const yup::File& file, bool holdsDrive)
{
    current.name = name;
    current.factory = factoryIndex;
    current.file = file;
    current.values = captureRegistration();
    if (! holdsDrive) current.values.erase (kParamDrive);   // an older user preset: the Drive stayed as it was
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool LowreyAudioProcessor::isPresetModified() const
{
    const auto now = captureRegistration();
    for (auto& [id, v] : now)
    {
        // a tab the preset does not hold (saved before it existed) loads at its default, the tubes
        // at the organ's own; the Drive stays as it was, so it is not a change
        const auto it = current.values.find (id);
        const auto* p = param (id);
        // opening or closing the Symphonizers' plate with nothing lit there changes no sound; a preset
        // from before the switch opened with it as its voices needed
        if (id == kParamSymphOn && (it == current.values.end() || ! usesSymphonizers())) continue;
        // the strings' model, missing from a preset saved before it: the one the Symphonizer model brought
        if (it == current.values.end() && id == kParamStringsModel)
        {
            const auto sm = current.values.find (kParamSymphModel);
            if (std::abs ((sm != current.values.end() && sm->second >= 0.5f ? 1.0f : 0.0f) - v) > 1.0e-4f) return true;
            continue;
        }
        const float was = it != current.values.end() ? it->second
                        : p == nullptr ? (float) choice (id)->whenMissing
                        : inPreset (id) == InPreset::asIs ? v : p->getDefaultValue();
        if (std::abs (was - v) > 1.0e-4f) return true;
    }
    return false;
}

yup::File LowreyAudioProcessor::getUserPresetFolder() const
{
    // the same folder as the JUCE version, so both see the same user presets
    return yup::File::getSpecialLocation (yup::File::userDocumentsDirectory).getChildFile ("Lowrey Festival").getChildFile ("Presets");
}

void LowreyAudioProcessor::refreshPresetList()
{
    fillPresetList();
    makeMenuOrder();
}

void LowreyAudioProcessor::fillPresetList()
{
    presetList.clear();
    for (int i = 0; i < kNumFactoryPresets; ++i)
        presetList.push_back ({ factory[(size_t) i].name, i, {}, factory[(size_t) i].folder, factory[(size_t) i].listed });

    const auto folder = getUserPresetFolder();
    if (! folder.isDirectory()) return;
    std::vector<PresetEntry> user;
    for (const auto& e : yup::RangedDirectoryIterator (folder, true, "*.fxp", yup::File::findFiles,
                                                       yup::File::FollowSymlinks::noCycles)) // a linked folder counts, once
    {
        const auto f = e.getFile();
        const auto rel = f.getParentDirectory() == folder ? yup::String() : f.getParentDirectory().getRelativePathFrom (folder);
        user.push_back ({ f.getFileNameWithoutExtension(), -1, f, rel.replaceCharacter ('\\', '/') });
    }
    std::sort (user.begin(), user.end(), [] (const PresetEntry& a, const PresetEntry& b)
    {
        if (a.folder.isEmpty() != b.folder.isEmpty()) return a.folder.isEmpty();
        const int c = a.folder.compareIgnoreCase (b.folder);
        return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0;
    });
    presetList.insert (presetList.end(), user.begin(), user.end());
}

// BROWSE shows the factory presets without a folder first (Lucy in the Sky, the last of them, right
// after the first 8), then one submenu per folder in the order the folders first appear; the user
// presets after them, already sorted that way (no folder first, then by folder). The arrows follow
// this order, so Lucy in the Sky comes after Hymn, not after the last book (owner, 2026-12-10).
void LowreyAudioProcessor::makeMenuOrder()
{
    menuOrder.clear();
    const int n = (int) presetList.size();
    auto listed = [this] (int i) { return presetList[(size_t) i].factory >= 0 && presetList[(size_t) i].listed; };
    for (int i = 0; i < n; ++i)
        if (listed (i) && presetList[(size_t) i].folder.isEmpty()) menuOrder.push_back (i);
    yup::StringArray folders;
    for (int i = 0; i < n; ++i)
        if (listed (i) && presetList[(size_t) i].folder.isNotEmpty()) folders.addIfNotAlreadyThere (presetList[(size_t) i].folder);
    for (auto& f : folders)
        for (int i = 0; i < n; ++i)
            if (listed (i) && presetList[(size_t) i].folder == f) menuOrder.push_back (i);
    for (int i = 0; i < n; ++i)
        if (presetList[(size_t) i].factory < 0) menuOrder.push_back (i);
}

int LowreyAudioProcessor::getMenuPosition() const
{
    const int i = getPresetIndex();
    const auto it = std::find (menuOrder.begin(), menuOrder.end(), i);
    return i >= 0 && it != menuOrder.end() ? (int) (it - menuOrder.begin()) : -1;
}

int LowreyAudioProcessor::getPresetIndex() const
{
    for (int i = 0; i < (int) presetList.size(); ++i)
    {
        const auto& e = presetList[(size_t) i];
        if (e.factory >= 0 ? e.factory == current.factory : (current.file != yup::File() && e.file == current.file)) return i;
    }
    return -1;
}

// Init (owner, 2026-12-03): every Swell flute but the 4', with Tone Color on together with the
// Quint; Melodia 8' and Flute 4' on the Great; the volume tabs on Full / Solo and Brilliance Full.
const LowreyAudioProcessor::Registration& LowreyAudioProcessor::initRegistration()
{
    static const Registration r {
        { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_piccolo2", 1 }, { "sw_quint513", 1 }, { "sw_tonecolor", 1 },
        { "gr_melodia8", 1 }, { "gr_flute4", 1 },
        { "swell_vol_full", 1 }, { "great_vol_full", 1 }, { "organ_vol_solo", 1 }, { "brilliance_full", 1 },
        { kPresetSpeaker, (float) kDefaultSpeaker },   // Jensen ideal (owner, 2026-12-12)
        { kParamDrive, 0 },                            // the amp as it is
    };
    return r;
}

void LowreyAudioProcessor::initPreset()
{
    applyRegistration (initRegistration());
    setCurrent ("Init", -1, {});
}

bool LowreyAudioProcessor::loadPreset (int listIndex)
{
    if (! yup::isPositiveAndBelow (listIndex, (int) presetList.size())) return false;
    const auto e = presetList[(size_t) listIndex];
    if (e.factory >= 0)
    {
        applyRegistration (factory[(size_t) e.factory].values);
        setCurrent (e.name, e.factory, {});
        return true;
    }
    yup::String error;
    return loadPresetFile (e.file, error);
}

bool LowreyAudioProcessor::stepPreset (int delta, yup::String& error)
{
    // in the order BROWSE shows them (menuOrder), not the factory numbers
    const int n = (int) menuOrder.size();
    if (n == 0) return false;
    const int i = getMenuPosition();
    int next = i < 0 ? (delta > 0 ? 0 : n - 1) : ((i + delta) % n + n) % n;
    // a user preset that cannot be read (moved, damaged) is skipped: the arrows got stuck on it
    for (int tries = 0; tries < n; ++tries, next = ((next + delta) % n + n) % n)
    {
        const int li = menuOrder[(size_t) next];
        const auto& e = presetList[(size_t) li];
        if (e.factory >= 0) { loadPreset (li); return true; }
        yup::String why;
        if (loadPresetFile (e.file, why)) return true;
        if (error.isEmpty()) error = e.name + ": " + why;
    }
    return false;
}

// The two things presets and projects have in common in their XML: a value by its id, and the choices
static yup::XmlElement* addParam (yup::XmlElement& to, const yup::String& id, float value)
{
    auto* e = to.createNewChildElement ("PARAM");
    e->setAttribute ("id", id);
    e->setAttribute ("value", (double) value);
    return e;
}

void LowreyAudioProcessor::saveChoices (yup::XmlElement& to) const
{
    for (auto& c : choices()) to.setAttribute (c.key, c.nameOf ((this->*c.get)()));
}

// The chunk of our .fxp files is XML with one PARAM per tab, the same as the JUCE version writes:
//   <LowreyPreset name="..." preampTube="12AX7"><PARAM id="sw_flute8" value="1"/> ... </LowreyPreset>
// so presets saved by either version load in the other (the JUCE version skips what it does not
// know: the tube, by name). A float program ('FxCk') is read too; it has no tube to take. A powerTube, held by
// the presets and projects saved while there was a choice of power tubes (2026-12-08 to 24), is skipped.
bool LowreyAudioProcessor::registrationFromProgram (const fxp::Program& prog, Registration& out, yup::String& error) const
{
    if (prog.fxId != kFxId) { error = "this preset belongs to another plugin"; return false; }
    out.clear();
    if (! prog.isChunk)
    {
        // a program saved by an older version has fewer parameters: new ones are only ever added at the end
        if (prog.params.empty() || prog.params.size() > paramList.size()) { error = "the preset has " + yup::String ((int) prog.params.size()) + " parameters, not " + yup::String ((int) paramList.size()); return false; }
        for (size_t i = 0; i < prog.params.size(); ++i)
            if (auto* p = paramList[i].get(); p != nullptr && paramRole[i] == InPreset::yes)
                out[p->getID()] = p->convertToDenormalizedValue (yup::jlimit (0.0f, 1.0f, prog.params[i]));
        return true;
    }
    auto xml = yup::parseXML (prog.chunk.toString());
    if (xml == nullptr) { error = "the preset data is damaged (or a JUCE binary state)"; return false; }
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
    {
        const auto id = e->getStringAttribute ("id");
        const int i = paramIndex (id);
        // the keying was a number here before 2026-12-23
        const bool known = i >= 0 ? paramRole[(size_t) i] != InPreset::no : id == kPresetKeying;
        if (known && e->hasAttribute ("value")) out[id] = (float) e->getDoubleAttribute ("value");
    }
    if (out.empty()) { error = "the preset holds no tabs"; return false; }
    // a name this version does not know is left out, so the choice gets what a preset without it gets
    for (auto& c : choices())
        if (const int i = c.indexOf (xml->getStringAttribute (c.key)); i >= 0) out[c.key] = (float) i;
    return true;
}

bool LowreyAudioProcessor::loadPresetFile (const yup::File& file, yup::String& error)
{
    yup::MemoryBlock data;
    if (! file.loadFileAsData (data)) { error = "cannot read " + file.getFileName(); return false; }
    fxp::Program prog;
    Registration r;
    if (! fxp::read (data, prog, error) || ! registrationFromProgram (prog, r, error)) return false;
    applyRegistration (r);
    setCurrent (file.getFileNameWithoutExtension(), -1, file, r.count (kParamDrive) > 0);
    return true;
}

bool LowreyAudioProcessor::savePresetFile (const yup::File& target, yup::String& error)
{
    const auto file = presetFileFor (target);
    const auto name = file.getFileNameWithoutExtension();
    if (name.isEmpty()) { error = "the preset needs a name"; return false; }

    yup::XmlElement xml ("LowreyPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("plugin", YupPlugin_Name);
    xml.setAttribute ("format", 1);
    saveChoices (xml);
    for (auto& [id, v] : captureRegistration())
        if (choice (id) == nullptr) addParam (xml, id, v);
    const auto text = xml.toString();
    yup::MemoryBlock chunk (text.toRawUTF8(), text.getNumBytesAsUTF8());
    const auto data = fxp::writeChunkProgram (kFxId, 1, (int) paramList.size(), name, chunk);

    if (! file.getParentDirectory().createDirectory() || ! file.replaceWithData (data.getData(), data.getSize()))
    { error = "cannot write " + file.getFullPathName(); return false; }
    setCurrent (name, -1, file);
    changedByHand();   // the project names the new preset
    refreshPresetList();
    return true;
}

bool LowreyAudioProcessor::deleteUserPreset (const yup::File& file)
{
    if (! file.existsAsFile() || ! (file.moveToTrash() || file.deleteFile())) return false;
    if (current.file == file) { current.file = yup::File(); current.factory = -1; }
    refreshPresetList();
    return true;
}

void LowreyAudioProcessor::setCurrentPreset (int index) noexcept
{
    if (index < 0 || index >= kNumFactoryPresets) return;
    // VST3 and CLAP hosts repeat the program they already have, which must not undo the player's changes. An
    // Audio Unit host only sends the one picked from its preset list: picked again, the organ goes back to it.
    const bool here = yup::MessageManager::existsAndIsCurrentThread();
    const bool pickedAgain = here && getWrapperType() == yup::AudioPluginWrapperType::au && isPresetModified();
    if (index == current.factory && pendingProgram.load() < 0 && ! pickedAgain) return;
    if (here) loadPreset (index);
    else pendingProgram = index;
}

yup::String LowreyAudioProcessor::getPresetName (int index) const
{
    return yup::isPositiveAndBelow (index, kNumFactoryPresets) ? factory[(size_t) index].name : yup::String();
}

// ------------------------------------------------------------------------- state
// XML, like the JUCE version's: every parameter, the current preset (to show it and its
// "modified" mark again), the console size and the learned MIDI controls.

yup::Result LowreyAudioProcessor::saveStateIntoMemory (yup::MemoryBlock& data)
{
    yup::XmlElement state ("LowreyState");
    for (auto& p : paramList) addParam (state, p->getID(), p->getValue());
    auto* pr = state.createNewChildElement ("CurrentPreset");
    pr->setAttribute ("name", current.name);
    pr->setAttribute ("factory", current.factory);
    if (current.file != yup::File()) pr->setAttribute ("file", current.file.getFullPathName());
    for (auto& [id, v] : current.values)
    {
        auto* e = addParam (*pr, id, v);
        if (auto* c = choice (id)) e->setAttribute ("name", c->nameOf ((int) std::lround (v)));
    }
    if (uiScale.load() > 0.0f) state.setAttribute ("uiScale", (double) uiScale.load());
    state.setAttribute ("limiter", limiter.load() ? 1 : 0);
    state.setAttribute ("bars", barsCount.load() ? 1 : 0);
    saveChoices (state);

    auto* map = state.createNewChildElement ("MidiMap");
    for (int key : getMidiKeys())
        if (auto* prm = paramAt (getMidiMapParam (key)))
        {
            auto* t = map->createNewChildElement ("Map");
            t->setAttribute ("key", key);
            t->setAttribute ("param", prm->getID());
            t->setAttribute ("toggle", isMidiToggle (key));
        }
    const auto text = state.toString();
    data = yup::MemoryBlock (text.toRawUTF8(), text.getNumBytesAsUTF8());
    return yup::Result::ok();
}

yup::Result LowreyAudioProcessor::loadStateFromMemory (const yup::MemoryBlock& data)
{
    // SSO-25 1.0.0 (JUCE) saved the same XML in JUCE's binary wrapper: "VC2!", the length of the
    // text, the text; its VST3 build added the JUCE bypass data after it, which is not needed.
    yup::String text;
    const auto* bytes = static_cast<const unsigned char*> (data.getData());
    if (data.getSize() > 8 && std::memcmp (bytes, "VC2!", 4) == 0)
    {
        const auto len = (size_t) bytes[4] | ((size_t) bytes[5] << 8) | ((size_t) bytes[6] << 16) | ((size_t) bytes[7] << 24);
        if (len == 0 || len > data.getSize() - 8) return yup::Result::fail ("damaged SSO-25 1.0 state");
        size_t n = 0;
        while (n < len && bytes[8 + n] != 0) ++n;   // the text ends with a null
        text = yup::String::fromUTF8 (reinterpret_cast<const char*> (bytes + 8), (int) n);
    }
    else text = data.toString();

    auto state = yup::parseXML (text);
    if (state == nullptr || ! state->hasTagName ("LowreyState")) return yup::Result::fail ("not an SSO-25 state");

    // a parameter the state does not hold (saved before it existed) goes to its default, so an old
    // project sounds as it did even when loaded into an instance where it was changed
    std::vector<bool> seen (paramList.size(), false);
    for (auto* e : state->getChildWithTagNameIterator ("PARAM"))
    {
        const int i = paramIndex (e->getStringAttribute ("id"));
        if (i < 0) continue;
        auto* p = paramList[(size_t) i].get();
        p->setValue ((float) e->getDoubleAttribute ("value", p->getDefaultValue()));
        seen[(size_t) i] = true;
    }
    for (size_t i = 0; i < paramList.size(); ++i)
        if (! seen[i]) paramList[i]->setValue (paramList[i]->getDefaultValue());
    auto held = [this, &seen] (const char* id) { const int i = paramIndex (id); return i >= 0 && seen[(size_t) i]; };
    migrateOldTabs (held);
    // a project from before the Symphonizers' switch always had them on: on if it plays one of them
    if (! held (kParamSymphOn)) setPlain (kParamSymphOn, usesSymphonizers() ? 1.0f : 0.0f);
    symphByHand = getPlain (kParamSymphOn) >= 0.5f && ! usesSymphonizers();   // open with nothing lit there: no preset does that

    clearMidiMap(); // the learned controls belong to the project: a state without them has none
    if (auto* map = state->getChildByName ("MidiMap"))
        for (auto* t : map->getChildWithTagNameIterator ("Map"))
        {
            const int key = t->getIntAttribute ("key", -1), idx = paramIndex (t->getStringAttribute ("param"));
            if (yup::isPositiveAndBelow (key, kMidiKeys) && idx >= 0)
                midiMap[(size_t) key] = idx | (t->getBoolAttribute ("toggle") ? kToggleFlag : 0);
        }
    limiter = state->getBoolAttribute ("limiter");   // a project from before it: off
    barsCount = state->getBoolAttribute ("bars", true);   // before it they always counted
    if (state->hasAttribute ("uiScale"))
        uiScale = yup::jlimit (0.5f, 3.0f, (float) state->getDoubleAttribute ("uiScale"));
    // The oversampling is the user's now, not the project's (UserSettings). A project saved before
    // that holds its own: the first one opened on a computer without user settings hands it over,
    // so whoever had chosen one keeps it; after that the user's setting wins.
    if (state->hasAttribute ("ampOversampling"))
        lowrey::UserSettings::adoptFromOldProject (state->getIntAttribute ("ampOversampling"));
    // a project without a choice, or with a name this version does not know, gets what it sounded with then
    for (auto& c : choices())
    {
        const int i = c.indexOf (state->getStringAttribute (c.key));
        (this->*c.set) (i >= 0 ? i : c.whenMissing);
    }

    if (auto* pr = state->getChildByName ("CurrentPreset"))
    {
        current.name = pr->getStringAttribute ("name", "Init");
        current.factory = yup::jlimit (-1, kNumFactoryPresets - 1, pr->getIntAttribute ("factory", -1));
        current.file = pr->hasAttribute ("file") ? yup::File (pr->getStringAttribute ("file")) : yup::File();
        current.values.clear();
        for (auto* e : pr->getChildWithTagNameIterator ("PARAM"))
        {
            const auto id = e->getStringAttribute ("id");
            const double value = e->getDoubleAttribute ("value");
            if (id == "powerTube") continue;   // no longer a choice (2026-12-24)
            current.values[id] = (float) value;
            if (auto* c = choice (id))   // the preset's own (for its "modified" mark), by name
            {
                // a project saved before the names holds the tube's place in the list as it was until 2026-12-09
                static constexpr const char* oldPre[] = { "12AX7", "5751", "12AT7", "12AY7", "12AU7", "6SN7", "300B" };
                yup::String name = e->getStringAttribute ("name");
                if (name.isEmpty() && id == kPresetPreampTube) name = oldPre[yup::jlimit (0, 6, (int) std::lround (value))];
                if (name.isEmpty() && id == kPresetKeying)     name = keyingName ((int) std::lround (value));   // before 2026-12-23
                const int i = c->indexOf (name);
                current.values[id] = (float) (i >= 0 ? i : c->whenMissing);
            }
        }
        // 1.0.0 kept the preset's tabs as attributes of CurrentPreset
        for (size_t i = 0; i < paramList.size(); ++i)
            if (const auto id = paramList[i]->getID(); paramRole[i] == InPreset::yes && pr->hasAttribute (id))
                current.values[id] = (float) pr->getDoubleAttribute (id);
    }
    else setCurrent ("Init", -1, {});
#if YUP_EMSCRIPTEN
    // The browser keeps the organ from one visit to the next. The split is for one MIDI keyboard, so each
    // visit starts without it: left on once, it divided the keyboard on every visit after (owner, 2026-12-25).
    setPlain (kParamMidiLayout, 0.0f);
#endif
    // the host shows (and in CLAP keeps its own copy of) every value: it must read them all again
    updateHostDisplay (ChangeDetails().withParameterValuesChanged (true));
    return yup::Result::ok();
}

yup::AudioProcessorEditor* LowreyAudioProcessor::createEditor() { return new LowreyAudioProcessorEditor (*this); }

extern "C" yup::AudioProcessor* createPluginProcessor() { return new LowreyAudioProcessor(); }
