// A zoo of generated CLAP hosts: SSO-25.clap driven from several threads at once, with many
// instances, the plugin window coming and going, host extensions present or missing, and the CLAP
// thread rules checked on every call the plugin makes back into the host. ClapHost hostfuzz covers
// rates, ports, events and bad states one call at a time; this covers calls that overlap.
//
//   ClapZoo <path of SSO-25.clap> list | all [secs] | <host> [secs]
//   ZOO_GUI_SCALE=2 (with SDL_VIDEO_X11_SCALING_FACTOR=2 on Linux): gui-resize hosts call set_scale with it
//
// A host prints "PASS <host>" or "FAIL <host>: why". Hosts marked "(invalid)" break the CLAP rules
// on purpose: a failure there is the host's fault, but tells how forgiving the plugin is.
#include <clap/clap.h>
#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
 static void* dlopen (const char* p, int) { return (void*) LoadLibraryA (p); }
 static void* dlsym (void* h, const char* n) { return (void*) GetProcAddress ((HMODULE) h, n); }
 #define RTLD_NOW 0
#else
 #include <dlfcn.h>
 #include <csignal>
 #include <sys/wait.h>
 #include <unistd.h>
 #include <X11/Xlib.h>
 #include <X11/Xutil.h>
 #include <X11/extensions/XTest.h>
#endif
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>

using Clock = std::chrono::steady_clock;
static double ms (Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli> (b - a).count(); }
static double gSecs = 3.0;
static std::atomic<int> gFailures { 0 };
static void fail (const char* host, const std::string& why) { ++gFailures; printf ("  FAIL in %s: %s\n", host, why.c_str()); fflush (stdout); }

// ------------------------------------------------------------------------------ the host side

static std::thread::id gMainThread = std::this_thread::get_id();
static thread_local bool tAudioThread = false;
static std::atomic<int> gWrongThread { 0 }, gCallbacks { 0 };
static std::atomic<bool> gNoExtensions { false };   // a bare host: every host extension missing
static std::mutex gLogLock;
static void wrongThread (const char* what, const char* where)
{
    ++gWrongThread;
    std::lock_guard<std::mutex> l (gLogLock);
    printf ("  HOST CHECK: plugin called %s from %s\n", what, where); fflush (stdout);
}
static bool onMain() { return std::this_thread::get_id() == gMainThread; }
static void mainOnly (const char* what) { if (! onMain()) wrongThread (what, tAudioThread ? "the audio thread" : "a non-main thread"); }

struct HostState { std::atomic<bool> callbackRequested { false }, restartRequested { false }; std::atomic<int> rescans { 0 }; };

static clap_host_thread_check threadCheck { [] (const clap_host*) { return onMain(); }, [] (const clap_host*) { return tAudioThread; } };
static clap_host_params hostParams {
    [] (const clap_host*, clap_param_rescan_flags) { mainOnly ("params.rescan"); },
    [] (const clap_host*, clap_id, clap_param_clear_flags) { mainOnly ("params.clear"); },
    [] (const clap_host*) { /* request_flush: any thread */ } };
static clap_host_state hostStateExt { [] (const clap_host*) { mainOnly ("state.mark_dirty"); } };
static clap_host_latency hostLatency { [] (const clap_host*) { mainOnly ("latency.changed"); } };
static clap_host_audio_ports hostPorts { [] (const clap_host*, uint32_t) { mainOnly ("audio_ports.is_rescan_flag_supported"); return true; },
                                         [] (const clap_host*, uint32_t) { mainOnly ("audio_ports.rescan"); } };
static clap_host_note_ports hostNotePorts { [] (const clap_host*) { mainOnly ("note_ports.supported_dialects"); return (uint32_t) (CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI); },
                                            [] (const clap_host*, uint32_t) { mainOnly ("note_ports.rescan"); } };
// Timers belong to the instance that registered them (as in Bitwig, Reaper, Ardour): the host
// calls that instance's on_timer, and forgets its timers when the instance is destroyed.
struct Timer { clap_id id; uint32_t period; Clock::time_point next; void* owner; };
static std::vector<Timer> gTimers; static clap_id gNextTimer = 1;
static std::atomic<int> gTimerCalls { 0 }, gUnknownTimers { 0 };
static clap_host_timer_support hostTimers {
    [] (const clap_host* h, uint32_t period, clap_id* id) { mainOnly ("timer_support.register_timer"); *id = gNextTimer++; gTimers.push_back ({ *id, period, Clock::now(), h->host_data }); return true; },
    [] (const clap_host* h, clap_id id) {
        mainOnly ("timer_support.unregister_timer");
        const auto n = gTimers.size();
        gTimers.erase (std::remove_if (gTimers.begin(), gTimers.end(), [&] (const Timer& t) { return t.id == id && t.owner == h->host_data; }), gTimers.end());
        if (gTimers.size() == n) { ++gUnknownTimers; printf ("  HOST CHECK: plugin unregistered timer %u it does not own\n", (unsigned) id); }
        return gTimers.size() != n; } };
#ifndef _WIN32
static clap_host_posix_fd_support hostFd {
    [] (const clap_host*, int, clap_posix_fd_flags_t) { mainOnly ("posix_fd.register_fd"); return true; },
    [] (const clap_host*, int, clap_posix_fd_flags_t) { mainOnly ("posix_fd.modify_fd"); return true; },
    [] (const clap_host*, int) { mainOnly ("posix_fd.unregister_fd"); return true; } };
#endif
// The sizes the plugin asked for with gui.request_resize (thread-safe in CLAP), for gui-resize
static std::mutex gResizeLock; static std::vector<std::pair<uint32_t, uint32_t>> gResizeRequests;
// gui-resize-sync: the host resizes its window and calls set_size from inside request_resize (Bitwig-like)
static std::function<void (uint32_t, uint32_t)> gResizeNow; static std::atomic<int> gResizedNow { 0 };
static clap_host_gui hostGuiExt {
    [] (const clap_host*) { mainOnly ("gui.resize_hints_changed"); },
    [] (const clap_host*, uint32_t w, uint32_t h)
    {
        if (gResizeNow && onMain()) { ++gResizedNow; gResizeNow (w, h); return true; }
        std::lock_guard<std::mutex> l (gResizeLock); gResizeRequests.push_back ({ w, h }); return true;
    },
    [] (const clap_host*) { mainOnly ("gui.request_show"); return true; },
    [] (const clap_host*) { mainOnly ("gui.request_hide"); return true; },
    [] (const clap_host*, bool) { mainOnly ("gui.closed"); } };

static const void* hostExt (const clap_host*, const char* id)
{
    if (gNoExtensions) return nullptr;
    if (! strcmp (id, CLAP_EXT_THREAD_CHECK)) return &threadCheck;
    if (! strcmp (id, CLAP_EXT_PARAMS)) return &hostParams;
    if (! strcmp (id, CLAP_EXT_STATE)) return &hostStateExt;
    if (! strcmp (id, CLAP_EXT_LATENCY)) return &hostLatency;
    if (! strcmp (id, CLAP_EXT_AUDIO_PORTS)) return &hostPorts;
    if (! strcmp (id, CLAP_EXT_NOTE_PORTS)) return &hostNotePorts;
    if (! strcmp (id, CLAP_EXT_TIMER_SUPPORT)) return &hostTimers;
    if (! strcmp (id, CLAP_EXT_GUI)) return &hostGuiExt;
#ifndef _WIN32
    if (! strcmp (id, CLAP_EXT_POSIX_FD_SUPPORT)) return &hostFd;
#endif
    return nullptr;
}

struct Inst;
static const clap_plugin_factory* gFactory = nullptr;
static const char* gPluginId = nullptr;

struct Inst
{
    clap_host host {};
    HostState hs;
    const clap_plugin* p = nullptr;
    const clap_plugin_params* params = nullptr;
    const clap_plugin_state* state = nullptr;
    const clap_plugin_gui* gui = nullptr;
    std::vector<clap_id> ids;
    bool open()
    {
        host = { CLAP_VERSION, this, "zoo", "test", "", "1", hostExt,
                 [] (const clap_host* h) { ((Inst*) h->host_data)->hs.restartRequested = true; },
                 [] (const clap_host*) {},
                 [] (const clap_host* h) { ((Inst*) h->host_data)->hs.callbackRequested = true; } };
        p = gFactory->create_plugin (gFactory, &host, gPluginId);
        if (! p || ! p->init (p)) { printf ("create/init failed\n"); return false; }
        params = (const clap_plugin_params*) p->get_extension (p, CLAP_EXT_PARAMS);
        state = (const clap_plugin_state*) p->get_extension (p, CLAP_EXT_STATE);
        gui = (const clap_plugin_gui*) p->get_extension (p, CLAP_EXT_GUI);
        if (params) for (uint32_t i = 0; i < params->count (p); ++i) { clap_param_info in {}; params->get_info (p, i, &in); ids.push_back (in.id); }
        return true;
    }
    // the host forgets the timers of an instance it destroys
    void close() { if (p) { p->destroy (p); p = nullptr; gTimers.erase (std::remove_if (gTimers.begin(), gTimers.end(), [this] (const Timer& t) { return t.owner == this; }), gTimers.end()); } }
    int timers() const { return (int) std::count_if (gTimers.begin(), gTimers.end(), [this] (const Timer& t) { return t.owner == this; }); }
    // what a CLAP host's main loop does: run requested callbacks and timers
    void service() { if (hs.callbackRequested.exchange (false)) { ++gCallbacks; p->on_main_thread (p); } }
};

