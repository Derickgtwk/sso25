#pragma once
#include <yup_audio_processors/yup_audio_processors.h>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <vector>
#include "TabDefs.h"
#include "FxpFile.h"
#include "UiNoteQueue.h"
#include "UserSettings.h"
#include "dsp/LowreyEngine.h"
#include "leslie/LeslieEngine.h"

namespace lowrey
{
// A tab's printed name without its hyphenation marks, then its footage: "Trombone 16'".
inline yup::String tabName (const TabDef& t)
{
    yup::String n = yup::String (t.name).removeCharacters ("-");
    if (*t.foot != 0) n << " " << t.foot;
    return n;
}

// A text written with the Lincolnwood's names for the flutes, or a parameter's name, as the chosen organ calls them (see kFluteTabs).
inline yup::String withFluteNames (yup::String text, int organ)
{
    if (organ != 1) return text.replace ("Tibia Main/Leslie", "Flutes Main/Leslie").replace ("Pan Tibia", "Pan Flutes").replace ("Ensemble Tibia", "Ensemble Flutes");
    if (text.startsWith ("Pedal")) return text;   // the pedals' own Flute
    for (auto* foot : { "16'", "8'", "4'" }) text = text.replace (yup::String ("Flute ") + foot, yup::String ("Tibia ") + foot);
    for (auto* name : { "Piccolo 2'", "Quint 5 1/3'", "Nazard 2 2/3'", "Tierce 1 3/5'", "Larigot 1 1/3'", "Fife 1'", "Melodia 8'" }) text = text.replace (name, "Tibia " + yup::String (name).fromFirstOccurrenceOf (" ", false, false));
    return text.replace ("Flutes: ", "Tibias: ");
}
} // namespace lowrey

