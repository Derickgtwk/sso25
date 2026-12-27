// SSO-25: which MIDI controllers the Standalone app plays from (SSO25_MIDI_INPUTS).
//
// Included into YUP's standalone wrapper (yup_audio_plugin_client_Standalone.cpp) by
// cmake/sso25_standalone_midi.cmake, inside namespace yup, before the content of the window.
//
// Owner, 2026-12-18: picking the MIDI controller in the Standalone was not easy. YUP had it only in
// Settings, as a list of small toggles under the audio settings, with every controller off at first.
// Now:
// - A "MIDI" button on the top bar opens a menu of the controllers found, with a light that blinks
//   when one plays. The menu is made when it opens, so it always lists what is plugged in now.
// - At first every controller plays, also one plugged in later ("Every controller"). Picking one in
//   the menu plays only that one; picking others adds them; picking a ticked one stops it.
// - The choice is kept in midi-inputs.xml, next to the Standalone's own standalone.xml. A chosen
//   controller unplugged and plugged in again plays again (found by its identifier, or by its name
//   when the system gave it another identifier).
// - The list in Settings shows and changes the same choice.
// - What each controller plays (owner, 2026-12-26): by its MIDI channels, as an organ of two manuals sends them, or
//   all of it one manual: two keyboards both on channel 1 play the Swell and the Great, and a synthesizer
//   whose layers send on several channels plays one manual. Kept by controller in the same file.

// Set by this file in the Standalone app: the Settings list hands its ticks here (see
// cmake/sso25_standalone_midi.cmake, the patch of AudioDeviceManagerPanel).
extern std::function<void (const StringArray&)> sso25MidiInputsChosen;