static void pumpTimers()
{
    const auto now = Clock::now();
    for (auto t : std::vector<Timer> (gTimers))
        if (now >= t.next)
        {
            for (auto& x : gTimers) if (x.id == t.id) x.next = now + std::chrono::milliseconds (t.period);
            auto* in = (Inst*) t.owner;
            if (auto* ts = (const clap_plugin_timer_support*) in->p->get_extension (in->p, CLAP_EXT_TIMER_SUPPORT)) { ++gTimerCalls; ts->on_timer (in->p, t.id); }
        }
}

// ------------------------------------------------------------------------------ events and audio

struct EvList
{
    std::vector<std::vector<uint8_t>> ev;
    clap_input_events in { this, [] (const clap_input_events* l) { return (uint32_t) ((EvList*) l->ctx)->ev.size(); },
                                 [] (const clap_input_events* l, uint32_t i) { return (const clap_event_header*) ((EvList*) l->ctx)->ev[i].data(); } };
    template <class T> void add (const T& e) { std::vector<uint8_t> b (sizeof (T)); memcpy (b.data(), &e, sizeof (T)); ev.push_back (b); }
    void note (bool on, int ch, int key, uint32_t time = 0, int32_t id = -1)
    {
        clap_event_note e {}; e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, (uint16_t) (on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
        e.note_id = id; e.port_index = 0; e.channel = (int16_t) ch; e.key = (int16_t) key; e.velocity = 0.8; add (e);
    }
    void param (clap_id id, double v, uint32_t time = 0)
    { clap_event_param_value e {}; e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 }; e.param_id = id; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = v; add (e); }
    void sort() { std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return ((const clap_event_header*) a.data())->time < ((const clap_event_header*) b.data())->time; }); }
};
static bool pushOut (const clap_output_events*, const clap_event_header*) { return true; }
static clap_output_events outEv { nullptr, pushOut };

struct Bufs
{
    std::vector<float> c[6];
    Bufs() { for (auto& v : c) v.assign (16384, 0.0f); }
    bool finite (uint32_t n) const { for (auto& v : c) for (uint32_t i = 0; i < n; ++i) if (! std::isfinite (v[i]) || std::fabs (v[i]) > 64.0f) return false; return true; }
};

static void process (Inst& in, Bufs& b, uint32_t n, EvList* ev = nullptr, uint32_t ports = 3, const clap_event_transport* tr = nullptr)
{
    float* ch[3][2]; clap_audio_buffer out[3] {};
    for (int i = 0; i < 3; ++i) { ch[i][0] = b.c[i * 2].data(); ch[i][1] = b.c[i * 2 + 1].data(); out[i].data32 = ch[i]; out[i].channel_count = 2; }
    EvList none; if (! ev) ev = &none;
    clap_process pr {}; pr.steady_time = -1; pr.frames_count = n; pr.transport = tr;
    pr.audio_outputs = out; pr.audio_outputs_count = ports; pr.in_events = &ev->in; pr.out_events = &outEv;
    in.p->process (in.p, &pr);
}

using Rng = std::mt19937;
static void playBlock (Inst& in, Bufs& b, Rng& r, uint32_t n)
{
    EvList ev;
    if (r() % 8 == 0) { const bool on = r() % 2; for (int k = 0; k < 6; ++k) ev.note (on, (int) (r() % 3), 36 + (int) (r() % 61), (uint32_t) (r() % std::max (1u, n))); }
    if (r() % 4 == 0 && ! in.ids.empty()) for (int k = 0; k < 4; ++k) ev.param (in.ids[r() % in.ids.size()], (r() % 3) * 0.5, (uint32_t) (r() % std::max (1u, n)));
    ev.sort();
    process (in, b, n, &ev);
}

struct Stream
{
    std::vector<uint8_t> d; size_t pos = 0;
    clap_ostream os { this, [] (const clap_ostream* s, const void* buf, uint64_t n) -> int64_t { auto* x = (Stream*) s->ctx; x->d.insert (x->d.end(), (const uint8_t*) buf, (const uint8_t*) buf + n); return (int64_t) n; } };
    clap_istream is { this, [] (const clap_istream* s, void* buf, uint64_t n) -> int64_t { auto* x = (Stream*) s->ctx; n = std::min<uint64_t> (n, x->d.size() - x->pos); if (n) memcpy (buf, x->d.data() + x->pos, n); x->pos += n; return (int64_t) n; } };
    // the streams point at the Stream they belong to (a copied Stream must not read the original)
    const clap_ostream* out() { os.ctx = this; return &os; }
    const clap_istream* in() { is.ctx = this; return &is; }
};

// starts the audio thread's work as a CLAP host does: activate on the main thread, then
// start_processing on the audio thread
static bool activate (Inst& in, double sr = 48000.0, uint32_t maxFrames = 1024) { return in.p->activate (in.p, sr, 1, maxFrames); }

static bool timed (std::function<void()> step) { auto t0 = Clock::now(); while (ms (t0, Clock::now()) < gSecs * 1000.0) step(); return true; }

