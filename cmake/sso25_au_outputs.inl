    // SSO-25, inside YUP's Audio Unit wrapper: the organ's four outputs (cmake/sso25_au_outputs.cmake).

    void sso25MakeOutputs()
    {
        CreateElements();
        SetNumberOfElements (kAudioUnitScope_Output, static_cast<UInt32> (jmax (1, processor->getNumAudioOutputs())));

        UInt32 element = 0;
        for (const auto& bus : processor->getBusLayout().getOutputBuses())
        {
            if (bus.getType() != AudioBus::Type::Audio)
                continue;

            const auto name = bus.getName().toCFString();
            Output (element++).SetName (name);
            CFRelease (name);
        }
    }

    // Only the main output's channels are agreed with the host: the others keep the ones they have
    bool ValidFormat (AudioUnitScope inScope, AudioUnitElement inElement, const AudioStreamBasicDescription& inNewFormat) override
    {
        if (! AudioPluginAUBase::ValidFormat (inScope, inElement, inNewFormat))
            return false;

        return inScope != kAudioUnitScope_Output || inElement == 0 || ! isAudioBusElement (inScope, inElement)
            || static_cast<int> (inNewFormat.mChannelsPerFrame) == processor->getBusLayout().getAudioBusNumChannels (static_cast<int> (inElement), false);
    }

    // The host asks for the outputs it uses one after the other, all with the same time stamp. The first one asked for has
    // the organ play into all of them, each into its element's own buffer, and the others only hand theirs over. Returns
    // true when the organ has to play. An output the host never asked for is given to the organ without buffers, as a
    // switched-off one in VST3: what would play there stays on the main output.
    bool sso25BeginOutputs (const AudioTimeStamp& timeStamp, UInt32 asked, UInt32 numFrames)
    {
        const auto askedBit = static_cast<uint32> (1) << asked;

        // the same output asked for again is the next block, also from a host whose time stamp stands still
        const bool newBlock = NeedsToRender (timeStamp) || (sso25OutputsGiven & askedBit) != 0;

        if (newBlock)
        {
            sso25OutputsGiven = 0;
            sso25OutputsPlayed = 0;
            sso25OutputsUsed |= askedBit | 1u;
            sso25FramesPlayed = numFrames;

            audioChannels.clear();
            renderViews.outputBusViews.clear();

            size_t channel = 0;
            UInt32 element = 0;

            for (const auto& bus : processor->getBusLayout().getOutputBuses())
            {
                if (bus.getType() != AudioBus::Type::Audio)
                    continue;

                const auto numChannels = static_cast<UInt32> (bus.getNumChannels());
                auto* pointers = renderViews.outputChannelPtrStorage.data() + channel;
                std::fill (pointers, pointers + numChannels, nullptr);

                const auto elementBit = static_cast<uint32> (1) << element;
                auto& output = Output (element);

                // the one asked for has its buffers already; a host that keeps the memory of the others to itself gets them silent
                if ((sso25OutputsUsed & elementBit) != 0 && (element == asked || output.WillAllocateBuffer()))
                {
                    const auto& buffers = element == asked ? output.GetBufferList() : output.PrepareBuffer (numFrames);

                    for (UInt32 ch = 0; ch < jmin (numChannels, buffers.mNumberBuffers); ++ch)
                    {
                        pointers[ch] = static_cast<float*> (buffers.mBuffers[element == 0 ? mapChannel (mainOutputOrder, ch) : ch].mData);
                        audioChannels.push_back (pointers[ch]);
                    }

                    sso25OutputsPlayed |= elementBit;
                }

                renderViews.outputBusViews.emplace_back (pointers, static_cast<int> (numChannels), bus.getRole());
                channel += numChannels;
                ++element;
            }
        }
        else if ((sso25OutputsPlayed & askedBit) == 0 || numFrames > sso25FramesPlayed)
        {
            // asked for for the first time, when this block has already been played without it
            auto& buffers = Output (asked).GetBufferList();
            for (UInt32 ch = 0; ch < buffers.mNumberBuffers; ++ch)
                std::memset (buffers.mBuffers[ch].mData, 0, buffers.mBuffers[ch].mDataByteSize);

            sso25OutputsUsed |= askedBit;
        }

        sso25OutputsGiven |= askedBit;
        return newBlock;
    }

    // One bit for each output (render thread only)
    uint32 sso25OutputsUsed = 0;    // asked for by the host at least once
    uint32 sso25OutputsPlayed = 0;  // the organ played into it in this block
    uint32 sso25OutputsGiven = 0;   // handed to the host in this block
    UInt32 sso25FramesPlayed = 0;