class StandaloneMidiInputs final : public ChangeBroadcaster
    , public MidiKeyboardStateListener   // the on-screen keyboard: always the Swell
    , private MidiInputCallback
    , private AsyncUpdater
{
public:
    static StandaloneMidiInputs& get()
    {
        static StandaloneMidiInputs inputs;
        return inputs;
    }

    // Message thread, after the device manager has opened what it kept from the last time.
    void attach (AudioDeviceManager& deviceManager, MidiMessageCollector& midiCollector, AudioProcessor& processor, File settingsFile)
    {
        manager = &deviceManager;
        collector = &midiCollector;
        for (const auto& parameter : processor.getParameters())
            for (int part = 0; part < numParts; ++part)
                if (parameter->getID() == String (channelParameters[part]))
                    channels[part] = parameter;
        for (const auto& parameter : processor.getParameters())
            if (parameter->getID() == String ("midi_layout"))
                split = parameter;
        file = std::move (settingsFile);

        if (! load())
        {
            // First start with this version: controllers turned on in Settings before are kept as the
            // choice; with none, every controller plays.
            automatic = true;
            for (const auto& device : MidiInput::getAvailableDevices())
            {
                if (manager->isMidiInputDeviceEnabled (device.identifier))
                {
                    automatic = false;
                    chosen.add (device);
                }
            }
            save();
        }

        manager->addMidiInputDeviceCallback ({}, this);
        sso25MidiInputsChosen = [this] (const StringArray& identifiers) { chooseInSettings (identifiers); };

        // After the device manager's own listener (it opens again the inputs it had), so this decides last.
        deviceListConnection = MidiDeviceListConnection::make ([this] { triggerAsyncUpdate(); });

#if YUP_EMSCRIPTEN
        // The browser does not always tell when a keyboard appears: the list is looked at twice a second.
        poll.onTimer = [this]
        {
            if (listSignature (MidiInput::getAvailableDevices()) != lastSignature)
                triggerAsyncUpdate();
        };
        poll.startTimer (500);
#endif

        apply();
    }

    // Message thread, before the device manager goes.
    void detach()
    {
        if (manager == nullptr)
            return;

#if YUP_EMSCRIPTEN
        poll.stopTimer();
#endif
        cancelPendingUpdate();
        deviceListConnection = {};
        sso25MidiInputsChosen = nullptr;
        manager->removeMidiInputDeviceCallback ({}, this);
        manager = nullptr;
        collector = nullptr;
        for (auto& channel : channels)
            channel = nullptr;
        split = nullptr;
    }

    //==============================================================================
    struct Entry
    {
        String name;
        String identifier;
        bool connected = false;
        bool used = false;
        int plays = byChannel;
    };

    // What a controller plays: 0 the Swell, 1 the Great, 2 the pedal, or whatever its channels say.
    static constexpr int byChannel = -1, numParts = 3;
    static constexpr const char* partNames[numParts] = { "Swell", "Great", "Pedal" };

    // Message thread. Its notes held now are let go: their note offs would go somewhere else.
    void setPlays (const String& identifier, int part)
    {
        const auto devices = MidiInput::getAvailableDevices();
        MidiDeviceInfo device ({}, identifier);
        for (const auto& entry : getEntries())
            if (entry.identifier == identifier)
                device.name = entry.name;

        releaseNotes ([&] (const String& source) { return source == identifier; });
        {
            const ScopedLock sl (sourceLock);
            assigned.erase (std::remove_if (assigned.begin(), assigned.end(),
                                            [&] (const Assigned& a) { return matches (a.device, device, devices); }),
                            assigned.end());
            if (part != byChannel)
                assigned.push_back ({ device, part });
            sources.clear();
        }
        // the one-keyboard split divides whatever plays: left on, a controller given one manual still played two
        if (part != byChannel && split != nullptr && split->getValue() >= 0.5f)
            split->setValueNotifyingHost (0.0f);
        changed();
    }

    // The on-screen keyboard and the computer's keys
    void handleNoteOn (MidiKeyboardState*, int, int note, float velocity) override
    {
        send (MidiMessage::noteOn (channelOf (0), note, velocity));
    }

    void handleNoteOff (MidiKeyboardState*, int, int note, float velocity) override
    {
        send (MidiMessage::noteOff (channelOf (0), note, velocity));
    }

    // The controllers plugged in now, then the chosen ones that are not.
    std::vector<Entry> getEntries() const
    {
        std::vector<Entry> entries;
        const auto devices = MidiInput::getAvailableDevices();

        for (const auto& device : devices)
            entries.push_back ({ device.name, device.identifier, true, automatic || isChosen (device, devices), playsOf (device, devices) });

        if (! automatic)
        {
            for (const auto& wanted : chosen)
            {
                const bool present = std::any_of (devices.begin(), devices.end(), [&] (const auto& d)
                {
                    return matches (wanted, d, devices);
                });

                if (! present)
                    entries.push_back ({ wanted.name, wanted.identifier, false, true, playsOf (wanted, devices) });
            }
        }

        return entries;
    }

    bool isAutomatic() const noexcept { return automatic; }

    // Every controller plays, also the ones plugged in later.
    void setAutomatic()
    {
        automatic = true;
        chosen.clear();
        changed();
    }

    // A controller picked in the menu. From "Every controller": only that one. Otherwise a ticked
    // one stops and another one is added.
    void pick (const String& identifier)
    {
        const auto devices = MidiInput::getAvailableDevices();
        const auto device = std::find_if (devices.begin(), devices.end(), [&] (const auto& d) { return d.identifier == identifier; });

        if (automatic)
        {
            automatic = false;
            chosen.clear();
            if (device != devices.end())
                chosen.add (*device);
            changed();
            return;
        }

        const int before = chosen.size();
        chosen.removeIf ([&] (const MidiDeviceInfo& wanted)
        {
            return wanted.identifier == identifier || (device != devices.end() && matches (wanted, *device, devices));
        });

        if (chosen.size() == before && device != devices.end())
            chosen.add (*device);

        changed();
    }

    // The ticks of the list in Settings: the controllers listed there (the ones plugged in now).
    // Chosen controllers not plugged in stay chosen.
    void chooseInSettings (const StringArray& identifiers)
    {
        const auto devices = MidiInput::getAvailableDevices();

        Array<MidiDeviceInfo> next;
        if (! automatic)
        {
            for (const auto& wanted : chosen)
            {
                const bool present = std::any_of (devices.begin(), devices.end(), [&] (const auto& d) { return matches (wanted, d, devices); });
                if (! present)
                    next.add (wanted);
            }
        }

        for (const auto& device : devices)
            if (identifiers.contains (device.identifier))
                next.add (device);

        automatic = false;
        chosen = next;
        changed();
    }

    // The text of the top bar button: what plays now.
    String describe() const
    {
        int playing = 0, connected = 0;
        String firstPlaying, firstUnplugged;
        for (const auto& e : getEntries())
        {
            connected += e.connected ? 1 : 0;
            if (e.used && e.connected && playing++ == 0)
                firstPlaying = e.name;
            if (e.used && ! e.connected && firstUnplugged.isEmpty())
                firstUnplugged = e.name;
        }

        if (automatic)
            return connected == 0 ? String ("MIDI: no controller found")
                 : connected == 1 ? "MIDI: " + firstPlaying
                                  : "MIDI: all " + String (connected) + " controllers";

        if (playing == 0)
            return firstUnplugged.isNotEmpty() ? "MIDI: " + firstUnplugged + " (unplugged)" : String ("MIDI: off");

        return playing == 1 ? "MIDI: " + firstPlaying
                            : "MIDI: " + String (playing) + " controllers";
    }

    // Any thread: grows by one for each MIDI message that came from a controller.
    uint32 getActivity() const noexcept { return activity.load (std::memory_order_relaxed); }

private:
    StandaloneMidiInputs() = default;

    static constexpr const char* channelParameters[numParts] = { "midi_ch_swell", "midi_ch_great", "midi_ch_pedal" };

    struct Assigned
    {
        MidiDeviceInfo device;
        int part;
    };

    // A controller that has played: where its notes go, and the channels each note is held on.
    struct Source
    {
        String identifier;
        int plays = byChannel;
        std::array<uint16, 128> held {};
    };

    // The channel the plugin listens to for a division (the plugin's own parameter).
    int channelOf (int part) const
    {
        return channels[part] != nullptr ? jlimit (1, 16, 1 + roundToInt (channels[part]->getValue())) : part + 1;
    }

    void send (MidiMessage message)
    {
        if (collector == nullptr)
            return;
        if (message.getTimeStamp() == 0.0)
            message.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
        collector->addMessageToQueue (message);
    }

    int playsOf (const MidiDeviceInfo& device, const Array<MidiDeviceInfo>& devices) const
    {
        const ScopedLock sl (sourceLock);
        for (const auto& a : assigned)
            if (a.device.identifier == device.identifier)
                return a.part;
        for (const auto& a : assigned)
            if (matches (a.device, device, devices))
                return a.part;
        return byChannel;
    }

    // The controller's notes held now end, on the channels they were sent on.
    template <typename Which>
    void releaseNotes (Which&& which)
    {
        const ScopedLock sl (sourceLock);
        for (auto& source : sources)
        {
            if (! which (source.identifier))
                continue;
            for (int note = 0; note < 128; ++note)
            {
                const auto held = std::exchange (source.held[(size_t) note], uint16 (0));
                for (int ch = 1; ch <= 16; ++ch)
                    if ((held & (1u << (ch - 1))) != 0)
                        send (MidiMessage::noteOff (goesTo (source, ch), note));
            }
        }
    }

    // Channel 10 is drums by custom, the pads of many keyboards: those never play a manual by themselves.
    int goesTo (const Source& source, int channel) const
    {
        return source.plays == byChannel || channel == 10 ? channel : channelOf (source.plays);
    }

    // MIDI thread: the controller's notes on their way to the organ.
    void pass (const MidiInput* input, const MidiMessage& message)
    {
        const ScopedLock sl (sourceLock);
        const auto identifier = input != nullptr ? input->getIdentifier() : String();
        auto source = std::find_if (sources.begin(), sources.end(), [&] (const Source& s) { return s.identifier == identifier; });
        if (source == sources.end())
        {
            Source added;
            added.identifier = identifier;
            const MidiDeviceInfo device (input != nullptr ? input->getName() : String(), identifier);
            added.plays = playsOf (device, lastDevices);
            source = sources.insert (sources.end(), added);
        }

        if (message.isAllNotesOff())
        {
            // some keyboards send it each time their last key goes up: it ends this controller's own notes, not those
            // of another one that plays the same manual
            const auto bit = 1u << (message.getChannel() - 1);
            for (int note = 0; note < 128; ++note)
                if ((source->held[(size_t) note] & bit) != 0)
                    pass (input, MidiMessage::noteOff (message.getChannel(), note).withTimeStamp (message.getTimeStamp()));
            return;
        }

        if (! message.isNoteOnOrOff())
        {
            if (message.isAllSoundOff())
                for (auto& s : sources)
                    s.held.fill (0);
            send (message);
            return;
        }

        const int channel = message.getChannel(), goes = goesTo (*source, channel);
        auto& held = source->held[(size_t) message.getNoteNumber()];
        const auto bit = (uint16) (1u << (channel - 1));

        // Layers that send one key on several channels are one key of the manual: the first starts it, the last ends it.
        const auto others = (uint16) (held & ~bit & (channel == 10 ? 0 : ~(1u << 9)));
        const bool repeated = source->plays != byChannel && channel != 10 && others != 0;
        held = (uint16) (message.isNoteOn() ? held | bit : held & ~bit);
        if (repeated)
            return;

        auto moved = message;
        moved.setChannel (goes);
        send (moved);
    }

    // MIDI thread (from the device manager, for every input it has open).
    void handleIncomingMidiMessage (MidiInput* input, const MidiMessage& message) override
    {
        pass (input, message);

        // clock and active sensing come all the time from some controllers: only playing blinks the light
        if (message.getRawDataSize() > 0 && message.getRawData()[0] >= 0xf8)
            return;

        activity.fetch_add (1, std::memory_order_relaxed);
    }

    void handleAsyncUpdate() override
    {
        apply();
    }

    // A chosen controller is this device: the same identifier, or the same name when no device has that
    // identifier now (unplugged and plugged in again, the system may give it another one). With two
    // controllers of the same name, the one that kept its identifier is not taken for the other.
    static bool matches (const MidiDeviceInfo& wanted, const MidiDeviceInfo& device, const Array<MidiDeviceInfo>& devices)
    {
        if (wanted.identifier == device.identifier)
            return true;

        if (wanted.name != device.name)
            return false;

        return std::none_of (devices.begin(), devices.end(), [&] (const auto& d) { return d.identifier == wanted.identifier; });
    }

    bool isChosen (const MidiDeviceInfo& device, const Array<MidiDeviceInfo>& devices) const
    {
        for (const auto& wanted : chosen)
        {
            if (! matches (wanted, device, devices))
                continue;

            // the same name: not a device that another chosen entry names by its identifier
            if (wanted.identifier != device.identifier
                && std::any_of (chosen.begin(), chosen.end(), [&] (const auto& w) { return w.identifier == device.identifier; }))
                continue;

            return true;
        }

        return false;
    }

    static String listSignature (const Array<MidiDeviceInfo>& devices)
    {
        String s;
        for (const auto& d : devices)
            s << d.identifier << '\n' << d.name << '\n';
        return s;
    }

    void changed()
    {
        save();
        apply();
    }

    // The device manager opens the inputs that play and closes the others.
    void apply()
    {
        if (manager == nullptr)
            return;

        const auto devices = MidiInput::getAvailableDevices();
        lastSignature = listSignature (devices);
        {
            const ScopedLock sl (sourceLock);
            lastDevices = devices;
        }

        // a controller left out or unplugged with a key held does not leave the note sounding
        releaseNotes ([&] (const String& identifier)
        {
            return std::none_of (devices.begin(), devices.end(), [&] (const auto& d)
            {
                return d.identifier == identifier && (automatic || isChosen (d, devices));
            });
        });

        bool chosenUpdated = false;
        for (const auto& device : devices)
        {
            const bool wanted = automatic || isChosen (device, devices);

            if (manager->isMidiInputDeviceEnabled (device.identifier) != wanted)
                manager->setMidiInputDeviceEnabled (device.identifier, wanted);

            // a chosen controller found by its name keeps its new identifier from now on
            if (! automatic && wanted)
            {
                for (auto& w : chosen)
                {
                    if (w.identifier != device.identifier && matches (w, device, devices))
                    {
                        w.identifier = device.identifier;
                        chosenUpdated = true;
                        break;
                    }
                }
            }
        }

        if (chosenUpdated)
            save();

        sendChangeMessage();
    }

    bool load()
    {
#if YUP_EMSCRIPTEN
        const auto root = lowrey::readXmlFromBrowser ("SSO25_MIDI_INPUTS");
#else
        const auto root = lowrey::readXmlFile (file, "SSO25_MIDI_INPUTS");
#endif
        if (root == nullptr)
            return false;

        automatic = root->getStringAttribute ("mode") != "chosen";
        chosen.clear();
        assigned.clear();
        for (auto* e = root->getFirstChildElement(); e != nullptr; e = e->getNextElement())
            if (e->hasTagName ("INPUT"))
                chosen.add (MidiDeviceInfo (e->getStringAttribute ("name"), e->getStringAttribute ("identifier")));
            else if (e->hasTagName ("PLAYS"))
                for (int part = 0; part < numParts; ++part)
                    if (e->getStringAttribute ("part") == partNames[part])
                        assigned.push_back ({ MidiDeviceInfo (e->getStringAttribute ("name"), e->getStringAttribute ("identifier")), part });

        return true;
    }

    void save() const
    {
        XmlElement root ("SSO25_MIDI_INPUTS");
        root.setAttribute ("mode", automatic ? "all" : "chosen");
        if (! automatic)
        {
            for (const auto& wanted : chosen)
            {
                auto* e = root.createNewChildElement ("INPUT");
                e->setAttribute ("name", wanted.name);
                e->setAttribute ("identifier", wanted.identifier);
            }
        }

        for (const auto& a : assigned)
        {
            auto* e = root.createNewChildElement ("PLAYS");
            e->setAttribute ("name", a.device.name);
            e->setAttribute ("identifier", a.device.identifier);
            e->setAttribute ("part", partNames[a.part]);
        }

#if YUP_EMSCRIPTEN
        lowrey::writeXmlToBrowser (root);
#else
        lowrey::writeXmlFile (file, root);
#endif
    }

    AudioDeviceManager* manager = nullptr;
    MidiMessageCollector* collector = nullptr;
    AudioParameter::Ptr channels[numParts];
    AudioParameter::Ptr split;    // one keyboard plays the whole organ

    CriticalSection sourceLock;   // the four below: the MIDI threads play while the menu changes them
    std::vector<Assigned> assigned;
    std::vector<Source> sources;
    Array<MidiDeviceInfo> lastDevices;

    File file;
    bool automatic = true;
    Array<MidiDeviceInfo> chosen;
    MidiDeviceListConnection deviceListConnection;
    String lastSignature;
    std::atomic<uint32> activity { 0 };
#if YUP_EMSCRIPTEN
    TimedCallback poll;
#endif
};

