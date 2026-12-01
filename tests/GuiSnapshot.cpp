// Development helper: opens the editor off-screen, saves a PNG of it, and runs the processor
// with MIDI to check the plugin path end to end. Not part of the plugin.
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());

    LowreyAudioProcessor proc;
    proc.prepareToPlay (48000.0, 512);
    proc.recallPreset (3);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setVisible (true);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png;
        auto f = out.getChildFile ("gui.png"); f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
        std::printf ("editor %d x %d -> %s\n", ed->getWidth(), ed->getHeight(), f.getFullPathName().toRawUTF8());
    }

    // processBlock with MIDI on all three channels
    juce::AudioBuffer<float> buf (2, 512);
    float peak = 0.0f;
    for (int b = 0; b < 200; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 1) { midi.addEvent (juce::MidiMessage::noteOn (1, 76, (juce::uint8) 100), 10);
                      for (int n : { 52, 55, 60 }) midi.addEvent (juce::MidiMessage::noteOn (2, n, (juce::uint8) 100), 20);
                      midi.addEvent (juce::MidiMessage::noteOn (3, 36, (juce::uint8) 100), 30); }
        if (b == 150) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        proc.processBlock (buf, midi);
        peak = juce::jmax (peak, buf.getMagnitude (0, 0, 512));
    }
    // a block larger than the one announced in prepareToPlay must render without allocating
    juce::AudioBuffer<float> big (2, 2048);
    juce::MidiBuffer late;
    late.addEvent (juce::MidiMessage::noteOn (1, 76, (juce::uint8) 100), 1500); // past the prepared size
    proc.processBlock (big, late);
    const float bigPeak = big.getMagnitude (0, 1500, 548);
    std::printf ("processBlock peak %.3f, oversized block peak %.3f\n", peak, bigPeak);
    if (bigPeak <= 0.0f || ! std::isfinite (bigPeak)) return 1;
    return peak > 0.01f ? 0 : 1;
}
