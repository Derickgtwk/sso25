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
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    int version = 1;

    auto addBool = [&] (const TabDef& t, const juce::String& prefix)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { t.id, version },
                                                                prefix + prettyName (t), false));
    };

    for (auto& t : kSwellTabs)  addBool (t, "Swell ");
    for (auto& t : kEffectTabs) addBool (t, "Effect ");
    for (auto& t : kGreatTabs)
    {
        if (juce::String (t.id) == "gr_accomp8")
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { t.id, version }, "Great Accomp 8'",
                                                                      juce::StringArray { "Off", "Soft", "Med." }, 0));
        else
            addBool (t, "Great ");
    }
    for (auto& t : kRockerTabs)
        if (! isPedalLevelTab (t.id)) addBool (t, "");

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { kParamPedLevel, version }, "Pedal Volume",
                                                              juce::StringArray { "Soft", "Med.", "Full" }, 1));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { kParamGlide, version }, "Glide Switch", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kParamExpression, version }, "Expression",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kParamMaster, version }, "Master Volume",
                                                             juce::NormalisableRange<float> (0.0f, 1.0f), 0.7f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { kParamTune, version }, "Tuning (cents)",
                                                             juce::NormalisableRange<float> (-50.0f, 50.0f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { kParamMidiLayout, version }, "MIDI Layout",
                                                              juce::StringArray { "Ch 1 Swell / Ch 2 Great / Ch 3 Pedal",
                                                                                  "One channel, split at C4" }, 0));
    return layout;
}

LowreyAudioProcessor::LowreyAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LowreyState", createLayout())
{
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<juce::RangedAudioParameter*> (p))
            raw[wp->getParameterID()] = apvts.getRawParameterValue (wp->getParameterID());
    loadFactoryPresets();
}

float LowreyAudioProcessor::rawValue (const char* id) const
{
    auto it = raw.find (id);
    return it != raw.end() && it->second != nullptr ? it->second->load() : 0.0f;
}

bool LowreyAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void LowreyAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    mono.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    Settings s; buildSettings (s); engine.setSettings (s);
}

void LowreyAudioProcessor::buildSettings (Settings& s) const
{
    for (int i = 0; i < kNumSwellTabs; ++i) s.voice[kVoiceSwellBase + i] = on (kSwellTabs[i].id) ? 1.0f : 0.0f;
    for (int i = 3; i < kNumEffectTabs; ++i) s.voice[kVoiceEffectBase + i - 3] = on (kEffectTabs[i].id) ? 1.0f : 0.0f;
    for (int i = 1; i < kNumGreatTabs; ++i) s.voice[kVoiceGreatBase + i - 1] = on (kGreatTabs[i].id) ? 1.0f : 0.0f;
    const int accomp = (int) std::lround (rawValue ("gr_accomp8"));
    s.voice[kVoiceAccomp] = accomp == 0 ? 0.0f : (accomp == 1 ? 0.6f : 1.0f);

    s.sustOn = on ("fx_sust_on");      s.sustLong = on ("fx_sust_long");   s.attackSlow = on ("fx_attack_slow");
    s.vibOn = on ("vib_on");           s.vibHeavy = on ("vib_heavy");      s.vibFast = on ("vib_fast");
    s.glideVibrato = on ("glide_vibrato"); s.glideAuto = on ("glide_auto");
    s.aocOn = on ("aoc_on");           s.aocFull = on ("aoc_full");
    s.s2gOn = on ("s2g_on");           s.s2gFull = on ("s2g_full");
    s.swellTrem = on ("swell_trem");   s.swellCancel = on ("swell_cancel");
    s.swellVolFull = on ("swell_vol_full"); s.greatVolFull = on ("great_vol_full");
    s.organVolSolo = on ("organ_vol_solo"); s.brillianceFull = on ("brilliance_full");
    s.pedBourdon = on ("ped_bourdon16"); s.pedStringBass = on ("ped_stringbass8");
    s.pedSustOn = on ("ped_sust_on");  s.pedSustLong = on ("ped_sust_long");
    s.pedLevel = (int) std::lround (rawValue (kParamPedLevel));
    s.tuneCents = rawValue (kParamTune);
    s.master = rawValue (kParamMaster);
}

void LowreyAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    const bool split = rawValue (kParamMidiLayout) > 0.5f;
    const int ch = m.getChannel();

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
    if ((int) mono.size() < numSamples) mono.resize ((size_t) numSamples);

    Settings s; buildSettings (s); engine.setSettings (s);

    auto applyControls = [&]
    {
        engine.setExpression (rawValue (kParamExpression) * ccExpression);
        engine.setGlideSwitch (on (kParamGlide) || ccGlide);
    };
    applyControls();

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, numSamples, meta.samplePosition);
        if (t > pos) { engine.render (mono.data() + pos, t - pos); pos = t; }
        handleMidi (meta.getMessage());
        applyControls();
    }
    if (numSamples > pos) engine.render (mono.data() + pos, numSamples - pos);

    for (int c = 0; c < buffer.getNumChannels(); ++c)
        buffer.copyFrom (c, 0, mono.data(), numSamples);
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
    make (1, "Flutes",        { { "sw_flute16", 1 }, { "sw_flute8", 1 }, { "sw_flute4", 1 }, { "vib_on", 1 } });
    make (2, "Full Solo",     { { "sw_solo16", 1 }, { "sw_solo8", 1 }, { "sw_solo4", 1 }, { "sw_solo2", 1 },
                                { "gr_accomp8", 2 }, { "gr_solo8", 1 }, { "vib_on", 1 }, { "vib_heavy", 1 }, { "ped_bourdon16", 1 } });
    make (3, "Trumpet + AOC", { { "sw_trumpet8", 1 }, { "sw_solo8", 1 }, { "fx_sust_long", 1 }, { "gr_melodia8", 1 },
                                { "gr_viola8", 1 }, { "aoc_on", 1 }, { "vib_on", 1 }, { "glide_vibrato", 1 } });
    make (4, "Vibra-Harp",    { { "sw_flute8", 1 }, { "sw_string8", 1 }, { "fx_vibraharp", 1 }, { "fx_sust_on", 1 },
                                { "gr_melodia8", 1 }, { "gr_solo4", 1 }, { "s2g_on", 1 }, { "s2g_full", 1 }, { "vib_on", 1 } });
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
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* LowreyAudioProcessor::createEditor() { return new LowreyAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LowreyAudioProcessor(); }
