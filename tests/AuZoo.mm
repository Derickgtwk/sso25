// Generated DAWs for the Audio Unit, the format of Logic, GarageBand and MainStage: what those hosts
// do with a plugin, and what careless ones get wrong, each in a process of its own (zoo_common.h).
//
//   AuZoo <SSO-25.component> <host | all | list | savestate F | loadstate F> [seconds per host]
//
// savestate / loadstate: a project as a host saves it (the ClassInfo property, as a property list),
// with every parameter printed as "id value title" for tests/states/compare.py. Run savestate with an
// older component and loadstate with the new one.
// The component is registered from the path given (nothing has to be installed), except by
// "out-of-process", which needs it in ~/Library/Audio/Plug-Ins/Components and Apple silicon.
#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <mach/mach_time.h>
#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <cmath>
#include <map>
#include <memory>
#include <random>
#include "zoo_common.h"

static AudioComponent gComponent = nullptr;
static const AudioComponentDescription kDesc { kAudioUnitType_MusicDevice, 'Lfst', 'Lwry', 0, 0 };

static std::string text (CFStringRef s)
{
    char b[512] = {};
    if (s == nullptr || ! CFStringGetCString (s, b, sizeof (b), kCFStringEncodingUTF8)) return {};
    return b;
}

static std::string code (OSStatus e) { return std::to_string ((int) e); }

static bool registerComponent (const char* path)
{
    CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path, (CFIndex) strlen (path), true);
    CFBundleRef bundle = CFBundleCreate (nullptr, url);
    CFRelease (url);
    if (bundle == nullptr || ! CFBundleLoadExecutable (bundle)) { printf ("FAIL: %s cannot be loaded\n", path); return false; }
    NSArray* list = (__bridge NSArray*) CFBundleGetValueForInfoDictionaryKey (bundle, CFSTR ("AudioComponents"));
    NSDictionary* info = [list firstObject];
    auto factory = (AudioComponentFactoryFunction) CFBundleGetFunctionPointerForName (bundle, (__bridge CFStringRef) info[@"factoryFunction"]);
    if (factory == nullptr) { printf ("FAIL: no factory function in %s\n", path); return false; }
    gComponent = AudioComponentRegister (&kDesc, (__bridge CFStringRef) info[@"name"], (UInt32) [info[@"version"] unsignedIntValue], factory);
    return gComponent != nullptr;   // the bundle stays loaded, as in a DAW
}

// One Audio Unit, as a channel strip holds it
struct Unit
{
    AudioUnit u = nullptr;
    double rate = 48000; UInt32 maxFrames = 512; double time = 0;
    std::vector<float> l, r;
    float peak = 0;
    bool bad = false;     // a sample that is not a number, or far too loud
    int channels = 2;

    explicit Unit (double sr = 48000, UInt32 most = 512, bool start = true)
    {
        if (AudioComponentInstanceNew (gComponent, &u) != noErr) { u = nullptr; return; }
        if (start) init (sr, most);
    }
    explicit Unit (AudioUnit ready) : u (ready) {}
    ~Unit() { close(); }
    void close() { if (u) { AudioUnitUninitialize (u); AudioComponentInstanceDispose (u); u = nullptr; } }
    Unit (const Unit&) = delete; Unit& operator= (const Unit&) = delete;

    OSStatus format (double sr, UInt32 ch)
    {
        AudioStreamBasicDescription f { sr, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, ch, 32, 0 };
        return AudioUnitSetProperty (u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof (f));
    }
    OSStatus init (double sr, UInt32 most)
    {
        AudioUnitUninitialize (u);
        rate = sr; maxFrames = most;
        if (auto e = format (sr, (UInt32) channels)) return e;
        if (auto e = AudioUnitSetProperty (u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &most, sizeof (most))) return e;
        l.assign (most, 0); r.assign (most, 0);
        return AudioUnitInitialize (u);
    }
    OSStatus render (UInt32 n, bool ownBuffers = true)
    {
        struct { UInt32 count; AudioBuffer b[2]; } list { (UInt32) channels, { { 1, n * 4, nullptr }, { 1, n * 4, nullptr } } };
        if (l.size() < n) { l.resize (n); r.resize (n); }
        if (ownBuffers) { list.b[0].mData = l.data(); list.b[1].mData = r.data(); }   // else the Audio Unit lends its own
        AudioTimeStamp ts {}; ts.mSampleTime = time; ts.mHostTime = mach_absolute_time(); ts.mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid;
        AudioUnitRenderActionFlags flags = 0;
        const OSStatus e = AudioUnitRender (u, &flags, &ts, 0, n, (AudioBufferList*) &list);
        if (e == noErr)
        {
            time += n;
            for (int c = 0; c < channels; ++c)
                if (auto* d = (const float*) list.b[c].mData)
                    for (UInt32 i = 0; i < n; ++i) { if (! (std::abs (d[i]) < 100.0f)) bad = true;   // every tab in LINE, which has no amplifier to hold it, passes 16
                                                         peak = std::max (peak, std::abs (d[i])); }
        }
        return e;
    }
    float loud (int blocks, UInt32 n = 512) { peak = 0; for (int i = 0; i < blocks; ++i) render (n); return peak; }
    void midi (int st, int a, int b, UInt32 at = 0) { MusicDeviceMIDIEvent (u, (UInt32) st, (UInt32) a, (UInt32) b, at); }
    void chord (bool on) { for (int k : { 48, 60, 64, 67, 72 }) midi (on ? 0x90 : 0x80, k, on ? 100 : 0); }
    float get (AudioUnitParameterID id) { AudioUnitParameterValue v = -999; AudioUnitGetParameter (u, id, kAudioUnitScope_Global, 0, &v); return v; }
    OSStatus set (AudioUnitParameterID id, float v, UInt32 at = 0) { return AudioUnitSetParameter (u, id, kAudioUnitScope_Global, 0, v, at); }
    CFPropertyListRef state() { CFPropertyListRef p = nullptr; UInt32 s = sizeof (p); AudioUnitGetProperty (u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &p, &s); return p; }
    OSStatus state (CFPropertyListRef p) { return AudioUnitSetProperty (u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &p, sizeof (p)); }

    struct Param { AudioUnitParameterID id; std::string title; float lo, hi, def; UInt32 unit, flags; };
    std::vector<Param> params()
    {
        UInt32 size = 0; std::vector<Param> out;
        AudioUnitGetPropertyInfo (u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr);
        std::vector<AudioUnitParameterID> ids (size / sizeof (AudioUnitParameterID));
        if (ids.empty() || AudioUnitGetProperty (u, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size) != noErr) return out;
        for (auto id : ids)
        {
            AudioUnitParameterInfo i {}; UInt32 s = sizeof (i);
            if (AudioUnitGetProperty (u, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &i, &s) != noErr) continue;
            Param p { id, i.name, i.minValue, i.maxValue, i.defaultValue, i.unit, i.flags };
            if ((i.flags & kAudioUnitParameterFlag_HasCFNameString) && i.cfNameString)
            {
                p.title = text (i.cfNameString);
                if (i.flags & kAudioUnitParameterFlag_CFNameRelease) CFRelease (i.cfNameString);
            }
            out.push_back (p);
        }
        return out;
    }
};

static bool opened (const char* host, const Unit& a) { if (a.u) return true; fail (host, "the Audio Unit does not open"); return false; }
#define NEED(cond, why) do { if (! (cond)) fail (H, why); } while (0)

// a thread with the priority a DAW gives its audio, for blocks of n samples
static void audioPriority (double rate, UInt32 n)
{
    mach_timebase_info_data_t tb; mach_timebase_info (&tb);
    const double period = n / rate * 1e9 * tb.denom / tb.numer;
    thread_time_constraint_policy_data_t p { (uint32_t) period, (uint32_t) (period * 0.4), (uint32_t) (period * 0.8), 1 };
    thread_policy_set (mach_thread_self(), THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t) &p, THREAD_TIME_CONSTRAINT_POLICY_COUNT);
}

// ---------------------------------------------------------------------------------- hosts without a window

