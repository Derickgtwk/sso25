// Development helper: opens the editor off-screen, saves a PNG of it, and runs the processor
// with MIDI to check the plugin path end to end. Not part of the plugin.
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

using namespace lowrey;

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

    // ---------------------------------------------------------------- parameters as the DAW sees them
    {
        // grouped by section, in the same order and with the same IDs as before the groups
        juce::StringArray expected = LowreyAudioProcessor::registrationParamIDs();
        for (auto* id : { kParamGlide, kParamExpression, kParamMaster, kParamTune, kParamMidiLayout }) expected.add (id);
        juce::StringArray actual;
        for (auto* prm : proc.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) actual.add (r->getParameterID());
        if (actual != expected) { std::printf ("FAIL parameter order changed\n"); return 1; }
        const auto groups = proc.getParameterTree().getSubgroups (false);
        if (groups.size() != 7) { std::printf ("FAIL %d parameter groups\n", groups.size()); return 1; }
        auto* vib = proc.apvts.getParameter ("vib_heavy");
        if (vib->getText (1.0f, 32) != "Heavy" || vib->getText (0.0f, 32) != "Light") { std::printf ("FAIL rocker value text\n"); return 1; }
        std::printf ("parameters: %d in %d groups, rocker text %s / %s\n", actual.size(), groups.size(),
                     vib->getText (0.0f, 32).toRawUTF8(), vib->getText (1.0f, 32).toRawUTF8());
    }

    // ---------------------------------------------------------------- MIDI learn
    {
        LowreyAudioProcessor p;
        p.prepareToPlay (48000.0, 512);
        auto run = [&p] (std::initializer_list<juce::MidiMessage> msgs)
        {
            juce::MidiBuffer midi; int pos = 0;
            for (auto& m : msgs) midi.addEvent (m, pos++);
            juce::AudioBuffer<float> o (2, 512);
            p.processBlock (o, midi);
        };
        auto plain = [&p] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };

        // CC 20 on channel 1 -> Swell Flute 8' (switch: on from 64 up)
        const int flute8 = p.paramIndex ("sw_flute8");
        p.startMidiLearn (flute8);
        run ({ juce::MidiMessage::controllerEvent (1, 20, 100) });
        const int ccKey = LowreyAudioProcessor::midiKey (1, false, 20);
        if (p.getMidiMapParam (ccKey) != flute8 || p.getMidiLearnParam() != -1 || p.takeLearnedKey() != ccKey)
        { std::printf ("FAIL learn CC 20\n"); return 1; }
        if (plain ("sw_flute8") > 0.5f) { std::printf ("FAIL the learning move must not switch the tab\n"); return 1; }
        run ({ juce::MidiMessage::controllerEvent (1, 20, 127) });
        const bool onAfter127 = plain ("sw_flute8") > 0.5f;
        run ({ juce::MidiMessage::controllerEvent (1, 20, 0) });
        if (! onAfter127 || plain ("sw_flute8") > 0.5f) { std::printf ("FAIL CC 20 switch\n"); return 1; }

        // a note on channel 1 -> Vibrato On (toggle); the note no longer plays
        const int vibOn = p.paramIndex ("vib_on");
        p.startMidiLearn (vibOn);
        run ({ juce::MidiMessage::noteOn (1, 98, (juce::uint8) 90) });
        const int noteKey = LowreyAudioProcessor::midiKey (1, true, 98);
        if (p.getMidiMapParam (noteKey) != vibOn || ! p.isMidiToggle (noteKey)) { std::printf ("FAIL learn note\n"); return 1; }
        run ({ juce::MidiMessage::noteOff (1, 98), juce::MidiMessage::noteOn (1, 98, (juce::uint8) 90) });
        const bool vibAfterPress = plain ("vib_on") > 0.5f;
        run ({ juce::MidiMessage::noteOff (1, 98) });
        const bool vibAfterRelease = plain ("vib_on") > 0.5f;
        run ({ juce::MidiMessage::noteOn (1, 98, (juce::uint8) 90) });
        if (! vibAfterPress || ! vibAfterRelease || plain ("vib_on") > 0.5f) { std::printf ("FAIL note toggle\n"); return 1; }

        // a CC on a choice: Pedal Volume follows the CC (0 = Soft, 127 = Full)
        p.startMidiLearn (p.paramIndex (kParamPedLevel));
        run ({ juce::MidiMessage::controllerEvent (2, 21, 64) });
        run ({ juce::MidiMessage::controllerEvent (2, 21, 127) });
        const float full = plain (kParamPedLevel);
        run ({ juce::MidiMessage::controllerEvent (2, 21, 0) });
        if (std::abs (full - 2.0f) > 0.01f || plain (kParamPedLevel) > 0.01f) { std::printf ("FAIL CC on Pedal Volume\n"); return 1; }

        // the mappings travel with the project
        juce::MemoryBlock state;
        p.getStateInformation (state);
        LowreyAudioProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        if (q.getMidiKeys().size() != 3 || q.getMidiMapParam (ccKey) != flute8 || ! q.isMidiToggle (noteKey))
        { std::printf ("FAIL MIDI map in state (%d keys)\n", (int) q.getMidiKeys().size()); return 1; }
        std::printf ("MIDI learn: %s, %s, %s\n", LowreyAudioProcessor::midiKeyName (ccKey).toRawUTF8(),
                     LowreyAudioProcessor::midiKeyName (noteKey).toRawUTF8(),
                     LowreyAudioProcessor::midiKeyName (LowreyAudioProcessor::midiKey (2, false, 21)).toRawUTF8());
        q.forgetMidiKey (ccKey);
        if (q.getMidiKeys().size() != 2) { std::printf ("FAIL forget\n"); return 1; }
        q.clearMidiMap();
        if (! q.getMidiKeys().empty()) { std::printf ("FAIL clear\n"); return 1; }
    }

    // ---------------------------------------------------------------- editor: right-click and the DAW's parameter lookup
    {
        LowreyAudioProcessor p;
        p.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* le = dynamic_cast<LowreyAudioProcessorEditor*> (ed.get());
        TabButton* flute = nullptr;
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (auto* t = dynamic_cast<TabButton*> (ch)) if (t->paramID == "sw_flute8") flute = t;
                find (*ch);
            }
        };
        find (*ed);
        if (flute == nullptr) { std::printf ("FAIL no Flute 8' tab\n"); return 1; }
        if (le->getControlParameterIndex (*flute) != p.paramIndex ("sw_flute8")) { std::printf ("FAIL getControlParameterIndex\n"); return 1; }

        auto click = [&] (juce::ModifierKeys mods)
        {
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            const juce::Point<float> pos (10.0f, 10.0f);
            const auto now = juce::Time::getCurrentTime();
            juce::MouseEvent e (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, flute, flute, now, pos, now, 1, false);
            flute->mouseDown (e);
            flute->mouseUp (e.withNewPosition (pos));
        };
        // a headless run has no screen to open a menu on, so count the calls instead
        int menus = 0;
        flute->onMenu = [&menus] { ++menus; };
        click (juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier));
        if (menus != 1 || p.apvts.getRawParameterValue ("sw_flute8")->load() > 0.5f) { std::printf ("FAIL right-click switched the tab\n"); return 1; }
        click (juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
        if (p.apvts.getRawParameterValue ("sw_flute8")->load() < 0.5f) { std::printf ("FAIL left-click did not switch the tab\n"); return 1; }
        std::printf ("editor: right-click opens the menu, left-click switches; DAW parameter lookup ok\n");
    }
    return 0;
}
