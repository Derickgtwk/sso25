# SSO-25: the Standalone app and a sound device that is not there (YUP's AudioDeviceManager), found by the
# sound device tests on Windows, 2026-12-24.
#
# 1. The only sound device unplugged and plugged in again, or one plugged in after the app was opened: the app stayed
#    silent until it was opened again, since YUP looks at the new list of devices only while one is open.
# 2. The app opened once with no sound device and a MIDI keyboard plugged in: it was silent every time after that too.
#    The setup is saved with the MIDI controllers in it, and its empty device name was taken for a choice of no sound.
# 3. The same saving wrote down the device in use as if the user had chosen it, so with a MIDI keyboard plugged in the
#    app did not follow the system to another sound device, and forgot a chosen one that was unplugged for a while.
#
# The device part of the saved setup now changes only when a device is chosen. "No sound" is a choice only when there
# was a device to choose, and is saved as audioDeviceOff.
set (sso25_audio_io "${sso25_yup_src}/modules/yup_audio_devices/audio_io")

sso25_patch ("${sso25_audio_io}/yup_AudioDeviceManager.h" "SSO25_SOUND_DEVICE"
    "    void updateXml();\n"
    "    // SSO25_SOUND_DEVICE: the device part is written only when the user chose the device (or none: switchedOff)\n    void updateXml (bool deviceChosen = false, bool switchedOff = false);\n    bool isDeviceChosen() const;\n")
sso25_patch ("${sso25_audio_io}/yup_AudioDeviceManager.cpp" "SSO25_SOUND_DEVICE"
    "        if (lastExplicitSettings == nullptr && preferredDeviceName.isEmpty())\n"
    "        if (! isDeviceChosen() && preferredDeviceName.isEmpty())\n"
    "        updateCurrentSetup();\n    }\n\n    sendChangeMessage();\n}\n\nvoid AudioDeviceManager::midiDeviceListChanged()\n"
    "        updateCurrentSetup();\n    }\n    else if (lastExplicitSettings == nullptr || ! lastExplicitSettings->hasAttribute (\"audioDeviceOff\"))\n    {\n        // SSO25_SOUND_DEVICE: nothing is open, and not because the user wants no sound: the device came back, or the\n        // first one was plugged in. (Each type tells of its own list only, the others may still have their old one.)\n        for (auto* type : availableDeviceTypes)\n            type->scanForDevices();\n\n        const auto saved = createStateXml();\n        initialise (numInputChansNeeded, numOutputChansNeeded, saved.get(), true, preferredDeviceName);\n    }\n\n    sendChangeMessage();\n}\n\nvoid AudioDeviceManager::midiDeviceListChanged()\n"
    "    error = setAudioDeviceSetup (setup, true);\n\n    if (error.isNotEmpty() && selectDefaultDeviceOnFailure)\n"
    "    // SSO25_SOUND_DEVICE: a setup saved while there was no device is not a choice of no sound\n    const auto noneSaved = setup.inputDeviceName.isEmpty() && setup.outputDeviceName.isEmpty();\n\n    if (! noneSaved || xml.hasAttribute (\"audioDeviceOff\"))\n        error = setAudioDeviceSetup (setup, true);\n\n    if ((error.isNotEmpty() || (noneSaved && ! xml.hasAttribute (\"audioDeviceOff\"))) && selectDefaultDeviceOnFailure)\n"
    "        deleteCurrentDevice();\n\n        if (treatAsChosenDevice)\n            updateXml();\n\n        return {};\n"
    "        deleteCurrentDevice();\n\n        if (treatAsChosenDevice) // SSO25_SOUND_DEVICE: no sound is a choice where there is a device to choose\n            updateXml (true, getCurrentDeviceTypeObject() != nullptr && ! getCurrentDeviceTypeObject()->getDeviceNames (false).isEmpty());\n\n        return {};\n"
    "    if (currentSetup.inputChannels.isZero() && currentSetup.outputChannels.isZero())\n    {\n        if (treatAsChosenDevice)\n            updateXml();\n"
    "    if (currentSetup.inputChannels.isZero() && currentSetup.outputChannels.isZero())\n    {\n        if (treatAsChosenDevice)\n            updateXml (true);\n"
    "                *(lastDeviceTypeConfigs.getUnchecked (i)) = currentSetup;\n\n        if (treatAsChosenDevice)\n            updateXml();\n"
    "                *(lastDeviceTypeConfigs.getUnchecked (i)) = currentSetup;\n\n        if (treatAsChosenDevice)\n            updateXml (true);\n"
    "void AudioDeviceManager::updateXml()\n{\n    lastExplicitSettings.reset (new XmlElement (\"DEVICESETUP\"));\n\n    lastExplicitSettings->setAttribute (\"deviceType\", currentDeviceType);\n    lastExplicitSettings->setAttribute (\"audioOutputDeviceName\", currentSetup.outputDeviceName);\n    lastExplicitSettings->setAttribute (\"audioInputDeviceName\", currentSetup.inputDeviceName);\n\n    if (currentAudioDevice != nullptr)\n    {\n"
    "bool AudioDeviceManager::isDeviceChosen() const\n{\n    return lastExplicitSettings != nullptr\n        && (lastExplicitSettings->hasAttribute (\"audioDeviceOff\")\n            || lastExplicitSettings->getStringAttribute (\"audioDeviceName\").isNotEmpty()\n            || lastExplicitSettings->getStringAttribute (\"audioOutputDeviceName\").isNotEmpty()\n            || lastExplicitSettings->getStringAttribute (\"audioInputDeviceName\").isNotEmpty());\n}\n\nvoid AudioDeviceManager::updateXml (bool deviceChosen, bool switchedOff)\n{\n    const auto previous = std::move (lastExplicitSettings);\n    lastExplicitSettings.reset (new XmlElement (\"DEVICESETUP\"));\n\n    if (deviceChosen)\n    {\n        lastExplicitSettings->setAttribute (\"deviceType\", currentDeviceType);\n        lastExplicitSettings->setAttribute (\"audioOutputDeviceName\", currentSetup.outputDeviceName);\n        lastExplicitSettings->setAttribute (\"audioInputDeviceName\", currentSetup.inputDeviceName);\n\n        if (switchedOff)\n            lastExplicitSettings->setAttribute (\"audioDeviceOff\", 1);\n    }\n    else if (previous != nullptr)\n    {\n        for (auto* name : { \"deviceType\", \"audioDeviceName\", \"audioOutputDeviceName\", \"audioInputDeviceName\", \"audioDeviceRate\", \"audioDeviceBufferSize\", \"audioDeviceInChans\", \"audioDeviceOutChans\", \"audioDeviceOff\" })\n            if (previous->hasAttribute (name))\n                lastExplicitSettings->setAttribute (name, previous->getStringAttribute (name));\n    }\n\n    if (deviceChosen && currentAudioDevice != nullptr)\n    {\n")
