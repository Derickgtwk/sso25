// SSO-25: MIDI controllers in VST3 (included into YUP's VST3 wrapper by CMakeLists.txt).
//
// VST3 hosts (FL Studio, Cubase, Studio One, Live...) do not pass MIDI CC messages to a plugin:
// they ask the plugin, through IMidiMapping, which parameter each controller of each channel
// drives, and send the controller as changes of that parameter. YUP maps nothing, so CC 11
// (expression), CC 64 (glide), the MIDI-learned controls and CC 120/123 (all notes off) never
// reached SSO-25. As JUCE did in SSO-25 1.0.0 (JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS), every
// controller of every channel gets a hidden, non-automatable parameter, with the same IDs JUCE
// used ('mdm' + n), and its changes are turned back into MIDI messages at their sample offsets.
namespace sso25_midi_cc
{
static constexpr int kChannels = 16;
static constexpr int kControllers = Steinberg::Vst::kCountCtrlNumber; // 0..127, 128 aftertouch, 129 pitch bend
static constexpr Steinberg::Vst::ParamID kFirstID = 0x6d636d00;         // 'mdm', as JUCE's managed parameters
static constexpr int kCount = kChannels * kControllers;

inline bool paramFor (Steinberg::int32 busIndex, Steinberg::int16 channel, Steinberg::Vst::CtrlNumber controller, Steinberg::Vst::ParamID& id)
{
    if (busIndex != 0 || channel < 0 || channel >= kChannels || controller < 0 || controller >= kControllers)
        return false;
    id = kFirstID + (Steinberg::Vst::ParamID) (channel * kControllers + controller);
    return true;
}

inline bool isCcParam (Steinberg::Vst::ParamID id) noexcept
{
    return id >= kFirstID && id < kFirstID + (Steinberg::Vst::ParamID) kCount;
}

inline void addParameters (Steinberg::Vst::ParameterContainer& parameters)
{
    for (int i = 0; i < kCount; ++i)
    {
        const auto title = String ("MIDI CC ") + String (i / kControllers) + "|" + String (i % kControllers);
        parameters.addParameter (new Steinberg::Vst::Parameter (toTChar (title.toUTF16()),
                                                                kFirstID + (Steinberg::Vst::ParamID) i, nullptr, 0.0, 0,
                                                                0, Steinberg::Vst::kRootUnitId));
    }
}

// The points of one controller's queue, as MIDI messages.
inline void addToMidi (Steinberg::Vst::IParamValueQueue& queue, Steinberg::Vst::ParamID id, int lastSampleOffset, MidiBuffer& midi)
{
    const int index = (int) (id - kFirstID);
    const int channel = index / kControllers + 1, controller = index % kControllers;
    for (Steinberg::int32 p = 0; p < queue.getPointCount(); ++p)
    {
        Steinberg::int32 offset = 0;
        Steinberg::Vst::ParamValue value = 0;
        if (queue.getPoint (p, offset, value) != Steinberg::kResultOk)
            continue;
        offset = jlimit (0, lastSampleOffset, (int) offset);
        value = value > 0.0 ? jmin (value, 1.0) : 0.0;   // "not a number" too
        if (controller == Steinberg::Vst::kAfterTouch)
            midi.addEvent (MidiMessage::channelPressureChange (channel, jmin (127, (int) (value * 128.0))), (int) offset);
        else if (controller == Steinberg::Vst::kPitchBend)
            midi.addEvent (MidiMessage::pitchWheel (channel, jmin (0x3fff, (int) (value * 0x4000))), (int) offset);
        else
            midi.addEvent (MidiMessage::controllerEvent (channel, controller, jmin (127, (int) (value * 128.0))), (int) offset);
    }
}
} // namespace sso25_midi_cc

