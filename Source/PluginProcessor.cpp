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
// second one is only used when the Leslie rocker is on LINE: then the main output carries the Swell
// and the second one the Great, each with the pedal (a multi-output instrument, like a drum
// plugin's: one organ, computed once, two buses). Outside LINE the second output is silent.
// A third stereo output (owner, 2026-12-10) carries the pedal alone in LINE; then the pedal leaves
// the other two. A host that does not give the third one buffers keeps the pedal mixed into the
// manual lines as before. Outside LINE it is silent too: the pedal plays in the whole organ.
// The Great and Pedal outputs start switched off (owner, 2026-12-11): the DAW shows one stereo
// output until the user switches the others on; until then Line plays everything on the main one.
yup::AudioBusLayout makeBusLayout()
{
    using B = yup::AudioBus;
    return yup::AudioBusLayout ({}, { B ("Main / Swell", B::Type::Audio, B::Direction::Output, 2),
                                      B ("Great (Line)", B::Type::Audio, B::Direction::Output, 2, B::Role::Auxiliary, false),
                                      B ("Pedal (Line)", B::Type::Audio, B::Direction::Output, 2, B::Role::Auxiliary, false) });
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
        if (isAccompTab (t.id)) add (choice (t.id, "Great Accomp 8'", { "Off", "Soft", "Med." }, 0), "Great");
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
    // Internal / External / Line (Line added 2026-12-09 as a third value after the two old ones,
    // so a project or preset saved with Internal (0) or External (1) opens as it was)
    add (choice (kParamLeslieExt, "Leslie (Internal/External/Line)", { kLeslieTabs[1].up, kLeslieTabs[1].dn, kLeslieLineLabel }, 1), "Leslie");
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
    add (plain (kParamBrassVolume, "Brass Volume (old)", 0.0f, 1.0f, 0.7f), "Brass Symphonizer");
    add (choice (kParamChorus, "Multi-Channel Chorus", { "Off", "On" }, 0), "Vibrato - Glide");
    add (plain (kParamChorusSpeed, "Chorus Speed", 0.0f, 1.0f, 0.5f), "Vibrato - Glide");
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
    add (choice (kParamSymphOn, "Symphonizers", { "Off", "On" }, 1), "Brass Symphonizer");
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
    // the D575's Magic Genie (2026-12-22), after every older parameter
    {
        yup::StringArray rhythms;
        for (const auto& p : genie::kPatterns) rhythms.add (p.name);
        add (choice (kParamGenieOn, "Magic Genie", { "Off", "On" }, 0), "Magic Genie");
        add (choice (kParamGenieMcs, "Music Chord System", { "Off", "On" }, 0), "Magic Genie");
        add (choice (kParamGenieRhythm, "Genie Rhythm", rhythms, 0), "Magic Genie");
        add (choice (kParamGenieStart, "Genie Start", { "Off", "On" }, 0), "Magic Genie");
        add (choice (kParamGenieSync, "Genie Follows the DAW", { "Off", "On" }, 1), "Magic Genie");
        add (plain (kParamGenieTempo, "Genie Tempo", 40.0f, 240.0f, 100.0f), "Magic Genie");
        add (choice (kParamGeniePiano, "Genie Piano", { "Off", "On" }, 0), "Magic Genie");
        add (choice (kParamGenieGuitar, "Genie Guitar", { "Off", "On" }, 0), "Magic Genie");
        add (choice (kParamGenieBanjo, "Genie Banjo", { "Off", "On" }, 0), "Magic Genie");
        add (choice (kParamGenieBass, "Genie Bass", { "Off", "On" }, 0), "Magic Genie");
        add (plain (kParamGenieVolume, "Genie Volume", 0.0f, 1.0f, 0.7f), "Magic Genie");
        add (plain (kParamGenieBassVolume, "Genie Bass Volume", 0.0f, 1.0f, 0.7f), "Magic Genie");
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
    add (choice (kParamPercussion, "Percussion", { "Off", "On" }, 0), "Special Effects");
    add (choice (kParamPercLength, "Percussion Length", { "Short", "Long" }, 0), "Special Effects");
    add (choice (kParamPercVoice, "Percussion Voices", { kPercVoiceNames[0], kPercVoiceNames[1], kPercVoiceNames[2] }, 0), "Special Effects");
    add (choice (kParamPlainRepeat, "Repeat", { "Off", "On" }, 0), "Special Effects");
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

    auto P = [this] (const char* id)
    {
        auto* v = param (id);
        jassert (v != nullptr); // every id used here must exist in addParameters()
        return v;
    };
    for (int v = 0; v < kNumVoices; ++v) ap.voice[v] = P (voiceTabId (v));
    ap.sustOn = P ("fx_sust_on");          ap.sustLong = P ("fx_sust_long");     ap.attackSlow = P ("fx_attack_slow");
    ap.vibOn = P ("vib_on");               ap.vibHeavy = P ("vib_heavy");        ap.vibFast = P ("vib_fast");
    ap.glideVibrato = P ("glide_vibrato"); ap.glideAuto = P ("glide_auto");
    ap.aocOn = P ("aoc_on");               ap.aocFull = P ("aoc_full");
    ap.s2gOn = P ("s2g_on");               ap.s2gFull = P ("s2g_full");
    ap.swellTrem = P ("swell_trem");       ap.swellCancel = P ("swell_cancel");
    ap.swellVolFull = P ("swell_vol_full"); ap.greatVolFull = P ("great_vol_full");
    ap.organVolSolo = P ("organ_vol_solo"); ap.brillianceFull = P ("brilliance_full");
    ap.pedBourdon = P ("ped_bourdon16");   ap.pedStringBass = P ("ped_stringbass8");
    ap.pedSustOn = P ("ped_sust_on");      ap.pedSustLong = P ("ped_sust_long");
    ap.pedLevel = P (kParamPedLevel);      ap.glide = P (kParamGlide);           ap.expression = P (kParamExpression);
    ap.master = P (kParamMaster);          ap.tune = P (kParamTune);             ap.midiLayout = P (kParamMidiLayout);
    ap.leslieTrem = P (kParamLeslieTrem); ap.leslieExt = P (kParamLeslieExt); ap.drive = P (kParamDrive);
    ap.marimbaRepeat = P (kParamMarimbaRepeat); ap.repeatSpeed = P (kParamRepeatSpeed);
    ap.repeatSync = P (kParamRepeatSync);        ap.repeatNote = P (kParamRepeatNote);
    ap.harp = P (kParamHarp);                    ap.harpSpeed = P (kParamHarpSpeed);
    ap.glideWhole = P (kParamGlideWhole);         ap.splitNote = P (kParamSplitNote);
    for (int i = 0; i < 4; ++i) ap.brassVoices[i] = P (kParamBrassVoiceIds[i]);
    ap.chorus = P (kParamChorus);          ap.chorusSpeed = P (kParamChorusSpeed);           ap.brassCancel = P (kParamBrassCancel);
    ap.brassSpeed = P (kParamBrassSpeed);   ap.brassDepth = P (kParamBrassDepth);   ap.brassVolume = P (kParamBrassVolume);
    for (int i = 0; i < 3; ++i) ap.strVoices[i] = P (kParamStringVoiceIds[i]);
    ap.strChorus = P (kParamStringChorus);   ap.strCancel = P (kParamStringCancel);   ap.strSustain = P (kParamStringSustain);
    ap.strAnim = P (kParamStringAnim);       ap.strVolume = P (kParamStringVolume);   ap.strBalance = P (kParamStringBalance);
    ap.strBass = P (kParamStringBass);       ap.strTreble = P (kParamStringTreble);
    ap.wowOn = P (kParamWowOn);   ap.wowFull = P (kParamWowFull);   ap.wowHigh = P (kParamWowHigh);
    ap.wowAttack = P (kParamWowAttack);   ap.wowDecay = P (kParamWowDecay);
    ap.stereo[0] = P (kParamStereoSwell); ap.stereo[1] = P (kParamStereoGreat);
    ap.stereo[2] = P (kParamStereoTibia); ap.stereo[3] = P (kParamStereoReed);
    ap.pan[0] = P (kParamPanSwell); ap.pan[1] = P (kParamPanGreat);
    ap.pan[2] = P (kParamPanTibia); ap.pan[3] = P (kParamPanReed);
    ap.ensemble = P (kParamEnsemble);
    ap.symphModel = P (kParamSymphModel);   ap.stringsModel = P (kParamStringsModel);   ap.orchPreset = P (kParamOrchPreset);
    ap.orchOctave = P (kParamOrchOctave);   ap.orchToLower = P (kParamOrchToLower);
    for (int i = 0; i < 5; ++i) ap.h25Strings[i] = P (kParamH25StringIds[i]);
    ap.symphOn = P (kParamSymphOn);
    for (int i = 0; i < 3; ++i) ap.choir[i] = P (kParamChoirIds[i]);
    ap.choirVolume = P (kParamChoirVolume);
    ap.strLow = P (kParamStringLow);   ap.strHigh = P (kParamStringHigh);   ap.strTouchVib = P (kParamStringTouchVib);
    ap.strManual = P (kParamStringManual);   ap.strReverb = P (kParamStringReverb);
    ap.d575Orch = P (kParamD575Orch);   ap.d575Repeat = P (kParamD575Repeat);   ap.d575OrchChorus = P (kParamD575OrchChorus);
    ap.d575Sustain = P (kParamD575Sustain);   ap.d575Vibrato = P (kParamD575Vibrato);   ap.d575Solo = P (kParamD575Solo);
    ap.d575SoloTuning = P (kParamD575SoloTuning);   ap.d575SoloTremDepth = P (kParamD575SoloTremDepth);
    ap.d575SoloTremSpeed = P (kParamD575SoloTremSpeed);   ap.d575SoloVolume = P (kParamD575SoloVolume);
    ap.d575DoubleBass = P (kParamD575DoubleBass);
    ap.genieOn = P (kParamGenieOn);   ap.genieMcs = P (kParamGenieMcs);   ap.genieRhythm = P (kParamGenieRhythm);
    ap.genieStart = P (kParamGenieStart);   ap.genieSync = P (kParamGenieSync);   ap.genieTempo = P (kParamGenieTempo);
    ap.geniePiano = P (kParamGeniePiano);   ap.genieGuitar = P (kParamGenieGuitar);   ap.genieBanjo = P (kParamGenieBanjo);
    ap.genieBass = P (kParamGenieBass);   ap.genieVolume = P (kParamGenieVolume);   ap.genieBassVolume = P (kParamGenieBassVolume);
    for (int i = 0; i < kNumSynthFaders; ++i) ap.synthF[i] = P (kSynthFaders[i].id);
    ap.synthWave = P (kParamSynthWave);   ap.synthFilter = P (kParamSynthFilter);
    ap.synthMode = P (kParamSynthMode);   ap.synthManual = P (kParamSynthManual);   ap.synthCancel = P (kParamSynthCancel);
    ap.ensembleManual = P (kParamEnsembleManual);
    ap.ensTibia = P (kParamEnsTibia); ap.ensReed = P (kParamEnsReed);
    ap.percussion = P (kParamPercussion); ap.percVoice = P (kParamPercVoice); ap.percLength = P (kParamPercLength); ap.plainRepeat = P (kParamPlainRepeat);

    for (auto& m : midiMap) m = -1;
    lowrey::UserSettings::getAmpOversampling();   // reads the user's settings file here, never on the audio thread
    loadFactoryPresets();
    // a new instance starts on Init; a saved project or preset replaces it in loadStateFromMemory
    for (auto& [id, v] : initRegistration())
        if (auto* p = param (id)) p->setValue (v);
    current.values = captureRegistration();
    current.values.erase (kParamMidiLayout);   // Init leaves the keyboard layout as it is
    current.values.erase (kParamSplitNote);
    refreshPresetList();
    jassert (getNumParams() <= kMaxLearnParams);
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
    cancelPendingUpdate();
    for (int i = 0; i < kMaxLearnParams; ++i)
        if (learnGestureUntil[(size_t) i] != 0.0)
            if (auto* p = paramAt (i)) p->endChangeGesture();
}

void LowreyAudioProcessor::prepareToPlay (const yup::AudioSpec& spec)
{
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
        mono.clear(); monoR.clear(); left.clear(); right.clear(); lineGreat.clear(); lineGreatR.clear(); linePedal.clear(); ensL.clear(); ensR.clear();
        engine.setEnsembleOutputs (nullptr, nullptr);
        return;
    }
    engine.prepare (spec.sampleRate);
    tube.setOversampling (lowrey::UserSettings::ampOversamplingNow());
    tube.setPreampTube (preampTube.load());
    tube.setPowerTube (powerTube.load());
    tube.prepare (spec.sampleRate);   // Drive starts where it was, then glide to the parameters
    // The work buffers hold at most kMaxChunk samples: longer blocks are rendered in pieces, so
    // a host that announces an enormous (or garbage) block size costs no memory and cannot make
    // this allocation fail.
    mono.assign ((size_t) yup::jlimit (64, kMaxChunk, spec.maxBlockSize), 0.0f);
    left.assign (mono.size(), 0.0f);
    right.assign (mono.size(), 0.0f);
    monoR.assign (mono.size(), 0.0f);
    lineGreat.assign (mono.size(), 0.0f);
    lineGreatR.assign (mono.size(), 0.0f);
    linePedal.assign (mono.size(), 0.0f);
    ensL.assign (mono.size(), 0.0f);
    ensR.assign (mono.size(), 0.0f);
    engine.setEnsembleOutputs (ensL.data(), ensR.data());
    leslie.setInternal (leslieMode() == kLeslieInternal);
    leslie.setSpeed (leslieSpeed());
    leslie.setSpeakerVoicing (leslieSpeaker.load());
    leslie.prepare (spec.sampleRate);
    Settings s; buildSettings (s); engine.setSettings (s);
}

