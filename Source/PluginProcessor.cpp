#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace lowrey;

namespace
{
bool isPedalLevelTab (const char* id)
{
    const juce::String s (id);
    return s == "ped_soft" || s == "ped_med" || s == "ped_full";
}

juce::String prettyName (const TabDef& t)
{
    juce::String n = juce::String (t.name).replace ("-", "");
    if (*t.foot != 0) n << " " << t.foot;
    if (*t.up != 0)   n << " (" << t.up << "/" << t.dn << ")";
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
        if (juce::String (t.id) == "gr_accomp8")
            greatG->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { t.id, version }, "Great Accomp 8'",
                                                                            juce::StringArray { "Off", "Soft", "Med." }, 0));
        else
            greatG->addChild (tab (t, "Great "));
    }

    // rocker tabs: 0..4 vibrato and glide, 5..14 controls, 15..18 pedal (19..21 are ped_level)
    auto vibGlide = group ("vibrato_glide", "Vibrato - Glide");
    auto controls = group ("controls", "Controls");
    auto pedal    = group ("pedal", "Pedal");
    for (int i = 0; i < kNumRockerTabs; ++i)
    {
        const auto& t = kRockerTabs[i];
        if (isPedalLevelTab (t.id)) continue;
        (i < 5 ? vibGlide : (i < 15 ? controls : pedal))->addChild (tab (t, ""));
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
    for (int i = 0; i < kNumSwellTabs; ++i)  ap.swell[i]  = P (kSwellTabs[i].id);
    for (int i = 0; i < kNumEffectTabs; ++i) ap.effect[i] = P (kEffectTabs[i].id);
    for (int i = 0; i < kNumGreatTabs; ++i)  ap.great[i]  = P (kGreatTabs[i].id);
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

    const auto reg = registrationParamIDs();
    for (auto* prm : getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm);
        paramList.push_back (r);
        paramIsRegistration.push_back (r != nullptr && reg.contains (r->getParameterID()));
    }
    for (auto& m : midiMap) m = -1;
    loadFactoryPresets();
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
    for (int i = 0; i < kNumSwellTabs; ++i) s.voice[kVoiceSwellBase + i] = on (ap.swell[i]) ? 1.0f : 0.0f;
    for (int i = 3; i < kNumEffectTabs; ++i) s.voice[kVoiceEffectBase + i - 3] = on (ap.effect[i]) ? 1.0f : 0.0f;
    for (int i = 1; i < kNumGreatTabs; ++i) s.voice[kVoiceGreatBase + i - 1] = on (ap.great[i]) ? 1.0f : 0.0f;
    const int accomp = (int) std::lround (val (ap.great[0])); // gr_accomp8: Off / Soft / Med.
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
    {
        p->setValueNotifyingHost (norm);
        if (paramIsRegistration[(size_t) (map & 0xffff)]) currentPreset = -1;
    }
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
        const int p = m.getProgramChangeNumber();
        if (p <= kNumPresets) { pendingProgram = p; triggerAsyncUpdate(); }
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

juce::StringArray LowreyAudioProcessor::registrationParamIDs()
{
    juce::StringArray ids;
    for (auto& t : kSwellTabs)  ids.add (t.id);
    for (auto& t : kEffectTabs) ids.add (t.id);
    for (auto& t : kGreatTabs)  ids.add (t.id);
    for (auto& t : kRockerTabs) if (! isPedalLevelTab (t.id)) ids.add (t.id);
    ids.add (kParamPedLevel);
    return ids;
}