// Logic's "Factory Presets", Live's browser: the list of presets, then some of them chosen
static bool hostPresets()
{
    static const char* H = "au-factory-presets";
    Unit a; if (! opened (H, a)) return false;
    std::vector<std::string> names; CFArrayRef kept = nullptr;
    for (int round = 0; round < 3; ++round)   // hosts ask more than once, and release what they got
    {
        CFArrayRef list = nullptr; UInt32 size = sizeof (list);
        const auto e = AudioUnitGetProperty (a.u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &size);
        if (e != noErr || list == nullptr) { fail (H, "no list of factory presets, error " + code (e)); return false; }
        std::vector<std::string> now;
        for (CFIndex i = 0; i < CFArrayGetCount (list); ++i)
        {
            auto* p = (const AUPreset*) CFArrayGetValueAtIndex (list, i);   // the property's documented form
            if (p->presetNumber != (SInt32) i) { fail (H, "preset " + std::to_string (i) + " says its number is " + std::to_string (p->presetNumber) + ": the entries are not AUPreset"); return false; }
            now.push_back (text (p->presetName));
            if (now.back().empty()) { fail (H, "preset " + std::to_string (i) + " has no name"); return false; }
        }
        if (round == 0) names = now; else NEED (now == names, "the second list is not the first one");
        if (kept) CFRelease (kept);
        kept = list;
    }
    printf ("  %d presets, from \"%s\" to \"%s\"\n", (int) names.size(), names.front().c_str(), names.back().c_str());
    const auto all = a.params();
    for (size_t i = 0; i < names.size(); i += 7)
    {
        auto* p = (const AUPreset*) CFArrayGetValueAtIndex (kept, (CFIndex) i);
        const auto e = AudioUnitSetProperty (a.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, p, sizeof (*p));
        NEED (e == noErr, "choosing \"" + names[i] + "\" gives error " + code (e));
        a.chord (true); NEED (a.loud (20) > 0.0f, "\"" + names[i] + "\" is silent"); a.chord (false); a.loud (5);
        AUPreset now {}; UInt32 s = sizeof (now);
        NEED (AudioUnitGetProperty (a.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &now, &s) == noErr, "the chosen preset cannot be read back");
        NEED (now.presetNumber == (SInt32) i && text (now.presetName) == names[i], "chose \"" + names[i] + "\", reads back \"" + text (now.presetName) + "\" (" + std::to_string (now.presetNumber) + ")");
        if (now.presetName) CFRelease (now.presetName);
        // some tabs moved, and the same preset picked again: back to it
        std::vector<float> was; for (auto& x : all) was.push_back (a.get (x.id));
        for (size_t k = 0; k < all.size(); k += 3) a.set (all[k].id, was[k] > (all[k].lo + all[k].hi) / 2 ? all[k].lo : all[k].hi);
        a.render (512); AudioUnitSetProperty (a.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, p, sizeof (*p)); a.render (512);
        int left = 0; std::string which; for (size_t k = 0; k < all.size(); ++k) if (std::abs (a.get (all[k].id) - was[k]) > 0.002f * std::max (1.0f, all[k].hi - all[k].lo)) { ++left; which += " [" + all[k].title + "]"; }
        if (i == 0) printf ("  picked again, these stay as the player left them:%s\n", which.c_str());
        NEED (left < 25, "\"" + names[i] + "\" picked again leaves " + std::to_string (left) + " controls moved");
    }
    a.close();
    NEED (text (((const AUPreset*) CFArrayGetValueAtIndex (kept, 3))->presetName) == names[3], "the names are gone once the Audio Unit is closed");
    CFRelease (kept);
    // a number that is not in the list, and a user's own preset
    Unit b; const AUPreset none { 5000, CFSTR ("not there") }, mine { -1, CFSTR ("My organ") };
    NEED (AudioUnitSetProperty (b.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &none, sizeof (none)) != noErr, "a preset that does not exist was accepted");
    NEED (AudioUnitSetProperty (b.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &mine, sizeof (mine)) == noErr, "a user preset was refused");
    return true;
}

// a control surface or the generic view of a host: every parameter's name, range, text and value
static bool hostParameters()
{
    static const char* H = "au-parameters";
    Unit a; if (! opened (H, a)) return false;
    const auto all = a.params(); int texts = 0, lists = 0;
    NEED (all.size() > 100, "only " + std::to_string (all.size()) + " parameters");
    std::map<std::string, int> titles;
    for (auto& p : all)
    {
        ++titles[p.title];
        NEED (p.flags & kAudioUnitParameterFlag_CFNameRelease, p.title + ": its name is not given to the host to release");
        NEED (! p.title.empty(), "parameter " + std::to_string (p.id) + " has no name");
        NEED (p.hi > p.lo && p.def >= p.lo && p.def <= p.hi, p.title + ": range " + std::to_string (p.lo) + " to " + std::to_string (p.hi) + ", default " + std::to_string (p.def));
        for (float at : { p.hi, p.lo, p.lo + (p.hi - p.lo) * 0.5f, p.def })
        {
            const bool steps = p.unit == kAudioUnitParameterUnit_Indexed || p.unit == kAudioUnitParameterUnit_Boolean;
            if (steps) at = std::floor (at);
            a.set (p.id, at);
            const float now = a.get (p.id);
            NEED (now >= p.lo - 1e-4f && now <= p.hi + 1e-4f && std::abs (now - at) <= (steps ? 0.51f : 0.02f * (p.hi - p.lo)), p.title + " set to " + std::to_string (at) + " reads " + std::to_string (now));
            AudioUnitParameterStringFromValue s { p.id, &at, nullptr }; UInt32 size = sizeof (s);
            if (AudioUnitGetProperty (a.u, kAudioUnitProperty_ParameterStringFromValue, kAudioUnitScope_Global, 0, &s, &size) == noErr && s.outString)
            {
                ++texts; NEED (! text (s.outString).empty(), p.title + " has an empty text at " + std::to_string (at));
                AudioUnitParameterValueFromString back { p.id, s.outString, -999 }; UInt32 bs = sizeof (back);
                AudioUnitGetProperty (a.u, kAudioUnitProperty_ParameterValueFromString, kAudioUnitScope_Global, 0, &back, &bs);
                CFRelease (s.outString);
            }
        }
        CFArrayRef values = nullptr; UInt32 size = sizeof (values);
        if (AudioUnitGetProperty (a.u, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global, p.id, &values, &size) == noErr && values)
        {
            ++lists; NEED (CFArrayGetCount (values) == (CFIndex) std::lround (p.hi - p.lo) + 1, p.title + ": " + std::to_string (CFArrayGetCount (values)) + " names for its positions");
            CFRelease (values);
        }
        a.render (64);
    }
    for (auto& t : titles) NEED (t.second == 1, std::to_string (t.second) + " parameters are called \"" + t.first + "\"");
    for (float odd : { INFINITY, -INFINITY, NAN, 1e30f, -1e30f }) for (size_t i = 0; i < all.size(); i += 5) a.set (all[i].id, odd);
    a.set (0xfffffff0, 1.0f); a.chord (true); a.loud (40);
    NEED (! a.bad, "values that are not numbers reach the sound");
    printf ("  %d parameters, %d texts, %d lists of positions\n", (int) all.size(), texts, lists);
    return true;
}

// what "Save" and "Open" of a project do; undo does it while playing
static bool hostState()
{
    static const char* H = "au-project";
    std::mt19937 rng (7);
    for (int round = 0; round < 6; ++round)
    {
        Unit a, b; if (! opened (H, a) || ! opened (H, b)) return false;
        const auto all = a.params();
        for (int i = 0; i < 60; ++i) { auto& p = all[rng() % all.size()]; a.set (p.id, p.lo + (p.hi - p.lo) * (float) (rng() % 1001) / 1000.0f); }
        a.render (512);
        CFPropertyListRef s = a.state();
        if (s == nullptr) { fail (H, "no state"); return false; }
        CFErrorRef err = nullptr;   // hosts write it to disk
        CFDataRef disk = CFPropertyListCreateData (nullptr, s, kCFPropertyListBinaryFormat_v1_0, 0, &err);
        NEED (disk != nullptr, "the state cannot be written to a file");
        CFPropertyListRef again = CFPropertyListCreateWithData (nullptr, disk, kCFPropertyListImmutable, nullptr, nullptr);
        if (round & 1) { b.chord (true); b.loud (3); }   // undo while playing
        const auto e = b.state (again);
        NEED (e == noErr, "loading gives error " + code (e));
        b.render (512);
        int differ = 0; std::string which;
        for (auto& p : all) if (std::abs (a.get (p.id) - b.get (p.id)) > 0.002f * std::max (1.0f, p.hi - p.lo)) { ++differ; which = p.title + " " + std::to_string (a.get (p.id)) + " -> " + std::to_string (b.get (p.id)); }
        NEED (differ == 0, std::to_string (differ) + " parameters differ after loading, one is " + which);
        CFRelease (again); CFRelease (disk); CFRelease (s);
    }
    return true;
}

