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
        auto* le = dynamic_cast<LowreyAudioProcessorEditor*> (ed.get());
        if (le == nullptr) return 1;
        le->prepareWoodNow();
        le->setScale (1.0f);
        ed->setVisible (true);
        auto save = [&] (const juce::String& name, float scale)
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
            juce::PNGImageFormat png;
            auto f = out.getChildFile (name); f.deleteFile();
            juce::FileOutputStream os (f);
            png.writeImageToStream (img, os);
            std::printf ("editor %d x %d -> %s\n", ed->getWidth(), ed->getHeight(), f.getFullPathName().toRawUTF8());
        };
        save ("gui.png", 2.0f);

        // the console scales as a whole and the host keeps the size with the project
        const auto base = le->getBaseSize();
        le->setScale (1.5f);
        if (ed->getWidth() != juce::roundToInt ((float) base.x * 1.5f) || std::abs (proc.getUiScale() - 1.5f) > 0.01f)
        { std::printf ("FAIL scale: %d x %d, stored %.2f\n", ed->getWidth(), ed->getHeight(), proc.getUiScale()); return 1; }
        save ("gui_150.png", 1.0f);
        proc.recallPreset (2);
        save ("gui_full.png", 1.0f);
        le->setScale (1.0f);

        // keys: 5 recalls memory 5, S then 8 stores into memory 8, 0 cancels
        le->keyPressed (juce::KeyPress ('5'));
        if (proc.getCurrentPreset() != 5) { std::printf ("FAIL key 5\n"); return 1; }
        le->keyPressed (juce::KeyPress ('s'));
        le->keyPressed (juce::KeyPress ('8'));
        if (proc.getCurrentPreset() != 8 || proc.getPreset (8).values != proc.getPreset (5).values) { std::printf ("FAIL key S + 8\n"); return 1; }
        le->keyPressed (juce::KeyPress ('0'));
        if (proc.getCurrentPreset() != 0) { std::printf ("FAIL key 0\n"); return 1; }
        proc.recallPreset (3);
    }
    // a reopened editor comes back at the stored size
    proc.setUiScale (1.25f);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* le = dynamic_cast<LowreyAudioProcessorEditor*> (ed.get());
        if (std::abs (le->getScale() - 1.25f) > 0.01f) { std::printf ("FAIL reopen scale %.2f\n", le->getScale()); return 1; }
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
    if (peak <= 0.01f) return 1;

    // every memory is filled, names only real parameters, sounds, and is in the host's program list
    const auto ids = LowreyAudioProcessor::registrationParamIDs();
    if (proc.getNumPrograms() != LowreyAudioProcessor::kNumPresets) { std::printf ("FAIL program count\n"); return 1; }
    for (int n = 1; n <= LowreyAudioProcessor::kNumPresets; ++n)
    {
        const auto& pr = proc.getPreset (n);
        if (! pr.used) { std::printf ("FAIL memory %d empty\n", n); return 1; }
        for (auto& [id, v] : pr.values)
            if (! ids.contains (id)) { std::printf ("FAIL memory %d names unknown tab %s\n", n, id.toRawUTF8()); return 1; }

        LowreyAudioProcessor p;
        p.prepareToPlay (48000.0, 512);
        p.setCurrentProgram (n - 1);
        if (p.getCurrentProgram() != n - 1) { std::printf ("FAIL setCurrentProgram %d\n", n - 1); return 1; }
        float pk = 0.0f;
        for (int b = 0; b < 40; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 1) { midi.addEvent (juce::MidiMessage::noteOn (1, 76, (juce::uint8) 100), 0);
                          midi.addEvent (juce::MidiMessage::noteOn (2, 55, (juce::uint8) 100), 0); }
            juce::AudioBuffer<float> o (2, 512);
            p.processBlock (o, midi);
            pk = juce::jmax (pk, o.getMagnitude (0, 0, 512));
        }
        std::printf ("memory %d \"%s\" peak %.3f\n", n, p.getProgramName (n - 1).toRawUTF8(), pk);
        if (pk <= 0.01f || ! std::isfinite (pk)) { std::printf ("FAIL memory %d silent\n", n); return 1; }
    }
    proc.storePreset (8);
    proc.changeProgramName (7, "My Registration");
    if (proc.getProgramName (7) != "8 My Registration" || proc.getCurrentProgram() != 7) { std::printf ("FAIL store/rename\n"); return 1; }
    return 0;
}
