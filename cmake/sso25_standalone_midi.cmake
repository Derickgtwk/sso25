# SSO-25: choosing the MIDI controller in the Standalone app (owner, 2026-12-18: it was not an easy
# choice, and the Settings window misbehaved). The choice itself is cmake/sso25_standalone_midi.inl:
# a MIDI button on the top bar, every controller playing at first (also ones plugged in later), the
# choice kept in midi-inputs.xml. The patches here put it into YUP's Standalone wrapper and make the
# list in Settings change the same choice.

set (sso25_device_panel_dir "${sso25_yup_src}/modules/yup_audio_gui/device_manager")

# The wrapper: the choice is read after the device manager has opened what it kept, and let go
# before the device manager closes.
sso25_patch ("${sso25_standalone}" "SSO25_MIDI_INPUTS"
    "#include \"yup_StandaloneContent.h\"\n"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_xml_file.h\"\n\nnamespace yup\n{\n#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_standalone_midi.inl\" // SSO25_MIDI_INPUTS\n} // namespace yup\n\n#include \"yup_StandaloneContent.h\"\n"
    "        deviceManager.addMidiInputDeviceCallback ({}, &player.getMidiMessageCollector());\n"
    "        StandaloneMidiInputs::get().attach (deviceManager, player.getMidiMessageCollector(), *processor, stateStore.getFile() == File() ? File() : stateStore.getFile().getSiblingFile (\"midi-inputs.xml\"));\n"
    "        deviceManager.removeMidiInputDeviceCallback ({}, &player.getMidiMessageCollector());\n"
    "        StandaloneMidiInputs::get().detach();\n")

# The top bar: the MIDI button (with its light) left of Keyboard and Settings.
sso25_patch ("${sso25_standalone_content}" "SSO25_MIDI_INPUTS"
    "        addChildComponent (keyboardButton);\n        keyboardButton.setVisible (playsNotes);\n"
    "        addChildComponent (keyboardButton);\n        keyboardButton.setVisible (playsNotes);\n\n        // SSO25_MIDI_INPUTS: the MIDI controllers, on the top bar\n        sso25MidiBar.onShowSettings = [this] { showSettings(); };\n        addChildComponent (sso25MidiBar);\n        sso25MidiBar.setVisible (playsNotes);\n"
    "        keyboardButton.setVisible (toolbarVisible && playsNotes);\n"
    "        keyboardButton.setVisible (toolbarVisible && playsNotes);\n        sso25MidiBar.setVisible (toolbarVisible && playsNotes);\n"
    "            keyboardButton.setBounds (toolbar.removeFromRight (90.0f));\n"
    "            keyboardButton.setBounds (toolbar.removeFromRight (90.0f));\n            toolbar.removeFromRight (12.0f);\n            sso25MidiBar.setBounds (toolbar.removeFromRight (jmax (0.0f, jmin (StandaloneMidiBar::preferredWidth, toolbar.getWidth()))));\n"
    "    TextButton settingsButton;\n"
    "    TextButton settingsButton;\n    StandaloneMidiBar sso25MidiBar;\n"
    # the on-screen keyboard on the Swell's channel, whichever it is
    "        keyboardState.addListener (&midiCollector);\n"
    "        keyboardState.addListener (&StandaloneMidiInputs::get());\n"
    "        keyboardState.removeListener (&midiCollector);\n"
    "        keyboardState.removeListener (&StandaloneMidiInputs::get());\n")

# Settings: the list of MIDI inputs shows the same choice and changes it. Before, YUP also set every
# input again from that list whenever an audio setting changed, from a list made when the window
# opened: a controller plugged in since then was turned off by picking a sample rate. Its list also
# did not follow changes made elsewhere. A controller plugged in or out while one of the window's
# lists is open closes the list: its lines would pick by numbers that now mean another device.
sso25_patch ("${sso25_device_panel_dir}/yup_AudioDeviceManagerPanel.h" "SSO25_MIDI_INPUTS"
    "    , private AsyncUpdater\n{"
    "    , private AsyncUpdater\n    , private ChangeListener // SSO25_MIDI_INPUTS\n{"
    "    explicit AudioDeviceManagerPanel (AudioDeviceManager& manager);\n"
    "    explicit AudioDeviceManagerPanel (AudioDeviceManager& manager);\n    ~AudioDeviceManagerPanel() override;\n"
    "    void handleAsyncUpdate() override;\n"
    "    void handleAsyncUpdate() override;\n    void changeListenerCallback (ChangeBroadcaster*) override;\n")

