#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace lowrey;

namespace
{
// the parameter name: a two-label tab adds its labels, "Vibrato (Light/Heavy)"
juce::String prettyName (const TabDef& t)
{
    auto n = tabName (t);
    if (*t.up != 0) n << " (" << t.up << "/" << t.dn << ")";
    return n;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout LowreyAudioProcessor::createLayout()
{
    // Parameters come in groups, so that a DAW lists them by section. The order and the IDs are
    // the same as before the groups, so saved projects and automation still find them.
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const int version = 1;

    auto tab = [&] (const TabDef& t, const juce::String& prefix)
    {
        // a two-label tab shows its labels as values (Light / Heavy), a plain tab shows Off / On
        const juce::String up (t.up), dn (t.dn);
        auto attrs = juce::AudioParameterBoolAttributes{};
        if (up.isNotEmpty())
            attrs = attrs.withStringFromValueFunction ([up, dn] (bool v, int) { return v ? dn : up; })
                         .withValueFromStringFunction ([dn] (const juce::String& text)
                                                       { return text.trim().equalsIgnoreCase (dn) || text.trim() == "1"; });
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { t.id, version }, prefix + prettyName (t), false, attrs);
    };
    auto group = [] (const char* id, const char* name)
    {
        return std::make_unique<juce::AudioProcessorParameterGroup> (id, name, " | ");
    };

    auto swell = group ("swell", "Swell");
    for (auto& t : kSwellTabs) swell->addChild (tab (t, "Swell "));

    auto effects = group ("effects", "Special Effects");
    for (auto& t : kEffectTabs) effects->addChild (tab (t, "Effect "));

    auto greatG = group ("great", "Great");
    for (auto& t : kGreatTabs)
    {
        if (isAccompTab (t.id))
            greatG->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { t.id, version }, "Great Accomp 8'",
                                                                            juce::StringArray { "Off", "Soft", "Med." }, 0));
        else
            greatG->addChild (tab (t, "Great "));
    }

    // rocker tabs; the three Pedal Volume tabs share one choice parameter, added after them
    auto vibGlide = group ("vibrato_glide", "Vibrato - Glide");
    auto controls = group ("controls", "Controls");
    auto pedal    = group ("pedal", "Pedal");
    for (int i = 0; i < kNumRockerTabs; ++i)
    {
        const auto& t = kRockerTabs[i];
        if (pedalLevelOfTab (t.id) >= 0) continue;
        (i < kFirstControlRocker ? vibGlide : (i < kFirstPedalRocker ? controls : pedal))->addChild (tab (t, ""));
    }
    pedal->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { kParamPedLevel, version }, "Pedal Volume",
                                                                   juce::StringArray { "Soft", "Med.", "Full" }, 1));

    auto global = group ("global", "Global");
    global->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { kParamGlide, version }, "Glide Switch", false));
    global->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kParamExpression, version }, "Expression",
                                                                   juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f));
    global->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kParamMaster, version }, "Master Volume",
                                                                   juce::NormalisableRange<float> (0.0f, 1.0f), 0.7f));
    global->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kParamTune, version }, "Tuning (cents)",
                                                                   juce::NormalisableRange<float> (-50.0f, 50.0f), 0.0f));
    global->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { kParamMidiLayout, version }, "MIDI Layout",
                                                                    juce::StringArray { "Ch 1 Swell / Ch 2 Great / Ch 3 Pedal",
                                                                                        "One channel, split at C4" }, 0));
    // added last so that no earlier parameter moves
    global->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { kParamClean, version }, "Clean (no saturation)", false));

    layout.add (std::move (swell), std::move (effects), std::move (greatG), std::move (vibGlide),
                std::move (controls), std::move (pedal), std::move (global));
    return layout;
}