//==============================================================================
// On the top bar of the Standalone window: a light that blinks when a controller plays, and the
// button that opens the menu of controllers.
class StandaloneMidiBar final : public Component
    , private ChangeListener
    , private Timer
{
public:
    StandaloneMidiBar()
        : Component ("StandaloneMidiBar")
    {
        setOpaque (false);
        button.onClick = [this] { showMenu(); };
        addAndMakeVisible (button);

        StandaloneMidiInputs::get().addChangeListener (this);
        refresh();
        startTimerHz (30);
    }

    ~StandaloneMidiBar() override
    {
        if (menu != nullptr)
            menu->dismiss();

        StandaloneMidiInputs::get().removeChangeListener (this);
    }

    // Opens the Settings window (the menu's last line).
    std::function<void()> onShowSettings;

    static constexpr float preferredWidth = 290.0f;

    void paint (Graphics& g) override
    {
        const auto led = getLedBounds();
        const bool lit = Time::getMillisecondCounter() - litAt < 150;

        g.setFillColor (Colors::black.withAlpha (0.5f));
        g.fillEllipse (led.enlarged (1.5f));
        g.setFillColor (lit ? Color (0xff59f05a) : Color (0xff1f3a20));
        g.fillEllipse (led);
    }

    void resized() override
    {
        auto bounds = getLocalBounds();
        bounds.removeFromLeft (getLedBounds().getWidth() + 10.0f);
        button.setBounds (bounds);
    }

private:
    Rectangle<float> getLedBounds() const
    {
        return Rectangle<float> (3.0f, getHeight() * 0.5f - 5.0f, 10.0f, 10.0f);
    }

    void timerCallback() override
    {
        const auto now = StandaloneMidiInputs::get().getActivity();
        if (now != lastActivity)
        {
            lastActivity = now;
            litAt = Time::getMillisecondCounter();
            repaint();
            wasLit = true;
        }
        else if (wasLit && Time::getMillisecondCounter() - litAt >= 150)
        {
            wasLit = false;
            repaint();
        }
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        refresh();

        // a controller plugged in or out while the menu is open: its lines are not right any more
        const auto entries = StandaloneMidiInputs::get().getEntries();
        if (menu != nullptr && menu->isBeingShown() && signatureOf (entries) != menuSignature)
            menu->dismiss();
    }

    void refresh()
    {
        button.setButtonText (StandaloneMidiInputs::get().describe());
    }

    static String signatureOf (const std::vector<StandaloneMidiInputs::Entry>& entries)
    {
        String s;
        for (const auto& e : entries)
            s << e.identifier << (e.connected ? "+" : "-") << e.plays << '\n';
        return s;
    }

    enum ItemIds
    {
        everyId = 1,
        noneFoundId = 2,
        settingsId = 3,
        hintId = 4,
        firstDeviceId = 100,
        firstPlaysId = 10000   // four for each controller: by channel, Swell, Great, Pedal
    };

    void showMenu()
    {
        if (menu != nullptr && menu->isBeingShown())
        {
            menu->dismiss();
            return;
        }

        auto& inputs = StandaloneMidiInputs::get();
        const auto entries = inputs.getEntries();
        menuSignature = signatureOf (entries);

        auto* parent = getTopLevelComponent();
        menu = PopupMenu::create (PopupMenu::Options {}
                                      .withParentComponent (parent)
                                      .withMinimumWidth ((int) button.getWidth())
                                      .withRelativePosition (&button));

        menu->addItem ("Every controller, also ones plugged in later", everyId, true, inputs.isAutomatic());
        menu->addSeparator();

        bool anyConnected = false;
        for (size_t i = 0; i < entries.size(); ++i)
        {
            const auto& e = entries[i];
            anyConnected = anyConnected || e.connected;
            menu->addItem (e.connected ? e.name : e.name + " (unplugged, plays when plugged in)",
                           firstDeviceId + (int) i,
                           true,
                           e.used);
        }

        if (! anyConnected)
            menu->addItem ("No MIDI controller found: plug one in", noneFoundId, false, false);
        else
            menu->addItem (inputs.isAutomatic() ? "(click a controller to play only from it)"
                                                : "(click a controller to add it or leave it out)",
                           hintId, false, false);

        if (anyConnected)
        {
            menu->addSeparator();
            for (size_t i = 0; i < entries.size(); ++i)
            {
                const auto& e = entries[i];
                if (! e.used)
                    continue;

                auto plays = PopupMenu::create (PopupMenu::Options {}.withParentComponent (parent));
                const int first = firstPlaysId + 4 * (int) i;
                plays->addItem ("By channel (organs)", first, true, e.plays == StandaloneMidiInputs::byChannel);
                for (int part = 0; part < StandaloneMidiInputs::numParts; ++part)
                    plays->addItem (String ("All of it on the ") + StandaloneMidiInputs::partNames[part], first + 1 + part, true, e.plays == part);

                menu->addSubMenu (e.name + " plays: " + (e.plays == StandaloneMidiInputs::byChannel ? String ("by channel") : String (StandaloneMidiInputs::partNames[e.plays])), plays);
            }
        }

        menu->addSeparator();
        menu->addItem ("Audio and MIDI settings...", settingsId);

        WeakReference<Component> self = this;
        menu->show ([self, entries] (int id)
        {
            auto* bar = static_cast<StandaloneMidiBar*> (self.get());
            if (bar == nullptr || id <= 0)
                return;

            auto& midi = StandaloneMidiInputs::get();
            if (id == everyId)
                midi.setAutomatic();
            else if (id == settingsId)
            {
                if (bar->onShowSettings)
                    bar->onShowSettings();
            }
            else if (id >= firstPlaysId && (id - firstPlaysId) / 4 < (int) entries.size())
                midi.setPlays (entries[(size_t) ((id - firstPlaysId) / 4)].identifier, (id - firstPlaysId) % 4 - 1);
            else if (id >= firstDeviceId && id - firstDeviceId < (int) entries.size())
                midi.pick (entries[(size_t) (id - firstDeviceId)].identifier);
        });
    }

    TextButton button;
    PopupMenu::Ptr menu;
    String menuSignature;
    uint32 lastActivity = 0;
    uint32 litAt = 0;
    bool wasLit = false;
};