#ifndef _WIN32
static Display* dpy() { static Display* d = XOpenDisplay (nullptr); return d; }
static void pumpUi (std::vector<Inst*> ins, double msTotal)
{
    auto t0 = Clock::now();
    do { for (auto* i : ins) i->service(); pumpTimers(); if (dpy()) while (XPending (dpy())) { XEvent e; XNextEvent (dpy(), &e); } std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
    while (ms (t0, Clock::now()) < msTotal);
}
struct Win
{
    Window w = 0;
    Win (uint32_t wd, uint32_t ht) { w = XCreateSimpleWindow (dpy(), DefaultRootWindow (dpy()), 0, 0, std::max (1u, wd), std::max (1u, ht), 0, 0, 0); XMapWindow (dpy(), w); XSync (dpy(), False); }
    ~Win() { XDestroyWindow (dpy(), w); XSync (dpy(), False); }
};
#else
static void pumpUi (std::vector<Inst*> ins, double msTotal)
{
    auto t0 = Clock::now();
    do { for (auto* i : ins) i->service(); pumpTimers(); MSG m; while (PeekMessageA (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageA (&m); } Sleep (5); }
    while (ms (t0, Clock::now()) < msTotal);
}
#endif

// ------------------------------------------------------------------------------ the hosts

// Bitwig / Reaper style: the audio thread plays while the main thread saves and loads the state,
// reads values and texts, and services callbacks and timers. All of it allowed by CLAP.
static bool hostThreaded()
{
    const char* H = "threaded";
    Inst in; if (! in.open()) return false;
    activate (in);
    std::atomic<bool> stop { false }, bad { false };
    std::thread audio ([&] {
        tAudioThread = true;
        in.p->start_processing (in.p);
        Bufs b; Rng r (1);
        while (! stop) { const uint32_t n = 64 + r() % 960; playBlock (in, b, r, n); if (! b.finite (n)) bad = true; }
        in.p->stop_processing (in.p);
    });
    Rng r (2); std::vector<Stream> saved;
    timed ([&] {
        switch (r() % 5)
        {
            case 0: { Stream s; in.state->save (in.p, s.out()); if (saved.size() < 6) saved.push_back (s); break; }
            case 1: if (! saved.empty()) { auto s = saved[r() % saved.size()]; s.pos = 0; in.state->load (in.p, s.in()); } break;
            case 2: for (auto id : in.ids) { double v; in.params->get_value (in.p, id, &v); char t[256]; in.params->value_to_text (in.p, id, v, t, sizeof t); } break;
            case 3: for (uint32_t i = 0; i < in.params->count (in.p); ++i) { clap_param_info pi {}; in.params->get_info (in.p, i, &pi); } break;
            case 4: pumpUi ({ &in }, 1); break;
        }
    });
    stop = true; audio.join();
    in.p->deactivate (in.p);
    pumpUi ({ &in }, 20);
    in.close();
    if (bad) fail (H, "non-finite or exploding output");
    return ! bad;
}

// Each block on whichever worker thread is free (never two at once), with start/stop_processing
// on the audio side and the main thread servicing callbacks in between.
static bool hostWorkerPool()
{
    const char* H = "worker-pool";
    Inst in; if (! in.open()) return false;
    activate (in);
    Bufs b; Rng r (3); bool bad = false; int n = 0;
    timed ([&] {
        std::thread t ([&] {
            tAudioThread = true;
            if (n % 10 == 0) in.p->start_processing (in.p);
            for (int i = 0; i < 4; ++i) { const uint32_t k = 32 + r() % 992; playBlock (in, b, r, k); if (! b.finite (k)) bad = true; }
            if (n % 10 == 9) in.p->stop_processing (in.p);
        });
        t.join(); ++n; pumpUi ({ &in }, 0);
    });
    if (n % 10 != 0) std::thread ([&] { tAudioThread = true; in.p->stop_processing (in.p); }).join();
    in.p->deactivate (in.p); in.close();
    if (bad) fail (H, "non-finite or exploding output");
    printf ("  %d worker threads\n", n);
    return ! bad;
}

// A big project: 6 instances on 6 audio threads, states moved between them on the main thread.
static bool hostParallel()
{
    const char* H = "parallel-instances";
    const int N = 6;
    std::vector<Inst> ins (N);
    for (int i = 0; i < N; ++i) { if (! ins[(size_t) i].open()) return false; activate (ins[(size_t) i], 44100.0 + 4800.0 * i, 512); }
    std::atomic<bool> stop { false }, bad { false };
    std::vector<std::thread> ts;
    for (int i = 0; i < N; ++i)
        ts.emplace_back ([&, i] { tAudioThread = true; auto& in = ins[(size_t) i]; in.p->start_processing (in.p); Bufs b; Rng r ((unsigned) i + 10);
                                  while (! stop) { const uint32_t n = 16 + r() % 496; playBlock (in, b, r, n); if (! b.finite (n)) bad = true; }
                                  in.p->stop_processing (in.p); });
    Rng r (4);
    std::vector<Inst*> all; for (auto& i : ins) all.push_back (&i);
    timed ([&] { Stream s; auto& a = ins[r() % N]; a.state->save (a.p, s.out()); auto& c = ins[r() % N]; c.state->load (c.p, s.in()); pumpUi (all, 1); });
    stop = true; for (auto& t : ts) t.join();
    for (auto& i : ins) { i.p->deactivate (i.p); i.close(); }
    if (bad) fail (H, "non-finite or exploding output");
    return ! bad;
}

// Projects opened and closed: instances made, played and destroyed while another plays.
static bool hostChurn()
{
    const char* H = "instance-churn";
    Inst keep; if (! keep.open()) return false;
    activate (keep);
    std::atomic<bool> stop { false }, bad { false };
    std::thread audio ([&] { tAudioThread = true; keep.p->start_processing (keep.p); Bufs b; Rng r (5); while (! stop) { playBlock (keep, b, r, 256); if (! b.finite (256)) bad = true; } keep.p->stop_processing (keep.p); });
    int made = 0;
    timed ([&] {
        Inst q; if (! q.open()) { bad = true; return; }
        activate (q, 96000.0, 128);
        std::thread ([&] { tAudioThread = true; q.p->start_processing (q.p); Bufs b; Rng r (6); for (int i = 0; i < 20; ++i) playBlock (q, b, r, 128); q.p->stop_processing (q.p); }).join();
        q.p->deactivate (q.p); pumpUi ({ &keep, &q }, 2); q.close(); ++made;
    });
    stop = true; audio.join(); keep.p->deactivate (keep.p); keep.close();
    if (bad) fail (H, "an instance failed or played garbage");
    printf ("  %d instances made and destroyed\n", made);
    return ! bad;
}

// Sample rate and block size changes as a DAW changing its audio device: deactivate, activate at
// the new settings, with the audio thread stopped in between, notes held across.
static bool hostReactivation()
{
    const char* H = "reactivation";
    Inst in; if (! in.open()) return false;
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0, 22050.0 };
    bool bad = false; Rng r (7);
    for (int i = 0; i < 60; ++i)
    {
        const uint32_t mf = 16u << (i % 9);
        if (! activate (in, rates[i % 6], mf)) { fail (H, "activate refused"); break; }
        std::thread ([&] {
            tAudioThread = true; in.p->start_processing (in.p); Bufs b;
            EvList on; if (i == 0) { for (int k : { 60, 64, 67 }) on.note (true, 0, k); } process (in, b, std::min (mf, 256u), &on);
            for (int k = 0; k < 30; ++k) { const uint32_t n = 1 + r() % mf; playBlock (in, b, r, n); if (! b.finite (n)) bad = true; }
            in.p->stop_processing (in.p);
        }).join();
        in.p->deactivate (in.p);
        pumpUi ({ &in }, 0);
    }
    in.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// A bare host: no host extension at all (no thread check, no timers, no params, no GUI support).
static bool hostBare()
{
    const char* H = "bare-host";
    gNoExtensions = true;
    Inst in; if (! in.open()) return false;
    activate (in);
    bool bad = false;
    std::thread ([&] { tAudioThread = true; in.p->start_processing (in.p); Bufs b; Rng r (8); for (int i = 0; i < 500; ++i) { playBlock (in, b, r, 256); if (! b.finite (256)) bad = true; } in.p->stop_processing (in.p); }).join();
    Stream s; in.state->save (in.p, s.out()); s.pos = 0; in.state->load (in.p, s.in());
    pumpUi ({ &in }, 50);
    in.p->deactivate (in.p); in.close();
    gNoExtensions = false;
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// Notes the CLAP way: note ids, note expressions, chokes, MIDI 1 and MIDI 2 events, sysex,
// parameter modulation, transports with odd tempo, all at sample positions inside the block.
static bool hostClapEvents()
{
    const char* H = "clap-events";
    Inst in; if (! in.open()) return false;
    activate (in);
    bool bad = false;
    std::thread ([&] {
        tAudioThread = true; in.p->start_processing (in.p); Bufs b; Rng r (9);
        for (int blk = 0; blk < 600; ++blk)
        {
            EvList ev;
            for (int k = 0; k < 12; ++k)
            {
                const uint32_t t = r() % 512;
                switch (r() % 8)
                {
                    case 0: ev.note (true, (int) (r() % 17) - 1, (int) (r() % 130) - 1, t, (int32_t) (r() % 1000) - 1); break;
                    case 1: ev.note (false, -1, -1, t, -1); break;   // wildcard note off
                    case 2: { clap_event_note_expression e {}; e.header = { sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_EXPRESSION, 0 }; e.expression_id = (clap_note_expression) (r() % 9); e.note_id = -1; e.port_index = 0; e.channel = 0; e.key = 60; e.value = (r() % 2) ? 1e9 : -3; ev.add (e); break; }
                    case 3: { clap_event_note e {}; e.header = { sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_CHOKE, 0 }; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; ev.add (e); break; }
                    case 4: { clap_event_midi e {}; e.header = { sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; e.port_index = (uint16_t) (r() % 3); e.data[0] = (uint8_t) r(); e.data[1] = (uint8_t) r(); e.data[2] = (uint8_t) r(); ev.add (e); break; }
                    case 5: { clap_event_midi2 e {}; e.header = { sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI2, 0 }; for (auto& d : e.data) d = (uint32_t) r(); ev.add (e); break; }
                    case 6: { static uint8_t sx[3] = { 0xf0, 0x01, 0xf7 }; clap_event_midi_sysex e {}; e.header = { sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI_SYSEX, 0 }; e.buffer = (r() % 2) ? sx : nullptr; e.size = (r() % 2) ? 3 : 0; ev.add (e); break; }
                    case 7: { clap_event_param_mod e {}; e.header = { sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_MOD, 0 }; e.param_id = in.ids[r() % in.ids.size()]; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.amount = (r() % 2) ? 1e6 : -1e6; ev.add (e); break; }
                }
            }
            ev.sort();
            clap_event_transport tr {}; tr.header = { sizeof tr, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };
            tr.flags = (uint32_t) r(); tr.tempo = blk % 3 == 0 ? 0.0 : blk % 3 == 1 ? -1.0 : std::nan (""); tr.tsig_denom = 0;
            process (in, b, 512, &ev, 3, blk % 2 ? &tr : nullptr);
            if (! b.finite (512)) bad = true;
        }
        in.p->stop_processing (in.p);
    }).join();
    in.p->deactivate (in.p); in.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// The plugin window as Bitwig / Reaper / Ardour handle it: created, parented, shown, hidden,
// resized and scaled, destroyed, again and again while playing; two windows at once; a floating
// window request; and set_parent on a window that is then destroyed before gui.destroy.
static bool hostGui()
{
    const char* H = "gui";
#ifndef _WIN32
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
#else
    const char* api = CLAP_WINDOW_API_WIN32;
#endif
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.gui->is_api_supported (in.p, api, false)) { fail (H, "no embedded GUI"); in.close(); return false; }
    activate (in);
    std::atomic<bool> stop { false }, bad { false };
    std::thread audio ([&] { tAudioThread = true; in.p->start_processing (in.p); Bufs b; Rng r (10); while (! stop) { playBlock (in, b, r, 256); if (! b.finite (256)) bad = true; std::this_thread::sleep_for (std::chrono::milliseconds (1)); } in.p->stop_processing (in.p); });
    int opened = 0;
    printf ("  floating window supported: %d\n", (int) in.gui->is_api_supported (in.p, api, true));
#ifndef _WIN32
    auto t0 = Clock::now();
    while (ms (t0, Clock::now()) < gSecs * 1000.0 || opened < 3)
    {
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); break; }
        in.gui->set_scale (in.p, opened % 3 == 0 ? 1.0 : opened % 3 == 1 ? 2.0 : 0.0);
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        if (w == 0 || h == 0) fail (H, "get_size gave 0");
        {
            Win win (w, h);
            clap_window cw { api, {} }; cw.x11 = win.w;
            if (! in.gui->set_parent (in.p, &cw)) fail (H, "set_parent failed");
            in.gui->show (in.p); pumpUi ({ &in }, 120);
            if (in.gui->can_resize (in.p)) { uint32_t nw = w * 3 / 2, nh = h * 3 / 2; in.gui->adjust_size (in.p, &nw, &nh); in.gui->set_size (in.p, nw, nh); uint32_t z = 0, zz = 0; in.gui->adjust_size (in.p, &z, &zz); }
            in.gui->hide (in.p); pumpUi ({ &in }, 30); in.gui->show (in.p); pumpUi ({ &in }, 60);
            { Stream s; in.state->save (in.p, s.out()); s.pos = 0; in.state->load (in.p, s.in()); }
            pumpUi ({ &in }, 60);
            in.gui->hide (in.p); in.gui->destroy (in.p);   // the plugin lets go first, then the host's window goes
        }
        pumpUi ({ &in }, 20);
        ++opened;
    }
    // two plugin windows at once
    {
        Inst q; if (q.open())
        {
            if (in.gui->create (in.p, api, false) && q.gui->create (q.p, api, false))
            {
                uint32_t w, h; in.gui->get_size (in.p, &w, &h);
                Win a (w, h), c (w, h); clap_window wa { api, {} }, wc { api, {} }; wa.x11 = a.w; wc.x11 = c.w;
                in.gui->set_parent (in.p, &wa); q.gui->set_parent (q.p, &wc); in.gui->show (in.p); q.gui->show (q.p);
                pumpUi ({ &in, &q }, 300);
                in.gui->destroy (in.p); pumpUi ({ &in, &q }, 30); q.gui->destroy (q.p);
            }
            q.close();
        }
    }
#endif
    stop = true; audio.join();
    in.p->deactivate (in.p); pumpUi ({ &in }, 20); in.close();
    printf ("  window opened %d times, callbacks %d\n", opened, gCallbacks.load());
    if (bad) fail (H, "non-finite output");
    return ! bad;
}


// The plugin window resized three ways, as a musician does it (user report on 0.8.2: "the CLAP window
// shows but can't be resized"): the host's window frame dragged (adjust_size + set_size while
// dragging, as Bitwig / Reaper do), the plugin's own Size choice (it asks with gui.request_resize;
// Linux), and the plugin's resize corner dragged with the mouse (Linux, XTest). The host follows each
// request as a DAW does (resizes its window, then set_size). After each, the plugin's window, the
// host's window and get_size must agree, and the size must have changed.
struct Sz { int w = 0, h = 0, x = 0, y = 0; };   // x, y: where the plugin window sits in the host's
static std::vector<std::pair<uint32_t, uint32_t>> takeResizeRequests()
{ std::lock_guard<std::mutex> l (gResizeLock); auto r = gResizeRequests; gResizeRequests.clear(); return r; }
#ifndef _WIN32
using HostWin = Window;
static HostWin makeHostWin (uint32_t w, uint32_t h) { Window x = XCreateSimpleWindow (dpy(), DefaultRootWindow (dpy()), 0, 0, std::max (1u, w), std::max (1u, h), 0, 0, 0); XMapWindow (dpy(), x); XSync (dpy(), False); return x; }
static void destroyHostWin (HostWin x) { XDestroyWindow (dpy(), x); XSync (dpy(), False); }
static void resizeHostWin (HostWin x, uint32_t w, uint32_t h) { XResizeWindow (dpy(), x, w, h); XSync (dpy(), False); }
static Sz sizeOf (Window x) { XWindowAttributes at {}; XGetWindowAttributes (dpy(), x, &at); return { at.width, at.height }; }
static Sz hostSize (HostWin x) { return sizeOf (x); }
static Sz childSize (HostWin x)
{
    Window root, parent, *kids = nullptr; unsigned n = 0; Sz s;
    XQueryTree (dpy(), x, &root, &parent, &kids, &n);
    for (unsigned i = 0; i < n; ++i) { XWindowAttributes at {}; XGetWindowAttributes (dpy(), kids[i], &at); if (at.map_state == IsViewable) s = { at.width, at.height, at.x, at.y }; }
    if (kids) XFree (kids);
    return s;
}
static clap_window clapWin (const char* api, HostWin x) { clap_window cw { api, {} }; cw.x11 = x; return cw; }
#else
using HostWin = HWND;
static HostWin makeHostWin (uint32_t w, uint32_t h)
{
    static bool registered = false;
    // a DAW's plugin window may be larger than the screen (Windows otherwise caps it at the screen size)
    WNDCLASSA wc {}; wc.hInstance = GetModuleHandleA (nullptr); wc.lpszClassName = "ClapZooResize";
    wc.lpfnWndProc = [] (HWND w, UINT m, WPARAM wp, LPARAM lp) -> LRESULT
    {
        if (m == WM_GETMINMAXINFO) { auto* mm = (MINMAXINFO*) lp; mm->ptMaxTrackSize = { 30000, 30000 }; mm->ptMaxSize = { 30000, 30000 }; return 0; }
        return DefWindowProcA (w, m, wp, lp);
    };
    if (! registered) { RegisterClassA (&wc); registered = true; }
    RECT r { 0, 0, (LONG) w, (LONG) h }; AdjustWindowRect (&r, WS_OVERLAPPEDWINDOW, FALSE);
    return CreateWindowA ("ClapZooResize", "host", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
}
static void destroyHostWin (HostWin x) { DestroyWindow (x); }
static void resizeHostWin (HostWin x, uint32_t w, uint32_t h)
{ RECT r { 0, 0, (LONG) w, (LONG) h }; AdjustWindowRect (&r, WS_OVERLAPPEDWINDOW, FALSE); SetWindowPos (x, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER); }
static Sz hostSize (HostWin x) { RECT r {}; GetClientRect (x, &r); return { (int) (r.right - r.left), (int) (r.bottom - r.top) }; }
static Sz childSize (HostWin x)
{
    Sz s;
    for (HWND c = GetWindow (x, GW_CHILD); c; c = GetWindow (c, GW_HWNDNEXT))
        if (IsWindowVisible (c))
        {
            RECT r {}; GetClientRect (c, &r);
            RECT wr {}; GetWindowRect (c, &wr); POINT at { wr.left, wr.top }; ScreenToClient (x, &at);
            s = { (int) (r.right - r.left), (int) (r.bottom - r.top), (int) at.x, (int) at.y };
        }
    return s;
}
static clap_window clapWin (const char* api, HostWin x) { clap_window cw { api, {} }; cw.win32 = x; return cw; }
#endif

static bool closeTo (int a, int b) { return std::abs (a - b) <= 2; }

// What a DAW does with the plugin's requests: its window takes the latest size asked for, then set_size
static int followRequests (Inst& in, HostWin x)
{
    const auto requests = takeResizeRequests();
    const int now = gResizedNow.exchange (0);
    if (requests.empty()) return now;
    const auto [w, h] = requests.back();
    if (getenv ("ZOO_VERBOSE")) printf ("    request_resize %ux%u (%d asked)\n", w, h, (int) requests.size());
    resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h);
    return (int) requests.size() + now;
}

static double gGuiScale = getenv ("ZOO_GUI_SCALE") ? atof (getenv ("ZOO_GUI_SCALE")) : 1.0;
static bool gSyncResize = false;
static bool hostGuiResize()
{
    const char* H = "gui-resize";
#ifndef _WIN32
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
#else
    const char* api = CLAP_WINDOW_API_WIN32;
#endif
    bool ok = true;
    double openScale = 0.0;   // the panel's size when it opens, relative to its base size
    auto check = [&] (const char* what, Inst& in, HostWin x, Sz before, bool mustChange) {
        uint32_t gw = 0, gh = 0; in.gui->get_size (in.p, &gw, &gh);
        const Sz host = hostSize (x), plug = childSize (x);
        const bool agree = closeTo (host.w, plug.w) && closeTo (host.h, plug.h) && closeTo ((int) gw, plug.w) && closeTo ((int) gh, plug.h);
        const bool changed = ! closeTo (plug.w, before.w) || ! closeTo (plug.h, before.h);
        printf ("  %-34s host window %dx%d, plugin window %dx%d at %d,%d, get_size %ux%u\n", what, host.w, host.h, plug.w, plug.h, plug.x, plug.y, gw, gh); fflush (stdout);
        if (plug.x != 0 || plug.y != 0) { fail (H, std::string (what) + ": the plugin window is not at the host window's top left corner"); ok = false; }
        if (! agree)
        {
            fail (H, std::string (what) + ": the host window, the plugin window and get_size disagree (host " + std::to_string (host.w) + "x" + std::to_string (host.h)
                         + ", plugin " + std::to_string (plug.w) + "x" + std::to_string (plug.h) + ", get_size " + std::to_string (gw) + "x" + std::to_string (gh) + ")");
            ok = false;
        }
        if (mustChange && ! changed) { fail (H, std::string (what) + ": the plugin window did not change size"); ok = false; }
        return plug;
    };
    auto pump = [&] (Inst& in, HostWin x, double msTotal) { auto t0 = Clock::now(); do { followRequests (in, x); pumpUi ({ &in }, 10); } while (ms (t0, Clock::now()) < msTotal); };

    // 1. the host's window frame dragged bigger, then smaller
    {
        Inst in; if (! in.open()) return false;
        if (! in.gui || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
        in.gui->set_scale (in.p, gGuiScale);
        uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
        clap_gui_resize_hints hints {}; const bool hasHints = in.gui->get_resize_hints (in.p, &hints);
        printf ("  get_size %ux%u, can_resize %d, hints %d (h %d, v %d, aspect %d %u:%u)\n", w0, h0, (int) in.gui->can_resize (in.p), (int) hasHints,
                (int) hints.can_resize_horizontally, (int) hints.can_resize_vertically, (int) hints.preserve_aspect_ratio, hints.aspect_ratio_width, hints.aspect_ratio_height);
        if (! in.gui->can_resize (in.p)) { fail (H, "can_resize is false"); ok = false; }
        if (hasHints && hints.aspect_ratio_width > 0) openScale = w0 / gGuiScale / hints.aspect_ratio_width;
        HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (api, x);
        if (gSyncResize) gResizeNow = [&in, x] (uint32_t w, uint32_t h) { resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h); };
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pump (in, x, 300);
        Sz s = check ("opened", in, x, {}, false);
        for (int pass = 0; pass < 2; ++pass)
        {
            const double target = pass == 0 ? 1.4 : 0.8;   // relative to the first size
            for (int step = 1; step <= 10; ++step)          // a drag: a new size every 20 ms
            {
                const double f = 1.0 + (target - 1.0) * step / 10.0;
                uint32_t w = (uint32_t) (w0 * f), h = (uint32_t) (h0 * f) + (uint32_t) step * 3;   // a hand is never exactly on the ratio
                in.gui->adjust_size (in.p, &w, &h); resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h);
                pump (in, x, 20);
            }
            // the mouse let go: the plugin snaps to its shape and asks for it (slow on a big software-rendered
            // screen: wait until the windows agree, at most 5 s)
            {
                auto t0 = Clock::now();
                do { pump (in, x, 100); uint32_t gw = 0, gh = 0; in.gui->get_size (in.p, &gw, &gh); const Sz hs = hostSize (x), ps = childSize (x);
                     if (ms (t0, Clock::now()) >= 600 && closeTo (hs.w, ps.w) && closeTo (hs.h, ps.h) && closeTo ((int) gw, ps.w) && closeTo ((int) gh, ps.h)) break; }
                while (ms (t0, Clock::now()) < 5000);
            }
            s = check (pass == 0 ? "host frame dragged bigger" : "host frame dragged smaller", in, x, s, true);
        }
        gResizeNow = nullptr; in.gui->hide (in.p); in.gui->destroy (in.p); destroyHostWin (x); pumpUi ({ &in }, 20); in.close();
    }
#ifndef _WIN32
    // 2. the plugin's Size choice (SSO25_TEST_SCALE picks a size a moment after the window opens;
    //    not on Windows, where the plugin has its own copy of the environment, read when it is loaded)
    {
        // a size other than the one it opens at (that depends on the screen)
        const char* pick = std::fabs (openScale - 1.25) < 0.05 ? "1.5" : "1.25";
        setenv ("SSO25_TEST_SCALE", pick, 1);
        Inst in; if (! in.open()) return false;
        in.gui->create (in.p, api, false); in.gui->set_scale (in.p, gGuiScale);
        uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
        HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (api, x);
        if (gSyncResize) gResizeNow = [&in, x] (uint32_t w, uint32_t h) { resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h); };
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        takeResizeRequests();
        int requests = 0; auto t0 = Clock::now();
        while (ms (t0, Clock::now()) < 3000) { requests += followRequests (in, x); pumpUi ({ &in }, 10); }
        printf ("  Size menu: %d resize requests\n", requests);
        if (requests == 0) { fail (H, "Size menu: the plugin never asked the host to resize (gui.request_resize)"); ok = false; }
        check (std::fabs (openScale - 1.25) < 0.05 ? "Size menu 150%" : "Size menu 125%", in, x, { (int) w0, (int) h0 }, true);
        gResizeNow = nullptr; in.gui->hide (in.p); in.gui->destroy (in.p); destroyHostWin (x); pumpUi ({ &in }, 20); in.close();
        unsetenv ("SSO25_TEST_SCALE");
    }
    // 3. the plugin's resize corner dragged with the mouse
    {
        int ev, er, maj, mnr;
        if (! XTestQueryExtension (dpy(), &ev, &er, &maj, &mnr)) printf ("  no XTest: corner drag skipped\n");
        else
        {
            Inst in; if (! in.open()) return false;
            in.gui->create (in.p, api, false); in.gui->set_scale (in.p, gGuiScale);
            uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
            HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (api, x);
            if (gSyncResize) gResizeNow = [&in, x] (uint32_t w, uint32_t h) { resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h); };
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pump (in, x, 1000);
            takeResizeRequests();
            // where the host window is on the screen (a window manager places it, and frames it)
            int rx = 0, ry = 0; { Window c; XTranslateCoordinates (dpy(), x, DefaultRootWindow (dpy()), 0, 0, &rx, &ry, &c); }
            int px = rx + (int) w0 - 4, py = ry + (int) h0 - 4, requests = 0;
            for (int i = 0; i <= 10; ++i) { XTestFakeMotionEvent (dpy(), -1, px - 100 + i * 10, py - 100 + i * 10, 0); XSync (dpy(), False); pump (in, x, 30); }   // the pointer comes in
            XTestFakeButtonEvent (dpy(), 1, True, 0); XSync (dpy(), False); pump (in, x, 100);
            for (int i = 1; i <= 20; ++i) { XTestFakeMotionEvent (dpy(), -1, px + i * 12, py + i * 8, 0); XSync (dpy(), False); requests += followRequests (in, x); pumpUi ({ &in }, 25); }
            XTestFakeButtonEvent (dpy(), 1, False, 0); XSync (dpy(), False);
            auto t0 = Clock::now(); while (ms (t0, Clock::now()) < 600) { requests += followRequests (in, x); pumpUi ({ &in }, 10); }
            printf ("  corner drag: %d resize requests\n", requests);
            if (requests == 0) { fail (H, "corner drag: the plugin never asked the host to resize (gui.request_resize)"); ok = false; }
            check ("corner dragged", in, x, { (int) w0, (int) h0 }, true);
            gResizeNow = nullptr; in.gui->hide (in.p); in.gui->destroy (in.p); destroyHostWin (x); pumpUi ({ &in }, 20); in.close();
        }
    }
