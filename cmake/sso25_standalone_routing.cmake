# SSO-25: the Standalone app sends each output of the organ (Main / Swell, Great, Pedal, Symphonizer) to the
# sound card outputs the user picks, in a card of the Settings window (owner, 2026-12-13: the
# Standalone feeding an audio interface, each output leaving on its own analog output).
# YUP copied output n of the plugin to output n of the device, and SSO-25 kept the whole organ on
# the first two outputs in the Standalone. The routing itself is cmake/sso25_standalone_routing.inl.


# The routing code goes into the wrapper ahead of the player that uses it.
sso25_patch ("${sso25_standalone}" "SSO25_OUTPUT_ROUTING"
    "#include \"yup_StandaloneProcessorPlayer.h\"\n"
    "#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_xml_file.h\"\n\nnamespace yup\n{\n#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_standalone_routing.inl\" // SSO25_OUTPUT_ROUTING\n} // namespace yup\n\n#include \"yup_StandaloneProcessorPlayer.h\"\n"
    # the outputs of this processor, and the file the choices are kept in, before the device starts
    "        const auto deviceError = deviceManager.initialise ("
    "        StandaloneOutputRouting::get().setBuses (*processor);\n        StandaloneOutputRouting::get().setFile (stateStore.getFile() == File() ? File() : stateStore.getFile().getSiblingFile (\"outputs.xml\"));\n        StandaloneOutputRouting::get().load();\n\n        const auto deviceError = deviceManager.initialise (")

# The player adds each output of the processor to the device outputs it is sent to. Output n of
# the device is found by its number, whichever of the device's outputs are turned on.
sso25_patch ("${sso25_wrappers}/standalone/yup_StandaloneProcessorPlayer.h" "SSO25_OUTPUT_ROUTING"
    "        deviceMidi.ensureSize (midiStorageBytes);\n\n        prepare ("
    "        deviceMidi.ensureSize (midiStorageBytes);\n\n        // SSO25_OUTPUT_ROUTING: where each device output is in the callback's array (-1: not on)\n        const auto active = device->getActiveOutputChannels();\n        sso25ActiveIndex.assign ((size_t) jmax (0, active.getHighestBit() + 1), -1);\n        for (int output = 0, index = 0; output < (int) sso25ActiveIndex.size(); ++output)\n            if (active[output])\n                sso25ActiveIndex[(size_t) output] = index++;\n\n        prepare ("
    "        for (int ch = 0; ch < numOutputChannels; ++ch)\n        {\n            auto* destination = outputChannelData[ch];"
    "        if (StandaloneOutputRouting::get().getNumBuses() > 0)\n            sso25RouteOutputs (workChannels, numProcessorOutputs, sso25ActiveIndex, outputChannelData, numOutputChannels, start, numSamples);\n        else\n        for (int ch = 0; ch < numOutputChannels; ++ch)\n        {\n            auto* destination = outputChannelData[ch];"
    # what the processor writes to: the work buffer, less an output that goes with its keyboard
    "        buildBusViews();\n\n"
    "        sso25BusChannels = workChannels;\n        buildBusViews();\n\n"
    "            outputViews.emplace_back (workChannels.data() + channel,"
    "            outputViews.emplace_back (sso25BusChannels.data() + channel,"
    "        AudioBuffer<float> audio (workChannels.data(),"
    "        StandaloneOutputRouting::get().giveBuses (workChannels, sso25BusChannels);\n        AudioBuffer<float> audio (workChannels.data(),"
    "    int numProcessorOutputs = 0;\n"
    "    int numProcessorOutputs = 0;\n    std::vector<int> sso25ActiveIndex;\n    std::vector<float*> sso25BusChannels;\n")

