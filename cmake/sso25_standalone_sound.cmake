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
# 4. The sound device stopped while the list of devices stayed the same (Windows' sound service restarted, another
#    program took the device for itself, the JACK server or PipeWire restarted on Linux): silent until opened again.
#
# The device part of the saved setup now changes only when a device is chosen. "No sound" is a choice only when there
# was a device to choose, and is saved as audioDeviceOff. A device that stopped is opened again (SSO25_SOUND_WATCH): the
# app looks once a second, and after two looks with no sound asked for and the device itself saying that it stopped, it
# opens what it would open at its start, and goes on trying every two seconds until one opens. On Windows a device that
# says it plays is not believed: the sound asked for since the last look has to be about what it can play.
#
# A restarted sound service on Windows was worse than silent: the service took no more sound from the app, and YUP's
# Windows Audio device went straight on to the next block, a whole processor core busy playing to nobody. After ten
# blocks refused in a row the device is now over (SSO25_WASAPI_LOST), and the app opens it again.
set (sso25_audio_io "${sso25_yup_src}/modules/yup_audio_devices/audio_io")

sso25_patch ("${sso25_audio_io}/yup_AudioDeviceManager.h" "SSO25_SOUND_DEVICE"
    "    void updateXml();\n"
    "    // SSO25_SOUND_DEVICE: the device part is written only when the user chose the device (or none: switchedOff)\n    void updateXml (bool deviceChosen = false, bool switchedOff = false);\n    bool isDeviceChosen() const;\n    bool openingAgain = false;\n")