void LowreyAudioProcessor::buildSettings (Settings& s) const
{
    for (int v = 0; v < kNumVoices; ++v) s.voice[v] = on (ap.voice[v]) ? 1.0f : 0.0f;
    const int accomp = (int) std::lround (val (ap.voice[kVoiceAccomp])); // Off / Soft / Med.
    s.voice[kVoiceAccomp] = accomp == 0 ? 0.0f : (accomp == 1 ? 0.6f : 1.0f);

    s.sustOn = on (ap.sustOn);         s.sustLong = on (ap.sustLong);      s.attackSlow = on (ap.attackSlow);
    s.vibOn = on (ap.vibOn);           s.vibHeavy = on (ap.vibHeavy);      s.vibFast = on (ap.vibFast);
    s.glideVibrato = on (ap.glideVibrato); s.glideAuto = on (ap.glideAuto);
    s.aocOn = on (ap.aocOn);           s.aocFull = on (ap.aocFull);
    s.s2gOn = on (ap.s2gOn);           s.s2gFull = on (ap.s2gFull);
    s.swellTrem = on (ap.swellTrem);   s.swellCancel = on (ap.swellCancel);
    s.swellVolFull = on (ap.swellVolFull); s.greatVolFull = on (ap.greatVolFull);
    s.organVolSolo = on (ap.organVolSolo); s.brillianceFull = on (ap.brillianceFull);
    s.pedBourdon = on (ap.pedBourdon); s.pedStringBass = on (ap.pedStringBass);
    s.pedSustOn = on (ap.pedSustOn);   s.pedSustLong = on (ap.pedSustLong);
    s.pedLevel = (int) std::lround (val (ap.pedLevel));
    s.tuneCents = val (ap.tune);
    s.master = val (ap.master);
    s.driveDb = val (ap.drive);
    s.repeatTogether = on (ap.plainRepeat); s.repeatOn = s.repeatTogether || on (ap.marimbaRepeat);
    s.percussion = on (ap.percussion) ? (on (ap.percLength) ? 2 : 1) : 0;
    s.percVoice = yup::jlimit (0, 2, (int) std::lround (val (ap.percVoice)));
    s.harpSpeed = val (ap.harpSpeed);
    s.glideWhole = on (ap.glideWhole);
    s.gakKeying = keying.load() == 1;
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
    }
    s.chorusOn = on (ap.chorus);
    s.chorusSpeed = val (ap.chorusSpeed);
    s.chorusFast = (int) std::lround (val (ap.leslieTrem)) == kLeslieFast;
    s.chorusStereo = leslieMode() != kLeslieInternal;
    s.ensembleMode = yup::jlimit (0, 2, (int) std::lround (val (ap.ensemble)));
    s.ensembleManual = yup::jlimit (0, 2, (int) std::lround (val (ap.ensembleManual)));
    s.ensTibia = on (ap.ensTibia); s.ensReed = on (ap.ensReed);
    s.symphOn = on (ap.symphOn);
    s.choirMask = 0;
    for (int i = 0; i < 3; ++i) if (on (ap.choir[i])) s.choirMask |= 1u << i;
    s.choirVolume = val (ap.choirVolume);
    s.stringsModel = val (ap.stringsModel) >= 0.5f ? 1 : 0;
    s.genieOn = on (ap.genieOn);   s.genieMcs = on (ap.genieMcs);   s.genieRun = on (ap.genieStart);   s.genieBass = on (ap.genieBass);
    s.genieRhythm = yup::jlimit (0, genie::kNumRhythms - 1, (int) std::lround (val (ap.genieRhythm)));
    s.genieVoices = (on (ap.geniePiano) ? 1u : 0u) | (on (ap.genieGuitar) ? 2u : 0u) | (on (ap.genieBanjo) ? 4u : 0u);
    s.genieBpm = val (ap.genieTempo);   s.genieVolume = val (ap.genieVolume);   s.genieBassVolume = val (ap.genieBassVolume);
    s.h25Strings = 0;
    for (int i = 0; i < 5; ++i) if (on (ap.h25Strings[i])) s.h25Strings |= 1u << i;   // stereo where no built-in rotor takes it in mono
    // the rockers have two sets of values: Main/Both/Leslie inside the built-in Leslie, Left/Centre/Right
    // (the same three places, 0/1/2) outside it; the mode picks the set, each keeps its own
    for (int i = 0; i < 4; ++i)
        s.stereo[i] = yup::jlimit (0, 2, (int) std::lround (val (leslieMode() == kLeslieInternal ? ap.stereo[i] : ap.pan[i])));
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
    if (const int i = map & 0xffff; i < kMaxLearnParams)
        learnedMoved[(size_t) (i >> 5)].fetch_or (1u << (i & 31)); // the message thread tells the host
    return true;
}

