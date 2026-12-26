// SSO-25: where each output of the organ goes in the Standalone app (SSO25_OUTPUT_ROUTING).
//
// Included into YUP's standalone wrapper (yup_audio_plugin_client_Standalone.cpp) by
// cmake/sso25_standalone_routing.cmake, inside namespace yup, before the processor player.
//
// The organ has four stereo outputs: Main / Swell, Great (Line), Pedal (Line) and Symphonizer (Line). In a DAW each one
// is a channel of the mixer; the Standalone plays straight on the sound card, so here every output
// is sent to the card outputs the user picks: a pair (outputs 3 + 4), one output (output 5, mono) or
// nowhere. Outputs sent to the same place are added together, so the default (Swell, Great and
// Pedal on outputs 1 + 2) is the whole organ on the first two outputs, as before. The Symphonizers' starts "with
// its keyboard": the plugin gets no buffers for it, as from a DAW that has the output switched off. With an interface of many outputs
// each manual can leave on its own analog output.
//
// Every output of the device can be picked, and picking one turns it on ("Active output channels" in the same
// window; owner, 2026-12-26). The choices are kept per computer, in outputs.xml next to the Standalone's own
// standalone.xml.

class StandaloneOutputRouting
{
public:
    // A destination: 0, 1, 2 ... a pair starting at that device output (0 = outputs 1 + 2);
    // off (-1) nowhere; -2, -3 ... one output, mono (-2 = output 1, -3 = output 2).
    static constexpr int off = -1;
    static constexpr int withKeyboard = 1023;   // the Symphonizers' only
    static constexpr int maxBuses = 8;

    static constexpr int mono (int output) noexcept { return -2 - output; }
    static constexpr bool isMono (int destination) noexcept { return destination <= -2; }
    static constexpr int monoOutput (int destination) noexcept { return -2 - destination; }

    static StandaloneOutputRouting& get()
    {
        static StandaloneOutputRouting routing;
        return routing;
    }

    // Message thread, before the device starts: the output buses of the processor, in the order of
    // its channels (the order the player lays them out in).
    void setBuses (AudioProcessor& processor)
    {
        numBuses = 0;
        for (const auto& bus : processor.getBusLayout().getOutputBuses())
        {
            if (bus.getType() != AudioBus::Type::Audio || numBuses == maxBuses)
                continue;

            names[numBuses] = bus.getName();
            channels[numBuses] = bus.getNumChannels();
            // every output on outputs 1 + 2: the whole organ there; the Symphonizers with the keyboard that plays them
            destinations[numBuses] = canFollow (numBuses) ? withKeyboard : 0;
            ++numBuses;
        }
    }

    int getNumBuses() const noexcept { return numBuses; }
    bool canFollow (int bus) const { return names[bus].startsWith ("Symphonizer"); }

    // Audio thread, before the processor runs: the channels it gets, those of an output that goes with its
    // keyboard taken out.
    void giveBuses (const std::vector<float*>& work, std::vector<float*>& given) const noexcept
    {
        size_t ch = 0;
        for (int bus = 0; bus < numBuses; ++bus)
            for (int c = 0; c < channels[bus] && ch < given.size(); ++c, ++ch)
                given[ch] = getDestination (bus) == withKeyboard ? nullptr : work[ch];
    }
    const String& getBusName (int bus) const { return names[bus]; }
    int getBusChannels (int bus) const noexcept { return channels[bus]; }

    // Any thread (the audio thread reads it once per block).
    int getDestination (int bus) const noexcept { return destinations[bus].load (std::memory_order_relaxed); }

    // Message thread: the user picked a place; it is kept in the file at once.
    void setDestination (int bus, int destination)
    {
        if (bus < 0 || bus >= numBuses)
            return;

        destinations[bus].store (jlimit (mono (1023), 1023, destination), std::memory_order_relaxed);
        save();
    }

    void setFile (File f) { file = std::move (f); }

    void load()
    {
        const auto root = lowrey::readXmlFile (file, "SSO25_OUTPUTS");
        if (root == nullptr)
            return;

        for (auto* e = root->getFirstChildElement(); e != nullptr; e = e->getNextElement())
        {
            const int bus = e->getIntAttribute ("bus", -1);
            if (e->hasTagName ("OUTPUT") && bus >= 0 && bus < numBuses && e->hasAttribute ("destination"))
                destinations[bus].store (jlimit (mono (1023), 1023, e->getIntAttribute ("destination")), std::memory_order_relaxed);
        }
    }