LowreyAudioProcessor::LowreyAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LowreyState", createLayout())
{
    auto P = [this] (const char* id)
    {
        auto* v = apvts.getRawParameterValue (id);
        jassert (v != nullptr); // every id used here must exist in createLayout()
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
    ap.clean = P (kParamClean);

    for (auto* prm : getParameters())
        paramList.push_back (dynamic_cast<juce::RangedAudioParameter*> (prm));
    for (auto& m : midiMap) m = -1;
    loadFactoryPresets();
    // a new instance starts on Init; a saved project or preset replaces it in setStateInformation
    for (auto& [id, v] : initRegistration())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    current.values = captureRegistration();
    refreshPresetList();
}

bool LowreyAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void LowreyAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    mono.assign ((size_t) juce::jmax (64, samplesPerBlock), 0.0f);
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
    s.clean = on (ap.clean);
}

// ---------------------------------------------------------------- MIDI learn

juce::String LowreyAudioProcessor::midiKeyName (int key)
{
    const int ch = key / 256 + 1, n = key % 128;
    const bool note = (key % 256) >= 128;
    return (note ? "Note " + juce::MidiMessage::getMidiNoteName (n, true, true, 4) : "CC " + juce::String (n))
           + " ch " + juce::String (ch);
}

int LowreyAudioProcessor::paramIndex (const juce::String& id) const
{
    for (int i = 0; i < (int) paramList.size(); ++i)
        if (paramList[(size_t) i] != nullptr && paramList[(size_t) i]->getParameterID() == id) return i;
    return -1;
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

// A learned CC or note moves its parameter. Runs on the audio thread: the parameter is set
// directly (JUCE passes the change to the host), and nothing is allocated.
bool LowreyAudioProcessor::applyLearned (int key, int value, bool isCc, bool noteOn)
{
    const int map = midiMap[(size_t) key].load();
    if (map < 0) return false;
    auto* p = paramAt (map & 0xffff);
    if (p == nullptr) return true;

    const bool toggle = (map & kToggleFlag) != 0;
    const int prev = lastMidiValue[(size_t) key];
    lastMidiValue[(size_t) key] = (juce::uint8) value;
    const bool stepped = p->isDiscrete() || p->isBoolean();
    const int steps = stepped ? juce::jmax (2, p->getNumSteps()) : 2;

    float norm = p->getValue();
    if (toggle)
    {
        const bool press = isCc ? (value >= 64 && prev < 64) : noteOn;
        if (! press) return true;
        if (stepped)
        {
            const int cur = juce::roundToInt (p->getValue() * (float) (steps - 1));
            norm = (float) ((cur + 1) % steps) / (float) (steps - 1);
        }
        else norm = p->getValue() > 0.5f ? 0.0f : 1.0f;
    }
    else if (isCc) norm = p->isBoolean() ? (value >= 64 ? 1.0f : 0.0f) : (float) value / 127.0f;
    else           norm = noteOn ? 1.0f : 0.0f;

    if (stepped) norm = (float) juce::roundToInt (norm * (float) (steps - 1)) / (float) (steps - 1);
    if (std::abs (p->getValue() - norm) > 1.0e-6f)
        p->setValueNotifyingHost (norm);
    return true;
}

void LowreyAudioProcessor::handleMidi (const juce::MidiMessage& m)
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
                lastMidiValue[(size_t) key] = (juce::uint8) value;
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
            if (note < 36)      { division = Engine::kPedal; key = note - 24; }
            else if (note < 60) { division = Engine::kLower; key = note - kBaseMidi; }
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

void LowreyAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (mono.empty()) { buffer.clear(); return; } // not prepared yet

    Settings s; buildSettings (s); engine.setSettings (s);

    const int layout = on (ap.midiLayout) ? 1 : 0;
    if (layout != lastMidiLayout) { if (lastMidiLayout >= 0) engine.allNotesOff(); lastMidiLayout = layout; }

    auto applyControls = [&]
    {
        engine.setExpression (val (ap.expression) * ccExpression);
        engine.setGlideSwitch (on (ap.glide) || ccGlide);
    };
    applyControls();

    // Render up to sample 'end' in pieces that fit the mono buffer (a host may send a block
    // larger than the one announced in prepareToPlay; nothing is allocated here).
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        while (pos < end)
        {
            const int n = juce::jmin (end - pos, (int) mono.size());
            engine.render (mono.data(), n);
            for (int c = 0; c < buffer.getNumChannels(); ++c)
                buffer.copyFrom (c, pos, mono.data(), n);
            pos += n;
        }
    };

    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, numSamples, meta.samplePosition));
        handleMidi (meta.getMessage());
        applyControls();
    }
    renderTo (numSamples);
}

