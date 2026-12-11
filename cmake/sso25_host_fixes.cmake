# SSO-25: fixes to YUP's CLAP and VST3 wrappers for problems reported by users of 0.8.1
# (included by CMakeLists.txt; sso25_yup_src is the YUP checkout). Each patch looks for the exact
# YUP code it changes and stops the configure when that code is not there any more.

function (sso25_patch file marker)
    file (READ "${file}" src)
    if (src MATCHES "${marker}")
        return()
    endif()
    math (EXPR last "${ARGC} - 1")
    foreach (i RANGE 2 ${last} 2)
        math (EXPR j "${i} + 1")
        set (old "${ARGV${i}}")
        set (new "${ARGV${j}}")
        string (FIND "${src}" "${old}" at)
        if (at EQUAL -1)
            message (FATAL_ERROR "SSO-25: YUP changed, the ${marker} patch of ${file} could not be applied:\n${old}")
        endif()
        string (REPLACE "${old}" "${new}" src "${src}")
    endforeach()
    file (WRITE "${file}" "${src}")
endfunction()

set (sso25_clapw "${sso25_yup_src}/modules/yup_audio_plugin_client/clap/yup_audio_plugin_client_CLAP.cpp")
set (sso25_vst3w "${sso25_yup_src}/modules/yup_audio_plugin_client/vst3/yup_audio_plugin_client_VST3.cpp")

# CLAP had no plugin window: YUP's CLAP wrapper sized the editor inside it but never itself, so the
# window it put in the DAW's window stayed 0 x 0 (1 x 1 on screen) unless the host happened to call
# set_size. The wrapper now takes the editor's size when it is made, as the VST3 wrapper does.
sso25_patch ("${sso25_clapw}" "SSO25_CLAP_EDITOR_SIZE"
    "        processorEditor->setSize (processorEditor->getConstrainedSize (processorEditor->getInitialSize()).to<float>());\n        addAndMakeVisible (*processorEditor);\n"
    "        processorEditor->setSize (processorEditor->getConstrainedSize (processorEditor->getInitialSize()).to<float>());\n        setSize (processorEditor->getBounds().getSize()); // SSO25_CLAP_EDITOR_SIZE\n        addAndMakeVisible (*processorEditor);\n")

# Crash of the whole DAW (reported in Ableton Live): a host may hand over an output bus it has
# switched off (the Great and Pedal Line outputs, when nothing is routed from them) without
# buffers. Both wrappers read the channels of every bus into one list without looking, and read
# through the null pointer. Buses and channels without buffers are now left out of that list;
# SSO-25 already skips them in its own per-bus outputs.
sso25_patch ("${sso25_vst3w}" "SSO25_NULL_BUSES"
    "                    for (int32 ch = 0; ch < data.outputs[busIdx].numChannels; ++ch)\n                        outputChannelsDouble.push_back (reinterpret_cast<double*> (data.outputs[busIdx].channelBuffers64[mapOutputChannel (data, busIdx, ch)]));\n"
    "                    for (int32 ch = 0; data.outputs[busIdx].channelBuffers64 != nullptr && ch < data.outputs[busIdx].numChannels; ++ch) // SSO25_NULL_BUSES\n                        if (auto* channel = data.outputs[busIdx].channelBuffers64[mapOutputChannel (data, busIdx, ch)])\n                            outputChannelsDouble.push_back (reinterpret_cast<double*> (channel));\n"
    "                    for (int32 ch = 0; ch < data.outputs[busIdx].numChannels; ++ch)\n                        outputChannelsFloat.push_back (reinterpret_cast<float*> (data.outputs[busIdx].channelBuffers32[mapOutputChannel (data, busIdx, ch)]));\n"
    "                    for (int32 ch = 0; data.outputs[busIdx].channelBuffers32 != nullptr && ch < data.outputs[busIdx].numChannels; ++ch)\n                        if (auto* channel = data.outputs[busIdx].channelBuffers32[mapOutputChannel (data, busIdx, ch)])\n                            outputChannelsFloat.push_back (reinterpret_cast<float*> (channel));\n")