// projects damaged on disk, or of another plugin
static bool hostBrokenState()
{
    static const char* H = "au-broken-project";
    Unit a; if (! opened (H, a)) return false;
    std::mt19937 rng (3);
    NSDictionary* good = (NSDictionary*) CFBridgingRelease (a.state());
    std::vector<id> odd { @{}, @[], @"text", @42, [NSData data], [NSMutableData dataWithLength: 100000] };
    for (NSString* key in good)
    {
        for (id v in @[ @"text", @-1, [NSData data], [NSMutableData dataWithLength: 7], @[], @{}, [NSNull null] ])
        { NSMutableDictionary* d = [good mutableCopy]; d[key] = v; odd.push_back (d); }
        NSMutableDictionary* d = [good mutableCopy]; [d removeObjectForKey: key]; odd.push_back (d);
        if ([good[key] isKindOfClass: [NSData class]])
            for (int i = 0; i < 60; ++i)
            {
                NSMutableData* m = [good[key] mutableCopy];
                if (i & 1) [m setLength: rng() % (m.length + 1)];
                else for (int k = 0; k < 20 && m.length > 0; ++k) ((uint8_t*) m.mutableBytes)[rng() % m.length] = (uint8_t) rng();
                NSMutableDictionary* x = [good mutableCopy]; x[key] = m; odd.push_back (x);
            }
    }
    // Apple's list of values, which is empty in our own projects (they have the organ's state), filled as other plugins'
    // have it, then cut short, or saying that it is longer than it is: nothing may be read after its end
    NSMutableData* list = [NSMutableData data];
    const auto put = [&] (uint32_t v) { v = CFSwapInt32HostToBig (v); [list appendBytes: &v length: 4]; };
    const auto params = a.params(); const uint32_t many = 8; NEED (params.size() >= many, "too few parameters");
    put (kAudioUnitScope_Global); put (0); put (many);
    for (uint32_t i = 0; i < many; ++i) { uint32_t bits; const float v = params[i].lo; memcpy (&bits, &v, 4); put (params[i].id); put (bits); }
    { NSMutableDictionary* d = [good mutableCopy]; d[@"data"] = list; NEED (a.state ((__bridge CFPropertyListRef) d) == noErr, "a project with a list of values is refused"); }
    for (NSUInteger cut : { (NSUInteger) 3, (NSUInteger) 4, (NSUInteger) 7, (NSUInteger) 11, (NSUInteger) 12, (NSUInteger) 19, list.length - 1, list.length - 8 })
    { NSMutableDictionary* d = [good mutableCopy]; d[@"data"] = [list subdataWithRange: NSMakeRange (0, cut)]; odd.push_back (d); }
    for (int element : { 0, 9 })
    {
        NSMutableData* m = [list mutableCopy]; auto* b = (uint8_t*) m.mutableBytes;
        b[7] = (uint8_t) element; b[8] = 0x7f; b[9] = b[10] = b[11] = 0xff;
        NSMutableDictionary* d = [good mutableCopy]; d[@"data"] = m; odd.push_back (d);
    }
    int refused = 0;
    for (id x : odd) { refused += a.state ((__bridge CFPropertyListRef) x) != noErr; a.chord (true); a.loud (2); a.chord (false); }
    NEED (! a.bad, "a damaged project makes a broken sound");
    NEED (a.state ((__bridge CFPropertyListRef) good) == noErr, "after the damaged ones, a good project is refused");
    a.chord (true); NEED (a.loud (30) > 0.001f, "no sound any more");
    printf ("  %d damaged projects, %d refused\n", (int) odd.size(), refused);
    return true;
}

// sample rates, buffer sizes and restarts of Audio MIDI Setup, blocks of any length
static bool hostSizes()
{
    static const char* H = "au-buffer-sizes";
    Unit a (48000, 512, false); if (! opened (H, a)) return false;
    NEED (a.render (64) != noErr, "it renders before it is initialized");
    std::mt19937 rng (5); auto t0 = Clock::now(); int inits = 0;
    const double rates[] { 44100, 48000, 88200, 96000, 176400, 192000, 32000, 22050, 11025, 8000 };
    const UInt32 sizes[] { 512, 1, 17, 32, 128, 1024, 4096, 8192, 1156, 63 };
    while (ms (t0, Clock::now()) < gSecs * 1000 || inits < 20)
    {
        const double sr = rates[(size_t) inits % 10]; const UInt32 most = sizes[(size_t) (inits * 3 + inits / 10) % 10];
        const auto e = a.init (sr, most); ++inits;
        if (e != noErr) { fail (H, "error " + code (e) + " at " + std::to_string ((int) sr) + " Hz, " + std::to_string (most)); continue; }
        a.chord (true);
        for (UInt32 done = 0; done < (UInt32) (sr * 0.15);)
        {
            const UInt32 n = 1 + rng() % most;
            if (auto x = a.render (n, (rng() & 1) != 0)) { fail (H, "block of " + std::to_string (n) + " gives error " + code (x)); break; }
            done += n;
        }
        NEED (a.peak > 0.0005f, "silent at " + std::to_string ((int) sr) + " Hz, " + std::to_string (most)); a.peak = 0;
        NEED (a.render (most + 1) != noErr, "a block above the maximum is accepted");
        if (inits & 1) AudioUnitReset (a.u, kAudioUnitScope_Global, 0);   // else the notes are still down at the restart
        a.render (0);
    }
    NEED (! a.bad, "broken samples"); printf ("  %d restarts\n", inits);
    return true;
}

// Logic: audio on its own real-time threads, everything else on the main thread at the same time
static bool hostThreaded()
{
    static const char* H = "au-threaded";
    Unit a (48000, 256); if (! opened (H, a)) return false;
    const auto all = a.params();
    std::atomic<bool> stop { false }; std::atomic<int> blocks { 0 }, late { 0 }; double worst = 0;
    std::thread audio ([&]
    {
        audioPriority (48000, 256);
        const double period = 256.0 / 48.0; auto next = Clock::now(); std::mt19937 rng (1);
        while (! stop)
        {
            const auto t = Clock::now();
            if (blocks % 40 == 0) a.chord ((blocks / 40) & 1);
            if (blocks % 3 == 0) a.midi (0xb0, (int) (rng() % 120), (int) (rng() % 128), rng() % 256);
            if (blocks % 11 == 0) a.set (all[rng() % all.size()].id, 0.5f, rng() % 256);   // automation comes from this thread
            a.render (256); ++blocks;
            const double took = ms (t, Clock::now()); worst = std::max (worst, took); if (took > period) ++late;
            next += std::chrono::microseconds ((int) (period * 1000)); std::this_thread::sleep_until (next);
        }
    });
    std::mt19937 rng (2); CFPropertyListRef s = a.state(); int rounds = 0;
    timed ([&]
    {
        ++rounds;
        for (int i = 0; i < 30; ++i) { auto& p = all[rng() % all.size()]; a.set (p.id, p.lo + (p.hi - p.lo) * (float) (rng() % 101) / 100.0f); a.get (p.id); }
        if (rounds % 10 == 0) { if (auto x = a.state()) CFRelease (x); }
        if (rounds % 50 == 0) a.state (s);
        if (rounds % 35 == 0) { const AUPreset p { (SInt32) (rng() % 100), CFSTR ("x") }; AudioUnitSetProperty (a.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof (p)); }
        pumpWindows(); std::this_thread::sleep_for (std::chrono::milliseconds (4));
    });
    stop = true; audio.join(); CFRelease (s);
    NEED (! a.bad, "broken samples");
    printf ("  %d blocks, %d late, slowest %.2f ms of %.2f\n", (int) blocks, (int) late, worst, 256.0 / 48.0);
    return true;
}

