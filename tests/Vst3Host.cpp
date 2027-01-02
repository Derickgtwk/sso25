// A minimal VST3 host for tests: load, play, change registration, recall state, close.
//   Vst3Host <module binary> <mode> ...   (the binary inside the .vst3 bundle)
//   modes: params | buses | render N F [Title=v ...] | classes | load | play | change | state | savestate F | loadstate F [OUT: saved again] | cycle N | stress | editor N | resize | midi | quiet | hostbuses | hostfuzz
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/gui/iplugview.h"
#ifdef _WIN32
 #define NOMINMAX
 #include <cstdio>
 #include <windows.h>
 #include <psapi.h>
 static void* dlopen (const char* p, int) { return (void*) LoadLibraryA (p); }
 static void* dlsym (void* h, const char* n) { return (void*) GetProcAddress ((HMODULE) h, n); }
 static int dlclose (void* h) { return FreeLibrary ((HMODULE) h) ? 0 : 1; }
 static const char* dlerror() { static char b[64]; snprintf (b, sizeof b, "Windows error %lu", GetLastError()); return b; }
 #define RTLD_NOW 0
 #define RTLD_LOCAL 0
#else
 #include <dlfcn.h>
 #include <unistd.h>
#endif
#include <chrono>
#include <thread>
#include <mutex>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace Steinberg { namespace Vst {
DEF_CLASS_IID (IComponent) DEF_CLASS_IID (IAudioProcessor) DEF_CLASS_IID (IEditController) DEF_CLASS_IID (IHostApplication)
DEF_CLASS_IID (IEventList) DEF_CLASS_IID (IParameterChanges) DEF_CLASS_IID (IParamValueQueue) DEF_CLASS_IID (IComponentHandler)
DEF_CLASS_IID (IConnectionPoint) DEF_CLASS_IID (IMessage) DEF_CLASS_IID (IAttributeList) DEF_CLASS_IID (IMidiMapping)
}
#ifdef __linux__
namespace Linux { DEF_CLASS_IID (IRunLoop) }
#endif
DEF_CLASS_IID (IPlugView) DEF_CLASS_IID (IPlugFrame) DEF_CLASS_IID (IPluginBase) DEF_CLASS_IID (IPluginFactory) DEF_CLASS_IID (IBStream) DEF_CLASS_IID (FUnknown)
}

#include "host_clock.h"
#ifdef __APPLE__
 #include "host_window.h"
static double rssMB() { return memoryMB(); }
#elif defined(_WIN32)
static double rssMB() { PROCESS_MEMORY_COUNTERS c {}; GetProcessMemoryInfo (GetCurrentProcess(), &c, sizeof c); return c.WorkingSetSize / 1048576.0; }
#else
static double rssMB() { long pages = 0, rss = 0; FILE* f = fopen ("/proc/self/statm", "r"); if (f) { fscanf (f, "%ld %ld", &pages, &rss); fclose (f); } return rss * (double) sysconf (_SC_PAGESIZE) / 1048576.0; }
#endif

#define NOREF uint32 PLUGIN_API addRef() override { return 1; } uint32 PLUGIN_API release() override { return 1; }

#include <map>
struct Attrs : IAttributeList
{
    std::map<std::string, int64> ints; std::map<std::string, double> floats; std::map<std::string, std::vector<char>> bins;
    tresult PLUGIN_API setInt (AttrID id, int64 v) override { ints[id] = v; return kResultOk; }
    tresult PLUGIN_API getInt (AttrID id, int64& v) override { auto it = ints.find (id); if (it == ints.end()) return kResultFalse; v = it->second; return kResultOk; }
    tresult PLUGIN_API setFloat (AttrID id, double v) override { floats[id] = v; return kResultOk; }
    tresult PLUGIN_API getFloat (AttrID id, double& v) override { auto it = floats.find (id); if (it == floats.end()) return kResultFalse; v = it->second; return kResultOk; }
    tresult PLUGIN_API setString (AttrID, const TChar*) override { return kResultFalse; }
    tresult PLUGIN_API getString (AttrID, TChar*, uint32) override { return kResultFalse; }
    tresult PLUGIN_API setBinary (AttrID id, const void* d, uint32 n) override { bins[id].assign ((const char*) d, (const char*) d + n); return kResultOk; }
    tresult PLUGIN_API getBinary (AttrID id, const void*& d, uint32& n) override { auto it = bins.find (id); if (it == bins.end()) return kResultFalse; d = it->second.data(); n = (uint32) it->second.size(); return kResultTrue; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IAttributeList::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; addRef(); return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    int refs = 1;
    uint32 PLUGIN_API addRef() override { return ++refs; } uint32 PLUGIN_API release() override { if (--refs == 0) { delete this; return 0; } return refs; }
};
struct Msg : IMessage
{
    std::string id; Attrs* a = new Attrs();
    ~Msg() { a->release(); }
    FIDString PLUGIN_API getMessageID() override { return id.c_str(); }
    void PLUGIN_API setMessageID (FIDString i) override { id = i ? i : ""; }
    IAttributeList* PLUGIN_API getAttributes() override { return a; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IMessage::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; addRef(); return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    int refs = 1;
    uint32 PLUGIN_API addRef() override { return ++refs; } uint32 PLUGIN_API release() override { if (--refs == 0) { delete this; return 0; } return refs; }
};
#ifdef __linux__
// The host's run loop (Linux): plugins service their message thread from its timers.
struct RunLoop : Linux::IRunLoop
{
    std::vector<Linux::ITimerHandler*> timers;
    std::thread::id uiThread = std::this_thread::get_id();   // the run loop belongs to the host's UI thread
    int offThread = 0;                                        // calls from any other thread (a plugin bug)
    void checkThread (const char* what) { if (std::this_thread::get_id() != uiThread) { ++offThread; printf ("HOST CHECK: %s called off the UI thread\n", what); fflush (stdout); } }
    tresult PLUGIN_API registerEventHandler (Linux::IEventHandler*, Linux::FileDescriptor) override { checkThread ("registerEventHandler"); return kResultOk; }
    tresult PLUGIN_API unregisterEventHandler (Linux::IEventHandler*) override { return kResultOk; }
    tresult PLUGIN_API registerTimer (Linux::ITimerHandler* h, Linux::TimerInterval) override { checkThread ("registerTimer"); timers.push_back (h); return kResultOk; }
    tresult PLUGIN_API unregisterTimer (Linux::ITimerHandler* h) override { checkThread ("unregisterTimer"); timers.erase (std::remove (timers.begin(), timers.end(), h), timers.end()); return kResultOk; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, Linux::IRunLoop::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    NOREF
} runLoop;
#endif

// What a DAW's message loop does between audio blocks.
static void pumpMessages()
{
#ifdef _WIN32
    MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); }
#elif defined(__APPLE__)
    pumpWindows();
#else
    for (auto* t : std::vector<Linux::ITimerHandler*> (runLoop.timers)) t->onTimer();
#endif
}

struct Host : IHostApplication
{
    tresult PLUGIN_API getName (String128 name) override { const char* n = "bench"; for (int i = 0; i < 6; ++i) name[i] = n[i]; return kResultOk; }
    tresult PLUGIN_API createInstance (TUID cid, TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (cid, IMessage::iid) && FUnknownPrivate::iidEqual (iid, IMessage::iid)) { *obj = new Msg(); return kResultOk; }
        if (FUnknownPrivate::iidEqual (cid, IAttributeList::iid) && FUnknownPrivate::iidEqual (iid, IAttributeList::iid)) { *obj = new Attrs(); return kResultOk; }
        *obj = nullptr; return kNotImplemented;
    }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IHostApplication::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
#ifdef __linux__
        if (FUnknownPrivate::iidEqual (iid, Linux::IRunLoop::iid)) { *obj = &runLoop; return kResultOk; }
#endif
        *obj = nullptr; return kNoInterface;
    }
    NOREF
} host;