void LowreyAudioProcessor::loadFactoryPresets()
{
    auto make = [this] (int n, const char* name, std::initializer_list<std::pair<const char*, float>> vals)
    {
        Preset& p = presets[(size_t) n - 1];
        p.name = name; p.used = true; p.values.clear();
        for (auto& id : registrationParamIDs()) p.values[id] = 0.0f;
        p.values[kParamPedLevel] = 1.0f;
        for (auto& [id, v] : vals) p.values[id] = v;
    };
    // The Festival has no memory pistons, so none of these come from Lowrey literature. They are
    // starting points so that every piston does something; SET + piston overwrites any of them.
    make (1, "Flutes",        { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "vib_on", 1 } });
    make (2, "Full Solo",     { { "sw_flute16", 1 }, { "sw_solo16", 1 }, { "sw_trumpet8", 1 }, { "sw_string8", 1 }, { "sw_solo8", 1 },
                                { "sw_flute4", 1 }, { "sw_solo4", 1 }, { "sw_piccolo2", 1 }, { "sw_solo2", 1 },
                                { "gr_accomp8", 2 }, { "gr_diapason8", 1 }, { "gr_solo8", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 },
                                { "ped_bourdon16", 1 } });
    make (3, "Trumpet + AOC", { { "sw_trumpet8", 1 }, { "sw_solo8", 1 }, { "fx_sust_on", 1 }, { "fx_sust_long", 1 }, { "gr_melodia8", 1 },
                                { "gr_viola8", 1 }, { "aoc_on", 1 }, { "vib_on", 1 }, { "glide_vibrato", 1 } });
    make (4, "Vibra-Harp",    { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "fx_vibraharp", 1 }, { "fx_sust_on", 1 },
                                { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "s2g_on", 1 }, { "s2g_full", 1 }, { "vib_on", 1 } });
    make (5, "Theatre",       { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_piccolo2", 1 },
                                { "sw_quint513", 1 }, { "sw_tonecolor", 1 }, { "gr_accomp8", 1 }, { "gr_melodia8", 1 }, { "gr_viola8", 1 },
                                { "vib_on", 1 }, { "vib_heavy", 1 }, { "ped_bourdon16", 1 }, { "ped_stringbass8", 1 } });
    make (6, "Hymn",          { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "sw_flute4", 1 }, { "sw_string4", 1 },
                                { "gr_diapason8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 }, { "s2g_on", 1 },
                                { "ped_bourdon16", 1 } });
    make (7, "Guitar",        { { "fx_guitar", 1 }, { "gr_accomp8", 1 }, { "gr_melodia8", 1 },
                                { "ped_stringbass8", 1 }, { "ped_sust_on", 1 } });
    make (8, "Chimes",        { { "fx_chimes", 1 }, { "sw_flute8", 1 }, { "gr_melodia8", 1 }, { "gr_flute4", 1 },
                                { "ped_bourdon16", 1 } });
}

void LowreyAudioProcessor::recallPreset (int number)
{
    auto setPlain = [this] (const juce::String& id, float plain)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
            p->endChangeGesture();
        }
    };

    if (number == 0)
    {
        for (auto& id : registrationParamIDs()) setPlain (id, id == kParamPedLevel ? 1.0f : 0.0f);
        currentPreset = 0;
        return;
    }
    const Preset& pr = presets[(size_t) juce::jlimit (1, kNumPresets, number) - 1];
    if (! pr.used) return;
    for (auto& [id, v] : pr.values) setPlain (id, v);
    currentPreset = number;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void LowreyAudioProcessor::storePreset (int number)
{
    Preset& pr = presets[(size_t) juce::jlimit (1, kNumPresets, number) - 1];
    pr.used = true;
    pr.name = {};
    pr.values.clear();
    for (auto& id : registrationParamIDs())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
            pr.values[id] = p->convertFrom0to1 (p->getValue());
    currentPreset = number;
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void LowreyAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= kNumPresets || index + 1 == currentPreset.load()) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) recallPreset (index + 1);
    else { pendingProgram = index + 1; triggerAsyncUpdate(); }
}

const juce::String LowreyAudioProcessor::getProgramName (int index)
{
    if (index < 0 || index >= kNumPresets) return {};
    const Preset& pr = presets[(size_t) index];
    const juce::String n (index + 1);
    if (! pr.used) return n + " (empty)";
    return n + " " + (pr.name.isNotEmpty() ? pr.name : juce::String ("User"));
}

void LowreyAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    if (index < 0 || index >= kNumPresets) return;
    presets[(size_t) index].name = newName.trim().substring (0, 24);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void LowreyAudioProcessor::handleAsyncUpdate()
{
    const int p = pendingProgram.exchange (-1);
    if (p >= 0) recallPreset (p);
}

// ---------------------------------------------------------------- state

void LowreyAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    auto presetsTree = state.getOrCreateChildWithName ("Presets", nullptr);
    presetsTree.removeAllChildren (nullptr);
    for (int i = 0; i < kNumPresets; ++i)
    {
        const auto& pr = presets[(size_t) i];
        if (! pr.used) continue;
        juce::ValueTree t ("Preset");
        t.setProperty ("number", i + 1, nullptr);
        t.setProperty ("name", pr.name, nullptr);
        for (auto& [id, v] : pr.values) t.setProperty (juce::Identifier (id), v, nullptr);
        presetsTree.appendChild (t, nullptr);
    }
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

    auto presetsTree = state.getChildWithName ("Presets");
    if (presetsTree.isValid())
    {
        for (auto& p : presets) { p.used = false; p.values.clear(); p.name = {}; }
        for (auto t : presetsTree)
        {
            const int n = (int) t.getProperty ("number");
            if (n < 1 || n > kNumPresets) continue;
            Preset& pr = presets[(size_t) n - 1];
            pr.used = true;
            pr.name = t.getProperty ("name").toString();
            for (auto& id : registrationParamIDs())
                if (t.hasProperty (juce::Identifier (id))) pr.values[id] = (float) t.getProperty (juce::Identifier (id));
        }
        state.removeChild (presetsTree, nullptr);
    }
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
}

juce::AudioProcessorEditor* LowreyAudioProcessor::createEditor() { return new LowreyAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LowreyAudioProcessor(); }