// A learned control changed a parameter on the audio thread, where the host cannot be told. Here,
// on the message thread, the host gets the new value inside a gesture, as if the control on screen
// had been moved: the DAW shows it, records it as automation, and does not send its own older value
// back while the control keeps moving. The gesture ends 300 ms after the last move.
void LowreyAudioProcessor::timerCallback()
{
    // another process's instance may have changed the user's settings (every 2 s is enough)
    if (--settingsPoll <= 0) { settingsPoll = 60; lowrey::UserSettings::poll(); }

    const double now = yup::Time::getMillisecondCounterHiRes();
    for (int w = 0; w < kMaxLearnParams / 32; ++w)
        for (yup::uint32 bits = learnedMoved[(size_t) w].exchange (0); bits != 0; bits &= bits - 1)
        {
            int b = 0;
            while (((bits >> b) & 1u) == 0) ++b;
            const int i = w * 32 + b;
            auto* p = paramAt (i);
            if (p == nullptr) continue;
            if (learnGestureUntil[(size_t) i] == 0.0) p->beginChangeGesture();
            learnGestureUntil[(size_t) i] = now + 300.0;
            p->setValueNotifyingHost (p->getValue());
        }
    for (int i = 0; i < kMaxLearnParams; ++i)
        if (learnGestureUntil[(size_t) i] != 0.0 && now >= learnGestureUntil[(size_t) i])
        {
            learnGestureUntil[(size_t) i] = 0.0;
            if (auto* p = paramAt (i)) p->endChangeGesture();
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
                return;
            }
            if (applyLearned (key, value, isCc, noteOn)) return;
        }
    }

    if (m.isNoteOnOrOff())
    {
        const int note = m.getNoteNumber();
        int division = -1, key = -1;
        if (! split)
        {
            if (ch == 1) { division = Engine::kUpper; key = note - kBaseMidi; }
            else if (ch == 2) { division = Engine::kLower; key = note - kBaseMidi; }
            else if (ch == 3) { division = Engine::kPedal; key = note - 36; }
        }
        else
        {
            const int splitAt = splitNote();
            if (note < 36)           { division = Engine::kPedal; key = note - 24; }
            else if (note < splitAt) { division = Engine::kLower; key = note - kBaseMidi; }
            else                { division = Engine::kUpper; key = note - kBaseMidi; }
        }
        if (division < 0) return;
        if (m.isNoteOn()) engine.noteOn (division, key); else engine.noteOff (division, key);
    }
    else if (m.isController())
    {
        if (m.getControllerNumber() == 11) ccExpression = (float) m.getControllerValue() / 127.0f;
        else if (m.getControllerNumber() == 64) ccGlide = m.getControllerValue() >= 64;
        else if (m.getControllerNumber() == 121) { ccExpression = 1.0f; ccGlide = false; } // reset all controllers
        else if (m.getControllerNumber() == 123 || m.getControllerNumber() == 120) engine.allNotesOff();
    }
    else if (m.isProgramChange())
    {
        pendingProgram = m.getProgramChangeNumber(); // the list lives on the message thread
        triggerAsyncUpdate();
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
}