struct Handler : IComponentHandler
{
    tresult PLUGIN_API beginEdit (ParamID) override { return kResultOk; }
    std::vector<ParamID> edits; // what the plugin told the host it changed
    std::mutex m;
    tresult PLUGIN_API performEdit (ParamID id, ParamValue) override { std::lock_guard<std::mutex> l (m); edits.push_back (id); return kResultOk; }
    tresult PLUGIN_API endEdit (ParamID) override { return kResultOk; }
    std::vector<int32> restarts;
    tresult PLUGIN_API restartComponent (int32 flags) override { std::lock_guard<std::mutex> l (m); restarts.push_back (flags); return kResultOk; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IComponentHandler::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    NOREF
} handler;

struct Events : IEventList
{
    std::vector<Event> ev;
    int32 PLUGIN_API getEventCount() override { return (int32) ev.size(); }
    tresult PLUGIN_API getEvent (int32 i, Event& e) override { if (i < 0 || i >= (int32) ev.size()) return kResultFalse; e = ev[(size_t) i]; return kResultOk; }
    tresult PLUGIN_API addEvent (Event& e) override { ev.push_back (e); return kResultOk; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IEventList::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    NOREF
    void note (bool on, int ch, int pitch, int offset = 0)
    {
        Event e {}; e.busIndex = 0; e.sampleOffset = offset;
        if (on) { e.type = Event::kNoteOnEvent; e.noteOn.channel = (int16) ch; e.noteOn.pitch = (int16) pitch; e.noteOn.velocity = 0.8f; e.noteOn.noteId = -1; }
        else    { e.type = Event::kNoteOffEvent; e.noteOff.channel = (int16) ch; e.noteOff.pitch = (int16) pitch; e.noteOff.velocity = 0.0f; e.noteOff.noteId = -1; }
        ev.push_back (e);
    }
};

struct Queue : IParamValueQueue
{
    ParamID id = 0; ParamValue v = 0;
    Queue (ParamID i, ParamValue x) : id (i), v (x) {}
    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return 1; }
    tresult PLUGIN_API getPoint (int32, int32& off, ParamValue& val) override { off = 0; val = v; return kResultOk; }
    tresult PLUGIN_API addPoint (int32, ParamValue, int32&) override { return kResultFalse; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IParamValueQueue::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    NOREF
};

struct Changes : IParameterChanges
{
    std::vector<Queue> q;
    int32 PLUGIN_API getParameterCount() override { return (int32) q.size(); }
    IParamValueQueue* PLUGIN_API getParameterData (int32 i) override { return i >= 0 && i < (int32) q.size() ? &q[(size_t) i] : nullptr; }
    IParamValueQueue* PLUGIN_API addParameterData (const ParamID&, int32&) override { return nullptr; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IParameterChanges::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    NOREF
};

struct Stream : IBStream
{
    std::vector<char> d; int64 pos = 0;
    tresult PLUGIN_API read (void* b, int32 n, int32* r) override { n = (int32) std::max<int64> (0, std::min<int64> (n, (int64) d.size() - pos)); if (n > 0) memcpy (b, d.data() + pos, (size_t) n); pos += n; if (r) *r = n; return kResultOk; }
    tresult PLUGIN_API write (void* b, int32 n, int32* w) override { if (pos + n > (int64) d.size()) d.resize ((size_t) (pos + n)); memcpy (d.data() + pos, b, (size_t) n); pos += n; if (w) *w = n; return kResultOk; }
    tresult PLUGIN_API seek (int64 p, int32 mode, int64* r) override { pos = mode == kIBSeekSet ? p : mode == kIBSeekCur ? pos + p : (int64) d.size() + p; if (r) *r = pos; return kResultOk; }
    tresult PLUGIN_API tell (int64* p) override { *p = pos; return kResultOk; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IBStream::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    NOREF
};

static const double SR = 48000.0;
static const int BS = 256;
static int gBuses = 1;   // output buses the host connects (render: 2 = main + Great (Line), 3 = + Pedal (Line), 4 = + Symphonizer (Line))

struct Plug
{
    static std::mutex& moduleLock() { static std::mutex m; return m; }
    static int& moduleUsers() { static int n = 0; return n; }
    void* lib = nullptr;
    IPluginFactory* f = nullptr;
    IComponent* comp = nullptr;
    IAudioProcessor* proc = nullptr;
    IEditController* ctrl = nullptr;
    bool separateCtrl = false;
    IConnectionPoint *a = nullptr, *b = nullptr;
    std::vector<float> L = std::vector<float> (BS), R = std::vector<float> (BS);
    std::vector<float> L2 = std::vector<float> (BS), R2 = std::vector<float> (BS);   // the second output bus
    std::vector<float> L3 = std::vector<float> (BS), R3 = std::vector<float> (BS);   // the third output bus
    std::vector<float> L4 = std::vector<float> (BS), R4 = std::vector<float> (BS);   // the fourth output bus

    bool open (const char* path)
    {
        lib = dlopen (path, RTLD_NOW | RTLD_LOCAL);
        if (! lib) { printf ("dlopen: %s\n", dlerror()); return false; }
        {
            // a DAW enters the module once, however many instances it makes (tests/Vst3Zoo.cpp makes several)
            std::lock_guard<std::mutex> l (moduleLock());
            if (moduleUsers()++ == 0)
            {
                if (auto entry = (bool (*)(void*)) dlsym (lib, "ModuleEntry")) { if (! entry (lib)) printf ("ModuleEntry returned false\n"); }
                if (auto init = (bool (*)()) dlsym (lib, "InitDll")) { if (! init()) printf ("InitDll returned false\n"); }
#ifdef __APPLE__
                if (! enterBundle (path, lib, true)) printf ("bundleEntry failed\n");
#endif
            }
        }
        auto gf = (IPluginFactory* (*)()) dlsym (lib, "GetPluginFactory");
        if (! gf) { printf ("no GetPluginFactory export\n"); return false; }
        f = gf();
        if (! f) { printf ("GetPluginFactory returned null\n"); return false; }
        for (int i = 0; i < f->countClasses(); ++i)
        {
            PClassInfo ci; f->getClassInfo (i, &ci);
            if (std::string (ci.category) != kVstAudioEffectClass) continue;
            if (f->createInstance (ci.cid, IComponent::iid, (void**) &comp) != kResultOk) { printf ("createInstance failed\n"); return false; }
            break;
        }
        if (! comp || comp->initialize (&host) != kResultOk) { printf ("initialize failed\n"); return false; }
        comp->queryInterface (IAudioProcessor::iid, (void**) &proc);
        if (comp->queryInterface (IEditController::iid, (void**) &ctrl) != kResultOk || ! ctrl)
        {
            TUID cid; comp->getControllerClassId (cid);
            if (f->createInstance (cid, IEditController::iid, (void**) &ctrl) == kResultOk && ctrl)
            {
                separateCtrl = true;
                ctrl->initialize (&host);
                comp->queryInterface (IConnectionPoint::iid, (void**) &a);
                ctrl->queryInterface (IConnectionPoint::iid, (void**) &b);
                if (a && b) { a->connect (b); b->connect (a); }
            }
        }
        if (ctrl) ctrl->setComponentHandler (&handler);
        return proc != nullptr;
    }

    void activate()
    {
        SpeakerArrangement out[4] = { SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo };
        proc->setBusArrangements (nullptr, 0, out, gBuses);
        for (int i = 0; i < gBuses; ++i) comp->activateBus (kAudio, kOutput, i, true);
        comp->activateBus (kEvent, kInput, 0, true);
        ProcessSetup s { kRealtime, kSample32, BS, SR };
        proc->setupProcessing (s);
        comp->setActive (true);
        proc->setProcessing (true);
    }

    void close()
    {
        if (proc) proc->setProcessing (false);
        if (comp) comp->setActive (false);
        if (a && b) { a->disconnect (b); b->disconnect (a); }
        if (a) a->release();
        if (b) b->release();
        if (ctrl) { ctrl->setComponentHandler (nullptr); if (separateCtrl) { ctrl->terminate(); ctrl->release(); } else ctrl->release(); }
        if (proc) proc->release();
        if (comp) { comp->terminate(); comp->release(); }
        if (f) f->release();
        {
            std::lock_guard<std::mutex> l (moduleLock());
            if (--moduleUsers() == 0)
            {
                if (auto exit = (bool (*)()) dlsym (lib, "ModuleExit")) exit();
                if (auto exit = (bool (*)()) dlsym (lib, "ExitDll")) exit();
#ifdef __APPLE__
                enterBundle ("", lib, false);
#endif
            }
        }
        dlclose (lib);
    }

    // one block; returns its peak
    float block (Events* ev = nullptr, Changes* ch = nullptr)
    {
        float* chans[2] = { L.data(), R.data() };
        float* chans2[2] = { L2.data(), R2.data() };
        float* chans3[2] = { L3.data(), R3.data() };
        float* chans4[2] = { L4.data(), R4.data() };
        AudioBusBuffers out[4] {}; out[0].numChannels = 2; out[0].channelBuffers32 = chans;
        out[1].numChannels = 2; out[1].channelBuffers32 = chans2;
        out[2].numChannels = 2; out[2].channelBuffers32 = chans3;
        out[3].numChannels = 2; out[3].channelBuffers32 = chans4;
        ProcessData d {};
        d.processMode = kRealtime; d.symbolicSampleSize = kSample32; d.numSamples = BS;
        d.numOutputs = gBuses; d.outputs = out;
        Events none; Changes noch;
        d.inputEvents = ev ? ev : &none;
        d.inputParameterChanges = ch ? ch : &noch;
        proc->process (d);
        float p = 0; for (int i = 0; i < BS; ++i) p = std::max (p, std::fabs (L[(size_t) i]));
        return p;
    }