// Logic's thread pool: many tracks, each block of each track on whichever thread is free
static bool hostParallel()
{
    static const char* H = "au-parallel-tracks";
    std::vector<std::unique_ptr<Unit>> units; for (int i = 0; i < 10; ++i) { units.push_back (std::make_unique<Unit> (44100, 512)); if (! opened (H, *units.back())) return false; }
    for (auto& u : units) u->chord (true);
    std::atomic<bool> stop { false }; std::atomic<int> next { 0 }, done { 0 }; std::vector<std::atomic<int>> turn (units.size());
    std::vector<std::thread> pool;
    for (int t = 0; t < 4; ++t) pool.emplace_back ([&]
    {
        while (! stop)
        {
            const size_t i = (size_t) next.fetch_add (1) % units.size();
            int free = 0; if (! turn[i].compare_exchange_strong (free, 1)) { std::this_thread::yield(); continue; }
            units[i]->render (512); ++done; turn[i] = 0;
        }
    });
    timed ([] { pumpWindows(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); });
    stop = true; for (auto& t : pool) t.join();
    for (auto& u : units) { NEED (! u->bad, "broken samples"); NEED (u->peak > 0.0005f, "a silent track"); }
    printf ("  %d blocks\n", (int) done);
    return true;
}

// a project opened and closed again and again: instances of every kind of life
static bool hostChurn()
{
    static const char* H = "au-instance-churn";
    { Unit warm; warm.chord (true); warm.loud (10); }
    double before = 0; int n = 0; auto t0 = Clock::now();
    while (ms (t0, Clock::now()) < gSecs * 1500 || n < 60)
    {
        @autoreleasepool
        {
            Unit a (48000, 512, n % 3 != 0), b; if (! opened (H, a) || ! opened (H, b)) return false;
            if (n % 3 != 0) { a.chord (true); a.loud (4); }
            if (n % 4 == 0) { auto s = a.state(); b.state (s); CFRelease (s); }
            if (n % 5 == 0) { AudioUnitUninitialize (b.u); AudioUnitUninitialize (b.u); AudioUnitInitialize (b.u); b.loud (2); }
        }
        if (++n == 20) before = memoryMB();
    }
    const double grew = memoryMB() - before;
    printf ("  %d projects, memory %+.1f MB after the 20th\n", n, grew);
    NEED (grew < 40, "memory grows with each project");
    return true;
}

// a keyboard player leaning on everything, and what a broken MIDI interface sends
static bool hostMidi()
{
    static const char* H = "au-midi-flood";
    Unit a (48000, 512); if (! opened (H, a)) return false;
    std::mt19937 rng (11); auto t0 = Clock::now(); long sent = 0;
    while (ms (t0, Clock::now()) < gSecs * 1000)
    {
        for (int i = 0; i < 700; ++i, ++sent)
            a.midi ((int) (0x80 + rng() % 0x80), (int) (rng() % 256), (int) (rng() % 256), i % 9 == 0 ? rng() : rng() % 512);
        std::vector<UInt8> x (1 + rng() % 2000); for (auto& v : x) v = (UInt8) (rng() & 0x7f); x.front() = 0xf0; x.back() = 0xf7;
        MusicDeviceSysEx (a.u, x.data(), (UInt32) x.size()); MusicDeviceSysEx (a.u, x.data(), 1);
        a.render (512);
    }
    NEED (! a.bad, "broken samples");
    for (int ch = 0; ch < 16; ++ch) { a.midi (0xb0 + ch, 123, 0); a.midi (0xb0 + ch, 120, 0); a.midi (0xb0 + ch, 121, 0); for (int k = 0; k < 128; ++k) a.midi (0x80 + ch, k, 0); }
    for (int i = 0; i < 900; ++i) a.render (512);
    NEED (a.loud (20) < 0.01f, "notes stay on after every key was let go");
    printf ("  %ld messages\n", sent);
    return true;
}

// REAPER's "flush FX on stop", Logic's panic: a reset with the keys still down, and no note off after it
static bool hostReset()
{
    static const char* H = "au-reset";
    Unit a (48000, 512); if (! opened (H, a)) return false;
    for (int i = 0; i < 5; ++i)
    {
        a.chord (true); NEED (a.loud (60) > 0.0005f, "silent");
        NEED (AudioUnitReset (a.u, kAudioUnitScope_Global, 0) == noErr, "the reset is refused");
        a.loud (400); const float left = a.loud (20);
        NEED (left < 0.0001f, "the keys stay down after a reset, peak " + std::to_string (left));
    }
    return true;
}

// the song position a host reports, sane or not
static double gBeat = 0, gTempo = 120; static Boolean gPlaying = true;
static bool hostTransport()
{
    static const char* H = "au-transport";
    Unit a (48000, 480); if (! opened (H, a)) return false;
    HostCallbackInfo cb {};
    cb.beatAndTempoProc = [] (void*, Float64* b, Float64* t) -> OSStatus { if (b) *b = gBeat; if (t) *t = gTempo; return noErr; };
    cb.musicalTimeLocationProc = [] (void*, UInt32* d, Float32* n, UInt32* q, Float64* m) -> OSStatus { if (d) *d = 0; if (n) *n = 0; if (q) *q = 0; if (m) *m = std::floor (gBeat / 4) * 4; return noErr; };
    cb.transportStateProc = [] (void*, Boolean* p, Boolean* c, Float64* s, Boolean* l, Float64* f, Float64* e) -> OSStatus { if (p) *p = gPlaying; if (c) *c = false; if (s) *s = gBeat * 24000; if (l) *l = true; if (f) *f = 8; if (e) *e = 4; return noErr; };
    NEED (AudioUnitSetProperty (a.u, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &cb, sizeof (cb)) == noErr, "the host's callbacks are refused");
    for (auto& p : a.params()) if (p.title.find ("Sync") != std::string::npos || p.title.find ("Repeat") != std::string::npos) a.set (p.id, p.hi);
    a.chord (true); int i = 0; const double odd[] { 0, -120, NAN, INFINITY, 1e12, 1e-12, 999, 20 };
    timed ([&]
    {
        ++i; gTempo = (i / 60) % 2 ? odd[(size_t) (i / 60) % 8] : 60 + i % 200;
        gBeat = (i / 90) % 3 == 1 ? (i % 2 ? NAN : -1e15) : (i / 90) % 3 == 2 ? std::fmod (i * 0.1, 4) : i * 0.02; gPlaying = (i / 50) % 3 != 2;
        a.render (480);
    });
    gTempo = 120; gBeat = 0; gPlaying = true; NEED (! a.bad, "broken samples"); NEED (a.loud (40, 480) > 0.0005f, "silent afterwards");
    return true;
}