// The SSO-25 processor, ported from JUCE to YUP. The engine (Source/dsp) is the same code; this
// class gives it parameters, MIDI, presets (factory + .fxp files), MIDI learn and the saved state.
class LowreyAudioProcessor : public yup::AudioProcessor,
                             private yup::Timer
{
public:
    LowreyAudioProcessor();
    ~LowreyAudioProcessor() override;

    void prepareToPlay (const yup::AudioSpec& spec) override;
    void releaseResources() override {}
    void flush() override { resetAsked = true; }   // the DAW's reset, from any thread: the next block lets go of every key
    void processBlock (yup::AudioProcessContext<float>& context) override;
    void processBlockBypassed (yup::AudioProcessContext<float>& context) override;

    bool hasEditor() const override { return true; }
    yup::AudioProcessorEditor* createEditor() override;

    bool acceptsMidi() const noexcept override { return true; }
    bool producesMidi() const noexcept override { return false; }
    int getTailSamples() override { return yup::roundToInt ((float) tailSeconds() * yup::jmax (1.0f, getSampleRate())); }

    // The factory presets are the host's program list. MIDI Program Change n picks entry n of the
    // whole preset list (factory presets first, then the user presets).
    int getCurrentPreset() const noexcept override { return yup::jmax (0, current.factory); }
    void setCurrentPreset (int index) noexcept override;
    int getNumPresets() const override { return kNumFactoryPresets; }
    yup::String getPresetName (int index) const override;
    void setPresetName (int, yup::StringRef) override {}

    yup::Result loadStateFromMemory (const yup::MemoryBlock& data) override;
    yup::Result saveStateIntoMemory (yup::MemoryBlock& data) override;

    // ---------------------------------------------------------------- parameters
    // Parameter by ID or by host index (the order they were added in).
    yup::AudioParameter* param (const yup::String& id) const;
    yup::AudioParameter* paramAt (int index) const noexcept
    {
        return yup::isPositiveAndBelow (index, (int) paramList.size()) ? paramList[(size_t) index].get() : nullptr;
    }
    int paramIndex (const yup::String& id) const;
    int getNumParams() const noexcept { return (int) paramList.size(); }

    float getPlain (const yup::String& id) const;                // message thread: a parameter's value
    void setPlain (const yup::String& id, float plain);          // message thread: as one gesture, the host is told

    // ---------------------------------------------------------------- presets
    // A preset's registration: parameter ID -> plain value, and a few entries that are not
    // parameters: the choices() below, among them the pre-amps' tube (kPresetPreampTube: index into
    // the TubeAmp's list). A preset without the tube (every factory preset, every preset saved before
    // 2026-12-08) has the organ's own, 12AX7, as it sounded when it was made. The MIDI keyboard layout
    // (kParamMidiLayout), channels and split point are never a preset's: they are how the user's keyboards are
    // wired, not part of the sound (owner, 2026-12-25: a preset switched the split on again). The
    // Drive (kParamDrive) is held by the presets saved since 2026-12-19, every factory preset and
    // Init; an older user preset without it leaves the Drive as it is.
    using Registration = std::map<yup::String, float>;
    // MIDI note name, C4 = 60 (the plugin's naming)
    static yup::String midiNoteName (int note)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return yup::String (names[((note % 12) + 12) % 12]) + yup::String (note / 12 - 1);
    }
    int midiChannel (int part) const;   // 1..16 of the Swell (0), Great (1) and pedal (2), without the split
    int splitNote() const;   // the lowest Swell note of the one-channel layout (MIDI)
    static constexpr const char* kPresetPreampTube = "preampTube";
    // The Leslie Internal speaker voicing, saved by name. A preset or project without it gets Jensen
    // legacy (kSpeakerWhenMissing); new instances, Init and the factory presets Jensen ideal.
    static constexpr const char* kPresetSpeaker    = "leslieSpeaker";
    // Which organ's circuits (owner, 2026-12-31): 0 = Lincolnwood, the organ's own, 1 = the Lowrey H25R's, chosen as one in the
    // menu. Two parts of it are saved, by name, as they were two choices until then, and a preset may mix them (-1):
    // the keying (neons and contacts, or the H25R's diodes; "GAK25H" in a preset from before is the H25R's now) and
    // the tone generator with its foldback and flute groups (dsp/ToneGenerator.h). One saved without them gets the Lincolnwood's.
    static constexpr const char* organName (int v) noexcept { return v == 2 ? "MX-1" : v == 1 ? "H25R" : v == 0 ? "Lincolnwood" : "Mixed"; }
    static constexpr int kNumOrgans = 3;
    int getOrgan() const noexcept { const int k = keying.load(); return k == generator.load() ? k : -1; }
    void setOrgan (int v) noexcept { setKeying (v); setGenerator (v); }
    static constexpr const char* kPresetKeying     = "keying";
    static constexpr const char* keyingName (int v) noexcept { return generatorName (v); }
    static int keyingIndex (const yup::String& n) { return n == "GAK25H" ? 1 : generatorIndex (n); }
    int getKeying() const noexcept { return keying.load(); }
    int getChoirVowel() const noexcept { return choirVowelNow.load (std::memory_order_relaxed); }
    void setKeying (int v) noexcept { keying = yup::jlimit (0, kNumOrgans - 1, v); }
    static constexpr const char* kPresetGenerator  = "generator";
    static constexpr const char* generatorName (int v) noexcept { return organName (v > 0 && v < kNumOrgans ? v : 0); }
    static int generatorIndex (const yup::String& n) { for (int v = 0; v < kNumOrgans; ++v) if (n == organName (v)) return v; return -1; }
    int getGenerator() const noexcept { return generator.load(); }
    void setGenerator (int v) noexcept { generator = yup::jlimit (0, kNumOrgans - 1, v); }
    // The H25R's optical limiter before the pre-amps (dsp/LampLimiter.h; owner, 2027-01-01), for either organ. Saved with the project and
    // not in presets, so it stays as it is while presets change.
    bool getLimiter() const noexcept { return limiter.load(); }
    void setLimiter (bool on) noexcept { limiter = on; }
    // Whether the drawbars' levels count (owner, 2027-01-01): only with the flutes on drawbars on the panel. Where they are tabs, a tab
    // that is on sounds full, as no level is seen there; the bars keep their places. Saved with the project, which sounds the same
    // whatever layout the computer's next window has.
    bool getBarsCount() const noexcept { return barsCount.load(); }
    void setBarsCount (bool on) noexcept { barsCount = on; }
    bool anyBarLowered() const noexcept;   // otherwise it makes no difference
    struct PresetEntry { yup::String name; int factory = -1; yup::File file; yup::String folder; bool listed = true; };   // listed: in the menu and under the arrows
    static constexpr int kNumFactoryPresets = 8 + 29 + 8 + 8 + 4 + 6 + 1 + 11 + 7 + 13 + 12 + 1;   // + Lucy in the Sky (0.8.0), + Harry Stoneham, + Rock Classics, New Voices, Modern Synth Layers (0.8.4.9), + Moon In June (0.8.4.9)

    // The .fxp file for a name typed in the save window: ".fxp" is added, never put in place of what
    // follows a dot ("Mr. Kite Fairground" was saved as "Mr.fxp")
    static yup::File presetFileFor (const yup::File& typed)
    {
        return typed.hasFileExtension ("fxp") ? typed : typed.getSiblingFile (typed.getFileName() + ".fxp");
    }
    const std::vector<PresetEntry>& getPresetList() const noexcept { return presetList; }
    void refreshPresetList();
    yup::File getUserPresetFolder() const;

    void initPreset();
    static const Registration& initRegistration();
    bool loadPreset (int listIndex);
    bool stepPreset (int delta, yup::String& error); // skips user presets that cannot be read
    int getMenuSize() const noexcept { return (int) menuOrder.size(); }
    int getMenuPosition() const;                     // the current preset's place in BROWSE order (menuOrder), or -1
    bool savePresetFile (const yup::File& file, yup::String& error);
    bool loadPresetFile (const yup::File& file, yup::String& error);
    bool deleteUserPreset (const yup::File& file);

    yup::String getPresetName() const { return current.name; }
    yup::File getPresetFile() const   { return current.file; }
    int getPresetIndex() const;
    bool isPresetModified() const;

    static constexpr int kFxId = fxp::fourCC ("Lfst");

    Registration captureRegistration() const;
    void applyRegistration (const Registration&);
    void migrateOldTabs (const std::function<bool (const char*)>& held);
    bool usesSymphonizers() const;
    // The Symphonizer plate opened by hand (its button, or a MIDI control that learned it) stays open from
    // preset to preset until it is closed by hand (owner, 2026-12-24)
    std::atomic<bool> symphByHand { false };

    float getUiScale() const noexcept   { return uiScale.load(); }
    void setUiScale (float s) noexcept  { uiScale = s; }

    // Oversampling of the tube stages (Drive): 1 (off), 2, 4, 8 or 16 at 44.1/48 kHz. A setting of
    // the user (owner, 2026-12-08): the same in every instance and project on this computer, kept
    // in UserSettings' file until the user changes it; not in projects, not in presets.
    int getAmpOversampling() const            { return lowrey::UserSettings::getAmpOversampling(); }
    void setAmpOversampling (int f)           { lowrey::UserSettings::setAmpOversampling (f); }

    // The pre-amps' tube (owner, 2026-12-08): index into the TubeAmp's list, 0 = the organ's own
    // 12AX7, 1 = the 300B. Not a parameter; saved with the project and in presets, by name.
    int getPreampTube() const noexcept { return preampTube.load(); }
    void setPreampTube (int i) noexcept { preampTube = yup::jlimit (0, lowrey::tube::TubeAmp::numPreampTubes() - 1, i); }

    // The speaker response of Leslie Internal (owner, 2026-12-11: a choice in the right-click
    // menu): lowrey::leslie::Speakers::Festival, shown as "Jensen legacy" (default: the curves
    // before PR #76), or Lucy (only the "Lucy in the Sky" factory preset holds it). Not a parameter; saved with the project and in presets, by name, like
    // the tubes. External and Line do not use it.
    // owner, 2026-12-12: Jensen ideal is the default (new instances, Init and every factory preset
    // but "Lucy in the Sky"); a project or preset saved without the attribute (before 0.8.4) keeps
    // Jensen legacy, so it sounds as it did
    static constexpr int kDefaultSpeaker = lowrey::leslie::Speakers::JensenIdeal;
    static constexpr int kSpeakerWhenMissing = lowrey::leslie::Speakers::Festival;
    int getLeslieSpeaker() const noexcept { return leslieSpeaker.load(); }
    // Since 2026-12-12 also more 8" drivers (Speakers::JensenIdeal .. Altec403A), and since
    // 2026-12-28 the two Lincolnwoods' whole units (Speakers::Unit17L, Unit14L), named by
    // Speakers::driver (v)->name.
    void setLeslieSpeaker (int v) noexcept
    {
        using lowrey::leslie::Speakers;
        leslieSpeaker = v = Speakers::clampVoicing (v);
        if (Speakers::unitOf (v) == Speakers::k10L2S) lastCone = v;
    }
    // Which built-in Leslie (Speakers::Unit). Going back to the 10L-2S finds the cone it had
    int getLeslieUnit() const noexcept { return lowrey::leslie::Speakers::unitOf (leslieSpeaker.load()); }
    void setLeslieUnit (int unit) noexcept
    {
        using lowrey::leslie::Speakers;
        setLeslieSpeaker (unit == Speakers::k17L2S ? Speakers::Unit17L : unit == Speakers::k14L2S ? Speakers::Unit14L : unit == Speakers::k102 ? Speakers::Unit102 : lastCone.load());
    }
    static const char* speakerName (int v) noexcept
    {
        using lowrey::leslie::Speakers;
        if (const auto* d = Speakers::driver (v)) return d->name;
        return v == Speakers::Lucy ? "Lucy" : "Jensen legacy";
    }
    // -1 for a name this version does not know
    static int speakerIndex (const yup::String& name) noexcept
    {
        for (int v = 0; v < lowrey::leslie::Speakers::kNumVoicings; ++v)
            if (name == speakerName (v)) return v;
        if (name == "Rotosonic warm") return lowrey::leslie::Speakers::Unit14L;   // its name for two days, in the browser version
        return -1;
    }

    // ---------------------------------------------------------------- MIDI learn
    static constexpr int kMidiKeys = 16 * 256; // (channel - 1) * 256 + (note ? 128 : 0) + number
    static int midiKey (int channel, bool note, int number) noexcept { return (channel - 1) * 256 + (note ? 128 : 0) + number; }
    static yup::String midiKeyName (int key);

    void startMidiLearn (int paramIndex) noexcept { learnParam = paramIndex; }
    void cancelMidiLearn() noexcept               { learnParam = -1; }
    int getMidiLearnParam() const noexcept        { return learnParam.load(); }
    int takeLearnedKey() noexcept                 { return learnedKey.exchange (-1); }
    // The player changed something the project keeps that is no parameter (a learned control, the tube, the window's
    // size...): the DAW cannot see that, and must be told that there is something to save
    void changedByHand()                          { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }
    // VU meters: the peak of each manual since the editor last asked (linear, 1 = full scale)
    float takeMeterUpper() noexcept               { return meterUpper.exchange (0.0f); }
    float takeMeterLower() noexcept               { return meterLower.exchange (0.0f); }

    int getMidiMapParam (int key) const noexcept  { const int v = midiMap[(size_t) key].load(); return v < 0 ? -1 : (v & 0xffff); }
    bool isMidiToggle (int key) const noexcept    { const int v = midiMap[(size_t) key].load(); return v >= 0 && (v & kToggleFlag) != 0; }
    void setMidiToggle (int key, bool toggle) noexcept;
    void forgetMidiKey (int key) noexcept         { midiMap[(size_t) key] = -1; }
    void clearMidiMap() noexcept                  { for (auto& m : midiMap) m = -1; }
    std::vector<int> getMidiKeys (int paramIndex = -1) const;

    // Notes played from the editor (the computer keyboard): handled on the audio thread.
    void queueUiNote (int division, int key, bool on) noexcept;