    // Name of a destination for the user: the output numbers, then the device's own names of those
    // outputs when it has names other than the numbers.
    static String describe (int destination, const StringArray& outputNames)
    {
        const auto nameOf = [&outputNames] (int output)
        {
            const auto name = outputNames[output].trim();
            return name == String (output + 1) ? String() : name;
        };
        const auto withNames = [] (String text, StringArray names)
        {
            names.removeEmptyStrings();
            return names.isEmpty() ? text : text + " (" + names.joinIntoString (", ") + ")";
        };

        if (destination == off)
            return "Off";
        if (destination == withKeyboard)
            return "With the keyboard that plays it";
        if (isMono (destination))
        {
            const int output = monoOutput (destination);
            return withNames ("Output " + String (output + 1) + ", mono", { nameOf (output) });
        }
        return withNames ("Outputs " + String (destination + 1) + " + " + String (destination + 2),
                          { nameOf (destination), nameOf (destination + 1) });
    }

private:
    void save() const
    {
        XmlElement root ("SSO25_OUTPUTS");
        for (int bus = 0; bus < numBuses; ++bus)
        {
            auto* e = root.createNewChildElement ("OUTPUT");
            e->setAttribute ("bus", bus);
            e->setAttribute ("name", names[bus]);
            e->setAttribute ("destination", getDestination (bus));
        }

        lowrey::writeXmlFile (file, root);
    }

    int numBuses = 0;
    String names[maxBuses];
    int channels[maxBuses] {};
    std::atomic<int> destinations[maxBuses] {};
    File file;
};

//==============================================================================
// Audio thread, called by the player after the processor has run: adds each output of the
// processor to the device outputs it is sent to. activeIndex[n] is the index in outputChannelData
// of device output n, or -1 when that output is not turned on.
static void sso25RouteOutputs (const std::vector<float*>& work,
                               int numProcessorOutputs,
                               const std::vector<int>& activeIndex,
                               float* const* outputChannelData,
                               int numOutputChannels,
                               int start,
                               int numSamples)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            FloatVectorOperations::clear (outputChannelData[ch] + start, numSamples);

    const auto target = [&] (int output) -> float*
    {
        if (output < 0 || output >= (int) activeIndex.size())
            return nullptr;
        const int index = activeIndex[(size_t) output];
        if (index < 0 || index >= numOutputChannels || outputChannelData[index] == nullptr)
            return nullptr;
        return outputChannelData[index] + start;
    };

    const auto& routing = StandaloneOutputRouting::get();
    int ch = 0;
    for (int bus = 0; bus < routing.getNumBuses(); ++bus)
    {
        const int busChannels = routing.getBusChannels (bus);
        const int destination = routing.getDestination (bus);
        const float* left = ch < numProcessorOutputs ? work[(size_t) ch] : nullptr;
        const float* right = busChannels > 1 && ch + 1 < numProcessorOutputs ? work[(size_t) ch + 1] : left;
        ch += busChannels;

        if (left == nullptr || destination == StandaloneOutputRouting::off || destination == StandaloneOutputRouting::withKeyboard)
            continue;

        if (StandaloneOutputRouting::isMono (destination))
        {
            if (auto* out = target (StandaloneOutputRouting::monoOutput (destination)))
            {
                FloatVectorOperations::addWithMultiply (out, left, 0.5f, numSamples);
                FloatVectorOperations::addWithMultiply (out, right, 0.5f, numSamples);
            }
        }
        else
        {
            if (auto* out = target (destination))
                FloatVectorOperations::add (out, left, numSamples);
            if (auto* out = target (destination + 1))
                FloatVectorOperations::add (out, right, numSamples);
        }
    }
}