// ---------------------------------------------------------------- presets

const juce::StringArray& LowreyAudioProcessor::registrationParamIDs()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray a;
        for (auto& t : kSwellTabs)  a.add (t.id);
        for (auto& t : kEffectTabs) a.add (t.id);
        for (auto& t : kGreatTabs)  a.add (t.id);
        for (auto& t : kRockerTabs) if (pedalLevelOfTab (t.id) < 0) a.add (t.id);
        a.add (kParamPedLevel);
        return a;
    }();
    return ids;
}

void LowreyAudioProcessor::loadFactoryPresets()
{
    int n = 0;
    auto make = [this, &n] (const char* name, const char* folder, std::initializer_list<std::pair<const char*, float>> vals)
    {
        jassert (n < kNumFactoryPresets);
        auto& f = factory[(size_t) juce::jmin (n++, kNumFactoryPresets - 1)];
        f.name = name;
        f.folder = folder;
        f.values.clear();
        for (auto& [id, v] : vals) f.values[id] = v;
    };
    // The Festival has no memory pistons, so these first 8 do not come from Lowrey literature. They
    // are starting points; the user saves their own registrations as .fxp files.
    make ("Flutes", "",        { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "vib_on", 1 } });
    make ("Full Solo", "",     { { "sw_flute16", 1 }, { "sw_solo16", 1 }, { "sw_trumpet8", 1 }, { "sw_string8", 1 }, { "sw_solo8", 1 },
                                 { "sw_flute4", 1 }, { "sw_solo4", 1 }, { "sw_piccolo2", 1 }, { "sw_solo2", 1 },
                                 { "gr_accomp8", 2 }, { "gr_diapason8", 1 }, { "gr_solo8", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 },
                                 { "ped_bourdon16", 1 } });
    make ("Trumpet + AOC", "", { { "sw_trumpet8", 1 }, { "sw_solo8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "gr_melodia8", 1 },
                                 { "gr_viola8", 1 }, { "aoc_on", 1 }, { "vib_on", 1 }, { "glide_vibrato", 1 } });
    make ("Vibra-Harp", "",    { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "fx_vibraharp", 1 }, { "fx_sust_on", 1 },
                                 { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "s2g_on", 1 }, { "s2g_full", 1 }, { "vib_on", 1 } });
    make ("Theatre", "",       { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_piccolo2", 1 },
                                 { "sw_quint513", 1 }, { "sw_tonecolor", 1 }, { "gr_accomp8", 1 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 },
                                 { "vib_on", 1 }, { "vib_heavy", 1 }, { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 } });
    make ("Hymn", "",          { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_string4", 1 },
                                 { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "s2g_on", 1 },
                                 { "ped_bourdon16", 1 } });
    make ("Guitar", "",        { { "fx_guitar", 1 }, { "gr_accomp8", 1 }, { "gr_melodia8", 1 },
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
    make ("Diapason", fun,               // p. 12, Rock of Ages; Heritage column (the Lincolnwood has an
                                         // upper Diapason the Festival lacks); both hands on the lower
          { { "gr_solo8", 1 }, { "gr_diapason8", 1 }, { "ped_bourdon16", 1 }, { kParamPedLevel, 0 } });
    make ("Saxophone", fun,              // p. 12, Good Night Ladies
          { { "sw_solo8", 1 }, { "sw_sax8", 1 }, { "gr_trombone8", 1 }, { "gr_englishhorn8", 1 }, { "fx_attack_slow", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 }, { "vib_fast", 1 }, { "vib_heavy", 1 } });
    make ("Oboe", fun,                   // p. 13, Dark Eyes
          { { "sw_solo8", 1 }, { "sw_oboe8", 1 }, { "gr_frenchhorn8", 1 }, { "gr_englishhorn8", 1 },
            { "ped_bourdon16", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 }, { "vib_on", 1 } });
    make ("French Horn", fun,            // p. 14, Bicycle Built for Two; both hands on the lower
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
            { "vib_on", 1 }, { "vib_heavy", 1 }, { "gr_accomp8", 1 }, { "gr_voxhumana8", 1 },
            { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    const char* styles = "Home Organ Styles";
    make ("Moonlight Reeds (AOC)", styles, // clarinet lead over saxes: AOC voices the lower chord under the melody
          { { "sw_solo8", 1 }, { "sw_clarinet8", 1 }, { "sw_sax8", 1 }, { "aoc_on", 1 }, { "vib_on", 1 },
            { "gr_melodia8", 1 }, { "gr_frenchhorn8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 }, { "ped_sust_on", 1 } });
    make ("Musette", styles,             // fast light vibrato for the beating reeds of a musette accordion
          { { "sw_solo8", 1 }, { "fx_accordion", 1 }, { "sw_flute4", 1 }, { "fx_attack_slow", 1 }, { "vib_on", 1 }, { "vib_fast", 1 },
            { "gr_accomp8", 1 }, { "ped_stringbass8", 1 }, { kParamPedLevel, 0 } });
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
    jassert (n == kNumFactoryPresets);
}

LowreyAudioProcessor::Registration LowreyAudioProcessor::captureRegistration() const
{
    Registration r;
    for (auto& id : registrationParamIDs())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
            r[id] = p->convertFrom0to1 (p->getValue());
    return r;
}

void LowreyAudioProcessor::applyRegistration (const Registration& values)
{
    for (auto& id : registrationParamIDs())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        {
            const auto it = values.find (id);
            const float norm = it != values.end() ? p->convertTo0to1 (it->second) : p->getDefaultValue();
            if (std::abs (p->getValue() - norm) < 1.0e-6f) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost (norm);
            p->endChangeGesture();
        }
}

void LowreyAudioProcessor::setCurrent (const juce::String& name, int factoryIndex, const juce::File& file)
{
    current.name = name;
    current.factory = factoryIndex;
    current.file = file;
    current.values = captureRegistration();
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

bool LowreyAudioProcessor::isPresetModified() const
{
    const auto now = captureRegistration();
    for (auto& [id, v] : now)
    {
        const auto it = current.values.find (id);
        if (it == current.values.end() || std::abs (it->second - v) > 1.0e-4f) return true;
    }
    return false;
}

juce::File LowreyAudioProcessor::getUserPresetFolder() const
{
    if (userFolderOverride != juce::File()) return userFolderOverride;
    // the folder keeps the plugin's first name, so presets saved before it was renamed SSO-25 stay in the list
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Lowrey Festival").getChildFile ("Presets");
}

void LowreyAudioProcessor::refreshPresetList()
{
    presetList.clear();
    for (int i = 0; i < kNumFactoryPresets; ++i)
        presetList.push_back ({ factory[(size_t) i].name, i, {}, factory[(size_t) i].folder });

    const auto folder = getUserPresetFolder();
    if (! folder.isDirectory()) return;
    std::vector<PresetEntry> user;
    for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*.fxp", juce::File::findFiles))
    {
        const auto f = e.getFile();
        const auto rel = f.getParentDirectory() == folder ? juce::String() : f.getParentDirectory().getRelativePathFrom (folder);
        user.push_back ({ f.getFileNameWithoutExtension(), -1, f, rel.replaceCharacter ('\\', '/') });
    }
    // top-level presets first, then each subfolder; alphabetical, ignoring case
    std::sort (user.begin(), user.end(), [] (const PresetEntry& a, const PresetEntry& b)
    {
        if (a.folder.isEmpty() != b.folder.isEmpty()) return a.folder.isEmpty();
        const int c = a.folder.compareIgnoreCase (b.folder);
        return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0;
    });
    presetList.insert (presetList.end(), user.begin(), user.end());
}

int LowreyAudioProcessor::getPresetIndex() const
{
    for (int i = 0; i < (int) presetList.size(); ++i)
    {
        const auto& e = presetList[(size_t) i];
        if (e.factory >= 0 ? e.factory == current.factory : (current.file != juce::File() && e.file == current.file)) return i;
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
    if (! juce::isPositiveAndBelow (listIndex, (int) presetList.size())) return false;
    const auto e = presetList[(size_t) listIndex];
    if (e.factory >= 0)
    {
        applyRegistration (factory[(size_t) e.factory].values);
        setCurrent (e.name, e.factory, {});
        return true;
    }
    juce::String error;
    return loadPresetFile (e.file, error);
}

void LowreyAudioProcessor::stepPreset (int delta)
{
    const int n = (int) presetList.size();
    if (n == 0) return;
    const int i = getPresetIndex();
    loadPreset (i < 0 ? (delta > 0 ? 0 : n - 1) : ((i + delta) % n + n) % n);
}

// The chunk of our .fxp files is XML with one PARAM per tab, like the plugin state:
//   <LowreyPreset name="..."><PARAM id="sw_flute8" value="1"/> ... </LowreyPreset>
// A chunk holding the whole plugin state (JUCE binary XML) is read the same way, and so is a
// float program ('FxCk', one value per parameter in the host's order).
bool LowreyAudioProcessor::registrationFromProgram (const fxp::Program& prog, Registration& out, juce::String& error) const
{
    if (prog.fxId != kFxId) { error = "this preset belongs to another plugin"; return false; }
    const auto& ids = registrationParamIDs();
    out.clear();
    if (! prog.isChunk)
    {
        if (prog.params.size() != paramList.size()) { error = "the preset has " + juce::String ((int) prog.params.size()) + " parameters, not " + juce::String ((int) paramList.size()); return false; }
        for (size_t i = 0; i < paramList.size(); ++i)
            if (auto* p = paramList[i]; p != nullptr && ids.contains (p->getParameterID()))
                out[p->getParameterID()] = p->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, prog.params[i]));
        return true;
    }
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (prog.chunk.getData(), (int) prog.chunk.getSize()));
    if (xml == nullptr) xml = juce::parseXML (prog.chunk.toString());
    if (xml == nullptr) { error = "the preset data is damaged"; return false; }
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
    {
        const auto id = e->getStringAttribute ("id");
        if (ids.contains (id) && e->hasAttribute ("value")) out[id] = (float) e->getDoubleAttribute ("value");
    }
    if (out.empty()) { error = "the preset holds no tabs"; return false; }
    return true;
}

bool LowreyAudioProcessor::loadPresetFile (const juce::File& file, juce::String& error)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data)) { error = "cannot read " + file.getFileName(); return false; }
    fxp::Program prog;
    Registration r;
    if (! fxp::read (data, prog, error) || ! registrationFromProgram (prog, r, error)) return false;
    applyRegistration (r);
    setCurrent (file.getFileNameWithoutExtension(), -1, file);
    return true;
}

bool LowreyAudioProcessor::savePresetFile (const juce::File& target, juce::String& error)
{
    const auto file = target.withFileExtension ("fxp");
    const auto name = file.getFileNameWithoutExtension();
    if (name.isEmpty()) { error = "the preset needs a name"; return false; }

    juce::XmlElement xml ("LowreyPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("plugin", JucePlugin_Name);
    xml.setAttribute ("format", 1);
    for (auto& [id, v] : captureRegistration())
    {
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", (double) v);
    }
    const auto text = xml.toString();
    juce::MemoryBlock chunk (text.toRawUTF8(), text.getNumBytesAsUTF8());
    const auto data = fxp::writeChunkProgram (kFxId, 1, (int) paramList.size(), name, chunk);

    if (! file.getParentDirectory().createDirectory() || ! file.replaceWithData (data.getData(), data.getSize()))
    { error = "cannot write " + file.getFullPathName(); return false; }
    setCurrent (name, -1, file);
    refreshPresetList();
    return true;
}

bool LowreyAudioProcessor::deleteUserPreset (const juce::File& file)
{
    if (! file.existsAsFile() || ! (file.moveToTrash() || file.deleteFile())) return false;
    if (current.file == file) { current.file = juce::File(); current.factory = -1; }
    refreshPresetList();
    return true;
}

void LowreyAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= kNumFactoryPresets || index == current.factory) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) loadPreset (index);
    else { pendingProgram = index; triggerAsyncUpdate(); }
}