    // parameter ids by their title
    std::vector<std::pair<ParamID, std::string>> params()
    {
        std::vector<std::pair<ParamID, std::string>> out;
        if (! ctrl) return out;
        for (int i = 0; i < ctrl->getParameterCount(); ++i)
        {
            ParameterInfo pi; ctrl->getParameterInfo (i, pi);
            std::string t; for (int k = 0; k < 128 && pi.title[k]; ++k) t += (char) pi.title[k];
            out.push_back ({ pi.id, t });
        }
        return out;
    }
};

// a full registration: every Swell and Great tab on (Accomp too)
static Changes fullRegistration (Plug& p, double value)
{
    Changes c;
    for (auto& [id, title] : p.params())
        if ((title.rfind ("Swell ", 0) == 0 || title.rfind ("Great ", 0) == 0) && title.find ("Volume") == std::string::npos && title.find ("Trem") == std::string::npos && title.find ("Cancel") == std::string::npos && title.find ("to Great") == std::string::npos && title.find ("MIDI") == std::string::npos)
            c.q.emplace_back (id, value);
    return c;
}

static void chord (Events& e, bool on)
{
    for (int k : { 60, 64, 67, 72, 76 }) e.note (on, 0, k);   // Swell (ch 1)
    for (int k : { 48, 52, 55 }) e.note (on, 1, k);           // Great (ch 2)
    e.note (on, 2, 36);                                       // Pedal (ch 3)
}

#ifndef SSO25_HOST_NO_MAIN   // tests/Vst3Zoo.cpp reuses this host without its main
int main (int argc, char** argv)
{
    if (argc < 3) return 1;
    const std::string mode = argv[2];
    if (mode == "cycle" || mode == "cycleunload")
    {
        // open, play a little, close: many times in one process. Crashes, time and memory growth
        const int n = argc > 3 ? atoi (argv[3]) : 50;
        double rss0 = 0; std::vector<double> t;
        // like a DAW: the module stays loaded, instances come and go (cycleunload: unloaded every time)
        if (mode == "cycle") dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
        for (int i = 0; i < n; ++i)
        {
            auto a = Clock::now();
            Plug q; if (! q.open (argv[1])) { printf ("open failed at %d\n", i); return 3; }
            q.activate();
            auto full = fullRegistration (q, 1.0);
            Events on; chord (on, true);
            q.block (&on, &full);
            for (int b = 0; b < 40; ++b) q.block();
            Stream st; q.comp->getState (&st); st.pos = 0; q.comp->setState (&st);
            q.close();
            t.push_back (ms (a, Clock::now()));
            if (i == 1) rss0 = rssMB();
        }
        std::vector<double> s = t; std::sort (s.begin(), s.end());
        printf ("cycles %d first_ms %.1f median_ms %.1f max_ms %.1f rss_after2_mb %.1f rss_end_mb %.1f\n", n, t[0], s[s.size() / 2], s.back(), rss0, rssMB());
        return 0;
    }
    if (mode == "hostfuzz")
    {
        // What odd DAWs and broken projects can hand a plugin, case by case, each one announced
        // before it runs (a crash names its case). Layout requests the plugin may refuse, buses
        // with fewer, more or no channels, blocks of 0, 1 or far more samples than prepared, odd
        // sample rates and block sizes, activation without setup, events out of range, garbage
        // states. Output must stay finite. A crash here is a crash in the DAW.
        int bad = 0, cases = 0;
        auto say = [] (const std::string& s) { printf ("case: %s\n", s.c_str()); fflush (stdout); };
        static std::vector<float> big[8];
        for (auto& v : big) v.assign (1 << 16, 0.0f);
        auto finiteAll = [] (int n) { for (auto& v : big) for (int i = 0; i < n && i < (int) v.size(); ++i) if (! std::isfinite (v[(size_t) i])) return false; return true; };
        auto proc = [&] (Plug& q, const std::vector<int>& chans, bool nullMain, int numSamples, Events* ev, Changes* ch)
        {
            // chans[b] = channels of bus b (-1: no buffers at all, -2: null channel pointers)
            static float* ptrs[8][8];
            AudioBusBuffers out[8] {};
            int used = 0;
            for (size_t b = 0; b < chans.size(); ++b)
            {
                const int c = chans[b];
                out[b].numChannels = c < 0 ? 2 : c;
                for (int k = 0; k < 8; ++k) ptrs[b][k] = c == -2 ? nullptr : big[(size_t) ((used + k) % 8)].data();
                out[b].channelBuffers32 = (c == -1 || (b == 0 && nullMain)) ? nullptr : ptrs[b];
                used += std::max (0, c);
            }
            ProcessData d {};
            d.processMode = kRealtime; d.symbolicSampleSize = kSample32; d.numSamples = numSamples;
            d.numOutputs = (int32) chans.size(); d.outputs = chans.empty() ? nullptr : out;
            Events none; Changes noch;
            d.inputEvents = ev ? ev : &none; d.inputParameterChanges = ch ? ch : &noch;
            const auto r = q.proc->process (d);
            ++cases;
            if (! finiteAll (std::min (numSamples, 1 << 16))) { printf ("  FAIL: non-finite output\n"); ++bad; }
            return r;
        };
        auto idOf = [] (Plug& q, const std::string& t) { for (auto& [id, title] : q.params()) if (title == t) return (int64) id; return (int64) -1; };
        auto lineChange = [&] (Plug& q, double v)
        {
            Changes c;
            for (auto& [id, title] : q.params()) if (title.find ("Leslie (Internal") != std::string::npos) c.q.emplace_back (id, v);
            return c;
        };
        auto setup = [] (Plug& q, double sr, int32 maxBlock)
        {
            ProcessSetup s { kRealtime, kSample32, maxBlock, sr };
            const auto r1 = q.proc->setupProcessing (s);
            const auto r2 = q.comp->setActive (true);
            const auto r3 = q.proc->setProcessing (true);
            printf ("  setup %d active %d processing %d\n", (int) r1, (int) r2, (int) r3);
        };
        auto unsetup = [] (Plug& q) { q.proc->setProcessing (false); q.comp->setActive (false); };

        // 1. lifecycle out of order
        {
            say ("process before setupProcessing/setActive");
            Plug q; if (! q.open (argv[1])) return 2;
            Events on; chord (on, true);
            proc (q, { 2, 2, 2 }, false, 256, &on, nullptr);
            say ("setActive without setupProcessing, then process");
            q.comp->setActive (true); q.proc->setProcessing (true);
            proc (q, { 2, 2, 2 }, false, 256, &on, nullptr);
            unsetup (q); q.close();
        }
        // 2. sample rates and block sizes as hosts (and broken hosts) declare them
        {
            const double rates[] = { 0.0, -48000.0, std::nan (""), 1.0, 8000.0, 11025.0, 22050.0, 44100.0, 96000.0, 192000.0, 384000.0, 768000.0, 1.0e7 };
            const int32 blocks[] = { 0, 1, 64, 8192, 1 << 20, 0x7fffffff };
            for (double sr : rates)
                for (int32 mb : blocks)
                {
                    if (! (sr > 1000.0 && sr < 1.0e6) && mb != 64) continue; // odd rates with one block size
                    say ("sample rate " + std::to_string (sr) + ", max block " + std::to_string (mb));
                    Plug q; if (! q.open (argv[1])) return 2;
                    SpeakerArrangement arr[4] = { SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo };
                    q.proc->setBusArrangements (nullptr, 0, arr, 4);
                    setup (q, sr, mb);
                    Events on; chord (on, true);
                    auto full = fullRegistration (q, 1.0);
                    for (int n : { 1, 3, 256, 4096, 65536 }) { proc (q, { 2, 2, 2 }, false, n, &on, &full); on.ev.clear(); }
                    auto line = lineChange (q, 1.0);
                    for (int n : { 1, 333, 65536 }) proc (q, { 2, 2, 2 }, false, n, nullptr, &line);
                    unsetup (q); q.close();
                }
        }
        // 3. bus layouts the plugin may refuse, and buffers that do not match what was agreed
        Plug q; if (! q.open (argv[1])) return 2;
        {
            say ("setBusArrangements variants");
            struct V { const char* name; std::vector<SpeakerArrangement> a; };
            const V vs[] = { { "mono main", { SpeakerArr::kMono, SpeakerArr::kStereo, SpeakerArr::kStereo } },
                             { "mono aux", { SpeakerArr::kStereo, SpeakerArr::kMono, SpeakerArr::kMono } },
                             { "all mono", { SpeakerArr::kMono, SpeakerArr::kMono, SpeakerArr::kMono } },
                             { "5.1 main", { SpeakerArr::k51, SpeakerArr::kStereo, SpeakerArr::kStereo } },
                             { "empty aux", { SpeakerArr::kStereo, SpeakerArr::kEmpty, SpeakerArr::kEmpty } },
                             { "one bus", { SpeakerArr::kStereo } },
                             { "two buses", { SpeakerArr::kStereo, SpeakerArr::kStereo } },
                             { "four buses", { SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo } },
                             { "stereo x3", { SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo } } };
            for (auto& v : vs)
            {
                auto a = v.a;
                const auto r = q.proc->setBusArrangements (nullptr, 0, a.data(), (int32) a.size());
                SpeakerArrangement got[4] {};
                for (int b = 0; b < 4; ++b) q.proc->getBusArrangement (kOutput, b, got[b]);
                printf ("  %s: %s, now %d/%d/%d channels\n", v.name, r == kResultOk ? "accepted" : "refused",
                        SpeakerArr::getChannelCount (got[0]), SpeakerArr::getChannelCount (got[1]), SpeakerArr::getChannelCount (got[2]));
            }
            for (int b = 0; b < 4; ++b) q.comp->activateBus (kAudio, kOutput, b, true);
            q.comp->activateBus (kEvent, kInput, 0, true);
            setup (q, 48000.0, 512);
        }
        {
            Events on; chord (on, true);
            auto full = fullRegistration (q, 1.0);
            proc (q, { 2, 2, 2 }, false, 256, &on, &full);
            struct B { const char* name; std::vector<int> ch; bool nullMain; };
            const B bs[] = { { "stereo x3", { 2, 2, 2 }, false }, { "mono main", { 1, 2, 2 }, false }, { "mono everything", { 1, 1, 1 }, false },
                             { "main without buffers", { -1, 2, 2 }, false }, { "main null channels", { -2, 2, 2 }, false },
                             { "main zero channels", { 0, 2, 2 }, false }, { "aux mono", { 2, 1, 1 }, false }, { "aux 8 channels", { 2, 8, 8 }, false },
                             { "main 6 channels (5.1)", { 6, 2, 2 }, false }, { "two buses", { 2, 2 }, false }, { "one bus", { 2 }, false },
                             { "no buses", {}, false }, { "four buses", { 2, 2, 2, 2 }, false }, { "eight buses", { 2, 2, 2, 2, 2, 2, 2, 2 }, false },
                             { "aux without buffers", { 2, -1, -1 }, false }, { "aux null channels", { 2, -2, -2 }, false },
                             { "great only, pedal missing", { 2, 2, -1 }, false }, { "pedal only, great missing", { 2, -1, 2 }, false } };
            for (int line = 0; line < 2; ++line)
                for (int bypass = 0; bypass < 2; ++bypass)
                {
                    auto c = lineChange (q, line ? 1.0 : 0.5);
                    if (auto by = idOf (q, "Bypass"); by >= 0) c.q.emplace_back ((ParamID) by, bypass ? 1.0 : 0.0);
                    proc (q, { 2, 2, 2 }, false, 64, nullptr, &c);
                    for (auto& b : bs)
                        for (int n : { 0, 1, 256, 2048 })
                        {
                            say (std::string (line ? "Line" : "normal") + (bypass ? ", bypassed, " : ", ") + b.name + ", " + std::to_string (n) + " samples");
                            proc (q, b.ch, b.nullMain, n, nullptr, nullptr);
                        }
                }
            // the buses come and go every block (a DAW routing outputs while playing), Line on and off
            say ("buses and Line flipping every block");
            unsigned seed = 7; auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
            for (int i = 0; i < 3000; ++i)
            {
                std::vector<int> ch; const int nb = (int) (rnd() % 4);
                for (int b = 0; b < nb; ++b) { const int r = (int) (rnd() % 6); ch.push_back (r == 0 ? -1 : r == 1 ? -2 : r == 2 ? 1 : 2); }
                auto c = lineChange (q, (rnd() % 3) * 0.5);
                Events ev; if (i % 40 == 0) chord (ev, true); if (i % 40 == 20) chord (ev, false);
                proc (q, ch, false, (int) (rnd() % 1500), &ev, &c);
            }
        }
        // 4. events out of range
        {
            say ("events out of range");
            Events ev;
            for (int off : { -1000, -1, 0, 255, 256, 100000 })
                for (int ch : { -1, 0, 2, 15, 16, 127 })
                    for (int pitch : { -1, 0, 60, 127, 128, 1000 }) { ev.note (true, ch, pitch, off); ev.note (false, ch, pitch, off); }
            Event sx {}; sx.type = Event::kDataEvent; sx.data.type = DataEvent::kMidiSysEx;
            static uint8 sysex[70000]; sysex[0] = 0xf0; sysex[sizeof sysex - 1] = 0xf7;
            sx.data.bytes = sysex; sx.data.size = sizeof sysex; ev.ev.push_back (sx);
            sx.data.bytes = sysex; sx.data.size = 0; ev.ev.push_back (sx);
            sx.data.bytes = nullptr; sx.data.size = 0; ev.ev.push_back (sx);
            Event pp {}; pp.type = Event::kPolyPressureEvent; pp.polyPressure.channel = 99; pp.polyPressure.pitch = 300; pp.polyPressure.pressure = 7.0f; ev.ev.push_back (pp);
            Event ne {}; ne.type = Event::kNoteExpressionValueEvent; ne.noteExpressionValue.noteId = 12345; ne.noteExpressionValue.typeId = 99; ne.noteExpressionValue.value = 1e30; ev.ev.push_back (ne);
            for (int i = 0; i < 4000; ++i) ev.note (i % 2 == 0, i % 3, 36 + i % 61, i % 256);   // a dense block
            Changes c;
            for (auto& [id, title] : q.params()) c.q.emplace_back (id, (id % 3) == 0 ? std::nan ("") : (id % 3) == 1 ? -5.0 : 7.0);
            c.q.emplace_back (0xffffffffu, 0.5); c.q.emplace_back (0x6d636dffu, 0.5);
            proc (q, { 2, 2, 2 }, false, 256, &ev, &c);
            for (int i = 0; i < 20; ++i) proc (q, { 2, 2, 2 }, false, 256, nullptr, nullptr);
            Changes reset = fullRegistration (q, 0.0); proc (q, { 2, 2, 2 }, false, 256, nullptr, &reset);
        }
        // 5. states: empty, garbage, truncated and damaged real ones
        {
            say ("states");
            Stream real; q.comp->getState (&real);
            auto load = [&] (const std::vector<char>& d)
            {
                Stream s; s.d = d; q.comp->setState (&s);
                if (q.ctrl) { s.pos = 0; q.ctrl->setComponentState (&s); }
                proc (q, { 2, 2, 2 }, false, 128, nullptr, nullptr);
            };
            load ({});
            unsigned seed = 3; auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
            for (int i = 0; i < 300; ++i) { std::vector<char> d (rnd() % 5000); for (auto& b : d) b = (char) rnd(); load (d); }
            for (size_t n = 0; n < real.d.size(); n += std::max<size_t> (1, real.d.size() / 200)) load (std::vector<char> (real.d.begin(), real.d.begin() + (long) n));
            for (int i = 0; i < 300; ++i) { auto d = real.d; for (int k = 0; k < 8; ++k) d[rnd() % d.size()] = (char) rnd(); load (d); }
            #define S(x) std::string (x, sizeof (x) - 1)
            const std::string odd[] = { S ("VC2!"), S ("VC2!\xff\xff\xff\x7f"), S ("VC2!\x10\x00\x00\x00<LowreyState"), S ("<LowreyState>"),
                                        S ("<LowreyState><MidiMap><Map key=\"999999\" param=\"x\"/><Map key=\"-5\" param=\"sw_trombone16\"/></MidiMap></LowreyState>"),
                                        S ("<LowreyState Preamp=\"999\" Power=\"-3\" Program=\"100000\" CurrentPreset=\"-1\"/>"),
                                        S ("<LowreyState><PARAM id=\"master\" value=\"nan\"/><PARAM id=\"tune\" value=\"1e308\"/><PARAM id=\"leslie_ext\" value=\"-7\"/></LowreyState>") };
            #undef S
            for (auto& s : odd) load (std::vector<char> (s.begin(), s.end()));
            std::string deep; for (int i = 0; i < 20000; ++i) deep += "<a>"; load (std::vector<char> (deep.begin(), deep.end()));
            load (real.d);
        }
        // 6. activation toggled with new rates while notes are held, as a DAW changing its audio device
        {
            say ("re-activation with new sample rates while playing");
            Events on; chord (on, true);
            proc (q, { 2, 2, 2 }, false, 256, &on, nullptr);
            const double rates[] = { 44100.0, 96000.0, 22050.0, 192000.0, 48000.0 };
            for (int i = 0; i < 40; ++i)
            {
                unsetup (q);
                setup (q, rates[i % 5], (int32) (32 << (i % 8)));
                auto c = lineChange (q, (i % 3) * 0.5);
                proc (q, { 2, 2, 2 }, false, 32 << (i % 8), nullptr, &c);
            }
        }
        unsetup (q); q.close();
        printf ("hostfuzz cases %d failures %d\n", cases, bad);
        return bad == 0 ? 0 : 2;
    }
    if (mode == "render" && argc > 3) gBuses = std::max (1, std::min (4, atoi (argv[3])));
    Plug p;
    auto t0 = Clock::now();
    if (! p.open (argv[1])) return 2;
    auto t1 = Clock::now();
    p.activate();
    auto t2 = Clock::now();

#ifdef _WIN32
    if (mode == "editor")
    {
        // As a DAW does: hold a chord, and open and close the plugin window again and again,
        // drawing for a while each time (the crash reported in FL Studio: close, reopen, notes held)
        const int n = argc > 3 ? atoi (argv[3]) : 10;
        WNDCLASSA wc {}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA (nullptr); wc.lpszClassName = "Vst3HostWnd";
        RegisterClassA (&wc);
        auto full = fullRegistration (p, 1.0);
        Events on; chord (on, true);
        p.block (&on, &full);
        for (int i = 0; i < n; ++i)
        {
            HWND wnd = CreateWindowA ("Vst3HostWnd", "host", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 1400, 1000, nullptr, nullptr, wc.hInstance, nullptr);
            auto a = Clock::now();
            IPlugView* view = p.ctrl ? p.ctrl->createView ("editor") : nullptr;
            if (! view) { printf ("no editor view\n"); return 4; }
            ViewRect r {}; view->getSize (&r);
            if (view->attached (wnd, kPlatformTypeHWND) != kResultOk) { printf ("attached failed\n"); return 5; }
            const double openMs = ms (a, Clock::now());
            // pump window messages and play for ~1.5 s
            auto t0 = Clock::now(); int blocks = 0;
            while (ms (t0, Clock::now()) < 1500.0)
            {
                MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); }
                p.block(); ++blocks;
                Sleep (2);
            }
            a = Clock::now();
            view->removed();
            view->release();
            DestroyWindow (wnd);
            MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); }
            printf ("editor %d: size %dx%d open_ms %.1f close_ms %.1f blocks %d rss_mb %.1f\n", i, r.right - r.left, r.bottom - r.top, openMs, ms (a, Clock::now()), blocks, rssMB());
            fflush (stdout);
        }
        p.close();
        printf ("editor_cycles_ok %d\n", n);
        return 0;
    }
    if (mode == "screenpos")
    {
        // A DAW's plugin window is moved by dragging the DAW's own window, which never moves the
        // plugin's child window inside it. The plugin (SSO25_TEST_SCREENPOS) prints where YUP thinks
        // it is on screen; menus are hit-tested with that, so it must follow the move.
        WNDCLASSA wc {}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA (nullptr); wc.lpszClassName = "Vst3HostMove";
        RegisterClassA (&wc);
        HWND wnd = CreateWindowA ("Vst3HostMove", "host", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 30, 1300, 900, nullptr, nullptr, wc.hInstance, nullptr);
        IPlugView* view = p.ctrl ? p.ctrl->createView ("editor") : nullptr;
        if (! view) { printf ("no editor view\n"); return 4; }
        if (view->attached (wnd, kPlatformTypeHWND) != kResultOk) { printf ("attached failed\n"); return 5; }
        auto run = [&] (double msTotal)
        {
            auto t0 = Clock::now();
            while (ms (t0, Clock::now()) < msTotal)
            {
                MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); }
                p.block();
                Sleep (2);
            }
        };
        auto report = [&] (const char* when)
        {
            HWND child = GetWindow (wnd, GW_CHILD);
            POINT o { 0, 0 }; if (child) ClientToScreen (child, &o);
            SetCursorPos (o.x + 50, o.y + 60);
            printf ("%s: plugin window really at %ld,%ld, mouse put at %ld,%ld\n", when, o.x, o.y, o.x + 50, o.y + 60);
            fflush (stdout);
            run (1200.0);
        };
        run (800.0);
        report ("before moving");
        SetWindowPos (wnd, nullptr, 420, 260, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        run (300.0);
        report ("after moving the host window");
        view->removed(); view->release(); DestroyWindow (wnd);
        p.close();
        return 0;
    }
    if (mode == "resize")
    {
        // The plugin changes its own size, as its Size menu does (SSO25_TEST_SCALE): a host frame
        // follows resizeView like most DAWs, or (NO_ONSIZE) never calls onSize back.
        const bool callOnSize = getenv ("NO_ONSIZE") == nullptr;
        WNDCLASSA wc {}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA (nullptr); wc.lpszClassName = "Vst3HostResize";
        RegisterClassA (&wc);
        const DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
        IPlugView* view = p.ctrl ? p.ctrl->createView ("editor") : nullptr;
        if (! view) { printf ("no editor view\n"); return 4; }
        ViewRect r {}; view->getSize (&r);
        RECT wr { 0, 0, r.getWidth(), r.getHeight() }; AdjustWindowRect (&wr, style, FALSE);
        HWND wnd = CreateWindowA ("Vst3HostResize", "host", style, 0, 0, wr.right - wr.left, wr.bottom - wr.top, nullptr, nullptr, wc.hInstance, nullptr);
        struct Frame : IPlugFrame
        {
            HWND wnd; DWORD style; bool callOnSize; int calls = 0;
            tresult PLUGIN_API resizeView (IPlugView* v, ViewRect* nr) override
            {
                ++calls;
                printf ("  resizeView %dx%d\n", nr->getWidth(), nr->getHeight()); fflush (stdout);
                RECT w { 0, 0, nr->getWidth(), nr->getHeight() }; AdjustWindowRect (&w, style, FALSE);
                SetWindowPos (wnd, nullptr, 0, 0, w.right - w.left, w.bottom - w.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                if (callOnSize) v->onSize (nr);
                return kResultOk;
            }
            tresult PLUGIN_API queryInterface (const TUID iid, void** o) override
            {
                if (FUnknownPrivate::iidEqual (iid, IPlugFrame::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *o = this; return kResultOk; }
                *o = nullptr; return kNoInterface;
            }
            NOREF
        } frame;
        frame.wnd = wnd; frame.style = style; frame.callOnSize = callOnSize;
        view->setFrame (&frame);
        printf ("getSize %dx%d onSize_from_host %d\n", r.getWidth(), r.getHeight(), (int) callOnSize);
        if (view->attached (wnd, kPlatformTypeHWND) != kResultOk) { printf ("attached failed\n"); return 5; }
        auto report = [&] (const char* when)
        {
            ViewRect v {}; view->getSize (&v);
            RECT host {}; GetClientRect (wnd, &host);
            HWND child = GetWindow (wnd, GW_CHILD);
            RECT c {}; if (child) { GetWindowRect (child, &c); MapWindowPoints (nullptr, wnd, (POINT*) &c, 2); }
            printf ("%s: view %dx%d, host area %ldx%ld, plugin window %ld,%ld %ldx%ld, resizeView calls %d\n", when, v.getWidth(), v.getHeight(),
                    host.right, host.bottom, c.left, c.top, c.right - c.left, c.bottom - c.top, frame.calls);
            fflush (stdout);
        };
        auto t0 = Clock::now(); bool before = false;
        while (ms (t0, Clock::now()) < 3500.0)
        {
            MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); }
            p.block();
            if (! before && ms (t0, Clock::now()) > 600.0) { report ("before"); before = true; }
            Sleep (2);
        }
        report ("after");
        view->removed(); view->release(); DestroyWindow (wnd);
        p.close();
        return 0;
    }