// "Bounce" offline must give what was heard; scheduled automation; bypass
static bool hostBounce()
{
    static const char* H = "au-bounce";
    std::vector<float> take[2];
    for (int offline = 0; offline < 2; ++offline)
    {
        Unit a (44100, 1024, false); if (! opened (H, a)) return false;
        UInt32 on = (UInt32) offline;
        NEED (AudioUnitSetProperty (a.u, kAudioUnitProperty_OfflineRender, kAudioUnitScope_Global, 0, &on, sizeof (on)) == noErr, "offline rendering is refused");
        a.init (44100, 1024); a.chord (true);
        for (int i = 0; i < 200; ++i) { if (i == 100) a.chord (false); if (i % 20 == 10) a.midi (0xb0, 11, 40 + i % 80); a.render (1024); take[offline].insert (take[offline].end(), a.l.begin(), a.l.begin() + 1024); }
        NEED (! a.bad && a.peak > 0.0005f, offline ? "the bounce is silent or broken" : "silent or broken");
    }
    double e0 = 0, e1 = 0; for (size_t i = 0; i < take[0].size(); ++i) { e0 += take[0][i] * take[0][i]; e1 += take[1][i] * take[1][i]; }
    printf ("  level of the bounce against playing: %+.2f dB\n", 10 * std::log10 (e1 / e0));
    NEED (std::abs (10 * std::log10 (e1 / e0)) < 1.0, "the bounce has another level");
    Unit a; const auto all = a.params(); a.chord (true); std::vector<AudioUnitParameterEvent> ev;
    for (auto& p : all)
    {
        AudioUnitParameterEvent x {}; x.scope = kAudioUnitScope_Global; x.parameter = p.id; x.eventType = kParameterEvent_Immediate; x.eventValues.immediate = { 100, p.hi }; ev.push_back (x);
        x.eventType = kParameterEvent_Ramped; x.eventValues.ramp = { 0, 512, p.lo, p.hi }; ev.push_back (x);
    }
    for (int i = 0; i < 50; ++i) { AudioUnitScheduleParameters (a.u, ev.data(), (UInt32) ev.size()); a.render (512); }
    NEED (! a.bad, "scheduled automation breaks the sound");
    UInt32 by = 1; Unit c; c.chord (true); c.loud (30); AudioUnitSetProperty (c.u, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &by, sizeof (by)); c.loud (30);
    NEED (c.loud (10) < 0.001f, "bypassed, it still sounds"); by = 0; AudioUnitSetProperty (c.u, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &by, sizeof (by));
    c.chord (false); c.chord (true); NEED (c.loud (60) > 0.0005f, "silent after the bypass");
    return true;
}