sso25_patch ("${sso25_clapw}" "SSO25_NULL_BUSES"
    "                for (uint32_t ch = 0; ch < process->audio_outputs[busIdx].channel_count; ++ch)\n                    wrapper->outputChannelsDouble.push_back (process->audio_outputs[busIdx].data64[ch]);\n"
    "                for (uint32_t ch = 0; process->audio_outputs[busIdx].data64 != nullptr && ch < process->audio_outputs[busIdx].channel_count; ++ch) // SSO25_NULL_BUSES\n                    if (auto* channel = process->audio_outputs[busIdx].data64[ch])\n                        wrapper->outputChannelsDouble.push_back (channel);\n"
    "                for (uint32_t ch = 0; ch < process->audio_outputs[busIdx].channel_count; ++ch)\n                    wrapper->outputChannelsFloat.push_back (process->audio_outputs[busIdx].data32[ch]);\n"
    "                for (uint32_t ch = 0; process->audio_outputs[busIdx].data32 != nullptr && ch < process->audio_outputs[busIdx].channel_count; ++ch)\n                    if (auto* channel = process->audio_outputs[busIdx].data32[ch])\n                        wrapper->outputChannelsFloat.push_back (channel);\n")

# Crash of the whole DAW on a MIDI system exclusive event without data (VST3): the wrapper handed
# the host's pointer to the MIDI buffer without looking, which read the first byte through it.
# Found with the Vst3Host hostfuzz test. Empty SysEx events are now skipped.
sso25_patch ("${sso25_vst3w}" "SSO25_EMPTY_SYSEX"
    "                        if (e.data.type == Vst::DataEvent::kMidiSysEx)\n                            midiBuffer.addEvent"
    "                        if (e.data.type == Vst::DataEvent::kMidiSysEx && e.data.bytes != nullptr && e.data.size > 0) // SSO25_EMPTY_SYSEX\n                            midiBuffer.addEvent")

# The Great and pedal outputs start switched off (owner, 2026-12-11), as on most multi-output
# instruments: the DAW makes one stereo channel, and the others when the user switches them on. A
# host may still hand over buffers for a switched-off output; SSO-25 then gets no channels for it
# (so Line keeps those manuals on the main output, nothing goes silent) and the buffers are cleared.
sso25_patch ("${sso25_vst3w}" "SSO25_INACTIVE_BUSES"
    "    AudioBusBufferView<FloatType> buildVST3OutputBusView (const Vst::ProcessData& data, int32 busIdx)\n    {\n        const auto& outBus = data.outputs[busIdx];\n"
    "    AudioBusBufferView<FloatType> buildVST3OutputBusView (const Vst::ProcessData& data, int32 busIdx)\n    {\n        const auto& outBus = data.outputs[busIdx];\n\n        // SSO25_INACTIVE_BUSES\n        if (busIdx > 0 && busIdx < static_cast<int32> (audioOutputs.size()) && ! audioOutputs[static_cast<size_t> (busIdx)]->isActive())\n        {\n            for (int32 ch = 0; outBus.numChannels > 0 && ch < outBus.numChannels; ++ch)\n            {\n                if constexpr (std::is_same_v<FloatType, double>)\n                {\n                    if (outBus.channelBuffers64 != nullptr && outBus.channelBuffers64[ch] != nullptr)\n                        std::memset (outBus.channelBuffers64[ch], 0, sizeof (double) * static_cast<size_t> (data.numSamples));\n                }\n                else if (outBus.channelBuffers32 != nullptr && outBus.channelBuffers32[ch] != nullptr)\n                    std::memset (outBus.channelBuffers32[ch], 0, sizeof (float) * static_cast<size_t> (data.numSamples));\n            }\n            return { nullptr, static_cast<int> (outBus.numChannels), processor->getBusLayout().getAudioBusRole (busIdx, false) };\n        }\n")
