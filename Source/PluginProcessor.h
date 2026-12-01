#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <map>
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

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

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

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void loadFactoryPresets();
    void buildSettings (lowrey::Settings& s) const;
    void handleMidi (const juce::MidiMessage& m);
    void handleAsyncUpdate() override;

    lowrey::Engine engine;
    std::vector<float> mono;

    std::map<juce::String, std::atomic<float>*> raw;
    float rawValue (const char* id) const;
    bool on (const char* id) const { return rawValue (id) > 0.5f; }

    std::array<Preset, kNumPresets> presets;
    std::atomic<int> currentPreset { -1 };
    std::atomic<int> pendingProgram { -1 };

    float ccExpression = 1.0f;
    bool ccGlide = false;
};