// Logic freezes, bounces in place and stops a silent track by the unit's TailTime: it must cover what still sounds, and
// the host must be told when a lever makes it longer
static bool hostTail()
{
    static const char* H = "au-tail";
    Unit a; if (! opened (H, a)) return false;
    auto tail = [&] { Float64 t = -1; UInt32 s = sizeof (t); AudioUnitGetProperty (a.u, kAudioUnitProperty_TailTime, kAudioUnitScope_Global, 0, &t, &s); return (double) t; };
    int told = 0;
    const AudioUnitPropertyListenerProc hear = [] (void* n, AudioUnit, AudioUnitPropertyID, AudioUnitScope, AudioUnitElement) { ++*(int*) n; };
    NEED (AudioUnitAddPropertyListener (a.u, kAudioUnitProperty_TailTime, hear, &told) == noErr, "nobody may listen to the tail");
    a.render (512); for (int i = 0; i < 20; ++i) { pumpWindows(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
    const double plain = tail(); told = 0;
    const auto all = a.params();
    for (const char* name : { "Symphonizers", "Strings Low", "Strings High", "String Volume", "Strings Sustain Length" })
    {
        bool there = false;
        for (auto& p : all) if (p.title == name) { a.set (p.id, p.hi); there = true; }
        NEED (there, std::string ("no parameter called ") + name);
    }
    a.render (512); for (int i = 0; i < 20; ++i) { pumpWindows(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
    const double longest = tail();
    a.chord (true); const float held = a.loud (400); a.chord (false);
    a.loud ((int) (longest * 48000 / 512) - 10);
    const float left = a.loud (100);
    printf ("  the tail is %.1f s, with the strings' longest sustain %.1f s (told %d times); played at %.4f, after the tail %.6f\n", plain, longest, told, held, left);
    NEED (plain >= 4 && plain < 10, "the tail of a plain registration is wrong");
    NEED (longest > 25, "the tail does not follow the strings' sustain");
    NEED (told > 0, "the host was not told that the tail changed");
    NEED (held > 0.001f && left < held * 0.001f, "cut while it can still be heard");
    AudioUnitRemovePropertyListenerWithUserData (a.u, kAudioUnitProperty_TailTime, hear, &told);
    return true;
}

// a mono channel strip, and channel counts nobody has
static bool hostChannels()
{
    static const char* H = "au-channels";
    for (int ch : { 1, 2, 3, 6, 0 })
    {
        Unit a (48000, 512, false); if (! opened (H, a)) return false;
        const auto f = a.format (48000, (UInt32) ch); OSStatus i = -1, r = -1;
        if (f == noErr && ch > 0 && ch <= 2) { a.channels = ch; i = a.init (48000, 512); if (i == noErr) { a.chord (true); a.loud (30); r = a.render (512); } }
        else if (f == noErr) i = AudioUnitInitialize (a.u);
        printf ("  %d channels: format %d, start %d, render %d, peak %.3f\n", ch, (int) f, (int) i, (int) r, a.peak);
        if (f == noErr && i == noErr && r == noErr) NEED (a.peak > 0.0005f && ! a.bad, std::to_string (ch) + " channels accepted, but silent or broken");
        if (ch == 2) NEED (r == noErr, "stereo does not work");
        if (ch > 2) NEED (f != noErr || i != noErr, std::to_string (ch) + " channels accepted");
    }
    return true;
}

// The organ's four outputs. On LINE Logic takes them all with the instrument on "Multi Output", block after block, and only
// the first one on "Stereo", as GarageBand does: the whole organ must then be there. Others ask in another order, use the
// unit's own buffers, bring the memory themselves, begin with an output later on, or give a time that stands still.
static bool hostOutputs()
{
    static const char* H = "au-outputs";
    static const char* const names[] = { "Main / Swell", "Great (Line)", "Pedal (Line)", "Symphonizer (Line)" };
    static constexpr UInt32 N = 512;

    struct Host   // a track with the organ on LINE, one stop on each keyboard and the strings on the Swell
    {
        Unit a { 48000, N, false };
        double time = 0;
        std::vector<float> l[4], r[4];   // everything each output has given
        OSStatus error = noErr;

        OSStatus format (UInt32 output, UInt32 channels)
        {
            const AudioStreamBasicDescription f { 48000, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, channels, 32, 0 };
            return AudioUnitSetProperty (a.u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, output, &f, sizeof (f));
        }
        std::string start (const std::vector<UInt32>& hostsMemory = {})   // the outputs for which the host brings the memory
        {
            for (UInt32 k = 0; k < 4; ++k) if (format (k, 2) != noErr) return "output " + std::to_string (k + 1) + " refuses 48 kHz in stereo";
            const UInt32 allocate = 0;
            for (UInt32 k : hostsMemory)
                if (AudioUnitSetProperty (a.u, kAudioUnitProperty_ShouldAllocateBuffer, kAudioUnitScope_Output, k, &allocate, sizeof (allocate)) != noErr) return "output " + std::to_string (k + 1) + " refuses the host's memory";
            if (a.init (48000, N) != noErr) return "it does not start";
            const auto all = a.params();
            for (const char* title : { "Leslie (Internal/External/Line)", "Swell Flute 8'", "Great Melodia 8'", "Pedal Bourdon 16'", "Symphonizers", "Strings High" })
            {
                const auto p = std::find_if (all.begin(), all.end(), [&] (const Unit::Param& x) { return x.title == title; });
                if (p == all.end()) return std::string ("no parameter called ") + title;
                a.set (p->id, p->hi);
            }
            return {};
        }
        void block (const std::vector<UInt32>& outputs, bool lent = false, double step = N)
        {
            for (UInt32 k : outputs)
            {
                const size_t at = l[k].size(); l[k].resize (at + N, 9.0f); r[k].resize (at + N, 9.0f);
                struct { UInt32 count; AudioBuffer b[2]; } list { 2, { { 1, N * 4, lent ? nullptr : l[k].data() + at }, { 1, N * 4, lent ? nullptr : r[k].data() + at } } };
                AudioTimeStamp ts {}; ts.mSampleTime = time; ts.mHostTime = mach_absolute_time(); ts.mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid;
                AudioUnitRenderActionFlags flags = 0;
                if (const auto e = AudioUnitRender (a.u, &flags, &ts, k, N, (AudioBufferList*) &list)) { error = e; continue; }
                if (lent) { memcpy (l[k].data() + at, list.b[0].mData, N * 4); memcpy (r[k].data() + at, list.b[1].mData, N * 4); }
            }
            time += step;
        }
        void blocks (int n, const std::vector<UInt32>& outputs, bool lent = false) { while (n-- > 0) block (outputs, lent); }
        float peak (int output, size_t from = 0) const { float p = 0; for (size_t i = from; i < l[output].size(); ++i) p = std::max ({ p, std::abs (l[output][i]), std::abs (r[output][i]) }); return p; }
        // the Swell, then the Great, then the pedal, each let go before the next one
        void phrase (const std::vector<UInt32>& outputs, bool lent = false)
        {
            blocks (4, outputs, lent);
            for (int channel = 0; channel < 3; ++channel) { a.midi (0x90 | channel, channel == 2 ? 36 : 60, 100); blocks (20, outputs, lent); a.midi (0x80 | channel, channel == 2 ? 36 : 60, 0); blocks (20, outputs, lent); }
        }
    };

    Host all; if (! opened (H, all.a)) return false;
    UInt32 count = 0, size = sizeof (count);
    AudioUnitGetProperty (all.a.u, kAudioUnitProperty_ElementCount, kAudioUnitScope_Output, 0, &count, &size);
    NEED (count == 4, std::to_string (count) + " outputs instead of 4");
    for (UInt32 k = 0; k < 4; ++k)
    {
        CFStringRef s = nullptr; size = sizeof (s);
        AudioUnitGetProperty (all.a.u, kAudioUnitProperty_ElementName, kAudioUnitScope_Output, k, &s, &size);
        const std::string name = text (s); if (s) CFRelease (s);
        NEED (name == names[k], "output " + std::to_string (k + 1) + " is called \"" + name + "\"");
    }
    // "Stereo" and "Multi Output" are what Logic makes of this list with one entry and of the number of outputs
    AUChannelInfo layouts[16] {}; size = sizeof (layouts);
    AudioUnitGetProperty (all.a.u, kAudioUnitProperty_SupportedNumChannels, kAudioUnitScope_Global, 0, layouts, &size);
    NEED (size == sizeof (AUChannelInfo) && layouts[0].inChannels == 0 && layouts[0].outChannels == 2, "the list of channel counts is not stereo alone");
    NEED (all.format (1, 1) != noErr, "the Great's output became mono");

    if (const auto e = all.start(); ! e.empty()) { fail (H, e); return false; }
    all.phrase ({ 0, 1, 2, 3 });
    // which output sounds in which part of the phrase: blocks 4..23 the Swell's key, 44..63 the Great's, 84..103 the pedal's
    auto part = [&] (const Host& h, int output, int from) { float p = 0; for (size_t i = (size_t) (from + 2) * N; i < (size_t) (from + 20) * N; ++i) p = std::max (p, std::abs (h.l[output][i])); return p; };
    for (int k = 0; k < 4; ++k) printf ("  %-19s Swell key %.4f, Great key %.4f, pedal key %.4f\n", names[k], part (all, k, 4), part (all, k, 44), part (all, k, 84));
    NEED (all.error == noErr, "error " + code (all.error));
    NEED (part (all, 0, 4) > 0.0005f && part (all, 3, 4) > 0.0005f && part (all, 1, 4) < 0.00001f && part (all, 2, 4) < 0.00001f, "the Swell's key does not play on the main and the Symphonizer's outputs alone");
    NEED (part (all, 1, 44) > 0.0005f && part (all, 0, 44) < 0.00001f && part (all, 2, 44) < 0.00001f, "the Great's key does not play on its output");
    NEED (part (all, 2, 84) > 0.0005f && part (all, 0, 84) < 0.00001f && part (all, 1, 84) < 0.00001f, "the pedal's key does not play on its output");

    Host stereo; if (const auto e = stereo.start(); ! e.empty()) { fail (H, e); return false; }
    stereo.phrase ({ 0 });
    float apart = 0; for (size_t i = 0; i < stereo.l[0].size(); ++i) apart = std::max ({ apart, std::abs (stereo.l[0][i] - all.l[0][i] - all.l[1][i] - all.l[2][i] - all.l[3][i]), std::abs (stereo.r[0][i] - all.r[0][i] - all.r[1][i] - all.r[2][i] - all.r[3][i]) });
    printf ("  a host with one output: peak %.4f, away from the sum of the four by %.6f\n", stereo.peak (0), apart);
    NEED (stereo.error == noErr && apart < stereo.peak (0) * 0.001f, "with one output the organ is not the sum of the four");

    // asked for in another order, in the unit's own buffers, and with the host's memory for all of them or for some
    for (int way = 0; way < 5; ++way)
    {
        static const char* const what[] = { " depends on the order the outputs are asked for", " differs in the unit's own buffers", " differs in the host's memory", " differs in the host's memory, asked for in another order", " differs when only the Great and the pedal are in the host's memory" };
        Host other; if (const auto e = other.start (way < 2 ? std::vector<UInt32> {} : way < 4 ? std::vector<UInt32> { 0, 1, 2, 3 } : std::vector<UInt32> { 1, 2 }); ! e.empty()) { fail (H, e); return false; }
        other.blocks (2, { 0, 1, 2, 3 }); other.time = 0; for (auto* x : { other.l, other.r }) for (int k = 0; k < 4; ++k) x[k].clear();
        Host same; if (const auto e = same.start(); ! e.empty()) { fail (H, e); return false; }
        same.blocks (2, { 0, 1, 2, 3 }); same.time = 0; for (auto* x : { same.l, same.r }) for (int k = 0; k < 4; ++k) x[k].clear();
        same.phrase ({ 0, 1, 2, 3 });
        if (way == 0 || way == 3) other.phrase ({ 3, 1, 0, 2 }); else other.phrase ({ 0, 1, 2, 3 }, way == 1);
        for (int k = 0; k < 4; ++k) NEED (other.error == noErr && other.l[k] == same.l[k] && other.r[k] == same.r[k], std::string (names[k]) + what[way]);
    }

    // the Great's output wanted later on: until then its keys are heard on the main one, and silent they are not left with old sound
    Host later; if (const auto e = later.start(); ! e.empty()) { fail (H, e); return false; }
    later.blocks (4, { 0 }); later.a.midi (0x91, 60, 100); later.blocks (20, { 0 });
    NEED (later.peak (0) > 0.0005f, "the Great is lost while nobody takes its output");
    later.blocks (1, { 0, 1 }); NEED (later.peak (1) == 0, "the first block of an output that was not in use is not silent");
    later.blocks (4, { 0, 1 }); const size_t from = later.l[0].size(); later.blocks (20, { 0, 1 });
    NEED (later.peak (1) > 0.0005f && later.peak (0, from) < 0.0001f, "the Great does not move to its output");
    UInt32 bypass = 1; AudioUnitSetProperty (later.a.u, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &bypass, sizeof (bypass));
    later.blocks (4, { 0, 1 }); const size_t off = later.l[1].size(); later.blocks (10, { 0, 1 });
    NEED (later.peak (0, off) == 0 && later.peak (1, off) == 0, "bypassed, an output still sounds");

    // a time that stands still
    Host still; if (const auto e = still.start(); ! e.empty()) { fail (H, e); return false; }
    still.a.midi (0x90, 61, 100); for (int i = 0; i < 20; ++i) still.block ({ 0 }, false, 0);
    NEED (std::vector<float> (still.l[0].end() - N, still.l[0].end()) != std::vector<float> (still.l[0].end() - 2 * N, still.l[0].end() - N), "with a time that stands still the organ repeats one block");
    return true;
}

// ---------------------------------------------------------------------------------- hosts with the plugin's window

static NSView* editorView (AudioUnit u, std::string& why)
{
    UInt32 size = 0; Boolean w;
    if (AudioUnitGetPropertyInfo (u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, &w) != noErr) { why = "no Cocoa view"; return nil; }
    AudioUnitCocoaViewInfo info {}; size = sizeof (info);
    if (auto e = AudioUnitGetProperty (u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &size)) { why = "CocoaUI error " + code (e); return nil; }
    NSURL* url = CFBridgingRelease (info.mCocoaAUViewBundleLocation); NSString* name = CFBridgingRelease (info.mCocoaAUViewClass[0]);
    Class c = [[NSBundle bundleWithURL: url] classNamed: name];
    if (c == Nil) { why = "its view class is not found"; return nil; }
    return [(id<AUCocoaUIBase>) [[c alloc] init] uiViewForAudioUnit: u withSize: NSMakeSize (900, 600)];
}

static void wait (double seconds, const std::function<void()>& also = {}) { auto t = Clock::now(); while (ms (t, Clock::now()) < seconds * 1000) { @autoreleasepool { pumpWindows(); if (also) also(); } std::this_thread::sleep_for (std::chrono::milliseconds (8)); } }

static bool showIn (const char* H, Unit& a, Win& win, bool checkDrawn = true)
{
    std::string why; NSView* v = editorView (a.u, why);
    if (v == nil) { fail (H, why.empty() ? "no view" : why); return false; }
    resizeHostWin (win.w, (uint32_t) v.frame.size.width, (uint32_t) v.frame.size.height);
    [v setFrameOrigin: NSZeroPoint]; [(__bridge NSView*) win.w addSubview: v]; wait (0.4);
    if (checkDrawn)
    {
        double s = -1; for (int i = 0; i < 12 && s < 3; ++i) { wait (0.4); s = panelSpread (win.w); }
        NEED (s < 0 || s >= 3, "the panel is blank (spread " + std::to_string (s) + ")");
    }
    return true;
}
static void clearWin (Win& win) { @autoreleasepool { for (NSView* v in [[(__bridge NSView*) win.w subviews] copy]) [v removeFromSuperview]; } pumpWindows(); }

// What a window drawn with Metal costs each time it is opened and closed with no plugin in it: on Apple silicon (the hosted
// runners at least) the system keeps one picture of every closed one, 3.5 MB at the panel's size.
static double plainWindowMB (Win& host, NSSize size)
{
    id<MTLDevice> gpu = MTLCreateSystemDefaultDevice(); if (gpu == nil) return 0;
    id<MTLCommandQueue> queue = [gpu newCommandQueue]; NSWindow* parent = [(__bridge NSView*) host.w window]; double before = 0;
    for (int n = 0; n < 12; ++n)
    {
        if (n == 4) before = memoryMB();
        @autoreleasepool
        {
            NSWindow* w = [[NSWindow alloc] initWithContentRect: NSMakeRect (parent.frame.origin.x, parent.frame.origin.y, size.width, size.height) styleMask: NSWindowStyleMaskBorderless backing: NSBackingStoreBuffered defer: NO];
            CAMetalLayer* layer = [CAMetalLayer layer]; layer.device = gpu; layer.pixelFormat = MTLPixelFormatBGRA8Unorm; { const double s = parent.backingScaleFactor; layer.drawableSize = CGSizeMake (size.width * s, size.height * s); }
            w.releasedWhenClosed = NO; w.contentView.wantsLayer = YES; w.contentView.layer = layer; [parent addChildWindow: w ordered: NSWindowAbove];
            for (int f = 0; f < 10; ++f) @autoreleasepool
            {
                if (id<CAMetalDrawable> d = [layer nextDrawable])
                {
                    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor]; pass.colorAttachments[0].texture = d.texture;
                    pass.colorAttachments[0].loadAction = MTLLoadActionClear; pass.colorAttachments[0].storeAction = MTLStoreActionStore;
                    id<MTLCommandBuffer> b = [queue commandBuffer]; [[b renderCommandEncoderWithDescriptor: pass] endEncoding]; [b presentDrawable: d]; [b commit];
                }
                wait (0.03);
            }
            [parent removeChildWindow: w]; [w close];
        }
        wait (0.05);
    }
    return (memoryMB() - before) / 8;
}

static bool hostEditor()
{
    static const char* H = "au-editor";
    Unit a (48000, 512, false); if (! opened (H, a)) return false;   // Logic may ask for the view first
    Win win (900, 600); if (! showIn (H, a, win)) return false;
    a.init (48000, 512); a.chord (true); double before = 0; int n = 0; auto t0 = Clock::now();
    const auto again = [&]
    {
        @autoreleasepool { clearWin (win); a.loud (5); if (! showIn (H, a, win, n % 6 == 0)) return false; a.loud (5); }   // as an application's own loop frees the views
        pumpWindows(); if (++n <= 6) before = std::max (before, memoryMB());   // the highest so far: the system may take memory back just before a reading
        if (n % 6 == 0) printf ("  %d openings: %.1f MB\n", n, memoryMB());
        return true;
    };
    while (ms (t0, Clock::now()) < gSecs * 3000 || n < 12) if (! again()) return false;
    const double grew = memoryMB() - before; const NSSize size = [(__bridge NSView*) win.w frame].size; clearWin (win);
    const double plain = plainWindowMB (win, size), own = grew - plain * (n - 6);
    printf ("  opened %d times, memory %+.1f MB over the first 6; %.1f MB each time, a window without the plugin %.1f MB\n", n, grew, grew / (n - 6), plain);
    NEED (own < 24 + (n - 6) * 0.5, "memory grows each time the window opens");
    a.render (512);
    return true;
}

// the window open while the song plays, automation and presets moving the tabs; it must not eat memory
static bool hostEditorPlaying()
{
    static const char* H = "au-editor-playing";
    Unit a (48000, 512); if (! opened (H, a)) return false;
    Win win (900, 600); if (! showIn (H, a, win)) return false;
    const auto all = a.params(); std::atomic<bool> stop { false }; std::atomic<int> n { 0 };
    std::thread audio ([&] { audioPriority (48000, 512); auto next = Clock::now(); while (! stop) { if (n % 30 == 0) a.chord ((n / 30) & 1); a.render (512); ++n; next += std::chrono::microseconds (10667); std::this_thread::sleep_until (next); } });
    std::mt19937 rng (4); double before = 0; int i = 0;
    const auto move = [&] { if (++i % 4 == 0) { auto& p = all[rng() % all.size()]; a.set (p.id, p.lo + (p.hi - p.lo) * (float) (rng() % 101) / 100.0f); }
                            if (i % 200 == 0) { const AUPreset p { (SInt32) (rng() % 108), CFSTR ("x") }; AudioUnitSetProperty (a.u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof (p)); } };
    wait (gSecs * 3, move); before = memoryMB(); wait (gSecs * 3, move);
    const double grew = memoryMB() - before; stop = true; audio.join();
    printf ("  memory %+.1f MB in the last %.0f s\n", grew, gSecs * 3); NEED (grew < 30 + gSecs * 3, "memory grows while it plays"); NEED (! a.bad, "broken samples");
    clearWin (win); return true;
}

// two windows of the same track (a floating one and the one in the mixer), and two tracks at once
static bool hostTwoViews()
{
    static const char* H = "au-two-windows";
    Unit a, b; if (! opened (H, a) || ! opened (H, b)) return false;
    Win w1 (900, 600), w2 (900, 600), w3 (900, 600);
    if (! showIn (H, a, w1) || ! showIn (H, b, w3) || ! showIn (H, a, w2)) return false;
    clearWin (w1); wait (0.3); NEED (panelSpread (w2.w) < 0 || panelSpread (w2.w) >= 3, "the second window went blank with the first");
    b.close(); wait (0.3); clearWin (w3); a.chord (true); a.loud (10); clearWin (w2); a.loud (10);
    return true;
}

// the window outlives the track; the view that is never shown; the view taken from window to window
static bool hostCareless()
{
    static const char* H = "au-careless-windows";
    auto t0 = Clock::now(); int n = 0;
    while (ms (t0, Clock::now()) < gSecs * 2000 || n < 5)
    {
        ++n;
        {
            Win win (900, 600); Unit a; if (! opened (H, a) || ! showIn (H, a, win, false)) return false;
            a.chord (true); a.loud (5); a.close();   // deleted with its window open
            wait (0.2); resizeHostWin (win.w, 700, 500); wait (0.1); clearWin (win);
        }
        @autoreleasepool { std::string why; Unit a; NSView* v = editorView (a.u, why); if (v == nil) { fail (H, why); return false; } a.loud (2); v = nil; }
        @autoreleasepool { std::string why; NSView* v = nil; { Unit a; v = editorView (a.u, why); } [v setFrameSize: NSMakeSize (500, 400)]; Win win (600, 500); [(__bridge NSView*) win.w addSubview: v]; wait (0.1); clearWin (win); }
        {
            Win one (900, 600), two (900, 600); Unit a; if (! showIn (H, a, one, false)) return false;
            NSView* v = [[(__bridge NSView*) one.w subviews] firstObject];
            for (int i = 0; i < 4; ++i) { [(__bridge NSView*) ((i & 1) ? one.w : two.w) addSubview: v]; wait (0.15); }
            const double s = panelSpread (one.w); NEED (s < 0 || s >= 3, "blank after moving between windows (spread " + std::to_string (s) + ")");
            clearWin (one);
        }
    }
    printf ("  %d rounds\n", n);
    return true;
}

// the edge of the window dragged
static bool hostResize()
{
    static const char* H = "au-resize";
    Unit a; if (! opened (H, a)) return false;
    Win win (900, 600); if (! showIn (H, a, win)) return false;
    NSView* v = [[(__bridge NSView*) win.w subviews] firstObject]; const NSSize first = v.frame.size; std::mt19937 rng (9);
    for (int i = 0; i < 60; ++i) { resizeHostWin (win.w, 300 + rng() % 1500, 200 + rng() % 1000); wait (0.03); }
    resizeHostWin (win.w, (uint32_t) first.width, (uint32_t) first.height); wait (1.0);
    printf ("  %.0f x %.0f, afterwards %.0f x %.0f\n", first.width, first.height, v.frame.size.width, v.frame.size.height);
    NEED (std::abs (v.frame.size.width - first.width) <= 3 && std::abs (v.frame.size.height - first.height) <= 3, "it does not come back to its first size");
    for (int i = 0; i < 40; ++i) { [v setFrameSize: NSMakeSize (100 + rng() % 2500, 50 + rng() % 1800)]; wait (0.02); }
    [v setFrameSize: NSMakeSize (0, 0)]; wait (0.1); [v setFrameSize: first]; wait (0.8);
    const double s = panelSpread (win.w); NEED (s < 0 || s >= 3, "blank after resizing"); clearWin (win);
    return true;
}

// Logic on Apple silicon: the plugin in Apple's hosting service, not in the DAW
static bool hostOutOfProcess()
{
    static const char* H = "au-out-of-process";
   #if ! defined(__arm64__)
    printf ("  only on Apple silicon\n"); return true;
   #endif
    AudioComponent c = nullptr;
    while ((c = AudioComponentFindNext (c, &kDesc)) != nullptr && c == gComponent) {}
    if (c == nullptr) { printf ("  not installed, nothing to test\n"); return true; }
    __block AudioUnit u = nullptr; __block OSStatus e = -1; __block bool done = false;
    AudioComponentInstantiate (c, kAudioComponentInstantiation_LoadOutOfProcess, ^(AudioComponentInstance i, OSStatus s) { u = i; e = s; done = true; });
    for (auto t = Clock::now(); ! done && ms (t, Clock::now()) < 30000;) wait (0.05);
    if (u == nullptr) { fail (H, "it does not open, error " + code (e)); return false; }
    Unit a (u); const auto s0 = a.init (48000, 512); NEED (s0 == noErr, "start error " + code (s0));
    a.chord (true); NEED (a.loud (200) > 0.0005f, "silent");
    const auto all = a.params(); NEED (all.size() > 100, std::to_string (all.size()) + " parameters");
    CFArrayRef list = nullptr; UInt32 size = sizeof (list);
    if (AudioUnitGetProperty (a.u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &size) == noErr && list)
    { printf ("  %ld presets\n", CFArrayGetCount (list)); NEED (CFArrayGetCount (list) > 100 && ! text (((const AUPreset*) CFArrayGetValueAtIndex (list, 1))->presetName).empty(), "the presets do not come through"); CFRelease (list); }
    else fail (H, "no factory presets");
    for (auto& p : all) a.set (p.id, p.hi); a.loud (5);
    if (auto s = a.state()) { NEED (a.state (s) == noErr, "its own project is refused"); CFRelease (s); } else fail (H, "no state");
    NEED (! a.bad, "broken samples");
    return true;
}

static const std::vector<HostDef> kHosts {
    { "au-factory-presets", "the factory preset list, as Logic and Live read it, and presets chosen from it", hostPresets },
    { "au-parameters", "every parameter's name, range, text and positions; values that are not numbers", hostParameters },
    { "au-project", "projects saved and opened, also while playing", hostState },
    { "au-broken-project", "damaged projects and those of other plugins", hostBrokenState },
    { "au-buffer-sizes", "sample rates, buffer sizes, restarts, blocks of any length", hostSizes },
    { "au-threaded", "audio on a real-time thread, everything else on the main thread", hostThreaded },
    { "au-parallel-tracks", "ten tracks on a pool of threads", hostParallel },
    { "au-instance-churn", "projects opened and closed, memory", hostChurn },
    { "au-midi-flood", "every MIDI message there is, and broken ones", hostMidi },
    { "au-reset", "the host's reset with keys held", hostReset },
    { "au-transport", "song positions and tempos, sane or not", hostTransport },
    { "au-bounce", "offline bounce, scheduled automation, bypass", hostBounce },
    { "au-tail", "the tail told to the host against what still sounds (freeze, bounce in place)", hostTail },
    { "au-channels", "mono and odd channel counts", hostChannels },
    { "au-outputs", "the organ's four outputs: all of them, the first one only, in any order", hostOutputs },
    { "au-editor", "the window opened and closed, drawn, memory", hostEditor },
    { "au-editor-playing", "the window open while the song plays and the tabs move", hostEditorPlaying },
    { "au-two-windows", "two windows of one track, two tracks", hostTwoViews },
    { "au-careless-windows", "the track deleted under its window, views never shown or moved", hostCareless },
    { "au-resize", "the window dragged to any size", hostResize },
    { "au-out-of-process", "the plugin in Apple's hosting service (Apple silicon)", hostOutOfProcess },
};

int main (int argc, char** argv)
{
    @autoreleasepool
    {
        const std::string what = argc > 2 ? argv[2] : "all";
        if (what == "list") { for (auto& h : kHosts) printf ("%-22s %s\n", h.name, h.what); return 0; }
        if (argc < 2) { printf ("AuZoo <SSO-25.component> <host | all | list | savestate F | loadstate F> [seconds]\n"); return 1; }
        if (what == "all") { if (argc > 3) gSecs = atof (argv[3]); return runAll (kHosts, argv[0], argv[1]); }
        if (! registerComponent (argv[1])) return 1;
        if ((what == "savestate" || what == "loadstate") && argc > 3)
        {
            Unit a; if (a.u == nullptr) return 1;
            const auto all = a.params(); NSString* file = @(argv[3]);
            if (what == "savestate")
            {
                std::mt19937 rng (25); for (auto& p : all) if (rng() % 3 == 0) a.set (p.id, p.unit == kAudioUnitParameterUnit_Boolean || p.unit == kAudioUnitParameterUnit_Indexed ? p.lo + (float) (rng() % (unsigned) (std::lround (p.hi - p.lo) + 1)) : p.lo + (p.hi - p.lo) * (float) (rng() % 101) / 100.0f);
                a.render (512);
                NSDictionary* d = CFBridgingRelease (a.state()); if (! [d writeToURL: [NSURL fileURLWithPath: file] error: nil]) return 1;
            }
            else { NSDictionary* d = [NSDictionary dictionaryWithContentsOfURL: [NSURL fileURLWithPath: file] error: nil]; if (const auto e = a.state ((__bridge CFPropertyListRef) d)) { printf ("FAIL: the project is refused, error %d\n", (int) e); return 2; } a.render (512); }
            for (auto& p : all) printf ("%u %.4f %s\n", (unsigned) p.id, a.get (p.id), p.title.c_str());
            return 0;
        }
        if (argc > 3) gSecs = atof (argv[3]);
        signal (SIGALRM, [] (int) { const char m[] = "  FAIL the plugin never came back: the host is frozen\n"; (void) ! write (1, m, sizeof (m) - 1); _exit (3); });
        for (auto& h : kHosts)
            if (what == h.name)
            {
                alarm ((unsigned) (120 + gSecs * 20));
                const int before = gFailures; printf ("%s: %s\n", h.name, h.what); fflush (stdout);
                const bool ok = h.fn() && gFailures == before;
                printf ("%s %s\n", ok ? "PASS" : "FAIL", h.name); fflush (stdout);
                return ok ? 0 : 1;
            }
        printf ("no host called %s\n", what.c_str());
        return 1;
    }
}