#endif
    return ok;
}

#ifndef _WIN32
// The plugin in a window laid out as a DAW lays it out (Linux report on 0.8.2: the panel drawn far
// from the window's top left corner, the rest grey): a top-level window placed by the window manager
// away from the screen's corner, a toolbar above, the plugin's area a child window under it. The DAW
// window is then moved (dragged by its title bar), the plugin's area moved inside it and moved to
// another top-level window (docked / floated), and the plugin's resize corner dragged after each move.
// After each step the plugin window must sit at the area's top left corner, fill it, and follow the
// mouse where it really is.
static bool hostGuiDawWindow()
{
    const char* H = "gui-daw-window";
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
    bool ok = true;
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    in.gui->set_scale (in.p, gGuiScale);
    uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
    const int toolbar = 40;
    // the moves below and the corner drags must stay on the screen (xvfb-run's default screen is too small)
    const int sw = DisplayWidth (dpy(), DefaultScreen (dpy())), sh = DisplayHeight (dpy(), DefaultScreen (dpy()));
    if (sw < (int) w0 + 700 || sh < (int) h0 + 600)
    {
        printf ("  screen %dx%d too small for a %ux%u window moved around: skipped (xvfb-run -s \"-screen 0 2560x1600x24\")\n", sw, sh, w0, h0);
        in.gui->destroy (in.p); in.close(); return true;
    }
    auto topLevel = [&] (int x, int y) {
        Window t = XCreateSimpleWindow (dpy(), DefaultRootWindow (dpy()), x, y, w0 + 20, h0 + toolbar + 100, 0, 0, 0x404040);
        XSizeHints hints {}; hints.flags = USPosition | PPosition; hints.x = x; hints.y = y; XSetWMNormalHints (dpy(), t, &hints);
        XStoreName (dpy(), t, "DAW"); XMapWindow (dpy(), t); XSync (dpy(), False); return t; };
    Window top = topLevel (100, 60);
    Window area = XCreateSimpleWindow (dpy(), top, 10, toolbar, w0, h0, 0, 0, 0xd3d3d3);
    XMapWindow (dpy(), area); XSync (dpy(), False);
    auto pump = [&] (double msTotal) { auto t0 = Clock::now(); do { followRequests (in, area); pumpUi ({ &in }, 10); } while (ms (t0, Clock::now()) < msTotal); };
    auto rootPos = [&] (Window w) { int rx = 0, ry = 0; Window c; XTranslateCoordinates (dpy(), w, DefaultRootWindow (dpy()), 0, 0, &rx, &ry, &c); return std::pair<int, int> { rx, ry }; };
    auto check = [&] (const std::string& what) {
        const Sz a = hostSize (area), plug = childSize (area);
        const auto [rx, ry] = rootPos (area);
        printf ("  %-40s area %dx%d at %d,%d on screen, plugin window %dx%d at %d,%d\n", what.c_str(), a.w, a.h, rx, ry, plug.w, plug.h, plug.x, plug.y); fflush (stdout);
        if (plug.x != 0 || plug.y != 0) { fail (H, what + ": the plugin window is not at the top left corner of its area"); ok = false; }
        if (! closeTo (plug.w, a.w) || ! closeTo (plug.h, a.h)) { fail (H, what + ": the plugin window does not fill its area"); ok = false; }
    };
    // the resize corner dragged 240 x 160 pixels: the plugin must ask for a bigger size, by about that much
    auto cornerDrag = [&] (const std::string& what) {
        int ev, er, maj, mnr;
        if (! XTestQueryExtension (dpy(), &ev, &er, &maj, &mnr)) { printf ("  no XTest: corner drag skipped\n"); return; }
        const Sz before = childSize (area);
        const auto [rx, ry] = rootPos (area);
        const int px = rx + before.w - 4, py = ry + before.h - 4;
        takeResizeRequests();
        int requests = 0;
        for (int i = 0; i <= 10; ++i) { XTestFakeMotionEvent (dpy(), -1, px - 100 + i * 10, py - 100 + i * 10, 0); XSync (dpy(), False); pump (30); }
        XTestFakeButtonEvent (dpy(), 1, True, 0); XSync (dpy(), False); pump (100);
        for (int i = 1; i <= 20; ++i) { XTestFakeMotionEvent (dpy(), -1, px + i * 12, py + i * 8, 0); XSync (dpy(), False); requests += followRequests (in, area); pumpUi ({ &in }, 25); }
        XTestFakeButtonEvent (dpy(), 1, False, 0); XSync (dpy(), False);
        auto t0 = Clock::now(); while (ms (t0, Clock::now()) < 600) { requests += followRequests (in, area); pumpUi ({ &in }, 10); }
        XTestFakeMotionEvent (dpy(), -1, 5, 5, 0); XSync (dpy(), False); pump (50);
        const Sz after = childSize (area);
        const int dw = after.w - before.w, dh = after.h - before.h;
        printf ("  %-40s %d resize requests, %dx%d -> %dx%d\n", (what + ": corner drag").c_str(), requests, before.w, before.h, after.w, after.h); fflush (stdout);
        // the panel keeps its shape: the bigger of the two moves wins (240 wide or 160 high), within 25%
        const bool followed = (dw > 180 && dw < 300) || (dh > 120 && dh < 200);
        if (requests == 0 || ! followed) { fail (H, what + ": corner drag of 240 x 160 resized the plugin by " + std::to_string (dw) + " x " + std::to_string (dh)); ok = false; }
        // back to the first size, as the host would after its own frame was dragged
        XResizeWindow (dpy(), area, w0, h0); XSync (dpy(), False); in.gui->set_size (in.p, w0, h0); pump (300);
    };

    clap_window cw = clapWin (api, area);
    in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pump (500);
    check ("opened in a DAW window at 100,60");
    cornerDrag ("opened");

    XMoveWindow (dpy(), top, 400, 200); XSync (dpy(), False); pump (300);
    check ("DAW window moved to 400,200");
    cornerDrag ("after the DAW window moved");

    XMoveWindow (dpy(), area, 10, toolbar + 60); XSync (dpy(), False); pump (300);
    check ("area moved down inside the DAW window");
    cornerDrag ("after the area moved");

    Window top2 = topLevel (250, 120);
    XReparentWindow (dpy(), area, top2, 10, toolbar); XSync (dpy(), False); pump (300);
    check ("area moved to another window (floated)");
    cornerDrag ("after the area was floated");

    // hidden and shown again, as a DAW does when its plugin window is closed and opened
    in.gui->hide (in.p); pump (100); in.gui->show (in.p); pump (300);
    check ("hidden and shown again");

    in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 20);
    XDestroyWindow (dpy(), area); XDestroyWindow (dpy(), top); XDestroyWindow (dpy(), top2); XSync (dpy(), False);
    pumpUi ({ &in }, 20); in.close();
    return ok;
}
#endif