sso25_patch ("${sso25_device_panel_dir}/yup_AudioDeviceManagerPanel.cpp" "SSO25_MIDI_INPUTS"
    "namespace yup\n{\n\nAudioDeviceManagerPanel::AudioDeviceManagerPanel"
    "namespace yup\n{\n\n// SSO25_MIDI_INPUTS: set by the SSO-25 Standalone app, which keeps the choice of MIDI inputs itself\nstd::function<void (const StringArray&)> sso25MidiInputsChosen;\n\nAudioDeviceManagerPanel::AudioDeviceManagerPanel"
    "        stagedMidiInputIds = ids;\n        triggerAsyncUpdate();\n"
    "        stagedMidiInputIds = ids;\n        if (sso25MidiInputsChosen != nullptr)\n        {\n            sso25MidiInputsChosen (ids);\n            return;\n        }\n        triggerAsyncUpdate();\n"
    "    populateFromManager();\n}\n\nvoid AudioDeviceManagerPanel::populateFromManager()"
    "    populateFromManager();\n    manager.addChangeListener (this);\n}\n\nAudioDeviceManagerPanel::~AudioDeviceManagerPanel()\n{\n    manager.removeChangeListener (this);\n}\n\n// The MIDI inputs turned on or off elsewhere (SSO-25's MIDI button, a controller plugged in): the list follows.\nvoid AudioDeviceManagerPanel::changeListenerCallback (ChangeBroadcaster*)\n{\n    // and the device outputs turned on by the ORGAN OUTPUTS card beside it\n    const auto applied = manager.getAudioDeviceSetup();\n    if (applied.outputDeviceName == stagedSetup.outputDeviceName && applied.outputChannels != stagedSetup.outputChannels && ! isUpdatePending())\n    {\n        stagedSetup = applied;\n        repopulateDeviceDependent();\n    }\n\n    const auto devices = MidiInput::getAvailableDevices();\n    StringArray enabled;\n    for (const auto& device : devices)\n        if (manager.isMidiInputDeviceEnabled (device.identifier))\n            enabled.add (device.identifier);\n\n    const bool sameRows = devices.size() == midiSection.getNumInputDevices();\n    if (sameRows && enabled == stagedMidiInputIds)\n        return;\n\n    stagedMidiInputIds = enabled;\n    midiSection.populateInputs (devices, enabled);\n    if (! sameRows)\n        listsChanged();\n}\n\nvoid AudioDeviceManagerPanel::populateFromManager()"
    "    for (const auto& dev : midiInputDevices)\n        manager.setMidiInputDeviceEnabled"
    "    if (sso25MidiInputsChosen == nullptr)\n    for (const auto& dev : midiInputDevices)\n        manager.setMidiInputDeviceEnabled"
    "    return MidiDeviceListConnection::make ([this]\n    {\n        populateFromManager();"
    "    return MidiDeviceListConnection::make ([this]\n    {\n        PopupMenu::dismissAllPopups();\n        populateFromManager();")

# Settings: a whole row of the MIDI list ticks its controller, not only the small box at its left.
sso25_patch ("${sso25_device_panel_dir}/yup_MidiSection.h" "SSO25_MIDI_INPUTS"
    "        void setup (const String& name, bool enabled, std::function<void (bool)> onToggled);\n"
    "        void setup (const String& name, bool enabled, std::function<void (bool)> onToggled);\n        void mouseDown (const MouseEvent& event) override; // SSO25_MIDI_INPUTS: the whole row ticks\n"
    "        Label nameLabel;\n"
    "        Label nameLabel;\n        std::function<void (bool)> sso25Toggled;\n")

sso25_patch ("${sso25_device_panel_dir}/yup_MidiSection.cpp" "SSO25_MIDI_INPUTS"
    "    setWantsMouseEvents (false, true);\n    addAndMakeVisible (toggle);\n    addAndMakeVisible (nameLabel);\n}\n"
    "    setWantsMouseEvents (true, true);\n    addAndMakeVisible (toggle);\n    addAndMakeVisible (nameLabel);\n    nameLabel.setWantsMouseEvents (false, false);\n}\n\n// SSO25_MIDI_INPUTS: a click on the name ticks the controller too\nvoid MidiSection::MidiInputRowComponent::mouseDown (const MouseEvent&)\n{\n    toggle.setToggleState (! toggle.getToggleState(), dontSendNotification);\n    if (sso25Toggled != nullptr)\n        sso25Toggled (toggle.getToggleState());\n}\n"
    "    nameLabel.setText (name, dontSendNotification);\n"
    "    nameLabel.setText (name, dontSendNotification);\n    sso25Toggled = onToggled;\n"
    "    inputsLabel.setText (\"Active MIDI inputs:\", dontSendNotification);"
    "    inputsLabel.setText (\"MIDI controllers that play (also on the MIDI button):\", dontSendNotification);")
