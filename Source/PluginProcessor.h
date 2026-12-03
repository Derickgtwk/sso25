#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <map>
#include <vector>
#include "TabDefs.h"
#include "FxpFile.h"
#include "dsp/LowreyEngine.h"

namespace lowrey
{
// A tab's printed name without its hyphenation marks, then its footage: "Trombone 16'".
inline juce::String tabName (const TabDef& t)
{
    juce::String n = juce::String (t.name).removeCharacters ("-");
    if (*t.foot != 0) n << " " << t.foot;
    return n;
}
} // namespace lowrey

class LowreyAudioProcessor : public juce::AudioProcessor,
                             private juce::AsyncUpdater
{
public:
    LowreyAudioProcessor();
    ~LowreyAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock; // the double-precision overload stays JUCE's default

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    // The factory presets are the host's program list. MIDI Program Change n picks entry n of the
    // whole preset list (factory presets first, then the user presets). New factory presets go at
    // the end, because a saved project names its preset by factory index.
    int getNumPrograms() override { return kNumFactoryPresets; }
    int getCurrentProgram() override { return juce::jmax (0, current.factory); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---------------------------------------------------------------- presets
    // As in most plugins: one current preset, picked from a list (the factory presets, then the
    // user's .fxp files), stepped with arrows, saved and loaded as VST 2 program files (.fxp).
    // A preset holds the registration: every tab, every rocker and the pedal level.
    // folder: the submenu of BROWSE (a user preset's subfolder, or a factory preset's book).
    using Registration = std::map<juce::String, float>; // parameter ID -> plain value
    struct PresetEntry { juce::String name; int factory = -1; juce::File file; juce::String folder; };
    static constexpr int kNumFactoryPresets = 8 + 29 + 8 + 8 + 4 + 6; // the plugin's own 8, Fun with the Lowrey Organ's 29, 8 more of mine, Mark Laub's 8, Music of Hawaii's 4, 3 + 3 from Melody Masterpieces and Famous Song Hits

    // message thread only
    const std::vector<PresetEntry>& getPresetList() const noexcept { return presetList; }
    void refreshPresetList();
    juce::File getUserPresetFolder() const;
    void setUserPresetFolder (const juce::File& folder) { userFolderOverride = folder; refreshPresetList(); }

    void initPreset();                                  // the Init registration (initRegistration)
    static const Registration& initRegistration();      // what a new instance starts with
    bool loadPreset (int listIndex);
    void stepPreset (int delta);                        // the arrows: wraps round the list
    bool savePresetFile (const juce::File& file, juce::String& error);
    bool loadPresetFile (const juce::File& file, juce::String& error);
    bool deleteUserPreset (const juce::File& file);     // to the bin

    juce::String getPresetName() const { return current.name; }
    juce::File getPresetFile() const   { return current.file; } // the user preset's file, if it is one
    int getPresetIndex() const;                         // in getPresetList(), or -1
    bool isPresetModified() const;                      // tabs moved since the preset was loaded or saved
    void applyPendingProgramChange() { handleUpdateNowIfNeeded(); } // a MIDI Program Change, now (tests)

    static constexpr int kFxId = fxp::fourCC ("Lfst"); // the PLUGIN_CODE in CMakeLists.txt

    const Registration& getFactoryPreset (int i) const { return factory[(size_t) juce::jlimit (0, kNumFactoryPresets - 1, i)].values; }
    Registration captureRegistration() const;
    void applyRegistration (const Registration&);       // tabs it does not name go to their default

    static const juce::StringArray& registrationParamIDs(); // every tab, every rocker and the pedal level

    // Console size chosen by the user (editor scale), kept with the project. 0 = not chosen yet.
    float getUiScale() const noexcept   { return uiScale.load(); }
    void setUiScale (float s) noexcept  { uiScale = s; }

    // ---------------------------------------------------------------- MIDI learn
    // Any CC (0..119) or note, on any channel, can drive one parameter. A learned note no longer
    // plays the organ. Switch mode: CC >= 64 = on (or the CC sets the value), note held = on.
    // Toggle mode: each press (CC rising past 64, or a note on) flips the tab or steps a choice.
    // Mappings are kept with the DAW project.
    static constexpr int kMidiKeys = 16 * 256; // (channel - 1) * 256 + (note ? 128 : 0) + number
    static int midiKey (int channel, bool note, int number) noexcept { return (channel - 1) * 256 + (note ? 128 : 0) + number; }
    static juce::String midiKeyName (int key);   // "CC 20 ch 1", "Note C4 ch 16"

    void startMidiLearn (int paramIndex) noexcept { learnParam = paramIndex; }
    void cancelMidiLearn() noexcept               { learnParam = -1; }
    int getMidiLearnParam() const noexcept        { return learnParam.load(); }
    int takeLearnedKey() noexcept                 { return learnedKey.exchange (-1); } // last key learned, for the display

    int getMidiMapParam (int key) const noexcept  { const int v = midiMap[(size_t) key].load(); return v < 0 ? -1 : (v & 0xffff); }
    bool isMidiToggle (int key) const noexcept    { const int v = midiMap[(size_t) key].load(); return v >= 0 && (v & kToggleFlag) != 0; }
    void setMidiToggle (int key, bool toggle) noexcept;
    void forgetMidiKey (int key) noexcept         { midiMap[(size_t) key] = -1; }
    void clearMidiMap() noexcept                  { for (auto& m : midiMap) m = -1; }
    std::vector<int> getMidiKeys (int paramIndex = -1) const; // all mapped keys, or those of one parameter

    // Parameter by host index (the order of createLayout()).
    juce::RangedAudioParameter* paramAt (int index) const noexcept
    {
        return juce::isPositiveAndBelow (index, (int) paramList.size()) ? paramList[(size_t) index] : nullptr;
    }
    int paramIndex (const juce::String& id) const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void loadFactoryPresets();
    void buildSettings (lowrey::Settings& s) const;
    void handleMidi (const juce::MidiMessage& m);
    void handleAsyncUpdate() override;

    lowrey::Engine engine;
    std::vector<float> mono;

    // Parameter values read on the audio thread. The pointers are looked up once, in the
    // constructor, so that processBlock never builds a juce::String or searches a map
    // (both allocate or lock, which the audio thread must not do).
    struct AudioParams
    {
        std::atomic<float>* voice[lowrey::kNumVoices] {}; // the tab of each engine voice
        std::atomic<float> *sustOn {}, *sustLong {}, *attackSlow {}, *vibOn {}, *vibHeavy {}, *vibFast {},
                           *glideVibrato {}, *glideAuto {}, *aocOn {}, *aocFull {}, *s2gOn {}, *s2gFull {},
                           *swellTrem {}, *swellCancel {}, *swellVolFull {}, *greatVolFull {}, *organVolSolo {},
                           *brillianceFull {}, *pedBourdon {}, *pedStringBass {}, *pedSustOn {}, *pedSustLong {},
                           *pedLevel {}, *glide {}, *expression {}, *master {}, *tune {}, *midiLayout {}, *clean {};
    } ap;
    static float val (const std::atomic<float>* p) noexcept { return p != nullptr ? p->load() : 0.0f; }
    static bool on (const std::atomic<float>* p) noexcept   { return val (p) > 0.5f; }

    struct Factory { juce::String name, folder; Registration values; };
    struct Current { juce::String name { "Init" }; int factory = -1; juce::File file; Registration values; };
    std::array<Factory, kNumFactoryPresets> factory;
    std::vector<PresetEntry> presetList;
    Current current;
    juce::File userFolderOverride;
    std::atomic<int> pendingProgram { -1 };
    void setCurrent (const juce::String& name, int factoryIndex, const juce::File& file);
    bool registrationFromProgram (const fxp::Program&, Registration&, juce::String& error) const;
    std::atomic<float> uiScale { 0.0f };

    static constexpr int kToggleFlag = 0x10000;
    std::array<std::atomic<int>, kMidiKeys> midiMap; // -1 = free, else parameter index | kToggleFlag
    std::array<juce::uint8, kMidiKeys> lastMidiValue {}; // audio thread only: last CC value / note state per key
    std::atomic<int> learnParam { -1 }, learnedKey { -1 };
    std::vector<juce::RangedAudioParameter*> paramList;
    bool applyLearned (int key, int value, bool isCc, bool noteOn); // audio thread

    float ccExpression = 1.0f;
    bool ccGlide = false;
    int lastMidiLayout = -1; // a layout change releases every key, so that no note hangs
};