sso25_patch ("${sso25_audio_io}/yup_AudioDeviceManager.cpp" "SSO25_SOUND_DEVICE"
    "        if (lastExplicitSettings == nullptr && preferredDeviceName.isEmpty())\n"
    "        if (! isDeviceChosen() && preferredDeviceName.isEmpty())\n"
    "        updateCurrentSetup();\n    }\n\n    sendChangeMessage();\n}\n\nvoid AudioDeviceManager::midiDeviceListChanged()\n"
    "        updateCurrentSetup();\n    }\n#if ! YUP_MOBILE\n    else if (! openingAgain && (lastExplicitSettings == nullptr || ! lastExplicitSettings->hasAttribute (\"audioDeviceOff\")))\n    {\n        // SSO25_SOUND_DEVICE: nothing is open, and not because the user wants no sound: the device came back, or the\n        // first one was plugged in. (Each type tells of its own list only, the others may still have their old one.)\n        const ScopedValueSetter<bool> once (openingAgain, true);\n\n        for (auto* type : availableDeviceTypes)\n            type->scanForDevices();\n\n        const auto saved = createStateXml();\n        initialise (numInputChansNeeded, numOutputChansNeeded, saved.get(), true, preferredDeviceName);\n    }\n#endif\n\n    sendChangeMessage();\n}\n\nvoid AudioDeviceManager::midiDeviceListChanged()\n"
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

sso25_patch ("${sso25_audio_io}/yup_AudioDeviceManager.h" "SSO25_SOUND_WATCH"
    "    void closeAudioDevice();\n\n"
    "    void closeAudioDevice();\n\n    /** SSO25_SOUND_WATCH: called once a second. Opens a sound device again if the one in use stopped by itself.\n        Returns true when it tried and none opened. */\n    bool reopenStoppedDevice();\n\n"
    "    int testSoundPosition = 0;\n"
    "    int testSoundPosition = 0;\n\n    std::atomic<uint32> samplesAsked { 0 }; // SSO25_SOUND_WATCH\n    uint32 lastSamplesAsked = 0;\n    int secondsStopped = 0;\n    bool reopening = false;\n")
sso25_patch ("${sso25_audio_io}/yup_AudioDeviceManager.cpp" "SSO25_SOUND_WATCH"
    "    const AudioLockType::ScopedLockType sl (audioCallbackLock);\n\n    inputLevelGetter->updateLevel ("
    "    samplesAsked.fetch_add (static_cast<uint32> (jmax (0, numSamples)), std::memory_order_relaxed); // SSO25_SOUND_WATCH\n\n    const AudioLockType::ScopedLockType sl (audioCallbackLock);\n\n    inputLevelGetter->updateLevel ("
    "void AudioDeviceManager::restartLastAudioDevice()\n{\n"
    "bool AudioDeviceManager::reopenStoppedDevice() // SSO25_SOUND_WATCH\n{\n    const auto asked = samplesAsked.load (std::memory_order_relaxed);\n    const auto sinceLastLook = asked - std::exchange (lastSamplesAsked, asked);\n    const auto saysItPlays = currentAudioDevice != nullptr && currentAudioDevice->isOpen() && currentAudioDevice->isPlaying();\n    auto isFine = currentAudioDevice != nullptr && (sinceLastLook > 0 || saysItPlays);\n\n#if YUP_WINDOWS\n    // Windows Audio and DirectSound may go on \"playing\" to a sound service that was restarted, much slower or much faster\n    // than anyone could hear: what counts is the sound asked for. (ASIO may stop for its control panel; and elsewhere a\n    // JACK or PipeWire program with nothing connected to it is asked for nothing.)\n    if (currentAudioDevice != nullptr && currentAudioDevice->getTypeName() != \"ASIO\")\n    {\n        const auto aSecond = currentAudioDevice->getCurrentSampleRate();\n        isFine = sinceLastLook > aSecond * 0.25 && sinceLastLook < aSecond * 4.0;\n    }\n#endif\n\n    if (isFine)\n    {\n        secondsStopped = 0;\n        reopening = false;\n        return false;\n    }\n\n    // with no device open, the list of devices tells of a new one, unless one was in use and stopped\n    if (currentAudioDevice == nullptr && ! reopening)\n        return false;\n\n    if (++secondsStopped < (saysItPlays ? 4 : 2))\n        return false;\n\n    secondsStopped = 0;\n\n    if (lastExplicitSettings != nullptr && lastExplicitSettings->hasAttribute (\"audioDeviceOff\"))\n    {\n        reopening = false;\n        return false;\n    }\n\n    reopening = true;\n    closeAudioDevice();\n\n    for (auto* type : availableDeviceTypes)\n        type->scanForDevices();\n\n    const auto saved = createStateXml();\n    initialise (numInputChansNeeded, numOutputChansNeeded, saved.get(), true, preferredDeviceName);\n    sendChangeMessage();\n    return currentAudioDevice == nullptr;\n}\n\nvoid AudioDeviceManager::restartLastAudioDevice()\n{\n")

sso25_patch ("${sso25_yup_src}/modules/yup_audio_devices/native/yup_WASAPI_windows.cpp" "SSO25_WASAPI_LOST"
    "            if (check (renderClient->GetBuffer ((UINT32) samplesToDo, &outputData)))\n            {\n                for (int i = 0; i < numChannelsToCopy; ++i)\n"
    "            if (check (renderClient->GetBuffer ((UINT32) samplesToDo, &outputData)))\n            {\n                refusedInARow = 0;\n\n                for (int i = 0; i < numChannelsToCopy; ++i)\n"
    "                renderClient->ReleaseBuffer ((UINT32) samplesToDo, 0);\n            }\n\n            bufferSize -= samplesToDo;\n"
    "                renderClient->ReleaseBuffer ((UINT32) samplesToDo, 0);\n            }\n            else if (++refusedInARow >= 10) // SSO25_WASAPI_LOST: the device or the sound service is gone\n            {\n                shouldShutdown = true;\n                break;\n            }\n\n            bufferSize -= samplesToDo;\n"
    "    ComSmartPtr<IAudioRenderClient> renderClient;\n"
    "    ComSmartPtr<IAudioRenderClient> renderClient;\n    int refusedInARow = 0;\n"
    "            if (! inputDeviceActive && ! outputDeviceActive)\n                continue;\n"
    "            if (! inputDeviceActive && ! outputDeviceActive)\n            {\n                Thread::sleep (1); // a stopped device is no reason to keep a processor core busy\n                continue;\n            }\n")

# (Not in a browser nor on a phone: the system stops the sound there whenever it likes, and gives it back. An iPhone also
# tells of a new list of devices from inside the opening of its only one, so opening it again from there never ended.)
sso25_patch ("${sso25_standalone}" "SSO25_SOUND_WATCH"
    "        deviceManager.addAudioCallback (&player);\n"
    "        deviceManager.addAudioCallback (&player);\n#if ! (YUP_WASM || YUP_MOBILE)\n        soundWatch = std::make_unique<SoundWatch> (*this); // SSO25_SOUND_WATCH\n#endif\n"
    "        saveState();\n\n        content = nullptr;\n"
    "#if ! (YUP_WASM || YUP_MOBILE)\n        soundWatch.reset();\n#endif\n\n        saveState();\n\n        content = nullptr;\n"
    "    AudioDeviceManager deviceManager;\n"
    "    AudioDeviceManager deviceManager;\n\n#if ! (YUP_WASM || YUP_MOBILE)\n    struct SoundWatch final : private Timer\n    {\n        explicit SoundWatch (AudioProcessorApplication& application)\n            : app (application)\n        {\n            startTimer (1000);\n        }\n\n        void timerCallback() override\n        {\n            [[maybe_unused]] const auto noneOpened = app.deviceManager.reopenStoppedDevice();\n#if YUP_LINUX\n            if (noneOpened)\n                app.tryOtherDrivers();\n#endif\n        }\n\n        AudioProcessorApplication& app;\n    };\n\n    std::unique_ptr<SoundWatch> soundWatch;\n#endif\n")

# Mac: with a sound device that also has inputs (most audio interfaces) the app asked for the microphone, and showed no
# window until that was answered: macOS asks for any app whose Info.plist has a text for the question, also when it only
# plays. SSO-25 has no input, so it has no such text, macOS asks nothing and the sound plays (measured with a virtual
# device with one input stream, 2026-12-24).
if (APPLE AND NOT IOS)
    sso25_patch ("${sso25_yup_src}/cmake/platforms/mac/ApplicationInfo.plist.in" "SSO25_NO_MICROPHONE"
        "\t<key>NSMicrophoneUsageDescription</key>\n\t<string>@YUP_MICROPHONE_USAGE@</string>\n"
        "\t<!-- SSO25_NO_MICROPHONE: the app only plays -->\n")
endif()
