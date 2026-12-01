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

    float ccExpression = 1.0f;
    bool ccGlide = false;
    int lastMidiLayout = -1; // a layout change releases every key, so that no note hangs
};