private:
    // What a preset does with a parameter: keeps it, keeps it but an older preset without it leaves it as
    // it stands, or never touches it
    enum class InPreset { yes, asIs, no };
    static InPreset inPreset (const yup::String& id);
    // The tubes, the speaker and the keying: not parameters, saved by name
    struct Choice
    {
        const char* key;
        const char* (*nameOf) (int) noexcept;
        int (*indexOf) (const yup::String& name);   // -1: not known
        int (LowreyAudioProcessor::*get)() const noexcept;
        void (LowreyAudioProcessor::*set) (int) noexcept;
        int whenMissing;
    };
    static const std::array<Choice, 4>& choices();
    static const Choice* choice (const yup::String& key);   // nullptr: not one of them
    void saveChoices (yup::XmlElement& to) const;
    void migrateLegacyStrings();
    void migrateStringsModel (bool held);
    void migrateLegacyBrass();
    void fillPresetList();
    void makeMenuOrder();
    void addParameters();
    static yup::uint32 juceHostParameterID (const yup::String& id);
    void loadFactoryPresets();
    void buildSettings (lowrey::Settings& s) const;
    void handleMidi (const yup::MidiMessage& m);
    bool registrationFromProgram (const fxp::Program&, Registration&, yup::String& error) const;
    void setCurrent (const yup::String& name, int factoryIndex, const yup::File& file, bool holdsDrive = true);
    bool applyLearned (int key, int value, bool isCc, bool noteOn); // audio thread
    bool applyLearnedBar (int bar, int key, int value, bool isCc, bool noteOn);
    int barParam[lowrey::kNumDrawbars] {}, barTab[lowrey::kNumDrawbars] {};   // each drawbar's own parameter and its tab's
    void timerCallback() override; // what the audio thread leaves for the message thread: presets to load, news for the host

    lowrey::Engine engine;                 // the organ
    lowrey::tube::TubeAmp tube;            // the tube distortion (manuals' pre-amp + power amp, Drive)
    lowrey::leslie::LeslieEngine leslie;   // the Leslie engine, after the organ
    // The audio block and the preparation that replaces its memory take turns. No format lets a host prepare the plugin
    // while a block is playing, but some do when they stop the sound card late, and the block then read memory that had
    // just been given back. The block never waits: it is silent if the organ is being prepared.
    struct Turn
    {
        Turn (std::atomic<bool>& f, int waitMs) : flag (f)
        {
            while (! (mine = ! flag.exchange (true, std::memory_order_acquire)) && waitMs-- > 0) yup::Thread::sleep (1);
        }
        ~Turn() { if (mine) flag.store (false, std::memory_order_release); }
        std::atomic<bool>& flag;
        bool mine = false;
    };
    std::atomic<bool> organBusy { false };
    std::vector<float> mono, monoR, stillPedal, left, right, lineGreat, lineGreatR, linePedal, linePedalR, lineSymph, lineSymphR;   // ...R: the right channel
    // the Ensemble's two speaker channels (engine.setEnsembleOutputs): all of it, or in Line the Swell's, the Great's and the pedal's
    std::vector<float> ensL, ensR, ensGreatL, ensGreatR, ensPedalL, ensPedalR, ensSymphL, ensSymphR;
    float loggedSampleRate = -1.0f; int loggedBlockSize = -1;   // last values written to the Windows log
    // sample rates the organ runs at (outside them it stays silent), and the work buffers' length
    static constexpr double kMinSampleRate = 8000.0, kMaxSampleRate = 1536000.0;
    static constexpr int kMaxChunk = 4096;

    std::vector<yup::AudioParameter::Ptr> paramList;
    std::vector<InPreset> paramRole;   // one per parameter
    std::map<yup::String, int> paramIndexById;

    // Parameters read on the audio thread, looked up once (AudioParameter::getValue is an atomic load).
    struct AudioParams
    {
        yup::AudioParameter* voice[lowrey::kNumVoices] {};
        yup::AudioParameter* bar[lowrey::kNumDrawbars] {};
        yup::AudioParameter *sustOn {}, *sustLong {}, *attackSlow {}, *vibOn {}, *vibHeavy {}, *vibFast {},
                            *glideVibrato {}, *glideAuto {}, *aocOn {}, *aocFull {}, *s2gOn {}, *s2gFull {},
                            *swellTrem {}, *swellCancel {}, *swellVolFull {}, *greatVolFull {}, *organVolSolo {},
                            *brillianceFull {}, *pedBourdon {}, *pedStringBass {}, *pedTrombone {}, *pedBassGuitar {}, *pedFlute {}, *accompSust {}, *pedSustOn {}, *pedSustLong {},
                            *pedLevel {}, *glide {}, *expression {}, *master {}, *tune {}, *midiLayout {},
                            *leslieTrem {}, *leslieExt {}, *drive {}, *marimbaRepeat {}, *stereo[4] {}, *pan[4] {},
                            *repeatSpeed {}, *repeatSync {}, *repeatNote {}, *harp {}, *harpSpeed {}, *glideWhole {}, *chiff {}, *pedalWow {}, *pedalWowFoot {},
                            *splitNote {}, *midiChannel[3] {}, *chorus {}, *chorusSpeed {}, *strChorus {}, *strCancel {}, *strSustain {},
                            *strAnim {}, *strVolume {}, *strBalance {}, *strBass {}, *strTreble {}, *ensemble {}, *ensembleCircuit {},
                            *symphOn {}, *choir[3] {}, *choirVolume {}, *choirVowel {}, *strLow {}, *strHigh {}, *strTouchVib {},
                            *strManual {}, *strReverb {}, *stringsModel {}, *stringsSet {}, *leslieCeleste {}, *aocOpen {}, *aocPlays {}, *synthFourPole {}, *synthBreath {}, *soloF[lowrey::kNumSoloFaders] {}, *soloOn {}, *soloWave {}, *soloManual {},
                            *strVolumeLower {}, *stringsBass {}, *strVolumePedal {}, *mx1Trem {}, *percHarmonic {}, *mx1Sustain {}, *mx1Percuss {}, *h25Strings[5] {},
                            *synthF[lowrey::kNumSynthFaders] {}, *synthWave {}, *synthFilter {}, *synthMode {},
                            *synthManual {}, *synthCancel {}, *ensembleManual {}, *ensTibia {}, *ensReed {},
                            *percussion {}, *plainRepeat {}, *accompLevel {}, *synthMix[lowrey::kNumSynthMixFaders] {}, *synthExtra[lowrey::kNumSynthExtraFaders] {},
                            *wowOn {}, *wowFull {}, *wowHigh {}, *wowAttack {}, *wowDecay {}, *wowVolume {};
    } ap;
    static float val (const yup::AudioParameter* p) noexcept { return p != nullptr ? p->getValue() : 0.0f; }
    static bool on (const yup::AudioParameter* p) noexcept   { return val (p) > 0.5f; }
    int leslieMode() const noexcept { return yup::jlimit (0, 2, (int) std::lround (val (ap.leslieExt))); }
    // the 102 and 103: the celeste, and whether the STEREO rockers feed the two cabinets apart
    void setLeslieFeeds() noexcept
    {
        leslie.setCeleste (on (ap.leslieCeleste));
        bool apart = false;
        for (auto* rocker : ap.stereo) apart = apart || std::lround (val (rocker)) != lowrey::kStereoBoth;
        leslie.setApart (apart);
    }
    int leslieSpeed() const noexcept { return yup::jlimit (0, 2, (int) std::lround (val (ap.leslieTrem))); }   // kLeslieSlow/Fast/Stop

    struct Factory { yup::String name, folder; Registration values; bool listed = true; };
    struct Current { yup::String name { "Init" }; int factory = -1; yup::File file; Registration values; };
    std::array<Factory, kNumFactoryPresets> factory;
    std::vector<PresetEntry> presetList;
    std::vector<int> menuOrder;   // presetList indices in BROWSE order (the arrows walk it); presetList
                                  // stays in factory-number order, which hosts and Program Change use
    Current current;
    std::atomic<int> pendingProgram { -1 };
    std::atomic<bool> limiter { false }, barsCount { true };
    std::atomic<float> uiScale { 0.0f };
    std::atomic<int> preampTube { 0 };
    std::atomic<int> leslieSpeaker { kDefaultSpeaker }, lastCone { kDefaultSpeaker };
    std::atomic<int> keying { 0 }, generator { 0 };
    std::atomic<int> choirVowelNow { 5 };

    static constexpr int kToggleFlag = 0x10000;
    std::array<std::atomic<int>, kMidiKeys> midiMap;
    std::array<yup::uint8, kMidiKeys> lastMidiValue {};
    std::atomic<int> learnParam { -1 }, learnedKey { -1 };
    std::atomic<bool> justLearned { false };   // told to the DAW on the message thread
    int tailSeconds() const noexcept;          // how long the organ may go on after the last key is up, whole seconds
    std::atomic<int> tailTold { 0 };           // what the DAW was told last
    std::atomic<bool> tailMoved { false };
    std::atomic<float> meterUpper { 0.0f }, meterLower { 0.0f };
    static_assert (std::atomic<float>::is_always_lock_free, "the meters need lock-free atomics");
    // Parameters moved by a learned control on the audio thread, and on the message thread until when each
    // one's gesture stays open (ms; 0 = none): one place per parameter, made in the constructor.
    std::vector<std::atomic<bool>> learnedMoved;
    std::atomic<bool> anyLearnedMoved { false };
    std::atomic<bool> resetAsked { false };
    std::vector<double> learnGestureUntil;

    // notes from the editor: a lock-free single-producer queue, read on the audio thread
    lowrey::UiNoteQueue uiNotes;

    // the expression pedal (CC 11): the volume it set, where it stands (-1: not heard of yet), and who has it
    float ccExpression = 1.0f, pedalAt = -1.0f;
    bool wowHasPedal = false;   // WOW is on, as seen last
    int pickUpFrom = 0;         // back from the wah, the pedal stands above (1) or below (-1) the volume it left, which waits for it
    int wowFootIndex = -1;
    void pedalMoved (float to) noexcept;
    void followWowSwitch() noexcept;
    bool wowHasOwnControl() const noexcept;
    void moveWowFoot (float to) noexcept;
    bool ccGlide = false;
    int lastMidiLayout = -1;
    int lastSplitNote = -1, lastChannels = -1;
    int settingsPoll = 0;   // timer ticks until the user settings file is looked at again

    YUP_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowreyAudioProcessor)
};