# The Settings window shows the card beside the device settings (or under them when the window is
# narrow); a click outside both closes it, as before outside the device settings.
sso25_patch ("${sso25_standalone_content}" "SSO25_OUTPUT_ROUTING"
    "            , panel (manager)\n"
    "            , panel (manager)\n            , routingCard (manager) // SSO25_OUTPUT_ROUTING\n"
    "            addAndMakeVisible (panel);\n"
    "            addAndMakeVisible (panel);\n            if (StandaloneOutputRouting::get().getNumBuses() > 0)\n                addAndMakeVisible (routingCard);\n"
    "            panel.setBounds (area.withSizeKeepingCenter (jmin (area.getWidth(), panelWidth),\n                                                         jmin (area.getHeight(), panel.getPreferredHeight())));\n"
    "            if (! routingCard.isVisible())\n            {\n                panel.setBounds (area.withSizeKeepingCenter (jmin (area.getWidth(), panelWidth),\n                                                             jmin (area.getHeight(), panel.getPreferredHeight())));\n                return;\n            }\n\n            const auto routingHeight = routingCard.getPreferredHeight();\n            if (area.getWidth() >= panelWidth + routingWidth)\n            {\n                auto row = area.withSizeKeepingCenter (panelWidth + routingWidth, jmin (area.getHeight(), jmax (panel.getPreferredHeight(), routingHeight)));\n                panel.setBounds (row.removeFromLeft (panelWidth).withHeight (jmin (area.getHeight(), panel.getPreferredHeight())));\n                routingCard.setBounds (row.withHeight (jmax (panel.getHeight(), jmin (row.getHeight(), routingHeight))));   // as tall as the device settings beside it\n            }\n            else\n            {\n                const auto width = jmin (area.getWidth(), panelWidth);\n                const auto panelHeight = jmax (0.0f, jmin (area.getHeight() - routingHeight, panel.getPreferredHeight()));\n                auto column = area.withSizeKeepingCenter (width, jmin (area.getHeight(), panelHeight + routingHeight));\n                panel.setBounds (column.removeFromTop (panelHeight));\n                routingCard.setBounds (column);\n            }\n"
    "            if (! panel.getBounds().contains (event.getPosition()))"
    "            if (! panel.getBounds().contains (event.getPosition())\n                && ! (routingCard.isVisible() && routingCard.getBounds().contains (event.getPosition())))"
    "        AudioDeviceManagerPanel panel;\n"
    "        AudioDeviceManagerPanel panel;\n        StandaloneRoutingCard routingCard;\n        static constexpr float routingWidth = 560.0f;\n")

# Windows: the ASIO driver joins the list (CMakeLists.txt, SSO25_ASIO). YUP makes its own list of
# drivers when it is first asked for it, so the list is made first and ASIO added after it.
sso25_patch ("${sso25_standalone}" "SSO25_ASIO_DRIVER"
    "extern \"C\" yup::AudioProcessor* YUP_AUDIO_PLUGIN_CREATE_FUNCTION();\n"
    "extern \"C\" yup::AudioProcessor* YUP_AUDIO_PLUGIN_CREATE_FUNCTION();\n\n#if SSO25_ASIO // SSO25_ASIO_DRIVER\nnamespace yup\n{\nAudioIODeviceType* sso25CreateAsioDeviceType();\n}\n#endif\n"
    "        StandaloneOutputRouting::get().load();\n"
    "        StandaloneOutputRouting::get().load();\n\n#if SSO25_ASIO\n        deviceManager.getAvailableDeviceTypes();\n        if (std::unique_ptr<AudioIODeviceType> asio { sso25CreateAsioDeviceType() })\n        {\n            asio->scanForDevices();\n            deviceManager.addAudioDeviceType (std::move (asio));\n        }\n#endif\n")

# Linux: ALSA is tried first and always has a "default" device, also where it cannot open: on a computer
# whose sound card belongs to a JACK server the app started without sound, though JACK was there. With no
# driver chosen in Settings yet, or with the chosen one gone, the next one that opens is used; that is not saved as
# a choice, so every start looks again (found with a JACK-only setup, 2026-12-23).
sso25_patch ("${sso25_standalone}" "SSO25_NEXT_DRIVER"
    "            yup::Logger::outputDebugString (\"Unable to open the audio device: \" + deviceError);\n"
    "            yup::Logger::outputDebugString (\"Unable to open the audio device: \" + deviceError);\n\n#if YUP_LINUX // SSO25_NEXT_DRIVER\n        tryOtherDrivers();\n#endif\n"
    "private:\n    void saveState()\n    {\n"
    "private:\n#if YUP_LINUX // SSO25_NEXT_DRIVER\n    void tryOtherDrivers()\n    {\n        const auto saved = deviceManager.createStateXml();\n        if (deviceManager.getCurrentAudioDevice() != nullptr || (saved != nullptr && saved->hasAttribute (\"audioDeviceOff\")))\n            return;\n\n        const auto first = deviceManager.getCurrentAudioDeviceType();\n        StringArray others;\n        for (auto* type : deviceManager.getAvailableDeviceTypes())\n            if (type->getTypeName() != first && ! type->getDeviceNames (false).isEmpty())\n                others.add (type->getTypeName());\n        for (auto& name : others)\n            if (deviceManager.getCurrentAudioDevice() == nullptr)\n                deviceManager.setCurrentAudioDeviceType (name, false);\n        if (deviceManager.getCurrentAudioDevice() != nullptr)\n            yup::Logger::outputDebugString (\"Using \" + deviceManager.getCurrentAudioDeviceType() + \" instead\");\n        else if (! others.isEmpty())\n            deviceManager.setCurrentAudioDeviceType (first, false);\n    }\n#endif\n\n    void saveState()\n    {\n")