#ifndef _WIN32
// The host's window is destroyed before gui.destroy (a host closing a floating plugin window from
// the window manager, then telling the plugin). CLAP does not say the parent must outlive the
// plugin's window; X11 destroys the plugin's own window with its parent.
static bool hostGuiParentGone()
{
    const char* H = "gui-parent-gone";
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
    Inst in; if (! in.open()) return false;
    for (int hideFirst = 0; hideFirst < 2; ++hideFirst)
    {
        printf ("  case: window destroyed, then %sgui.destroy\n", hideFirst ? "gui.hide and " : ""); fflush (stdout);
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); break; }
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        {
            Win win (w, h); clap_window cw { api, {} }; cw.x11 = win.w;
            in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pumpUi ({ &in }, 150);
        }
        pumpUi ({ &in }, 100);
        if (hideFirst) in.gui->hide (in.p);
        in.gui->destroy (in.p);
        pumpUi ({ &in }, 50);
    }
    in.close();
    return true;
}
#endif

#ifndef _WIN32
// A host window that takes over the showing of the windows inside it, as GTK's socket does (Ardour):
// X asks the host to show the plugin's window, and the host answers only when it is back in its own
// event loop. A plugin that waits for its window to be shown, inside the call that opens it, then
// freezes the host for good.
struct SocketWin : public Win
{
    using Win::Win;
    void redirect() { XSelectInput (dpy(), w, SubstructureRedirectMask | SubstructureNotifyMask); XSync (dpy(), False); }
    int asked = 0;
    void answer()
    {
        while (XPending (dpy()))
        {
            XEvent e; XNextEvent (dpy(), &e);
            if (e.type == MapRequest) { ++asked; XMapWindow (dpy(), e.xmaprequest.window); }
            else if (e.type == ConfigureRequest)
            {
                const auto& c = e.xconfigurerequest;
                XWindowChanges ch { c.x, c.y, c.width, c.height, c.border_width, c.above, c.detail };
                XConfigureWindow (dpy(), c.window, (unsigned) c.value_mask, &ch);
            }
        }
        XSync (dpy(), False);
    }
    // the plugin's window inside this one: shown, in the corner, and of the size asked for
    bool childIsRight (unsigned wd, unsigned ht)
    {
        Window root, parent, *kids = nullptr; unsigned n = 0;
        if (! XQueryTree (dpy(), w, &root, &parent, &kids, &n) || n == 0) { printf ("  no window of the plugin inside the host's\n"); return false; }
        XWindowAttributes a {}; XGetWindowAttributes (dpy(), kids[n - 1], &a); XFree (kids);
        printf ("  the plugin's window: %s, at %d,%d, %dx%d (asked %ux%u); the host was asked to show it %d time(s)\n",
                a.map_state == IsViewable ? "shown" : "NOT shown", a.x, a.y, a.width, a.height, wd, ht, asked);
        return a.map_state == IsViewable && a.x == 0 && a.y == 0 && a.width == (int) wd && a.height == (int) ht;
    }
};
// a host that hangs says nothing: end the program instead
struct HangGuard
{
    explicit HangGuard (unsigned seconds) { signal (SIGALRM, [] (int) { const char m[] = "  FAIL the plugin never came back: the host is frozen\n"; (void) ! write (1, m, sizeof (m) - 1); _exit (1); }); alarm (seconds); }
    ~HangGuard() { alarm (0); }
};