const juce::String LowreyAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, kNumFactoryPresets) ? factory[(size_t) index].name : juce::String();
}

void LowreyAudioProcessor::handleAsyncUpdate()
{
    const int p = pendingProgram.exchange (-1);
    if (p >= 0) loadPreset (p);
}

// ---------------------------------------------------------------- state

void LowreyAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    // which preset is current, and its tabs as loaded, so that the display and the "modified"
    // mark come back with the project (the tabs themselves are the parameters above)
    juce::ValueTree pr ("CurrentPreset");
    pr.setProperty ("name", current.name, nullptr);
    pr.setProperty ("factory", current.factory, nullptr);
    if (current.file != juce::File()) pr.setProperty ("file", current.file.getFullPathName(), nullptr);
    for (auto& [id, v] : current.values) pr.setProperty (juce::Identifier (id), v, nullptr);
    state.removeChild (state.getChildWithName ("CurrentPreset"), nullptr);
    state.appendChild (pr, nullptr);
    if (uiScale.load() > 0.0f) state.setProperty ("uiScale", uiScale.load(), nullptr);

    auto mapTree = state.getOrCreateChildWithName ("MidiMap", nullptr);
    mapTree.removeAllChildren (nullptr);
    for (int key : getMidiKeys())
        if (auto* prm = paramAt (getMidiMapParam (key)))
        {
            juce::ValueTree t ("Map");
            t.setProperty ("key", key, nullptr);
            t.setProperty ("param", prm->getParameterID(), nullptr);
            t.setProperty ("toggle", isMidiToggle (key), nullptr);
            mapTree.appendChild (t, nullptr);
        }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void LowreyAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;

    state.removeChild (state.getChildWithName ("Presets"), nullptr); // the 8 memories of older versions
    const auto pr = state.getChildWithName ("CurrentPreset");
    if (pr.isValid()) state.removeChild (pr, nullptr);
    // the learned controls belong to the project: a state without them has none
    clearMidiMap();
    auto mapTree = state.getChildWithName ("MidiMap");
    if (mapTree.isValid())
    {
        for (auto t : mapTree)
        {
            const int key = (int) t.getProperty ("key", -1), idx = paramIndex (t.getProperty ("param").toString());
            if (juce::isPositiveAndBelow (key, kMidiKeys) && idx >= 0)
                midiMap[(size_t) key] = idx | ((bool) t.getProperty ("toggle", false) ? kToggleFlag : 0);
        }
        state.removeChild (mapTree, nullptr);
    }
    if (state.hasProperty ("uiScale"))
    {
        uiScale = juce::jlimit (0.5f, 3.0f, (float) state.getProperty ("uiScale"));
        state.removeProperty ("uiScale", nullptr);
    }
    apvts.replaceState (state);

    if (pr.isValid())
    {
        current.name = pr.getProperty ("name", "Init").toString();
        current.factory = juce::jlimit (-1, kNumFactoryPresets - 1, (int) pr.getProperty ("factory", -1));
        current.file = pr.hasProperty ("file") ? juce::File (pr.getProperty ("file").toString()) : juce::File();
        current.values.clear();
        for (auto& id : registrationParamIDs())
            if (pr.hasProperty (juce::Identifier (id))) current.values[id] = (float) pr.getProperty (juce::Identifier (id));
    }
    else setCurrent ("Init", -1, {}); // an older project: its tabs as they are
}

juce::AudioProcessorEditor* LowreyAudioProcessor::createEditor() { return new LowreyAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LowreyAudioProcessor(); }