//==============================================================================
// The card in the Settings window where each output of the organ is sent somewhere.
class StandaloneRoutingCard final : public Component
    , private ChangeListener
{
public:
    explicit StandaloneRoutingCard (AudioDeviceManager& deviceManager)
        : Component ("StandaloneRoutingCard")
        , manager (deviceManager)
    {
        setOpaque (false);

        title.setText ("ORGAN OUTPUTS", dontSendNotification);
        title.setColor (Label::Style::textFillColorId, Color (0xffc9a660));   // brass, as the menus' headings
        addAndMakeVisible (title);
        hint1.setText ("All but Main / Swell need the Leslie rocker on Line.", dontSendNotification);
        hint2.setText ("Picking an output turns it on in the device.", dontSendNotification);
        for (auto* hint : { &hint1, &hint2 })
        {
            hint->setColor (Label::Style::textFillColorId, Color (0xff8f8371));
            addAndMakeVisible (*hint);
        }

        const auto& routing = StandaloneOutputRouting::get();
        for (int bus = 0; bus < routing.getNumBuses(); ++bus)
        {
            auto row = std::make_unique<Row>();
            row->name.setText (routing.getBusName (bus) + ":", dontSendNotification);
            addAndMakeVisible (row->name);
            addAndMakeVisible (row->choice);
            rows.push_back (std::move (row));
        }

        refresh();
        manager.addChangeListener (this);
    }

    ~StandaloneRoutingCard() override
    {
        manager.removeChangeListener (this);
    }

    static constexpr float itemHeight = 28.0f;
    static constexpr float itemGap = 4.0f;
    static constexpr float margin = 8.0f;
    static constexpr float shadowSides = 24.0f;
    static constexpr float shadowTop = 16.0f;
    static constexpr float shadowBottom = 32.0f;

    float getPreferredHeight() const
    {
        const auto items = 2.0f + (float) rows.size();
        return shadowTop + shadowBottom + 2.0f * margin + items * itemHeight + (items - 1.0f) * itemGap;
    }

    void paint (Graphics& g) override
    {
        const auto card = getCardBounds();
        g.setFillColor (Colors::black.withAlpha (0.35f));
        g.setFeather (24.0f);
        g.fillRoundedRect (card.translated (0.0f, 8.0f), 10.0f);
        g.setFillColor (Colors::black.withAlpha (0.25f));
        g.setFeather (4.0f);
        g.fillRoundedRect (card.translated (0.0f, 1.0f), 10.0f);
        g.setFeather (0.0f);
        g.setFillColor (ApplicationTheme::findComponentColor (*this, DocumentWindow::Style::backgroundColorId).value_or (Colors::dimgray));
        g.fillRoundedRect (card, 10.0f);
    }

    void resized() override
    {
        auto bounds = getCardBounds().reduced (margin);
        const auto take = [&bounds]
        {
            auto r = bounds.removeFromTop (itemHeight);
            bounds.removeFromTop (itemGap);
            return r;
        };

        // the first hint beside the title: a window as small as the default one has no height to spare
        auto top = take();
        title.setBounds (top.removeFromLeft (jmin (130.0f, top.getWidth() * 0.3f)));
        hint1.setBounds (top);
        for (auto& row : rows)
        {
            auto r = take();
            row->name.setBounds (r.removeFromLeft (jmin (130.0f, r.getWidth() * 0.3f)));
            row->choice.setBounds (r.reduced (2.0f, 0.0f));
        }
        hint2.setBounds (take());
    }

private:
    struct Row
    {
        Label name;
        ComboBox choice;
    };

    // Item ids: a destination d is item d + idOffset (ids must be above 0).
    static constexpr int idOffset = 2000;

    Rectangle<float> getCardBounds() const
    {
        return getLocalBounds().reduced (shadowSides, shadowTop, shadowSides, shadowBottom);
    }

    void changeListenerCallback (ChangeBroadcaster*) override
    {
        refresh();
    }

    // The device outputs of a destination, turned on when they are not: with its other settings as they are.
    void turnOn (int destination)
    {
        auto* device = manager.getCurrentAudioDevice();
        if (device == nullptr || destination == StandaloneOutputRouting::off || destination == StandaloneOutputRouting::withKeyboard)
            return;

        auto wanted = device->getActiveOutputChannels();
        const bool one = StandaloneOutputRouting::isMono (destination);
        wanted.setRange (one ? StandaloneOutputRouting::monoOutput (destination) : destination, one ? 1 : 2, true);
        if (wanted == device->getActiveOutputChannels() || wanted.getHighestBit() >= device->getOutputChannelNames().size())
            return;

        auto setup = manager.getAudioDeviceSetup();
        setup.outputChannels = wanted;
        setup.useDefaultOutputChannels = false;
        manager.setAudioDeviceSetup (setup, true);
    }

    // The choices are the outputs of the device open now.
    void refresh()
    {
        StringArray outputNames;
        if (auto* device = manager.getCurrentAudioDevice())
            outputNames = device->getOutputChannelNames();

        auto& routing = StandaloneOutputRouting::get();
        for (int bus = 0; bus < (int) rows.size(); ++bus)
        {
            auto& choice = rows[(size_t) bus]->choice;
            const int current = routing.getDestination (bus);

            choice.onSelectedItemChanged = nullptr;
            choice.clear();

            bool currentListed = false;
            const auto add = [&] (int destination)
            {
                choice.addItem (StandaloneOutputRouting::describe (destination, outputNames), destination + idOffset);
                currentListed = currentListed || destination == current;
            };

            if (routing.canFollow (bus))
                add (StandaloneOutputRouting::withKeyboard);
            for (int output = 0; output + 1 < outputNames.size(); output += 2)
                add (output);
            for (int output = 0; output < outputNames.size(); ++output)
                add (StandaloneOutputRouting::mono (output));
            add (StandaloneOutputRouting::off);

            // a place kept from before that this device does not have: shown, plays nowhere
            if (! currentListed)
                choice.addItem (StandaloneOutputRouting::describe (current, outputNames) + " (not on this device)", current + idOffset);

            choice.setSelectedId (current + idOffset, dontSendNotification);
            choice.onSelectedItemChanged = [this, bus]
            {
                const int id = rows[(size_t) bus]->choice.getSelectedId();
                if (id == 0)
                    return;
                StandaloneOutputRouting::get().setDestination (bus, id - idOffset);
                turnOn (id - idOffset);
            };
        }
    }

    AudioDeviceManager& manager;
    Label title, hint1, hint2;
    std::vector<std::unique_ptr<Row>> rows;
};