static bool hostGuiGtkSocket()
{
    const char* H = "gui-gtk-socket";
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
    Inst in; if (! in.open()) return false;
    for (int opening = 0; opening < 2; ++opening)
    {
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); break; }
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        SocketWin win (w, h); win.redirect(); clap_window cw { api, {} }; cw.x11 = win.w;
        fflush (stdout);
        {
            HangGuard guard (30);
            in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
            auto t0 = Clock::now();
            while (ms (t0, Clock::now()) < 600.0) { in.service(); pumpTimers(); win.answer(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
        }
        if (! win.childIsRight (w, h)) fail (H, "the plugin's window is not shown in the host's");
        in.gui->hide (in.p); in.gui->destroy (in.p);
        pumpUi ({ &in }, 30);
    }
    in.close();
    return true;
}
#endif

#ifndef _WIN32
// Runs the host as a click-to-focus window manager over it does: at each press it holds the pointer for
// a moment, gives a window the keyboard if there is one to give it to, then lets the click through.
static void pumpClickToFocus (Inst& in, Window focusTo, double msTotal)
{
    auto t0 = Clock::now();
    do
    {
        in.service(); pumpTimers();
        while (XPending (dpy()))
        {
            XEvent e; XNextEvent (dpy(), &e);
            if (e.type != ButtonPress) continue;
            std::this_thread::sleep_for (std::chrono::milliseconds (3));
            if (focusTo != None) XSetInputFocus (dpy(), focusTo, RevertToPointerRoot, CurrentTime);
            XAllowEvents (dpy(), ReplayPointer, e.xbutton.time); XSync (dpy(), False);
        }
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    } while (ms (t0, Clock::now()) < msTotal);
}

static std::vector<double> paramValues (Inst& in)
{
    std::vector<double> v;
    for (uint32_t i = 0; i < in.params->count (in.p); ++i)
    {
        clap_param_info info {}; double x = 0.0;
        if (in.params->get_info (in.p, i, &info)) in.params->get_value (in.p, info.id, &x);
        v.push_back (x);
    }
    return v;
}

// A tap shorter than the time a window manager takes to pass a click on: it holds the pointer for a
// moment at each press (click to focus), then lets the click through. The tab under the pointer must
// move once per tap (SDL heard the tap twice and the tab went down and up again).
static bool hostGuiQuickTap()
{
    const char* H = "gui-quick-tap";
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    int ev, er, maj, mnr;
    if (! XTestQueryExtension (dpy(), &ev, &er, &maj, &mnr)) { printf ("  no XTest: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    bool ok = true;
    {
        Win win (w, h); clap_window cw { api, {} }; cw.x11 = win.w;
        XGrabButton (dpy(), 1, AnyModifier, win.w, False, ButtonPressMask, GrabModeSync, GrabModeAsync, None, None);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, None, msTotal); };
        pump (800);
        int rx = 0, ry = 0; { Window c; XTranslateCoordinates (dpy(), win.w, DefaultRootWindow (dpy()), 0, 0, &rx, &ry, &c); }
        const int x = rx + (int) std::lround (w * 0.244), y = ry + (int) std::lround (h * 0.424);   // Swell, Flute 8'
        XTestFakeMotionEvent (dpy(), -1, x, y, 0); XSync (dpy(), False); pump (200);
        for (int held : { 100, 0, 0, 0, 0, 10, 10 })
        {
            const auto before = paramValues (in);
            XTestFakeButtonEvent (dpy(), 1, True, 0); XSync (dpy(), False);
            if (held > 0) pump (held);
            XTestFakeButtonEvent (dpy(), 1, False, 0); XSync (dpy(), False);
            pump (400);
            const auto after = paramValues (in);
            int moved = 0; for (size_t i = 0; i < before.size() && i < after.size(); ++i) moved += before[i] != after[i];
            printf ("  tap of %3d ms: %d control(s) moved\n", held, moved); fflush (stdout);
            if (moved != 1) { fail (H, held == 100 ? "no tab under the pointer (has the panel's layout changed?)" : "a quick tap did not move the tab once"); ok = false; break; }
        }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 30);
    }
    in.close();
    return ok;
}