void LowreyAudioProcessor::processBlock (yup::AudioProcessContext<float>& context)
{
    yup::ScopedNoDenormals noDenormals;
    auto& buffer = context.audio;
    const int numSamples = buffer.getNumSamples();
    if (mono.empty()) { buffer.clear(); return; } // not prepared yet

    Settings s; buildSettings (s);
    // The repeat in time with the DAW: the period from its tempo, the phase from its
    // position. The lever's note value is the time from one strike to the next: the Marimba Repeat's two
    // pulse trains take turns, so each has twice that period; the plain repeat strikes every time.
    double repeatPhase = -1.0, strikePhase = -1.0;
    if (s.repeatOn && on (ap.repeatSync))
    {
        const int note = yup::jlimit (0, kNumRepeatNotes - 1, (int) std::lround (val (ap.repeatNote)));
        const double busQuarters = 2.0 * kRepeatNoteQuarters[note];   // Pulse #1 to Pulse #1
        double bpm = 120.0;
        if (context.playHead != nullptr)
            if (const auto pos = context.playHead->getPosition())
            {
                if (const auto b = pos->getBpm(); b && *b >= 20.0 && *b <= 999.0) bpm = *b;
                if (const auto ppq = pos->getPpqPosition(); ppq && pos->getIsPlaying())
                {
                    const double q = std::fmod (*ppq, busQuarters);
                    repeatPhase = (q < 0.0 ? q + busQuarters : q) / busQuarters;
                    strikePhase = std::fmod (2.0 * repeatPhase, 1.0);
                }
            }
        s.repeatPeriod = busQuarters * 60.0 / bpm;
        s.strikePeriod = 0.5 * s.repeatPeriod;
        s.strikeSynced = strikePhase >= 0.0;
    }
    // the Magic Genie's rhythm: with Follow on and a DAW that reports where it is, it runs while the DAW
    // plays, on the DAW's beats; otherwise (stopped DAW without Follow, Standalone) at its own tempo
    if (s.genieOn)
    {
        bool hostClock = false;
        double beats = 0.0, bpm = 120.0;
        if (on (ap.genieSync) && context.playHead != nullptr)
            if (const auto pos = context.playHead->getPosition())
                if (const auto ppq = pos->getPpqPosition())
                {
                    hostClock = true;
                    beats = *ppq;
                    if (const auto b = pos->getBpm(); b && *b >= 20.0 && *b <= 999.0) bpm = *b;
                    if (! pos->getIsPlaying()) s.genieRun = false;
                }
        engine.setGenieClock (hostClock, beats, bpm);
    }
    engine.setSettings (s);
    if (repeatPhase >= 0.0) engine.syncRepeat (s.repeatTogether ? strikePhase : repeatPhase);
    if (strikePhase >= 0.0) engine.syncPercussion (strikePhase);
    tube.setDriveDb (s.driveDb);
    tube.setOversampling (lowrey::UserSettings::ampOversamplingNow());
    tube.setPreampTube (preampTube.load());
    tube.setPowerTube (powerTube.load());
    const int mode = leslieMode();
    const bool line = mode == kLeslieLine;
    leslie.setInternal (mode == kLeslieInternal);
    leslie.setSpeed (leslieSpeed());
    leslie.setSpeakerVoicing (leslieSpeaker.load());   // new coefficients only when it changed

    const int layout = on (ap.midiLayout) ? 1 : 0;
    if (layout != lastMidiLayout) { if (lastMidiLayout >= 0) engine.allNotesOff(); lastMidiLayout = layout; }
    // a new split point: a note held across it would get its note off on the other manual
    const int splitAt = splitNote();
    if (splitAt != lastSplitNote) { if (lastSplitNote >= 0 && layout == 1) engine.allNotesOff(); lastSplitNote = splitAt; }

    // notes played on the computer keyboard in the editor
    uiNotes.drain ([this] (int division, int key) { engine.noteOn (division, key); },
                   [this] (int division, int key) { engine.noteOff (division, key); });

    auto applyControls = [&]
    {
        engine.setExpression (val (ap.expression) * ccExpression);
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
    // The standalone app has all three outputs too: it sends each one to the sound card outputs the
    // user picked, and adds together those sent to the same place (by default all on outputs 1 + 2,
    // the whole organ there; cmake/sso25_standalone_routing.inl).
    const bool greatOut = greatBus.getWritePointer (0) != nullptr;
    const bool pedalOut = pedalBus.getWritePointer (0) != nullptr;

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
                engine.render (mono.data(), n, tube, nullptr, nullptr, monoR.data());
                // the built-in rotating speaker (Leslie Int.) and the Main's stationary speakers; on
                // External the amplifiers pass through, Main left and Leslie right
                leslie.process (mono.data(), engine.mainAmpRunning() ? monoR.data() : nullptr, left.data(), right.data(), n);
                // the Ensemble's Main and chorus speakers, beside the Leslie (H25-4)
                if (engine.ensembleWrote())
                    for (int i = 0; i < n; ++i) { left[(size_t) i] += ensL[(size_t) i]; right[(size_t) i] += ensR[(size_t) i]; }
                if (haveBuses)
                {
                    writeBus (mainBus, pos, left.data(), right.data(), n);
                    writeBus (greatBus, pos, nullptr, nullptr, n);
                    writeBus (pedalBus, pos, nullptr, nullptr, n);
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
                               monoR.data(), lineGreatR.data());
                // the Ensemble on the main (Swell) line, in stereo
                if (engine.ensembleWrote())
                    for (int i = 0; i < n; ++i) { mono[(size_t) i] += ensL[(size_t) i]; monoR[(size_t) i] += ensR[(size_t) i]; }
                if (pedalOut) writeBus (pedalBus, pos, linePedal.data(), linePedal.data(), n);
                else          writeBus (pedalBus, pos, nullptr, nullptr, n);
                if (greatOut) writeBus (greatBus, pos, lineGreat.data(), lineGreatR.data(), n);
                else
                {
                    writeBus (greatBus, pos, nullptr, nullptr, n);
                    for (int i = 0; i < n; ++i)
                    {
                        const float ped = pedalOut ? 0.0f : linePedal[(size_t) i];
                        mono[(size_t) i] += lineGreat[(size_t) i] + ped;
                        monoR[(size_t) i] += lineGreatR[(size_t) i] + ped;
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

const yup::StringArray& LowreyAudioProcessor::registrationParamIDs()
{
    static const yup::StringArray ids = []
    {
        yup::StringArray a;
        for (auto& t : kSwellTabs)  a.add (t.id);
        for (auto& t : kEffectTabs) a.add (t.id);
        for (auto& t : kGreatTabs)  a.add (t.id);
        for (auto& t : kRockerTabs) if (pedalLevelOfTab (t.id) < 0) a.add (t.id);
        a.add (kParamPedLevel);
        for (auto& t : kLeslieTabs) a.add (t.id);
        a.add (kParamMarimbaRepeat); a.add (kParamRepeatSpeed); a.add (kParamRepeatSync); a.add (kParamRepeatNote);
        a.add (kParamNazard);
        a.add (kParamKinura);
        a.add (kParamHarpSpeed);
        a.add (kParamGlideWhole);
        for (auto* id : kParamBrassVoiceIds) a.add (id);
        for (auto* id : { kParamBrassCancel, kParamBrassSpeed, kParamBrassDepth, kParamBrassVolume, kParamChorus, kParamChorusSpeed }) a.add (id);
        for (auto* id : kParamStringVoiceIds) a.add (id);
        for (auto* id : { kParamStringChorus, kParamStringCancel, kParamStringSustain, kParamStringAnim, kParamStringVolume,
                          kParamStringBalance, kParamStringBass, kParamStringTreble }) a.add (id);
        for (auto* id : { kParamWowOn, kParamWowFull, kParamWowHigh, kParamWowAttack, kParamWowDecay }) a.add (id);
        for (auto* id : { kParamStereoSwell, kParamStereoGreat, kParamStereoTibia, kParamStereoReed }) a.add (id);
        for (auto* id : { kParamPanSwell, kParamPanGreat, kParamPanTibia, kParamPanReed }) a.add (id);
        a.add (kParamEnsemble);
        a.add (kParamEnsembleManual);
        a.add (kParamEnsTibia); a.add (kParamEnsReed);
        a.add (kParamPercussion); a.add (kParamPercLength); a.add (kParamPercVoice); a.add (kParamPlainRepeat);
        for (auto* id : { kParamSymphModel, kParamOrchPreset, kParamOrchOctave, kParamOrchToLower, kParamStringsModel }) a.add (id);
        for (auto* id : kParamH25StringIds) a.add (id);
        for (auto* id : kParamChoirIds) a.add (id);
        a.add (kParamChoirVolume);
        for (auto* id : { kParamStringLow, kParamStringHigh, kParamStringTouchVib, kParamStringManual, kParamStringReverb }) a.add (id);
        for (auto* id : { kParamGenieOn, kParamGenieMcs, kParamGenieRhythm, kParamGenieSync, kParamGenieTempo, kParamGeniePiano,
                          kParamGenieGuitar, kParamGenieBanjo, kParamGenieBass, kParamGenieVolume, kParamGenieBassVolume }) a.add (id);
        for (auto& f : kSynthFaders) a.add (f.id);
        for (auto* id : { kParamSynthWave, kParamSynthFilter, kParamSynthMode, kParamSynthManual, kParamSynthCancel }) a.add (id);
        for (auto* id : { kParamD575Orch, kParamD575Repeat, kParamD575OrchChorus, kParamD575Sustain, kParamD575Vibrato, kParamD575Solo,
                          kParamD575SoloTuning, kParamD575SoloTremDepth, kParamD575SoloTremSpeed, kParamD575SoloVolume, kParamD575DoubleBass }) a.add (id);
        return a;
    }();
    return ids;
}

LowreyAudioProcessor::Registration LowreyAudioProcessor::captureRegistration() const
{
    Registration r;
    for (auto& id : registrationParamIDs())
        if (auto* p = param (id)) r[id] = p->getValue();
    r[kPresetPreampTube] = (float) getPreampTube();
    r[kPresetPowerTube] = (float) getPowerTube();
    r[kPresetSpeaker] = (float) getLeslieSpeaker();
    r[kPresetKeying] = (float) getKeying();
    if (auto* p = param (kParamMidiLayout)) r[kParamMidiLayout] = p->getValue();
    if (auto* p = param (kParamSplitNote)) r[kParamSplitNote] = p->getValue();
    if (auto* p = param (kParamDrive)) r[kParamDrive] = p->getValue();
    return r;
}

// Message thread. The tubes change on the audio thread with a 10 ms crossfade (TubeAmp), as from
// the menu, so a preset with other tubes does not click.
void LowreyAudioProcessor::applyRegistration (const Registration& values)
{
    for (auto& id : registrationParamIDs())
        if (auto* p = param (id))
        {
            const auto it = values.find (id);
            setPlain (id, it != values.end() ? it->second : p->getDefaultValue());
        }
    auto index = [&values] (const char* key)
    {
        const auto it = values.find (key);
        return it != values.end() ? (int) std::lround (it->second) : 0;   // none: the organ's own
    };
    setPreampTube (index (kPresetPreampTube));
    setPowerTube (index (kPresetPowerTube));
    setKeying (index (kPresetKeying));   // none: the Festival's
    if (const auto it = values.find (kPresetSpeaker); it != values.end()) setLeslieSpeaker ((int) std::lround (it->second));
    else setLeslieSpeaker (kSpeakerWhenMissing);   // none (saved before 0.8.4): Jensen legacy
    if (const auto it = values.find (kParamMidiLayout); it != values.end())   // none: as it is
    {
        setPlain (kParamMidiLayout, it->second);
        // the split point goes with the layout; a preset saved before it had one split at C4
        const auto sp = values.find (kParamSplitNote);
        setPlain (kParamSplitNote, sp != values.end() ? sp->second : (float) (kSplitDefaultMidi - kSplitFirstMidi));
    }
    // Drive (owner, 2026-12-19): held by the presets saved since then, by every factory preset and by
    // Init; a user preset saved before it leaves the Drive as it is
    if (const auto it = values.find (kParamDrive); it != values.end()) setPlain (kParamDrive, it->second);
    migrateLegacyStrings();
    migrateStringsModel (values.find (kParamStringsModel) != values.end());
    migrateLegacyBrass();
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
// cleared, so this happens once.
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
// 3.4 kHz; the Orchestral tables above), and the old controls are cleared, so this happens once. Only the
// model that was playing counts: the GAK25H's brass (Symphonizer model 0), the H25-4's Orchestral (1), the
// D575's Orchestral, Solo and Double Bass (2).
void LowreyAudioProcessor::migrateLegacyBrass()
{
    const int model = yup::jlimit (0, 2, (int) std::lround (getPlain (kParamSymphModel)));
    unsigned brass = 0;
    for (int i = 0; i < 4; ++i) if (on (param (kParamBrassVoiceIds[i]))) brass |= 1u << i;
    // the Wow Wow sounded with no preset lit too: then it was the bare keyed tone (as the flat Krumet)
    if (brass == 0 && on (param (kParamWowOn))) brass = 4u;
    const int h25 = model == 1 ? yup::jlimit (0, 16, (int) std::lround (getPlain (kParamOrchPreset))) : 0;
    const int d575 = model == 2 ? yup::jlimit (0, 19, (int) std::lround (getPlain (kParamD575Orch))) : 0;
    const int solo = model == 2 ? yup::jlimit (0, 9, (int) std::lround (getPlain (kParamD575Solo))) : 0;
    const bool bass = model == 2 && on (param (kParamD575DoubleBass));
    if (model != 0) brass = 0;
    const bool cancel = on (param (kParamBrassCancel));
    auto clearOld = [this]
    {
        for (auto* id : kParamBrassVoiceIds) setPlain (id, 0.0f);
        for (auto* id : { kParamWowOn, kParamWowFull, kParamBrassCancel, kParamOrchPreset, kParamOrchToLower, kParamD575Orch,
                          kParamD575Repeat, kParamD575OrchChorus, kParamD575Solo, kParamD575DoubleBass }) setPlain (id, 0.0f);
    };
    if (brass == 0 && h25 == 0 && d575 == 0 && solo == 0 && ! bass) { clearOld(); return; }
    auto set = [this] (const char* id, float v) { setPlain (id, v); };
    // the corner (Hz at C5) to the Cutoff fader: 40 Hz * 2^(8.6 x)
    auto cut = [] (double hz) { return (float) std::clamp (std::log2 (hz / 40.0) / 8.6, 0.0, 1.0); };
    for (auto& f : kSynthFaders) set (f.id, f.def);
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
        // Flugel: a peak near 530 Hz; Cornet: brighter, ~1.6 kHz; Krumet: flat (open); Post: 3.4 kHz
        static constexpr double corner[4] = { 530.0, 1600.0, 9000.0, 3400.0 };
        double c = 0.0; int n = 0;
        for (int i = 0; i < 4; ++i) if (brass & (1u << i)) { c += std::log2 (corner[i]); ++n; }
        set (kParamSynthWave, 0.0f);   // the GAK's divider squares
        set ("synth_cutoff", cut (std::exp2 (c / n)));
        set ("synth_res", (brass & 1u) != 0 ? 0.45f : 0.15f);
        set ("synth_aa", 0.1f); set ("synth_ad", 0.5f); set ("synth_as", 1.0f); set ("synth_ar", 0.25f);
        set ("synth_trem_speed", getPlain (kParamBrassSpeed));
        set ("synth_trem_depth", 0.5f * getPlain (kParamBrassDepth));
        const bool wow = on (param (kParamWowOn));
        set ("synth_env", wow ? (on (param (kParamWowFull)) ? 0.6f : 0.4f) : 0.0f);
        set ("synth_fa", 0.1f + 0.5f * getPlain (kParamWowAttack)); set ("synth_fd", 0.3f + 0.5f * getPlain (kParamWowDecay));
        set ("synth_fs", 0.0f); set ("synth_fr", 0.4f);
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

void LowreyAudioProcessor::setCurrent (const yup::String& name, int factoryIndex, const yup::File& file, bool holdsLayout, bool holdsDrive)
{
    current.name = name;
    current.factory = factoryIndex;
    current.file = file;
    current.values = captureRegistration();
    if (! holdsLayout) { current.values.erase (kParamMidiLayout); current.values.erase (kParamSplitNote); }   // the preset left the layout as it was
    if (! holdsDrive) current.values.erase (kParamDrive);   // an older user preset: the Drive stayed as it was
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool LowreyAudioProcessor::isPresetModified() const
{
    const auto now = captureRegistration();
    for (auto& [id, v] : now)
    {
        // a tab the preset does not hold (saved before it existed) loads at its default, the tubes
        // at the organ's own; the keyboard layout and the Drive stay as they were, so they are not a change
        const auto it = current.values.find (id);
        const auto* p = param (id);
        // the strings' model, missing from a preset saved before it: the one the Symphonizer model brought
        if (it == current.values.end() && id == kParamStringsModel)
        {
            const auto sm = current.values.find (kParamSymphModel);
            if (std::abs ((sm != current.values.end() && sm->second >= 0.5f ? 1.0f : 0.0f) - v) > 1.0e-4f) return true;
            continue;
        }
        const float was = it != current.values.end() ? it->second
                        : (id == kParamMidiLayout || id == kParamSplitNote || id == kParamDrive ? v : id == kPresetSpeaker ? (float) kSpeakerWhenMissing
                                                      : (p != nullptr ? p->getDefaultValue() : 0.0f));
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
        presetList.push_back ({ factory[(size_t) i].name, i, {}, factory[(size_t) i].folder });

    const auto folder = getUserPresetFolder();
    if (! folder.isDirectory()) return;
    std::vector<PresetEntry> user;
    for (const auto& e : yup::RangedDirectoryIterator (folder, true, "*.fxp", yup::File::findFiles))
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
// this order, so Lucy in the Sky comes after Chimes, not after the last book (owner, 2026-12-10).
void LowreyAudioProcessor::makeMenuOrder()
{
    menuOrder.clear();
    const int n = (int) presetList.size();
    for (int i = 0; i < n; ++i)
        if (presetList[(size_t) i].factory >= 0 && presetList[(size_t) i].folder.isEmpty()) menuOrder.push_back (i);
    yup::StringArray folders;
    for (int i = 0; i < n; ++i)
        if (presetList[(size_t) i].factory >= 0 && presetList[(size_t) i].folder.isNotEmpty()) folders.addIfNotAlreadyThere (presetList[(size_t) i].folder);
    for (auto& f : folders)
        for (int i = 0; i < n; ++i)
            if (presetList[(size_t) i].factory >= 0 && presetList[(size_t) i].folder == f) menuOrder.push_back (i);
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
    setCurrent ("Init", -1, {}, false);
}

bool LowreyAudioProcessor::loadPreset (int listIndex)
{
    if (! yup::isPositiveAndBelow (listIndex, (int) presetList.size())) return false;
    const auto e = presetList[(size_t) listIndex];
    if (e.factory >= 0)
    {
        applyRegistration (factory[(size_t) e.factory].values);
        setCurrent (e.name, e.factory, {}, false);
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

// The chunk of our .fxp files is XML with one PARAM per tab, the same as the JUCE version writes:
//   <LowreyPreset name="..." preampTube="12AX7" powerTube="7591"><PARAM id="sw_flute8" value="1"/> ... </LowreyPreset>
// so presets saved by either version load in the other (the JUCE version skips what it does not
// know: the tubes, by name, and the keyboard layout, a PARAM). A float program ('FxCk') is read
// too; it has neither the tubes nor (as it holds every parameter) a layout to take.
bool LowreyAudioProcessor::registrationFromProgram (const fxp::Program& prog, Registration& out, yup::String& error) const
{
    if (prog.fxId != kFxId) { error = "this preset belongs to another plugin"; return false; }
    const auto& ids = registrationParamIDs();
    out.clear();
    if (! prog.isChunk)
    {
        // a program saved by an older version has fewer parameters: new ones are only ever added at the end
        if (prog.params.empty() || prog.params.size() > paramList.size()) { error = "the preset has " + yup::String ((int) prog.params.size()) + " parameters, not " + yup::String ((int) paramList.size()); return false; }
        for (size_t i = 0; i < prog.params.size(); ++i)
            if (auto* p = paramList[i].get(); p != nullptr && ids.contains (p->getID()))
                out[p->getID()] = p->convertToDenormalizedValue (yup::jlimit (0.0f, 1.0f, prog.params[i]));
        return true;
    }
    auto xml = yup::parseXML (prog.chunk.toString());
    if (xml == nullptr) { error = "the preset data is damaged (or a JUCE binary state)"; return false; }
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
    {
        const auto id = e->getStringAttribute ("id");
        if ((ids.contains (id) || id == kPresetKeying || id == kParamMidiLayout || id == kParamSplitNote || id == kParamDrive) && e->hasAttribute ("value")) out[id] = (float) e->getDoubleAttribute ("value");
    }
    if (out.empty()) { error = "the preset holds no tabs"; return false; }
    // a tube this version does not know is left out, so the organ's own is used
    using lowrey::tube::TubeAmp;
    const auto pre = xml->getStringAttribute (kPresetPreampTube), pow = xml->getStringAttribute (kPresetPowerTube);
    if (const int i = TubeAmp::preampTubeIndex (pre.toRawUTF8()); i >= 0) out[kPresetPreampTube] = (float) i;   // removed: the closest
    if (const int i = TubeAmp::powerTubeIndex (pow.toRawUTF8()); i >= 0) out[kPresetPowerTube] = (float) i;   // removed: the 7591
    if (const int i = speakerIndex (xml->getStringAttribute (kPresetSpeaker)); i >= 0) out[kPresetSpeaker] = (float) i;   // none: Jensen legacy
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
    setCurrent (file.getFileNameWithoutExtension(), -1, file, r.count (kParamMidiLayout) > 0, r.count (kParamDrive) > 0);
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
    xml.setAttribute (kPresetPreampTube, lowrey::tube::TubeAmp::preampTubeName (getPreampTube()));
    xml.setAttribute (kPresetPowerTube, lowrey::tube::TubeAmp::powerTubeName (getPowerTube()));
    xml.setAttribute (kPresetSpeaker, speakerName (getLeslieSpeaker()));
    for (auto& [id, v] : captureRegistration())
    {
        if (id == kPresetPreampTube || id == kPresetPowerTube || id == kPresetSpeaker) continue;   // by name, above
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", (double) v);
    }
    const auto text = xml.toString();
    yup::MemoryBlock chunk (text.toRawUTF8(), text.getNumBytesAsUTF8());
    const auto data = fxp::writeChunkProgram (kFxId, 1, (int) paramList.size(), name, chunk);

    if (! file.getParentDirectory().createDirectory() || ! file.replaceWithData (data.getData(), data.getSize()))
    { error = "cannot write " + file.getFullPathName(); return false; }
    setCurrent (name, -1, file);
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
    if (index < 0 || index >= kNumFactoryPresets || index == current.factory) return;
    if (yup::MessageManager::existsAndIsCurrentThread()) loadPreset (index);
    else { pendingProgram = index; triggerAsyncUpdate(); }
}

yup::String LowreyAudioProcessor::getPresetName (int index) const
{
    return yup::isPositiveAndBelow (index, kNumFactoryPresets) ? factory[(size_t) index].name : yup::String();
}

void LowreyAudioProcessor::handleAsyncUpdate()
{
    const int p = pendingProgram.exchange (-1);
    if (p >= 0) loadPreset (p);
}

// ------------------------------------------------------------------------- state
// XML, like the JUCE version's: every parameter, the current preset (to show it and its
// "modified" mark again), the console size and the learned MIDI controls.

yup::Result LowreyAudioProcessor::saveStateIntoMemory (yup::MemoryBlock& data)
{
    yup::XmlElement state ("LowreyState");
    for (auto& p : paramList)
    {
        auto* e = state.createNewChildElement ("PARAM");
        e->setAttribute ("id", p->getID());
        e->setAttribute ("value", (double) p->getValue());
    }
    auto* pr = state.createNewChildElement ("CurrentPreset");
    pr->setAttribute ("name", current.name);
    pr->setAttribute ("factory", current.factory);
    if (current.file != yup::File()) pr->setAttribute ("file", current.file.getFullPathName());
    for (auto& [id, v] : current.values)
    {
        auto* e = pr->createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", (double) v);
        // the tubes also by name: their indices change when a tube is taken out
        using lowrey::tube::TubeAmp;
        if (id == kPresetPreampTube) e->setAttribute ("name", TubeAmp::preampTubeName ((int) std::lround (v)));
        if (id == kPresetPowerTube)  e->setAttribute ("name", TubeAmp::powerTubeName ((int) std::lround (v)));
        if (id == kPresetSpeaker)    e->setAttribute ("name", speakerName ((int) std::lround (v)));
    }
    if (uiScale.load() > 0.0f) state.setAttribute ("uiScale", (double) uiScale.load());
    state.setAttribute ("preampTube", lowrey::tube::TubeAmp::preampTubeName (preampTube.load()));
    state.setAttribute ("powerTube", lowrey::tube::TubeAmp::powerTubeName (powerTube.load()));
    state.setAttribute (kPresetSpeaker, speakerName (leslieSpeaker.load()));
    state.setAttribute (kPresetKeying, keyingName (keying.load()));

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
    migrateLegacyStrings();
    {
        const int si = paramIndex (kParamStringsModel);
        migrateStringsModel (si >= 0 && seen[(size_t) si]);
    }
    migrateLegacyBrass();

    clearMidiMap(); // the learned controls belong to the project: a state without them has none
    if (auto* map = state->getChildByName ("MidiMap"))
        for (auto* t : map->getChildWithTagNameIterator ("Map"))
        {
            const int key = t->getIntAttribute ("key", -1), idx = paramIndex (t->getStringAttribute ("param"));
            if (yup::isPositiveAndBelow (key, kMidiKeys) && idx >= 0)
                midiMap[(size_t) key] = idx | (t->getBoolAttribute ("toggle") ? kToggleFlag : 0);
        }
    if (state->hasAttribute ("uiScale"))
        uiScale = yup::jlimit (0.5f, 3.0f, (float) state->getDoubleAttribute ("uiScale"));
    // The oversampling is the user's now, not the project's (UserSettings). A project saved before
    // that holds its own: the first one opened on a computer without user settings hands it over,
    // so whoever had chosen one keeps it; after that the user's setting wins.
    if (state->hasAttribute ("ampOversampling"))
        lowrey::UserSettings::adoptFromOldProject (state->getIntAttribute ("ampOversampling"));
    // tubes by name; a project without them (or with a name this version does not know) gets the organ's own
    {
        using lowrey::tube::TubeAmp;
        const auto pre = state->getStringAttribute ("preampTube"), pow = state->getStringAttribute ("powerTube");
        int a = 0, b = 0;
        if (const int i = TubeAmp::preampTubeIndex (pre.toRawUTF8()); i >= 0) a = i;   // removed: the closest
        if (const int i = TubeAmp::powerTubeIndex (pow.toRawUTF8()); i >= 0) b = i;   // removed: the 7591
        setPreampTube (a);
        setPowerTube (b);
    }
    // the keying by name; a project without it gets the Festival's
    setKeying (state->getStringAttribute (kPresetKeying) == keyingName (1) ? 1 : 0);
    // the Leslie Internal speaker by name; a project without it (saved before 2026-12-11) gets Jensen legacy
    {
        const int i = speakerIndex (state->getStringAttribute (kPresetSpeaker));
        setLeslieSpeaker (i >= 0 ? i : kSpeakerWhenMissing);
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
            current.values[id] = (float) e->getDoubleAttribute ("value");
            // The preset's tubes (for its "modified" mark) by name; a project saved before the names
            // holds indices into the lists as they were until 2026-12-09.
            using lowrey::tube::TubeAmp;
            static constexpr const char* oldPre[] = { "12AX7", "5751", "12AT7", "12AY7", "12AU7", "6SN7", "300B" };
            static constexpr const char* oldPow[] = { "7591", "6L6GC", "EL34", "6V6GT", "KT66", "KT88" };
            const bool isPre = id == kPresetPreampTube, isPow = id == kPresetPowerTube;
            if (isPre || isPow)
            {
                const int old = yup::jlimit (0, isPre ? 6 : 5, (int) std::lround (e->getDoubleAttribute ("value")));
                const auto name = e->hasAttribute ("name") ? e->getStringAttribute ("name")
                                                           : yup::String (isPre ? oldPre[old] : oldPow[old]);
                const int i = isPre ? TubeAmp::preampTubeIndex (name.toRawUTF8()) : TubeAmp::powerTubeIndex (name.toRawUTF8());
                current.values[id] = (float) yup::jmax (0, i);
            }
            if (id == kPresetSpeaker)
            {
                const int i = speakerIndex (e->getStringAttribute ("name"));
                current.values[id] = (float) (i >= 0 ? i : kSpeakerWhenMissing);
            }
        }
        // 1.0.0 kept the preset's tabs as attributes of CurrentPreset
        for (auto& id : registrationParamIDs())
            if (pr->hasAttribute (id)) current.values[id] = (float) pr->getDoubleAttribute (id);
    }
    else setCurrent ("Init", -1, {}, false);
    // the host shows (and in CLAP keeps its own copy of) every value: it must read them all again
    updateHostDisplay (ChangeDetails().withParameterValuesChanged (true));
    return yup::Result::ok();
}

yup::AudioProcessorEditor* LowreyAudioProcessor::createEditor() { return new LowreyAudioProcessorEditor (*this); }

extern "C" yup::AudioProcessor* createPluginProcessor() { return new LowreyAudioProcessor(); }
