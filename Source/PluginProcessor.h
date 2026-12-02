#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <map>
#include <vector>
#include "TabDefs.h"
#include "dsp/LowreyEngine.h"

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

    // The 8 memories are also the host's program list (program i = memory i + 1), so that a
    // DAW's preset menu can recall them. MIDI Program Change keeps 0 = cancel, 1..8 = memories.
    int getNumPrograms() override { return kNumPresets; }
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load() - 1); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---------------------------------------------------------------- presets (8 memories + 0 = cancel)
    static constexpr int kNumPresets = 8;
    struct Preset { juce::String name; std::map<juce::String, float> values; bool used = false; };

    void recallPreset (int number);              // message thread; 0 = all tabs off
    void storePreset (int number);               // message thread
    const Preset& getPreset (int number) const   { return presets[(size_t) juce::jlimit (1, kNumPresets, number) - 1]; }
    int getCurrentPreset() const                 { return currentPreset.load(); }
    void clearCurrentPreset()                    { currentPreset = -1; }

    static juce::StringArray registrationParamIDs();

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
        std::atomic<float>* swell[lowrey::kNumSwellTabs] {};
        std::atomic<float>* effect[lowrey::kNumEffectTabs] {};
        std::atomic<float>* great[lowrey::kNumGreatTabs] {};
        std::atomic<float> *sustOn {}, *sustLong {}, *attackSlow {}, *vibOn {}, *vibHeavy {}, *vibFast {},
                           *glideVibrato {}, *glideAuto {}, *aocOn {}, *aocFull {}, *s2gOn {}, *s2gFull {},
                           *swellTrem {}, *swellCancel {}, *swellVolFull {}, *greatVolFull {}, *organVolSolo {},
                           *brillianceFull {}, *pedBourdon {}, *pedStringBass {}, *pedSustOn {}, *pedSustLong {},
                           *pedLevel {}, *glide {}, *expression {}, *master {}, *tune {}, *midiLayout {};
    } ap;
    static float val (const std::atomic<float>* p) noexcept { return p != nullptr ? p->load() : 0.0f; }
    static bool on (const std::atomic<float>* p) noexcept   { return val (p) > 0.5f; }

    std::array<Preset, kNumPresets> presets;
    std::atomic<int> currentPreset { -1 };
    std::atomic<int> pendingProgram { -1 };
    std::atomic<float> uiScale { 0.0f };

    static constexpr int kToggleFlag = 0x10000;
    std::array<std::atomic<int>, kMidiKeys> midiMap; // -1 = free, else parameter index | kToggleFlag
    std::array<juce::uint8, kMidiKeys> lastMidiValue {}; // audio thread only: last CC value / note state per key
    std::atomic<int> learnParam { -1 }, learnedKey { -1 };
    std::vector<juce::RangedAudioParameter*> paramList;
    std::vector<bool> paramIsRegistration;
    bool applyLearned (int key, int value, bool isCc, bool noteOn); // audio thread

    float ccExpression = 1.0f;
    bool ccGlide = false;
    int lastMidiLayout = -1; // a layout change releases every key, so that no note hangs
};