// A lever dragged by a click that also gives the window the keyboard, on past the window's edge and
// around it: the lever must follow the pointer out there too, and be let go of there.
static bool hostGuiDragOutside()
{
    const char* H = "gui-drag-outside";
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    int ev, er, maj, mnr;
    if (! XTestQueryExtension (dpy(), &ev, &er, &maj, &mnr)) { printf ("  no XTest: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    bool ok = true;
    {
        Win win (w, h); clap_window cw { api, {} }; cw.x11 = win.w;
        XGrabButton (dpy(), 1, AnyModifier, win.w, False, ButtonPressMask, GrabModeSync, GrabModeAsync, None, None);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        Window plugin = None;   // hosts pass the keyboard on to the plugin's own window
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, plugin, msTotal); };
        pump (800);
        { Window root, parent, *kids = nullptr; unsigned n = 0; if (XQueryTree (dpy(), win.w, &root, &parent, &kids, &n) && n > 0) plugin = kids[n - 1]; if (kids) XFree (kids); }
        int rx = 0, ry = 0; { Window c; XTranslateCoordinates (dpy(), win.w, DefaultRootWindow (dpy()), 0, 0, &rx, &ry, &c); }
        const int below = ry + (int) h + 25;
        if (below >= DisplayHeight (dpy(), DefaultScreen (dpy()))) printf ("  no room below the window on this screen: skipped\n");
        else for (int turn = 0; turn < 2; ++turn)
        {
            // the plugin has the keyboard, then the host takes it back
            if (plugin != None) { XSetInputFocus (dpy(), plugin, RevertToPointerRoot, CurrentTime); XSync (dpy(), False); pump (150); }
            XSetInputFocus (dpy(), win.w, RevertToPointerRoot, CurrentTime); XSync (dpy(), False); pump (300);
            int px = rx + (int) std::lround (w * 0.773), py = ry + (int) std::lround (h * 0.070);   // Master
            auto moveTo = [&] (int tx, int ty) {
                for (int i = 1; i <= 12; ++i) { XTestFakeMotionEvent (dpy(), -1, px + (tx - px) * i / 12, py + (ty - py) * i / 12, 0); XSync (dpy(), False); pump (15); }
                px = tx; py = ty;
            };
            XTestFakeMotionEvent (dpy(), -1, px, py, 0); XSync (dpy(), False); pump (200);
            const auto before = paramValues (in);
            XTestFakeButtonEvent (dpy(), 1, True, 0); XSync (dpy(), False); pump (100);
            moveTo (px, below);                                  // out of the window
            moveTo (px - (int) (w * 0.1), below);                // and on along it: the lever goes all the way down
            XTestFakeButtonEvent (dpy(), 1, False, 0); XSync (dpy(), False); pump (150);
            const auto dragged = paramValues (in);
            moveTo (px + (int) (w * 0.1), ry + (int) std::lround (h * 0.070)); pump (150);   // back over the lever, button up
            const auto after = paramValues (in);
            int moved = 0, still = 0; double value = 1.0;
            for (size_t i = 0; i < before.size() && i < after.size(); ++i) { if (before[i] != dragged[i]) { ++moved; value = dragged[i]; } still += after[i] != dragged[i]; }
            printf ("  dragged out of the window: %d control(s) moved, to %.2f; %d moved after letting go\n", moved, value, still); fflush (stdout);
            if (turn == 0 && (moved != 1 || value > 0.01)) { fail (H, "the lever did not follow the pointer outside the window"); ok = false; }
            if (still != 0) { fail (H, "the lever went on following after the button was let go of outside"); ok = false; }
            if (! ok) break;
        }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 30);
    }
    in.close();
    return ok;
}
#endif

// (invalid) Teardown shortcuts: plugin destroyed with its window still created and shown, while
// still active, and while processing (CLAP wants gui.destroy, stop_processing and deactivate first).
static bool hostCarelessTeardown()
{
    const char* H = "careless-teardown (invalid)";
#ifndef _WIN32
    const bool gui = dpy() != nullptr;
    const char* api = CLAP_WINDOW_API_X11;
#else
    const bool gui = true; const char* api = CLAP_WINDOW_API_WIN32;
#endif
    for (int c = 0; c < 3; ++c)
    {
        printf ("  case: %s\n", c == 0 ? "destroy with the window open" : c == 1 ? "destroy while active" : "destroy while processing"); fflush (stdout);
        Inst in; if (! in.open()) return false;
        activate (in);
        Bufs b; Rng r (11);
        tAudioThread = true; in.p->start_processing (in.p);
        for (int i = 0; i < 20; ++i) playBlock (in, b, r, 256);
        tAudioThread = false;
        if (c != 2) { tAudioThread = true; in.p->stop_processing (in.p); tAudioThread = false; }
#ifndef _WIN32
        std::unique_ptr<Win> win;
        if (c == 0 && gui && in.gui->create (in.p, api, false))
        {
            uint32_t w, h; in.gui->get_size (in.p, &w, &h); win = std::make_unique<Win> (w, h);
            clap_window cw { api, {} }; cw.x11 = win->w; in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pumpUi ({ &in }, 100);
        }
#endif
        if (c == 0) in.p->deactivate (in.p);
        in.close();
        pumpUi ({}, 30);
    }
    (void) H; (void) gui; (void) api;
    return true;
}

// (invalid) Events out of time order and past the block, as some buggy hosts send them.
static bool hostUnsortedEvents()
{
    const char* H = "unsorted-events (invalid)";
    Inst in; if (! in.open()) return false;
    activate (in);
    bool bad = false;
    std::thread ([&] {
        tAudioThread = true; in.p->start_processing (in.p); Bufs b; Rng r (12);
        for (int blk = 0; blk < 400; ++blk)
        {
            EvList ev;
            for (int k = 0; k < 30; ++k) { if (r() % 2) ev.note (r() % 2, (int) (r() % 3), 36 + (int) (r() % 61), r() % 2000); else ev.param (in.ids[r() % in.ids.size()], (r() % 3) * 0.5, r() % 2000); }
            process (in, b, 256, &ev);
            if (! b.finite (256)) bad = true;
        }
        in.p->stop_processing (in.p);
    }).join();
    in.p->deactivate (in.p); in.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

#ifndef _WIN32
// Two instances on a Linux host, the first one deleted (as a user removing a track): the plugin
// window and every message-thread job (program changes, MIDI learn, presets) of the instance left
// only run from a host timer, so it must still have one. Then MIDI program change on the survivor,
// which is applied on the message thread.
static bool hostFirstInstanceDeleted()
{
    const char* H = "first-instance-deleted";
    Inst a, b; if (! a.open() || ! b.open()) return false;
    printf ("  timers: first instance %d, second %d\n", a.timers(), b.timers());
    activate (b);
    auto probe = [&] (const char* when, uint8_t program)
    {
        // a program change on the audio thread, then the main loop runs for half a second
        std::vector<double> before; for (auto id : b.ids) { double v = 0; b.params->get_value (b.p, id, &v); before.push_back (v); }
        std::thread ([&] { tAudioThread = true; b.p->start_processing (b.p); Bufs bf; EvList ev;
                           clap_event_midi m {}; m.header = { sizeof m, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; m.data[0] = 0xc0; m.data[1] = program; ev.add (m);
                           process (b, bf, 256, &ev); b.p->stop_processing (b.p); }).join();
        const int calls0 = gTimerCalls.load();
        pumpUi ({ &a, &b }, 500);
        int changed = 0; for (size_t i = 0; i < b.ids.size(); ++i) { double v = 0; b.params->get_value (b.p, b.ids[i], &v); if (v != before[i]) ++changed; }
        printf ("  %s: host timer calls %d, parameters changed by the program change %d\n", when, gTimerCalls.load() - calls0, changed);
        return changed;
    };
    const int withBoth = probe ("both instances", 2);
    a.close();
    printf ("  first instance deleted: timers left for the second %d\n", b.timers());
    const int alone = probe ("second instance alone", 4);
    b.p->deactivate (b.p); b.close();
    printf ("  timers the plugin unregistered without owning them %d\n", gUnknownTimers.load());
    bool ok = true;
    if (withBoth > 0 && alone == 0) { fail (H, "after the first instance was deleted the second one's message thread stopped (no host timer)"); ok = false; }
    if (gUnknownTimers.load() > 0) { fail (H, "the plugin unregistered a timer it never registered"); ok = false; }
    return ok;
}
#endif

// Two copies of the plugin's file in one DAW, each with its window open: the VST3 and the CLAP together,
// or two versions side by side. Each copy brings its own window library, and the names it gives the
// system (window classes, X11 atoms, on the Mac the Objective-C classes) must not collide with the
// other's. The second file is a copy of the first, or ZOO_SECOND (another version of SSO-25.clap).
static std::string gModulePath;
static bool hostTwoCopies()
{
    const char* H = "two-copies";
#ifndef _WIN32
    if (! dpy()) { printf ("  no X display: skipped\n"); return true; }
    const char* api = CLAP_WINDOW_API_X11;
#else
    const char* api = CLAP_WINDOW_API_WIN32;
#endif
    std::string second = getenv ("ZOO_SECOND") ? getenv ("ZOO_SECOND") : "";
    std::error_code ec; std::filesystem::path made;
    if (second.empty())
    {
        made = std::filesystem::temp_directory_path (ec) / ("sso25-second-" + std::to_string (Clock::now().time_since_epoch().count()) + ".clap");
        if (! std::filesystem::copy_file (gModulePath, made, ec)) { fail (H, "could not copy the plugin: " + ec.message()); return false; }
        second = made.string();
    }
    void* lib2 = dlopen (second.c_str(), RTLD_NOW);
    auto* entry2 = lib2 ? (const clap_plugin_entry*) dlsym (lib2, "clap_entry") : nullptr;
    if (! entry2 || ! entry2->init (second.c_str())) { fail (H, "the second copy did not load"); return false; }
    auto* factory1 = gFactory; auto* factory2 = (const clap_plugin_factory*) entry2->get_factory (CLAP_PLUGIN_FACTORY_ID);
    bool ok = true;
    {
        Inst a, b;
        const bool openA = a.open(); gFactory = factory2; const bool openB = b.open(); gFactory = factory1;
        if (! openA || ! openB) { fail (H, "an instance did not open"); return false; }
        activate (a); activate (b);
        std::atomic<bool> stop { false }, bad { false };
        std::thread audio ([&] { tAudioThread = true; a.p->start_processing (a.p); b.p->start_processing (b.p); Bufs x; Rng r (12);
                                 while (! stop)
                                 {
                                     // notes only: a control that shows or hides a panel would change the window's size
                                     for (auto* in : { &a, &b }) { EvList ev; if (r() % 16 == 0) ev.note (r() % 2, (int) (r() % 3), 48 + (int) (r() % 25)); process (*in, x, 256, &ev); if (! x.finite (256)) bad = true; }
                                     std::this_thread::sleep_for (std::chrono::milliseconds (1));
                                 }
                                 a.p->stop_processing (a.p); b.p->stop_processing (b.p); });
        auto show = [&] (Inst& in) -> HostWin
        {
            uint32_t w = 0, h = 0; HostWin win {};
            if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); ok = false; return win; }
            in.gui->set_scale (in.p, 1.0); in.gui->get_size (in.p, &w, &h);
            win = makeHostWin (w, h); auto cw = clapWin (api, win);
            if (! in.gui->set_parent (in.p, &cw)) { fail (H, "set_parent failed"); ok = false; }
            in.gui->show (in.p);
            return win;
        };
        auto check = [&] (const char* what, HostWin win)
        {
            const auto h = hostSize (win), c = childSize (win);
            printf ("  %-34s host window %dx%d, plugin window %dx%d\n", what, h.w, h.h, c.w, c.h); fflush (stdout);
            if (c.w < 100 || ! closeTo (h.w, c.w) || ! closeTo (h.h, c.h)) { fail (H, std::string (what) + ": the plugin window does not fill the host's"); ok = false; }
        };
        for (int round = 0; round < 2; ++round)
        {
            // the first copy's window opened first, then the second's; closed in that order, then in the other
            HostWin wa = show (a); pumpUi ({ &a, &b }, 400); HostWin wb = show (b); pumpUi ({ &a, &b }, gSecs * 1000.0);
            check ("first copy, both windows open", wa); check ("second copy, both windows open", wb);
            Inst& one = round == 0 ? a : b; Inst& other = round == 0 ? b : a;
            one.gui->hide (one.p); one.gui->destroy (one.p); destroyHostWin (round == 0 ? wa : wb); pumpUi ({ &a, &b }, 500);
            check ("the other window after one closed", round == 0 ? wb : wa);
            other.gui->hide (other.p); other.gui->destroy (other.p); destroyHostWin (round == 0 ? wb : wa); pumpUi ({ &a, &b }, 50);
        }
        stop = true; audio.join();
        if (bad) { fail (H, "non-finite output"); ok = false; }
        a.p->deactivate (a.p); b.p->deactivate (b.p); pumpUi ({ &a, &b }, 20);
        b.close();
        // the second copy leaves the DAW; the first goes on, and opens its window again
        entry2->deinit();
        HostWin wa = show (a); pumpUi ({ &a }, 500); check ("first copy after the second left", wa);
        a.gui->hide (a.p); a.gui->destroy (a.p); destroyHostWin (wa); pumpUi ({ &a }, 20);
        a.close();
    }
    if (! made.empty()) std::filesystem::remove (made, ec);   // (Windows keeps a loaded file: left in the temporary folder)
    return ok;
}

