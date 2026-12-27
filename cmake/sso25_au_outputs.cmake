# SSO-25: the organ's four outputs in the Audio Unit, the format of Logic Pro and MainStage. YUP's wrapper gives an
# instrument one output, whatever the plugin has, so on LINE the Great, the pedal and the Symphonizers could only go out
# with the Swell, although the VST3 and the CLAP have an output for each. The unit now has one output element per output
# of the organ, with its name (cmake/sso25_au_outputs.inl). A host that uses the first one only, as Logic with
# the instrument on "Stereo" and GarageBand do, still gets the whole organ there (AuZoo au-outputs).
sso25_patch ("${sso25_auw}" "SSO25_AU_OUTPUTS"
    "            processor->addListener (this);\n        }\n\n        addParameterListeners();\n"
    "            processor->addListener (this);\n#if YupPlugin_IsSynth\n            sso25MakeOutputs(); // SSO25_AU_OUTPUTS\n#endif\n        }\n\n        addParameterListeners();\n"
    "                              getTotalAudioOutputChannels (*processor));\n        auxiliaryInputValid.resize"
    "                              getTotalAudioOutputChannels (*processor));\n#if YupPlugin_IsSynth\n        sso25PrepareOutputs();\n#endif\n        auxiliaryInputValid.resize"
    "        auto& outputBus = Output (inBusNumber);\n\n        outputBus.PrepareBuffer (inNumberFrames);\n        AudioBufferList& outBufList = outputBus.GetBufferList();\n\n        audioChannels.clear();\n        for (UInt32 ch = 0; ch < outBufList.mNumberBuffers; ++ch)\n        {\n            const auto auChannel = inBusNumber == 0 ? mapChannel (mainOutputOrder, ch) : ch;\n            audioChannels.push_back (static_cast<float*> (outBufList.mBuffers[auChannel].mData));\n        }\n\n"
    "        if (! sso25BeginOutputs (inTimeStamp, inBusNumber, inNumberFrames))\n            return noErr; // played when the first output of this block was asked for\n\n"
    "                                                 processParamChangeBuffer,\n                                                 &playHead };\n            processAudioBlock (*processor, context, bypass.isBypassed());\n\n            if (inBusNumber == 0)\n                sendMidiOutput (renderMidiBuffer, inTimeStamp);\n"
    "                                                 processParamChangeBuffer,\n                                                 &playHead,\n                                                 {},\n                                                 { renderViews.outputBusViews.data(), renderViews.outputBusViews.size() } };\n            processAudioBlock (*processor, context, bypass.isBypassed());\n\n            sendMidiOutput (renderMidiBuffer, inTimeStamp);\n"
    "        return inScope == kAudioUnitScope_Output && inElement == 0;\n    }\n"
    "        return inScope == kAudioUnitScope_Output && isAudioBusElement (inScope, inElement);\n    }\n\n#include \"${CMAKE_CURRENT_LIST_DIR}/sso25_au_outputs.inl\"\n")
