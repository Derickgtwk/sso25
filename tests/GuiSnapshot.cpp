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

    // user presets go to a scratch folder, never to the Documents folder
    const auto presetDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lowrey-preset-test");
    presetDir.deleteRecursively();

    LowreyAudioProcessor proc;
    proc.setUserPresetFolder (presetDir);
    proc.prepareToPlay (48000.0, 512);
    proc.loadPreset (2);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* le = dynamic_cast<LowreyAudioProcessorEditor*> (ed.get());
        if (le == nullptr) return 1;
        le->prepareTexturesNow();
        le->setScale (1.0f);
        ed->setVisible (true);

        // How long a repaint takes. The first one draws the console into its cache image and every
        // tab into its own; after that a repaint only copies them (it took 70-260 ms before, and
        // 6 ms for the area of one tab, which froze the window when many tabs changed).
        {
            juce::Image im (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
            auto timePaint = [&] (juce::Rectangle<int> clip)
            {
                juce::Graphics g (im);
                g.reduceClipRegion (clip);
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                ed->paintEntireComponent (g, true);
                return juce::Time::getMillisecondCounterHiRes() - t0;
            };
            const double first = timePaint (ed->getLocalBounds()), again = timePaint (ed->getLocalBounds());
            const double tab = timePaint ({ ed->getWidth() / 3, ed->getHeight() / 5, 50, 110 });
            std::printf ("info: repaint: first %.1f ms (fills the caches), again %.1f ms, one tab's area %.2f ms\n", first, again, tab);
        }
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
        proc.loadPreset (1);
        save ("gui_full.png", 1.0f);
        le->setScale (1.0f);

        // the arrow keys step through the list and wrap round
        proc.loadPreset (0);
        le->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        if (proc.getPresetIndex() != 1) { std::printf ("FAIL right arrow\n"); return 1; }
        le->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
        le->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
        if (proc.getPresetIndex() != LowreyAudioProcessor::kNumFactoryPresets - 1) { std::printf ("FAIL left arrow wrap\n"); return 1; }
        proc.loadPreset (2);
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

    // every factory preset names only real parameters, sounds, and is in the host's program list
    const auto ids = LowreyAudioProcessor::registrationParamIDs();
    if (proc.getNumPrograms() != LowreyAudioProcessor::kNumFactoryPresets) { std::printf ("FAIL program count\n"); return 1; }
    {
        // names are unique (the display and the host show only the name); the plugin's own 8 come
        // first and sit at the top of the menu, the book's follow in their submenus
        juce::StringArray names;
        for (int n = 0; n < LowreyAudioProcessor::kNumFactoryPresets; ++n) names.addIfNotAlreadyThere (proc.getProgramName (n));
        if (names.size() != LowreyAudioProcessor::kNumFactoryPresets) { std::printf ("FAIL two factory presets share a name\n"); return 1; }
        const auto& list = proc.getPresetList();
        int fun = 0, fx = 0, mine = 0, laub = 0, hawaii = 0, classics = 0, famous = 0;
        for (int n = 0; n < LowreyAudioProcessor::kNumFactoryPresets; ++n)
        {
            const auto& f = list[(size_t) n].folder;
            if ((n < 8) != f.isEmpty()) { std::printf ("FAIL factory preset %d folder \"%s\"\n", n, f.toRawUTF8()); return 1; }
            fun += f == "Fun with the Lowrey Organ" ? 1 : 0;
            fx += f == "Additional Special Effects" ? 1 : 0;
            mine += f == "Hawaiian" || f == "Home Organ Styles" ? 1 : 0;
            laub += f == "Sing Along with Mitch" ? 1 : 0;
            hawaii += f == "Music of Hawaii" ? 1 : 0;
            classics += f == "Melody Masterpieces" ? 1 : 0;
            famous += f == "Famous Song Hits" ? 1 : 0;
        }
        if (fun != 23 || fx != 6 || mine != 8 || laub != 8 || hawaii != 4 || classics != 3 || famous != 3)
        { std::printf ("FAIL book presets %d + %d, mine %d, Laub %d, Hawaii %d, classics %d, famous %d\n",
                       fun, fx, mine, laub, hawaii, classics, famous); return 1; }
        // spot checks against the book (Lincolnwood column, Festival tab names)
        auto has = [&] (const char* name, const char* id, float v)
        {
            for (int n = 0; n < LowreyAudioProcessor::kNumFactoryPresets; ++n)
                if (proc.getProgramName (n) == name)
                {
                    const auto& r = proc.getFactoryPreset (n);
                    const auto it = r.find (id);
                    return it != r.end() && it->second == v;
                }
            return false;
        };
        if (! has ("Theatre Organ", "s2g_full", 1) || ! has ("Theatre Organ", "organ_vol_solo", 1) || ! has ("Clarinet", "gr_diapason8", 1)
            || ! has ("Steel Guitar", kParamPedLevel, 1) || ! has ("Trumpet", "fx_attack_slow", 1) || ! has ("Echo Chamber", "sw_solo16", 1)
            || ! has ("My Buddy", "sw_cello16", 1) || ! has ("My Buddy", "ped_sust_long", 1) || ! has ("Carolina in the Morning", "gr_solo4", 1)
            || ! has ("Hawaiian Guitar", "swell_vol_full", 1) || ! has ("Hawaiian Guitar 4'", "gr_voxhumana8", 1)
            || ! has ("Polonaise", "sw_trombone16", 1) || ! has ("Melodie", "s2g_on", 1) || ! has ("Clair de Lune", kParamPedLevel, 0)
            || ! has ("Cocktails for Two", "fx_attack_slow", 1) || ! has ("To Each His Own", "fx_vibraharp", 1))
        { std::printf ("FAIL book registrations\n"); return 1; }
    }
    for (int n = 0; n < LowreyAudioProcessor::kNumFactoryPresets; ++n)
    {
        for (auto& [id, v] : proc.getFactoryPreset (n))
            if (! ids.contains (id)) { std::printf ("FAIL preset %d names unknown tab %s\n", n, id.toRawUTF8()); return 1; }

        LowreyAudioProcessor p;
        p.setUserPresetFolder (presetDir);
        p.prepareToPlay (48000.0, 512);
        p.setCurrentProgram (n);
        if (p.getCurrentProgram() != n || p.getPresetName() != p.getProgramName (n) || p.isPresetModified())
        { std::printf ("FAIL setCurrentProgram %d\n", n); return 1; }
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
        std::printf ("preset %d \"%s\" peak %.3f\n", n + 1, p.getProgramName (n).toRawUTF8(), pk);
        if (pk <= 0.01f || ! std::isfinite (pk)) { std::printf ("FAIL preset %d silent\n", n + 1); return 1; }
    }

    // ---------------------------------------------------------------- preset files (.fxp)
    {
        auto plain = [&proc] (const char* id) { auto* p = proc.apvts.getParameter (id); return p->convertFrom0to1 (p->getValue()); };
        auto flip = [&proc] (const char* id, float v) { proc.apvts.getParameter (id)->setValueNotifyingHost (v); };

        proc.loadPreset (2); // Trumpet + AOC
        if (proc.isPresetModified() || proc.getPresetName() != "Trumpet + AOC") { std::printf ("FAIL load factory preset\n"); return 1; }
        flip ("sw_flute8", 1.0f);
        if (! proc.isPresetModified()) { std::printf ("FAIL modified mark\n"); return 1; }

        juce::String error;
        const auto file = presetDir.getChildFile ("My Registration.fxp");
        if (! proc.savePresetFile (file, error) || proc.isPresetModified() || proc.getPresetName() != "My Registration")
        { std::printf ("FAIL save: %s\n", error.toRawUTF8()); return 1; }
        juce::MemoryBlock bytes;
        file.loadFileAsData (bytes);
        juce::MemoryInputStream in (bytes, false);
        const int magic = in.readIntBigEndian(); in.readIntBigEndian();
        const int kind = in.readIntBigEndian(); in.readIntBigEndian();
        const int fxId = in.readIntBigEndian();
        if (magic != fxp::fourCC ("CcnK") || kind != fxp::fourCC ("FPCh") || fxId != fxp::fourCC ("Lfst"))
        { std::printf ("FAIL fxp header\n"); return 1; }
        if (proc.getPresetList().size() != (size_t) LowreyAudioProcessor::kNumFactoryPresets + 1
            || proc.getPresetIndex() != LowreyAudioProcessor::kNumFactoryPresets)
        { std::printf ("FAIL user preset not listed\n"); return 1; }

        // Init (owner, 2026-12-03): Swell flutes but the 4', Quint + Tone Color, Great Melodia + Flute 4',
        // volume tabs Full / Solo, Brilliance Full
        auto isInit = [] (LowreyAudioProcessor& pr)
        {
            auto pl = [&pr] (const char* id) { auto* p = pr.apvts.getParameter (id); return p->convertFrom0to1 (p->getValue()); };
            for (auto* id : { "sw_flute16", "sw_flute8", "sw_piccolo2", "sw_quint513", "sw_tonecolor", "gr_melodia8", "gr_flute4",
                              "swell_vol_full", "great_vol_full", "organ_vol_solo", "brilliance_full" })
                if (pl (id) != 1.0f) return false;
            for (auto* id : { "sw_flute4", "sw_trumpet8", "sw_solo8", "gr_diapason8", "vib_on", "aoc_on", "ped_bourdon16" })
                if (pl (id) != 0.0f) return false;
            return pl (kParamPedLevel) == 1.0f && pl (kParamClean) == 0.0f;
        };
        proc.initPreset();
        if (! isInit (proc) || proc.isPresetModified() || proc.getPresetName() != "Init") { std::printf ("FAIL init\n"); return 1; }
        {
            LowreyAudioProcessor fresh; // a new instance starts on Init, unmodified
            if (! isInit (fresh) || fresh.isPresetModified() || fresh.getPresetName() != "Init") { std::printf ("FAIL new instance is not Init\n"); return 1; }
        }
        if (! proc.loadPresetFile (file, error) || plain ("sw_flute8") != 1.0f || plain ("sw_trumpet8") != 1.0f
            || plain ("aoc_on") != 1.0f || proc.isPresetModified())
        { std::printf ("FAIL load fxp: %s\n", error.toRawUTF8()); return 1; }

        // a subfolder becomes a submenu; the arrows run through factory then user presets
        presetDir.getChildFile ("Gospel").createDirectory();
        file.copyFileTo (presetDir.getChildFile ("Gospel/Sunday.fxp"));
        proc.refreshPresetList();
        const auto& list = proc.getPresetList();
        if (list.size() != (size_t) LowreyAudioProcessor::kNumFactoryPresets + 2 || list.back().folder != "Gospel" || list.back().name != "Sunday")
        { std::printf ("FAIL subfolder listing\n"); return 1; }
        proc.loadPreset (LowreyAudioProcessor::kNumFactoryPresets);
        proc.stepPreset (1);
        if (proc.getPresetName() != "Sunday") { std::printf ("FAIL step into the subfolder\n"); return 1; }
        proc.stepPreset (1);
        if (proc.getPresetIndex() != 0) { std::printf ("FAIL wrap to the first factory preset\n"); return 1; }

        // Program Change n picks entry n of the list (factory presets first)
        {
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::programChange (1, LowreyAudioProcessor::kNumFactoryPresets), 0);
            juce::AudioBuffer<float> o (2, 64);
            proc.processBlock (o, midi);
            proc.applyPendingProgramChange();
            if (proc.getPresetName() != "My Registration") { std::printf ("FAIL program change to a user preset\n"); return 1; }
        }

        // a float program ('FxCk', one value per parameter) loads too
        std::vector<float> values;
        for (auto* prm : proc.getParameters()) values.push_back (prm->getValue());
        values[(size_t) proc.paramIndex ("sw_cello16")] = 1.0f;
        const auto fxck = fxp::writeParamProgram (fxp::fourCC ("Lfst"), 1, "Cello", values);
        presetDir.getChildFile ("cello.fxp").replaceWithData (fxck.getData(), fxck.getSize());
        if (! proc.loadPresetFile (presetDir.getChildFile ("cello.fxp"), error) || plain ("sw_cello16") != 1.0f)
        { std::printf ("FAIL FxCk program: %s\n", error.toRawUTF8()); return 1; }

        // another plugin's preset and a bank are refused, and nothing changes
        const auto other = fxp::writeParamProgram (fxp::fourCC ("Abcd"), 1, "Other", values);
        presetDir.getChildFile ("other.fxp").replaceWithData (other.getData(), other.getSize());
        if (proc.loadPresetFile (presetDir.getChildFile ("other.fxp"), error)) { std::printf ("FAIL other plugin's preset accepted\n"); return 1; }
        std::printf ("refused: %s\n", error.toRawUTF8());
        auto bank = fxck;
        static_cast<char*> (bank.getData())[8] = 'F'; static_cast<char*> (bank.getData())[9] = 'x';
        static_cast<char*> (bank.getData())[10] = 'B'; static_cast<char*> (bank.getData())[11] = 'k';
        presetDir.getChildFile ("bank.fxp").replaceWithData (bank.getData(), bank.getSize());
        if (proc.loadPresetFile (presetDir.getChildFile ("bank.fxp"), error)) { std::printf ("FAIL bank accepted\n"); return 1; }
        std::printf ("refused: %s\n", error.toRawUTF8());

        // the project keeps which preset is current and whether it was changed
        proc.loadPresetFile (file, error);
        flip ("sw_oboe8", 1.0f);
        juce::MemoryBlock st;
        proc.getStateInformation (st);
        LowreyAudioProcessor q;
        q.setUserPresetFolder (presetDir);
        q.setStateInformation (st.getData(), (int) st.getSize());
        if (q.getPresetName() != "My Registration" || ! q.isPresetModified() || q.getPresetFile() != file)
        { std::printf ("FAIL preset in the project state\n"); return 1; }

        if (! proc.deleteUserPreset (file) || file.existsAsFile() || proc.getPresetFile() != juce::File())
        { std::printf ("FAIL delete\n"); return 1; }
        std::printf ("presets: %d factory, .fxp save/load/FxCk ok, %d user files after delete\n",
                     LowreyAudioProcessor::kNumFactoryPresets, (int) proc.getPresetList().size() - LowreyAudioProcessor::kNumFactoryPresets);
        presetDir.deleteRecursively();
    }

    // ---------------------------------------------------------------- parameters as the DAW sees them
    {
        // grouped by section, in the same order and with the same IDs as before the groups
        juce::StringArray expected = LowreyAudioProcessor::registrationParamIDs();
        // new parameters are only ever added at the end (Clean, 2026-12-03)
        for (auto* id : { kParamGlide, kParamExpression, kParamMaster, kParamTune, kParamMidiLayout, kParamClean }) expected.add (id);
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
        p.applyRegistration ({}); // every tab off, not the Init registration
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
        p.applyRegistration ({}); // every tab off, not the Init registration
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