struct HostDef { const char* name; const char* what; std::function<bool()> fn; };
static std::vector<HostDef> gHosts = {
    { "threaded", "audio thread plays while the main thread saves/loads state, reads values, services timers", hostThreaded },
    { "worker-pool", "each block on a different worker thread, start/stop_processing there", hostWorkerPool },
    { "parallel-instances", "6 instances on 6 audio threads, states moved between them", hostParallel },
    { "instance-churn", "instances made, played and destroyed while another plays", hostChurn },
    { "reactivation", "deactivate/activate with new rates and block sizes, notes held", hostReactivation },
    { "bare-host", "a host with no extensions at all", hostBare },
    { "clap-events", "note ids, expressions, chokes, MIDI 1/2, sysex, param mod, odd transports", hostClapEvents },
    { "gui", "window created/shown/hidden/resized/scaled/destroyed while playing, two windows", hostGui },
    { "gui-resize", "window resized by the host's frame, the plugin's Size choice and its resize corner", hostGuiResize },
    { "gui-resize-sync", "gui-resize with a host that resizes and calls set_size inside request_resize (Bitwig-like)", [] { gSyncResize = true; return hostGuiResize(); } },
#ifndef _WIN32
    { "first-instance-deleted", "two instances, the first deleted: the second must keep its host timer (Linux)", hostFirstInstanceDeleted },
#endif
#ifndef _WIN32
#ifndef _WIN32
    { "gui-daw-window", "window in a DAW-like layout (toolbar, WM placement), the DAW window moved, area moved and floated", hostGuiDawWindow },
#endif
    { "gui-parent-gone", "the host destroys its window before gui.destroy", hostGuiParentGone },
    { "gui-gtk-socket", "a host window that shows the plugin's only from its own event loop (Ardour, GTK)", hostGuiGtkSocket },
    { "gui-quick-tap", "taps shorter than a window manager's click to focus: a tab moves once per tap", hostGuiQuickTap },
    { "gui-drag-outside", "a lever dragged by the click that gives the window the keyboard, out of the window and around it", hostGuiDragOutside },
#endif
    { "two-copies", "two copies of the plugin's file loaded together (VST3 and CLAP, or two versions), both windows open", hostTwoCopies },
    { "careless-teardown", "(invalid) plugin destroyed with its window open, while active, while processing", hostCarelessTeardown },
    { "unsorted-events", "(invalid) events out of time order and past the block", hostUnsortedEvents },
};

static int runOne (const HostDef& h)
{
    printf ("== %s: %s\n", h.name, h.what); fflush (stdout);
    const int before = gFailures.load(), wrong = gWrongThread.load();
    bool ok = h.fn() && gFailures.load() == before;
    if (gWrongThread.load() != wrong && std::string (h.what).rfind ("(invalid)", 0) != 0)
    { printf ("  FAIL in %s: %d host calls from the wrong thread (a plugin bug)\n", h.name, gWrongThread.load() - wrong); ok = false; }
    printf ("%s %s\n", ok ? "PASS" : "FAIL", h.name); fflush (stdout);
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    if (argc < 3) { printf ("usage: ClapZoo <plugin.clap> list|all|<host> [seconds]\n"); return 1; }
    const std::string mode = argv[2];
    if (argc > 3) gSecs = atof (argv[3]);
    if (mode == "list") { for (auto& h : gHosts) printf ("%-20s %s\n", h.name, h.what); return 0; }
    if (mode == "all")
    {
        int failed = 0;
        for (auto& h : gHosts)
        {
            // each host in a process of its own: a crash names its host, and the others still run
            const std::string cmd = "\"" + std::string (argv[0]) + "\" \"" + argv[1] + "\" " + h.name + " " + std::to_string (gSecs);
            fflush (stdout);
#ifdef _WIN32
            // cmd.exe: the program by its full path, and the whole line in one more pair of quotes
            char self[MAX_PATH] {}; GetModuleFileNameA (nullptr, self, MAX_PATH);
            const std::string line = "\"\"" + std::string (self) + cmd.substr (cmd.find ('"', 1)) + "\"";
            const int st = std::system (line.c_str());
#else
            const int st = std::system (cmd.c_str());
#endif
#ifndef _WIN32
            if (WIFSIGNALED (st) || (WIFEXITED (st) && WEXITSTATUS (st) > 128)) { printf ("FAIL %s: crashed\n", h.name); ++failed; }
            else if (! WIFEXITED (st) || WEXITSTATUS (st) != 0) { if (WEXITSTATUS (st) != 1) printf ("FAIL %s: exit code %d\n", h.name, WEXITSTATUS (st)); ++failed; }
#else
            if (st != 0) { if (st != 1) printf ("FAIL %s: exit code %d (crashed)\n", h.name, st); ++failed; }
#endif
        }
        printf ("zoo: %d hosts, %d failed\n", (int) gHosts.size(), failed);
        return failed == 0 ? 0 : 2;
    }
    gModulePath = argv[1];
    void* lib = dlopen (argv[1], RTLD_NOW);
    if (! lib) { printf ("cannot load %s\n", argv[1]); return 2; }
    auto* entry = (const clap_plugin_entry*) dlsym (lib, "clap_entry");
    if (! entry || ! entry->init (argv[1])) { printf ("no clap_entry\n"); return 2; }
    gFactory = (const clap_plugin_factory*) entry->get_factory (CLAP_PLUGIN_FACTORY_ID);
    if (! gFactory || gFactory->get_plugin_count (gFactory) < 1) { printf ("no plugin\n"); return 2; }
    gPluginId = gFactory->get_plugin_descriptor (gFactory, 0)->id;
    int rc = -1;
    for (auto& h : gHosts) if (mode == h.name) { rc = runOne (h); break; }
    if (rc < 0) { printf ("no host called %s\n", mode.c_str()); rc = 1; }
    pumpUi ({}, 10);
    entry->deinit();
    return rc;
}