#endif
    if (mode == "buses")
    {
        // the audio outputs the plugin declares (Line mode: main = Swell, second = Great, third = pedal)
        const int n = p.comp->getBusCount (kAudio, kOutput);
        printf ("audio outputs %d\n", n);
        for (int i = 0; i < n; ++i)
        {
            BusInfo bi {}; p.comp->getBusInfo (kAudio, kOutput, i, bi);
            std::string name; for (int k = 0; k < 128 && bi.name[k]; ++k) name += (char) bi.name[k];
            printf ("  %d %s channels %d %s%s\n", i, name.c_str(), bi.channelCount, bi.busType == kMain ? "main" : "aux",
                    (bi.flags & BusInfo::kDefaultActive) ? " default-active" : "");
        }
        p.close();
        return n >= 1 ? 0 : 1;
    }
    if (mode == "render" && argc > 4)
    {
        // render <buses 1|2|3|4> <out.raw> [Title=normalized ...]: a fixed phrase on all three divisions
        // (6 s), every bus's two channels interleaved as raw float32 at 48 kHz; State=<file> loads a
        // saved state first. Used to check that a change leaves the sound bit for bit as it was,
        // and for the Line mode demos.
        Changes set;
        for (int i = 5; i < argc; ++i)
        {
            const std::string a = argv[i];
            if (a.rfind ("State=", 0) == 0)
            {
                // State=<file>: a saved state (savestate) loaded first, as a DAW opens a project
                Stream st; FILE* sf = fopen (a.c_str() + 6, "rb"); if (! sf) return 7;
                char b[4096]; size_t n; while ((n = fread (b, 1, sizeof b, sf)) > 0) st.d.insert (st.d.end(), b, b + n); fclose (sf);
                p.comp->setState (&st); st.pos = 0; if (p.ctrl) p.ctrl->setComponentState (&st);
                p.block();
                continue;
            }
            const auto eq = a.rfind ('=');
            if (eq == std::string::npos) continue;
            bool found = false;
            for (auto& [id, title] : p.params())
                if (title == a.substr (0, eq)) { set.q.emplace_back (id, atof (a.c_str() + eq + 1)); found = true; }
            if (! found) { printf ("no parameter %s\n", a.substr (0, eq).c_str()); return 4; }
        }
        p.block (nullptr, &set);
        FILE* f = fopen (argv[4], "wb");
        if (! f) return 5;
        const int blocks = (int) (6.0 * SR / BS);
        std::vector<float> frame;
        double processMs = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            Events ev;
            const int sec = b * BS / (int) SR, prev = (b - 1) * BS / (int) SR;
            if (b == 0 || sec != prev)
            {
                // a chord on each manual and a pedal note per second, then all released at 4 s
                static const int sw[4][3] = { { 72, 76, 79 }, { 74, 77, 81 }, { 71, 74, 79 }, { 72, 76, 84 } };
                static const int gr[4][3] = { { 48, 52, 55 }, { 50, 53, 57 }, { 47, 50, 55 }, { 48, 52, 55 } };
                static const int pd[4] = { 36, 38, 43, 36 };
                if (b > 0 && sec - 1 < 4) { for (int k : sw[sec - 1]) ev.note (false, 0, k); for (int k : gr[sec - 1]) ev.note (false, 1, k); ev.note (false, 2, pd[sec - 1]); }
                if (sec < 4) { for (int k : sw[sec]) ev.note (true, 0, k); for (int k : gr[sec]) ev.note (true, 1, k); ev.note (true, 2, pd[sec]); }
            }
            const auto t = Clock::now();
            p.block (&ev);
            processMs += ms (t, Clock::now());
            frame.clear();
            for (int i = 0; i < BS; ++i)
            {
                frame.push_back (p.L[(size_t) i]); frame.push_back (p.R[(size_t) i]);
                if (gBuses > 1) { frame.push_back (p.L2[(size_t) i]); frame.push_back (p.R2[(size_t) i]); }
                if (gBuses > 2) { frame.push_back (p.L3[(size_t) i]); frame.push_back (p.R3[(size_t) i]); }
                if (gBuses > 3) { frame.push_back (p.L4[(size_t) i]); frame.push_back (p.R4[(size_t) i]); }
            }
            fwrite (frame.data(), sizeof (float), frame.size(), f);
        }
        fclose (f);
        printf ("process_ms %.1f for %.1f s of audio (%.2f%% of real time)\n", processMs, blocks * BS / SR, processMs / (blocks * BS / SR * 10.0));
        p.close();
        return 0;
    }
    if (mode == "hostbuses")
    {
        // Buses as hosts really hand them over (Ableton Live among them): the extra
        // outputs switched off, then given without buffers, with zero channels, with null channel
        // pointers, or left out; a parameter flush with no audio. Each in normal and Line mode,
        // playing and bypassed. A crash here is a crash in the DAW.
        p.comp->activateBus (kAudio, kOutput, 1, false);
        p.comp->activateBus (kAudio, kOutput, 2, false);
        p.comp->activateBus (kAudio, kOutput, 3, false);
        ParamID lineId = 0, bypassId = 0;
        for (auto& [id, title] : p.params())
        {
            if (title.find ("Leslie (Internal") != std::string::npos) lineId = id;
            if (title == "Bypass") bypassId = id;
        }
        Events on; chord (on, true);
        auto full = fullRegistration (p, 1.0);
        p.block (&on, &full);
        float* chans[2] = { p.L.data(), p.R.data() };
        float* nulls[2] = { nullptr, nullptr };
        const char* names[] = { "no buffers", "zero channels", "null channel pointers", "main bus only", "flush (no audio)", "switched off, with buffers" };
        float* aux2[2] = { p.L2.data(), p.R2.data() };
        float* aux3[2] = { p.L3.data(), p.R3.data() };
        float* aux4[2] = { p.L4.data(), p.R4.data() };
        int bad = 0;
        for (int line = 0; line < 2; ++line)
            for (int bypass = 0; bypass < 2; ++bypass)
                for (int v = 0; v < 6; ++v)
                {
                    Changes c;
                    if (lineId) c.q.emplace_back (lineId, line ? 1.0 : 0.0);
                    if (bypassId) c.q.emplace_back (bypassId, bypass ? 1.0 : 0.0);
                    AudioBusBuffers out[4] {};
                    out[0].numChannels = 2; out[0].channelBuffers32 = chans;
                    for (int b = 1; b < 4; ++b)
                    {
                        out[b].numChannels = v == 1 ? 0 : 2;
                        out[b].channelBuffers32 = v == 2 ? nulls : v == 5 ? (b == 1 ? aux2 : b == 2 ? aux3 : aux4) : nullptr;
                    }
                    if (v == 5) for (auto* x : { &p.L2, &p.R2, &p.L3, &p.R3, &p.L4, &p.R4 }) std::fill (x->begin(), x->end(), 0.25f);
                    ProcessData d {};
                    d.processMode = kRealtime; d.symbolicSampleSize = kSample32;
                    d.numSamples = v == 4 ? 0 : BS;
                    d.numOutputs = v == 4 ? 0 : v == 3 ? 1 : 4;
                    d.outputs = v == 4 ? nullptr : out;
                    Events none;
                    d.inputEvents = &none; d.inputParameterChanges = &c;
                    for (int i = 0; i < 4; ++i)
                        if (p.proc->process (d) != kResultOk) { printf ("process failed: %s\n", names[v]); ++bad; break; }
                    float pk = 0; bool finite = true;
                    for (int i = 0; i < BS; ++i) { pk = std::max (pk, std::fabs (p.L[(size_t) i])); finite = finite && std::isfinite (p.L[(size_t) i]); }
                    if (! finite) ++bad;
                    if (v == 5)
                    {
                        // a switched-off output is not played on, and what the host left in it is cleared
                        float aux = 0; for (auto* x : { &p.L2, &p.R2, &p.L3, &p.R3, &p.L4, &p.R4 }) for (float s : *x) aux = std::max (aux, std::fabs (s));
                        if (aux != 0.0f) { printf ("FAIL: switched-off outputs hold %.3f\n", aux); ++bad; }
                        if (! bypass && pk == 0.0f) { printf ("FAIL: main output silent\n"); ++bad; }
                    }
                    printf ("%s, %s, %s: ok, peak %.3f\n", line ? "Line" : "normal", bypass ? "bypassed" : "playing", names[v], pk);
                }
        p.close();
        printf ("hostbuses_failures %d\n", bad);
        return bad == 0 ? 0 : 2;
    }
    if (mode == "params")
    {
        auto ps = p.params();
        printf ("separate controller %d, %zu params\n", (int) p.separateCtrl, ps.size());
        for (size_t i = 0; i < ps.size(); ++i) printf ("  %u %s\n", ps[i].first, ps[i].second.c_str());
        p.close();
        return 0;
    }
    if (mode == "load")
    {
        p.block();
        auto t3 = Clock::now();
        const double rss = rssMB();
        p.close();
        auto t4 = Clock::now();
        printf ("load_ms %.2f activate_ms %.2f first_block_ms %.3f close_ms %.2f rss_mb %.1f nparams %zu\n", ms (t0, t1), ms (t1, t2), ms (t2, t3), ms (t3, t4), rss, (size_t) 0);
        return 0;
    }
    if (mode == "play")
    {
        // full registration, 9 notes on all three divisions, 20 s; CPU per block and the onset latency
        auto full = fullRegistration (p, 1.0);
        p.block (nullptr, &full);
        for (int i = 0; i < 400; ++i) p.block();   // let things settle
        Events on; chord (on, true);
        std::vector<double> times;
        int onsetBlock = -1, onsetSample = -1;
        const int blocks = (int) (20.0 * SR / BS);
        for (int b = 0; b < blocks; ++b)
        {
            auto a = Clock::now();
            p.block (b == 0 ? &on : nullptr);
            times.push_back (ms (a, Clock::now()));
            if (onsetBlock < 0) for (int i = 0; i < BS; ++i) if (std::fabs (p.L[(size_t) i]) > 1.0e-3f) { onsetBlock = b; onsetSample = i; break; }
        }
        std::sort (times.begin(), times.end());
        double sum = 0; for (double t : times) sum += t;
        const double budget = BS / SR * 1000.0;
        printf ("cpu_pct %.2f block_ms_median %.4f block_ms_p99 %.4f block_ms_max %.4f budget_ms %.3f onset_samples %d full_tabs %zu\n",
                100.0 * sum / (blocks * budget), times[times.size() / 2], times[(size_t) (times.size() * 0.99)], times.back(), budget,
                onsetBlock < 0 ? -1 : onsetBlock * BS + onsetSample, full.q.size());
        p.close();
        return 0;
    }
    if (mode == "change")
    {
        // a held chord; the registration jumps between no tabs and all tabs. For each jump: how long the
        // block carrying it takes, and how many samples until the level is halfway to its new value
        Events on; chord (on, true);
        p.block (&on);
        for (int i = 0; i < 200; ++i) p.block();
        auto full = fullRegistration (p, 1.0), none = fullRegistration (p, 0.0);
        std::vector<double> times; std::vector<int> upLat, downLat;
        const int W = 32, after = 120;   // envelope window, blocks recorded after the change (~0.64 s)
        for (int r = 0; r < 40; ++r)
        {
            const bool up = r % 2 == 0;
            auto& c = up ? full : none;
            std::vector<float> env;
            auto pushEnv = [&] { for (int i = 0; i < BS; i += W) { float m = 0; for (int k = 0; k < W; ++k) m = std::max (m, std::fabs (p.L[(size_t) (i + k)])); env.push_back (m); } };
            p.block(); pushEnv(); const float before = env.back();
            env.clear();
            auto a = Clock::now();
            p.block (nullptr, &c);
            times.push_back (ms (a, Clock::now()));
            pushEnv();
            for (int i = 1; i < after; ++i) { p.block(); pushEnv(); }
            float fin = 0; for (size_t i = env.size() - env.size() / 5; i < env.size(); ++i) fin = std::max (fin, env[i]);
            const float half = 0.5f * (before + fin);
            int lat = -1;
            for (size_t i = 0; i < env.size(); ++i) if (up ? env[i] >= half : env[i] <= half) { lat = (int) (i * W); break; }
            (up ? upLat : downLat).push_back (lat);
            if (r < 2) printf ("  %s: before %.3f after %.3f\n", up ? "on" : "off", before, fin);
        }
        std::sort (times.begin(), times.end()); std::sort (upLat.begin(), upLat.end()); std::sort (downLat.begin(), downLat.end());
        printf ("change_block_ms_median %.4f change_block_ms_max %.4f on_halfway_ms %.2f off_halfway_ms %.2f tabs %zu\n", times[times.size() / 2], times.back(),
                upLat[upLat.size() / 2] / SR * 1000.0, downLat[downLat.size() / 2] / SR * 1000.0, full.q.size());
        p.close();
        return 0;
    }
    if (mode == "classes")
    {
        // the class IDs a DAW stores in its projects
        for (int i = 0; i < p.f->countClasses(); ++i)
        {
            PClassInfo ci; p.f->getClassInfo (i, &ci);
            printf ("%s ", ci.category);
            for (int k = 0; k < 16; ++k) printf ("%02X", (unsigned char) ci.cid[k]);
            printf (" %s\n", ci.name);
        }
        p.close();
        return 0;
    }
    if (mode == "savestate" && argc > 3)
    {
        // a recognisable registration (every third parameter up, the others at a mid value), saved as a DAW would
        Changes c; int i = 0;
        for (auto& [id, title] : p.params())
            if (title.find ("MIDI CC") == std::string::npos && title != "Bypass" && title != "Program")
                c.q.emplace_back (id, i++ % 3 == 0 ? 1.0 : 0.37);
        p.block (nullptr, &c);
        Stream st; p.comp->getState (&st);
        FILE* f = fopen (argv[3], "wb"); if (! f) return 7;
        fwrite (st.d.data(), 1, st.d.size(), f); fclose (f);
        printf ("saved %zu bytes\n", st.d.size());
        // what it held, in loadstate's format: loading it back must give the same (tests/states/compare.py)
        for (auto& [id, title] : p.params())
            if (title.find ("MIDI CC") == std::string::npos && title != "Bypass" && title != "Program")
                printf ("%u %.3f %s\n", id, p.ctrl->getParamNormalized (id), title.c_str());
        p.close();
        return 0;
    }
    if (mode == "loadstate" && argc > 3)
    {
        // a state saved by savestate (maybe by another build), loaded as a DAW opens a project
        Stream st; FILE* f = fopen (argv[3], "rb"); if (! f) return 7;
        char b[4096]; size_t n; while ((n = fread (b, 1, sizeof b, f)) > 0) st.d.insert (st.d.end(), b, b + n); fclose (f);
        const auto r1 = p.comp->setState (&st);
        st.pos = 0; const auto r2 = p.ctrl ? p.ctrl->setComponentState (&st) : kResultFalse;
        p.block();
        printf ("setState %d setComponentState %d\n", (int) r1, (int) r2);
        if (argc > 4)
        {
            Stream again; p.comp->getState (&again);
            FILE* o = fopen (argv[4], "wb"); if (! o) return 7;
            fwrite (again.d.data(), 1, again.d.size(), o); fclose (o);
        }
        for (auto& [id, title] : p.params())
            if (title.find ("MIDI CC") == std::string::npos && title != "Bypass" && title != "Program")
                printf ("%u %.3f %s\n", id, p.ctrl->getParamNormalized (id), title.c_str());
        p.close();
        return 0;
    }
    if (mode == "state")
    {
        // host preset recall: getState/setState of the component, timed
        auto full = fullRegistration (p, 1.0);
        p.block (nullptr, &full);
        Stream sFull; p.comp->getState (&sFull);
        auto none = fullRegistration (p, 0.0);
        p.block (nullptr, &none);
        Stream sNone; p.comp->getState (&sNone);
        std::vector<double> setT, getT;
        for (int r = 0; r < 200; ++r)
        {
            Stream& s = r % 2 ? sNone : sFull; s.pos = 0;
            auto a = Clock::now();
            p.comp->setState (&s);
            if (p.ctrl && p.separateCtrl) { s.pos = 0; p.ctrl->setComponentState (&s); }
            setT.push_back (ms (a, Clock::now()));
            p.block();
            Stream g; a = Clock::now(); p.comp->getState (&g); getT.push_back (ms (a, Clock::now()));
        }
        std::sort (setT.begin(), setT.end()); std::sort (getT.begin(), getT.end());
        printf ("setstate_ms_median %.3f setstate_ms_max %.3f getstate_ms_median %.3f state_bytes %zu\n", setT[setT.size() / 2], setT.back(), getT[getT.size() / 2], sFull.d.size());
        p.close();
        return 0;
    }
    if (mode == "midi")
    {
        // What a musician does with MIDI while playing, through the VST3 interfaces a DAW uses.
        // VST3 hosts send MIDI controllers only as changes of the parameter IMidiMapping names.
        int fails = 0;
        auto check = [&fails] (bool ok, const char* what, double a = 0, double b = 0)
        { printf ("%s %s (%.4g, %.4g)\n", ok ? "ok:  " : "FAIL:", what, a, b); if (! ok) ++fails; };
        auto ids = p.params();
        auto idOf = [&ids] (const std::string& title) { for (auto& [id, t] : ids) if (t == title) return (int64) id; return (int64) -1; };
        IMidiMapping* mm = nullptr;
        if (p.ctrl) p.ctrl->queryInterface (IMidiMapping::iid, (void**) &mm);
        auto ccParam = [mm] (int channel, int cc) -> int64
        { ParamID id = 0; return mm != nullptr && mm->getMidiControllerAssignment (0, (int16) channel, (CtrlNumber) cc, id) == kResultTrue ? (int64) id : -1; };
        auto sendCc = [&] (int channel, int cc, int value)
        {
            const int64 id = ccParam (channel, cc);
            Changes c; if (id >= 0) c.q.emplace_back ((ParamID) id, value / 127.0);
            return p.block (nullptr, &c);
        };
        auto rmsOver = [&p] (int blocks)
        { double e = 0; for (int b = 0; b < blocks; ++b) { p.block(); for (float v : p.L) e += (double) v * v; } return std::sqrt (e / (blocks * BS)); };

        check (ccParam (0, 11) >= 0 && ccParam (0, 64) >= 0 && ccParam (15, 123) >= 0, "IMidiMapping maps CC 11, CC 64 and CC 123 (all notes off)");

        // expression pedal (CC 11) on a held chord (Init registration)
        Events on; chord (on, true); Events off; chord (off, false);
        p.block (&on);
        const double loud = rmsOver (100);
        sendCc (0, 11, 0);
        const double soft = rmsOver (100);
        check (soft < loud * 0.3, "CC 11 = 0 turns the organ down (rms before, after)", loud, soft);
        sendCc (0, 11, 127);

        // processing stopped and started by the DAW with the keys still down: no note off will come for them
        {
            const double held = rmsOver (40);
            p.proc->setProcessing (false); p.proc->setProcessing (true);
            rmsOver (1500); const double left = rmsOver (20);
            p.block (&on); const double again = rmsOver (40);
            check (held > 1e-3 && left < 1e-4 && again > 1e-3, "keys held when the DAW stops the plugin are let go", held, left);
        }

        // learned controllers on channel 1: CC 20 switches Swell Trombone 16', CC 21 moves the synthesizer's
        // CUTOFF, one of the last controls in the list (the DAW was never told about those after the 128th)
        {
            const char* xml = "<LowreyState><MidiMap><Map key=\"20\" param=\"sw_trombone16\" toggle=\"0\"/><Map key=\"21\" param=\"synth_cutoff\" toggle=\"0\"/></MidiMap></LowreyState>";
            Stream st; st.d.assign (xml, xml + strlen (xml));
            p.comp->setState (&st);
            if (p.ctrl) { st.pos = 0; p.ctrl->setComponentState (&st); }
            for (auto [cc, title] : { std::pair { 20, "Swell Trombone 16'" }, std::pair { 21, "Synth Cutoff" } })
            {
                const int64 id = idOf (title);
                auto valueNow = [&] { return id >= 0 && p.ctrl ? p.ctrl->getParamNormalized ((ParamID) id) : -1.0; };
                printf ("%s:\n", title);
                Changes down; if (id >= 0) down.q.emplace_back ((ParamID) id, 0.0);
                p.block (nullptr, &down);
                const double before = valueNow();
                sendCc (0, cc, 127);
                const double after = valueNow();
                check (before >= 0 && before < 0.5 && after > 0.5, "a MIDI-learned CC moves its control (value before, after)", before, after);
                // the DAW must hear of it (its display, automation recording): the plugin tells it from its message thread
                handler.edits.clear();
                for (int i = 0; i < 40; ++i) { pumpMessages(); p.block(); std::this_thread::sleep_for (std::chrono::milliseconds (10)); }
                const auto told = std::count (handler.edits.begin(), handler.edits.end(), (ParamID) id);
                check (told > 0, "the DAW is told about a MIDI-learned change (performEdit calls)", (double) told);
            }
        }

        // a learned drawbar goes over nine places: pushed in, its tab is off; the others put it on, at a level (3 dB a step)
        {
            const char* xml = "<LowreyState><MidiMap><Map key=\"22\" param=\"bar_223\" toggle=\"0\"/></MidiMap></LowreyState>";
            Stream st; st.d.assign (xml, xml + strlen (xml));
            p.comp->setState (&st);
            if (p.ctrl) { st.pos = 0; p.ctrl->setComponentState (&st); }
            const int64 bar = idOf ("Swell Drawbar 2 2/3'"), tab = idOf ("Swell Nazard 2 2/3'");
            auto valueNow = [&] (int64 id) { return id >= 0 && p.ctrl ? p.ctrl->getParamNormalized ((ParamID) id) : -1.0; };
            bool places = true;
            for (int place = 0; place <= 8; ++place)
            {
                sendCc (0, 22, (int) std::lround (place * 127.0 / 8.0));
                if ((valueNow (tab) > 0.5) != (place > 0)) places = false;
                if (place > 0 && std::fabs (valueNow (bar) - (place - 1) / 7.0) > 0.01) places = false;
            }
            check (places, "a MIDI-learned drawbar takes its nine places (level, tab)", valueNow (bar), valueNow (tab));
        }

        // the drawbars' levels count only while the project has its flutes on drawbars: as a tab the same flute sounds full
        {
            double level[3] {};
            for (int i = 0; i < 3; ++i)   // full, bar at 1 that counts, bar at 1 with the flutes as tabs
            {
                char xml[300];
                snprintf (xml, sizeof xml, "<LowreyState bars=\"%d\"><PARAM id=\"sw_flute4\" value=\"1\"/><PARAM id=\"bar_4\" value=\"%d\"/></LowreyState>", i == 2 ? 0 : 1, i == 0 ? 7 : 0);
                Stream st; st.d.assign (xml, xml + strlen (xml));
                p.comp->setState (&st);
                if (p.ctrl) { st.pos = 0; p.ctrl->setComponentState (&st); }
                rmsOver (190);
                p.block (&on); rmsOver (40);
                level[i] = rmsOver (60);
                sendCc (0, 123, 0); sendCc (1, 123, 0);
            }
            check (level[1] < level[0] * 0.2, "a drawbar at 1 is softer than at 8 (rms)", level[0], level[1]);
            check (level[2] > level[0] * 0.9, "with the flutes as tabs the drawbar's level does not count (rms)", level[0], level[2]);
        }

        // the Flutes rocker of STEREO puts them at the left, and rests while the MX-1's electronic Leslie turns them on both sides
        for (int rotor = 0; rotor < 2; ++rotor)
        {
            char xml[500];
            snprintf (xml, sizeof xml, "<LowreyState><PARAM id=\"sw_flute8\" value=\"1\"/><PARAM id=\"ensemble\" value=\"1\"/><PARAM id=\"ens_tibia\" value=\"1\"/>"
                      "<PARAM id=\"leslie_ext\" value=\"1\"/><PARAM id=\"pan_tibia\" value=\"0\"/><PARAM id=\"mx1_trem\" value=\"%d\"/></LowreyState>", rotor);
            Stream st; st.d.assign (xml, xml + strlen (xml));
            p.comp->setState (&st);
            if (p.ctrl) { st.pos = 0; p.ctrl->setComponentState (&st); }
            rmsOver (190);
            Events one; one.note (true, 0, 72);
            p.block (&one); rmsOver (60);
            double left = 0.0, right = 0.0;
            for (int b = 0; b < 190; ++b) { p.block(); for (float v : p.L) left += (double) v * v; for (float v : p.R) right += (double) v * v; }
            left = std::sqrt (left / (190 * BS)); right = std::sqrt (right / (190 * BS));
            if (rotor == 0) check (left > 1.0e-3 && right < left * 0.05, "Flutes at Left: only on the left (rms left, right)", left, right);
            else check (right > left * 0.8 && right < left * 1.25, "Flutes at Left with the MX-1's electronic Leslie: on both sides (rms left, right)", left, right);
            sendCc (0, 123, 0);
        }

        // panic: CC 123 releases held notes
        {
            p.block (&on);
            rmsOver (40);
            sendCc (0, 123, 0); sendCc (1, 123, 0);   // each channel ends its own notes
            const double rest = rmsOver (190);   // about 1 s (the default sustain is short)
            float peak = 0; for (int b = 0; b < 20; ++b) peak = std::max (peak, p.block());
            check (peak < 1.0e-3f, "CC 123 (all notes off) silences held notes (peak after 1 s)", peak, rest);
        }

        // bypass with notes held: the output must be silent, and a note released while bypassed must not stick
        {
            const int64 bypass = idOf ("Bypass");
            check (bypass == 107 && idOf ("Program") == 108, "Bypass and Program keep the numbers projects hold (107, 108)", (double) bypass, (double) idOf ("Program"));
            const auto list = p.params(); // Ardour's projects hold a control's place in the list instead
            const auto placeOf = [&] (const char* t) { for (size_t i = 0; i < list.size(); ++i) if (list[i].second == t) return (double) i; return -1.0; };
            check (placeOf ("Program") == 107 && placeOf ("Bypass") == 108, "... and their places in the list (107, 108)", placeOf ("Program"), placeOf ("Bypass"));
            p.block (&on); rmsOver (40);
            Changes byOn; if (bypass >= 0) byOn.q.emplace_back ((ParamID) bypass, 1.0);
            std::fill (p.L.begin(), p.L.end(), 0.25f); std::fill (p.R.begin(), p.R.end(), 0.25f); // what the host's buffer held
            const float bypassedPeak = p.block (nullptr, &byOn);
            p.block (&off);                       // the keys are released while bypassed
            for (int b = 0; b < 10; ++b) p.block();
            Changes byOff; if (bypass >= 0) byOff.q.emplace_back ((ParamID) bypass, 0.0);
            p.block (nullptr, &byOff);
            float peak = 0; for (int b = 0; b < 200; ++b) peak = std::max (peak, p.block());
            check (bypass >= 0 && bypassedPeak == 0.0f, "bypassed, the instrument outputs silence (not the host's buffer)", bypassedPeak);
            check (peak < 1.0e-3f, "notes released while bypassed do not stick afterwards (peak)", peak);
        }
        p.close();
        printf ("midi_failures %d\n", fails);
        return fails == 0 ? 0 : 2;
    }
    if (mode == "quiet")
    {
        // The plugin tells the DAW of a change (performEdit) only when somebody other than the DAW made it. A DAW
        // that hears its own change, or a loaded project, back marks the project as changed and asks to save it.
        int bad = 0;
        auto named = [&] (ParamID id) { for (auto& [i, title] : p.params()) if (i == id) return title; return std::to_string (id); };
        auto listen = [&] (const char* what, const Events* on = nullptr)
        {
            for (int i = 0; i < 100; ++i) { pumpMessages(); p.block (i == 0 ? const_cast<Events*> (on) : nullptr); std::this_thread::sleep_for (std::chrono::milliseconds (10)); }
            std::lock_guard<std::mutex> l (handler.m);
            printf ("%s: %zu changes reported", handler.edits.empty() ? "ok:  " : "FAIL:", handler.edits.size());
            for (size_t i = 0; i < std::min<size_t> (4, handler.edits.size()); ++i) printf (" [%s]", named (handler.edits[i]).c_str());
            printf (", %zu restarts asked", handler.restarts.size());
            for (size_t i = 0; i < std::min<size_t> (4, handler.restarts.size()); ++i) printf (" %d", (int) handler.restarts[i]);
            printf ("; %s\n", what);
            bad += ! handler.edits.empty(); handler.edits.clear(); handler.restarts.clear();
        };
        Events on; chord (on, true);
        listen ("just opened"); listen ("playing", &on);
        Stream kept; p.comp->getState (&kept);
        auto full = fullRegistration (p, 1.0), some = fullRegistration (p, 0.4);
        p.block (nullptr, &full); listen ("the DAW's automation moved the tabs");
        if (p.ctrl) for (auto& [id, title] : p.params()) if (title.find ("MIDI CC") == std::string::npos && title != "Program") p.ctrl->setParamNormalized (id, 0.6);   // a chosen program does move the others
        p.block (nullptr, &some); listen ("the DAW set every control, as from its own list of them");
        kept.pos = 0; p.comp->setState (&kept); if (p.ctrl) { kept.pos = 0; p.ctrl->setComponentState (&kept); }
        listen ("a project was opened");
        p.close();
        return bad ? 2 : 0;
    }
    if (mode == "stress")
    {
        // rapid changes while playing: random tabs every block, notes on and off, 60 s of audio
        Events on; chord (on, true); Events off; chord (off, false);
        auto ids = p.params();
        // only the organ's own parameters (drop the hosts' MIDI CC mappings, bypass, program)
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i].second == "Power Amp Drive (dB)") { ids.resize (i + 1); break; }
        unsigned seed = 1;
        auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
        float peak = 0; int bad = 0;
        const int blocks = (int) (60.0 * SR / BS);
        auto a = Clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            Changes c;
            for (int k = 0; k < 4 && ! ids.empty(); ++k) { auto& [id, t] = ids[rnd() % ids.size()]; if (t.find ("Master") != std::string::npos || t.find ("Tun") != std::string::npos) continue; c.q.emplace_back (id, (double) (rnd() % 1000) / 999.0); }
            Events* e = (b % 50 == 0) ? &on : (b % 50 == 25) ? &off : nullptr;
            const float pk = p.block (e, &c);
            for (int i = 0; i < BS; ++i) if (! std::isfinite (p.L[(size_t) i])) ++bad;
            peak = std::max (peak, pk);
        }
        printf ("stress_cpu_pct %.2f nonfinite %d peak %.3f nparams %zu\n", 100.0 * ms (a, Clock::now()) / (blocks * BS / SR * 1000.0), bad, peak, ids.size());
        p.close();
        return 0;
    }
    if (mode == "stressall")
    {
        // Like stress, with every parameter of the organ (stress stops at the Drive, so the effects
        // added since 0.8.4 (Marimba Repeat, Symphonizers, Wow Wow, chorus, STEREO/pan rockers)
        // were never thrown about), rockers flipped back and forth in the same block, notes held
        // through it all, and the slowest block timed: a block that takes longer than its own
        // length is a dropout, one far longer a frozen DAW. [seconds] of audio, default 60.
        const double secs = argc > 3 ? std::max (1.0, atof (argv[3])) : 60.0;
        Events on; chord (on, true); Events off; chord (off, false);
        std::vector<std::pair<ParamID, std::string>> ids;
        for (auto& pr : p.params())
            if (pr.first < 0x6d636d00u && pr.second != "Bypass" && pr.second.find ("Program") == std::string::npos
                && pr.second.find ("Master") == std::string::npos && pr.second.find ("Tun") == std::string::npos)
                ids.push_back (pr);
        unsigned seed = 7;
        auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
        float peak = 0; int bad = 0; double worst = 0.0; int worstAt = -1;
        const int blocks = (int) (secs * SR / BS);
        const double rss0 = rssMB();
        auto a = Clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            Changes c;
            const int n = (b % 97 == 0) ? (int) ids.size() : 1 + (int) (rnd() % 8);   // now and then every parameter at once
            for (int k = 0; k < n && ! ids.empty(); ++k)
            {
                auto& [id, t] = b % 97 == 0 ? ids[(size_t) k] : ids[rnd() % ids.size()];
                const double v = (double) (rnd() % 3) * 0.5;   // 0, 0.5, 1: every step of a 3-way rocker
                c.q.emplace_back (id, rnd() % 4 == 0 ? (double) (rnd() % 1000) / 999.0 : v);
                if (rnd() % 8 == 0) c.q.emplace_back (id, 1.0 - v);   // and back again in the same block
            }
            Events* e = (b % 40 == 0) ? &on : (b % 40 == 30) ? &off : nullptr;
            const auto t0 = Clock::now();
            const float pk = p.block (e, &c);
            const double t = ms (t0, Clock::now());
            if (t > worst) { worst = t; worstAt = b; }
            for (int i = 0; i < BS; ++i) if (! std::isfinite (p.L[(size_t) i]) || ! std::isfinite (p.R[(size_t) i])) ++bad;
            peak = std::max (peak, pk);
        }
        const double blockMs = BS / SR * 1000.0;
        printf ("stressall_cpu_pct %.2f worst_block_ms %.2f (block %.2f ms, at %d) nonfinite %d peak %.3f nparams %zu memory %+.1f MB\n",
                100.0 * ms (a, Clock::now()) / (blocks * blockMs), worst, blockMs, worstAt, bad, peak, ids.size(), rssMB() - rss0);
        p.close();
        return bad == 0 ? 0 : 3;
    }
    return 1;
}
#endif
