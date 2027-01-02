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
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#define SSO25_TEST_MOUSE
#include "zoo_common.h"
#if defined(_WIN32)
static const char* const api = CLAP_WINDOW_API_WIN32;
static clap_window clapWin (HostWin x) { clap_window cw { api, {} }; cw.win32 = x; return cw; }
#elif defined(__APPLE__)
static const char* const api = CLAP_WINDOW_API_COCOA;
static clap_window clapWin (HostWin x) { clap_window cw { api, {} }; cw.cocoa = x; return cw; }
#else
static const char* const api = CLAP_WINDOW_API_X11;
static clap_window clapWin (HostWin x) { clap_window cw { api, {} }; cw.x11 = x; return cw; }
#endif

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
static std::atomic<int> gMarkedDirty { 0 };   // "there is something to save", said by the plugin
static clap_host_state hostStateExt { [] (const clap_host*) { mainOnly ("state.mark_dirty"); ++gMarkedDirty; } };
static clap_host_latency hostLatency { [] (const clap_host*) { mainOnly ("latency.changed"); } };
static clap_host_tail hostTail { [] (const clap_host*) { if (! tAudioThread) wrongThread ("tail.changed", "a thread that is not the audio thread"); } };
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
    if (! strcmp (id, CLAP_EXT_TAIL)) return &hostTail;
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
    std::vector<float> c[8];
    Bufs() { for (auto& v : c) v.assign (16384, 0.0f); }
    bool finite (uint32_t n) const { for (auto& v : c) for (uint32_t i = 0; i < n; ++i) if (! std::isfinite (v[i]) || std::fabs (v[i]) > 64.0f) return false; return true; }
};

static void process (Inst& in, Bufs& b, uint32_t n, EvList* ev = nullptr, uint32_t ports = 4, const clap_event_transport* tr = nullptr)
{
    float* ch[4][2]; clap_audio_buffer out[4] {};
    for (int i = 0; i < 4; ++i) { ch[i][0] = b.c[i * 2].data(); ch[i][1] = b.c[i * 2 + 1].data(); out[i].data32 = ch[i]; out[i].channel_count = 2; }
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

static void pumpUi (std::vector<Inst*> ins, double msTotal)
{
    auto t0 = Clock::now();
    do { for (auto* i : ins) i->service(); pumpTimers(); pumpWindows(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
    while (ms (t0, Clock::now()) < msTotal);
}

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
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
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
            auto cw = clapWin (win.w);
            if (! in.gui->set_parent (in.p, &cw)) fail (H, "set_parent failed");
            in.gui->show (in.p); pumpUi ({ &in }, 120);
#ifdef __APPLE__   // is it really drawn, in every quarter of its window?
            if (opened < 2)
            {
                double spread = 0; const auto d0 = Clock::now();
                do { pumpUi ({ &in }, 200); spread = panelSpread (win.w); } while (spread >= 0 && spread < 3.0 && ms (d0, Clock::now()) < 8000.0);
                printf ("  panel drawn: brightness spread %.1f in its emptiest quarter, %.0f ms after opening\n", spread, ms (d0, Clock::now()) + 120.0); fflush (stdout);
                if (spread >= 0 && spread < 3.0) fail (H, "the panel is not drawn");
            }
#endif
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
                Win a (w, h), c (w, h); auto wa = clapWin (a.w), wc = clapWin (c.w);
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
static std::vector<std::pair<uint32_t, uint32_t>> takeResizeRequests()
{ std::lock_guard<std::mutex> l (gResizeLock); auto r = gResizeRequests; gResizeRequests.clear(); return r; }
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
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    bool ok = true;
    double baseWidth = 0.0;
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
        if (hasHints && hints.aspect_ratio_width > 0) { baseWidth = hints.aspect_ratio_width; openScale = w0 / gGuiScale / baseWidth; }
        HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (x);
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
        // a size other than the one it opens at (that depends on the screen, and on a Mac with a small one this host makes
        // it larger once its first window is open): chosen when the panel tells its size, read a moment after that
        setenv ("SSO25_TEST_SCALE", "1.25", 1);
        Inst in; if (! in.open()) return false;
        in.gui->create (in.p, api, false); in.gui->set_scale (in.p, gGuiScale);
        uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
        if (baseWidth > 0) openScale = w0 / gGuiScale / baseWidth;
        if (std::fabs (openScale - 1.25) < 0.05) setenv ("SSO25_TEST_SCALE", "1.5", 1);
        HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (x);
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
        if (! mouseCan()) printf ("  the mouse cannot be moved from here: corner drag skipped\n");
        else
        {
            Inst in; if (! in.open()) return false;
            in.gui->create (in.p, api, false); in.gui->set_scale (in.p, gGuiScale);
            uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
            HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (x);
            if (gSyncResize) gResizeNow = [&in, x] (uint32_t w, uint32_t h) { resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h); };
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pump (in, x, 1000);
            takeResizeRequests();
            // where the host window is on the screen (a window manager places it, and frames it)
            const auto [rx, ry] = screenPos (x);
            if (const Sz s = screenSize(); rx + (int) w0 + 240 > s.w || ry + (int) h0 + 160 > s.h) printf ("  (the corner is dragged as far as the %dx%d screen goes)\n", s.w, s.h);
            int px = rx + (int) w0 - 4, py = ry + (int) h0 - 4, requests = 0;
            for (int i = 0; i <= 10; ++i) { mouseTo (px - 100 + i * 10, py - 100 + i * 10, false); pump (in, x, 30); }   // the pointer comes in
            mouseButton (px, py, true); pump (in, x, 100);
            for (int i = 1; i <= 20; ++i) { mouseTo (px + i * 12, py + i * 8, true); requests += followRequests (in, x); pumpUi ({ &in }, 25); }
            mouseButton (px + 240, py + 160, false);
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

// A Windows laptop with its screen at 150 %, in Bitwig Studio: the panel opened too small, and smaller again at every
// opening. A host like it: gives the scale, makes its window as large as it is told, follows every request inside the
// call (also those made while the plugin's window is being made) and then hands over its window's size. The panel must
// have the size it said before the window, at every opening. It shows the fault on Windows with the screen at 150 % and
// ZOO_GUI_SCALE=1.5 (there the plugin hears of its size while its window is being made); elsewhere it is a guard.
static bool hostGuiOpeningScale()
{
    const char* H = "gui-opening-scale";
#ifdef _WIN32   // as a DAW does: otherwise Windows says that every screen is at 100 %, and enlarges the picture
    if (auto* aware = (BOOL (WINAPI*) (HANDLE)) (void*) GetProcAddress (GetModuleHandleA ("user32.dll"), "SetProcessDpiAwarenessContext")) aware ((HANDLE) (intptr_t) -4);
#endif
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    bool ok = true;
    Inst in; if (! in.open()) return false;
    if (! in.gui) { fail (H, "no gui"); in.close(); return false; }
    uint32_t firstW = 0, firstH = 0;
    for (int opening = 0; opening < 4; ++opening)
    {
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); ok = false; break; }
        in.gui->set_scale (in.p, gGuiScale);
        uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
        if (opening == 0) { firstW = w0; firstH = h0; }
        HostWin x = makeHostWin (w0, h0); clap_window cw = clapWin (x);
        takeResizeRequests(); gResizedNow = 0;
        gResizeNow = [&in, x] (uint32_t w, uint32_t h) { resizeHostWin (x, w, h); in.gui->set_size (in.p, w, h); };
        in.gui->set_parent (in.p, &cw);
        const int whileOpening = gResizedNow.exchange (0);
        { const Sz s = hostSize (x); in.gui->set_size (in.p, (uint32_t) s.w, (uint32_t) s.h); }
        in.gui->show (in.p);
        auto t0 = Clock::now(); do { followRequests (in, x); pumpUi ({ &in }, 10); } while (ms (t0, Clock::now()) < 800.0);
        uint32_t gw = 0, gh = 0; in.gui->get_size (in.p, &gw, &gh);
        const Sz host = hostSize (x), plug = childSize (x);
        printf ("  opening %d: told %ux%u; then host window %dx%d, plugin window %dx%d, get_size %ux%u (%d requests while it opened)\n", opening + 1, w0, h0, host.w, host.h, plug.w, plug.h, gw, gh, whileOpening); fflush (stdout);
        if (! closeTo (host.w, plug.w) || ! closeTo (host.h, plug.h) || ! closeTo ((int) gw, plug.w) || ! closeTo ((int) gh, plug.h))
        { fail (H, "opening " + std::to_string (opening + 1) + ": the host window, the plugin window and get_size disagree"); ok = false; }
        if (std::abs (plug.w - (int) firstW) > 3 || std::abs (plug.h - (int) firstH) > 3)
        {
            fail (H, "opening " + std::to_string (opening + 1) + ": the panel is " + std::to_string (plug.w) + "x" + std::to_string (plug.h)
                         + " and not " + std::to_string (firstW) + "x" + std::to_string (firstH));
            ok = false;
        }
        gResizeNow = nullptr; in.gui->hide (in.p); in.gui->destroy (in.p); destroyHostWin (x); pumpUi ({ &in }, 30);
    }
    gResizeNow = nullptr; in.close();
    return ok;
}

#ifdef _WIN32
// A DAW that leaves the scaling of its windows to Windows, as this program does: the plugin must not change that. Until
// 0.8.5 it did when its window was made, and the windows the DAW made after that were drawn for another scale.
static bool hostGuiScalingOfTheDaw()
{
    const char* H = "gui-scaling-of-the-daw";
    using GetAwareness = HRESULT (WINAPI*) (HANDLE, int*);
    auto* awarenessOf = (GetAwareness) (void*) GetProcAddress (LoadLibraryA ("shcore.dll"), "GetProcessDpiAwareness");
    auto awareness = [&] { int a = -1; if (awarenessOf) awarenessOf (nullptr, &a); return a; };   // 0: Windows scales the windows
    const int before = awareness();
    HostWin x = makeHostWin (960, 540);
    Inst in; if (! in.open()) return false;
    if (! in.gui) { fail (H, "no gui"); in.close(); return false; }
    const int loaded = awareness();

    in.gui->create (in.p, api, false);
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    clap_window cw = clapWin (x);
    in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pumpUi ({ &in }, 300);
    const Sz plug = childSize (x);
    const int shown = awareness();
    printf ("  scaling (0 is Windows'): %d before the plugin, %d with it loaded, %d with its window; the panel %dx%d of %ux%u\n", before, loaded, shown, plug.w, plug.h, w, h);
    in.gui->hide (in.p); in.gui->destroy (in.p); destroyHostWin (x); pumpUi ({ &in }, 30); in.close();

    bool ok = true;
    if (before != 0) { fail (H, "this program does not leave its scaling to Windows: nothing was tested"); ok = false; }
    if (loaded != before || shown != before) { fail (H, "the plugin changed how the DAW's windows are scaled"); ok = false; }
    if (! closeTo (plug.w, (int) w) || ! closeTo (plug.h, (int) h)) { fail (H, "the panel does not have its size"); ok = false; }
    return ok;
}
#endif

#ifdef _WIN32
// Windows reports of 0.8.5 (issues #168 and #169: a second, blank window, the DAW closing). A DAW has messages of its own
// waiting while it opens the plugin's window (a click, a timer, "show the window"). They are the DAW's to hand out, once
// the plugin has returned: handed out from inside the plugin, the DAW does the next thing in the middle of this one.
static bool hostGuiDawMessages()
{
    const char* H = "gui-daw-messages";
    static int handedOut; handedOut = 0;
    static WNDPROC before;
    HostWin x = makeHostWin (960, 540);
    before = (WNDPROC) SetWindowLongPtrA (x, GWLP_WNDPROC, (LONG_PTR) (WNDPROC) [] (HWND w, UINT m, WPARAM wp, LPARAM lp) -> LRESULT
    { if (m == WM_APP + 77) { ++handedOut; return 0; } return CallWindowProcA (before, w, m, wp, lp); });
    Inst in; if (! in.open()) return false;
    if (! in.gui) { fail (H, "no gui"); in.close(); return false; }

    bool ok = true;
    for (int round = 0; round < 3; ++round)
    {
        clap_window cw = clapWin (x); uint32_t w = 0, h = 0;
        auto step = [&] (const char* what, auto&& call)
        {
            handedOut = 0; PostMessageA (x, WM_APP + 77, 0, 0);
            call();
            const int inside = handedOut;
            pumpUi ({ &in }, 30);
            if (inside) { printf ("  round %d, %s: the DAW's message was handed out inside the plugin\n", round, what); ok = false; }
            if (handedOut != 1) { fail (H, std::string ("the DAW's message was lost in ") + what); ok = false; }
        };
        step ("create", [&] { in.gui->create (in.p, api, false); });
        step ("get_size", [&] { in.gui->get_size (in.p, &w, &h); });
        step ("set_parent", [&] { in.gui->set_parent (in.p, &cw); });
        step ("show", [&] { in.gui->show (in.p); });
        step ("set_size", [&] { w = w * 3 / 4; h = h * 3 / 4; in.gui->adjust_size (in.p, &w, &h); in.gui->set_size (in.p, w, h); });
        pumpUi ({ &in }, 200);
        const Sz plug = childSize (x);
        if (! closeTo (plug.w, (int) w) || ! closeTo (plug.h, (int) h)) { fail (H, "the panel does not have its size"); ok = false; }
        step ("hide", [&] { in.gui->hide (in.p); });
        step ("destroy", [&] { in.gui->destroy (in.p); });
    }
    destroyHostWin (x); pumpUi ({ &in }, 30); in.close();
    if (! ok) fail (H, "the plugin hands out the DAW's messages");
    return ok;
}
#endif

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
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    bool ok = true;
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    in.gui->set_scale (in.p, gGuiScale);
    uint32_t w0 = 0, h0 = 0; in.gui->get_size (in.p, &w0, &h0);
    const int toolbar = 40;
    // the moves below and the corner drags must stay on the screen (xvfb-run's default screen is too small)
    const int sw = screenSize().w, sh = screenSize().h;
#ifdef __APPLE__   // the test machines' screens cannot be changed: a smaller panel instead
    if (sw < (int) w0 + 700 || sh < (int) h0 + 600) { w0 = (uint32_t) std::max (400, sw - 700); h0 = (uint32_t) std::max (200, sh - 600); in.gui->adjust_size (in.p, &w0, &h0); in.gui->set_size (in.p, w0, h0); in.gui->get_size (in.p, &w0, &h0); }
#endif
    if (sw < (int) w0 + 700 || sh < (int) h0 + 600)
    {
        printf ("  screen %dx%d too small for a %ux%u window moved around: skipped (xvfb-run -s \"-screen 0 2560x1600x24\")\n", sw, sh, w0, h0);
        in.gui->destroy (in.p); in.close(); return true;
    }
    auto topLevel = [&] (int x, int y) { return dawTop (x, y, (int) w0 + 20, (int) h0 + toolbar + 100); };
    HostWin top = topLevel (100, 60);
    HostWin area = dawArea (top, 10, toolbar, (int) w0, (int) h0);
    auto pump = [&] (double msTotal) { auto t0 = Clock::now(); do { followRequests (in, area); pumpUi ({ &in }, 10); } while (ms (t0, Clock::now()) < msTotal); };
    auto check = [&] (const std::string& what) {
        const Sz a = hostSize (area), plug = childSize (area);
        const auto [rx, ry] = screenPos (area);
        printf ("  %-40s area %dx%d at %d,%d on screen, plugin window %dx%d at %d,%d\n", what.c_str(), a.w, a.h, rx, ry, plug.w, plug.h, plug.x, plug.y); fflush (stdout);
        if (plug.x != 0 || plug.y != 0) { fail (H, what + ": the plugin window is not at the top left corner of its area"); ok = false; }
        if (! closeTo (plug.w, a.w) || ! closeTo (plug.h, a.h)) { fail (H, what + ": the plugin window does not fill its area"); ok = false; }
    };
    // the resize corner dragged 240 x 160 pixels: the plugin must ask for a bigger size, by about that much
    auto cornerDrag = [&] (const std::string& what) {
        if (! mouseCan()) { printf ("  the mouse cannot be moved from here: corner drag skipped\n"); return; }
        const Sz before = childSize (area);
        const auto [rx, ry] = screenPos (area);
        const int px = rx + before.w - 4, py = ry + before.h - 4;
        takeResizeRequests();
        int requests = 0;
        for (int i = 0; i <= 10; ++i) { mouseTo (px - 100 + i * 10, py - 100 + i * 10, false); pump (30); }
        mouseButton (px, py, true); pump (100);
        for (int i = 1; i <= 20; ++i) { mouseTo (px + i * 12, py + i * 8, true); requests += followRequests (in, area); pumpUi ({ &in }, 25); }
        mouseButton (px + 240, py + 160, false);
        auto t0 = Clock::now(); while (ms (t0, Clock::now()) < 600) { requests += followRequests (in, area); pumpUi ({ &in }, 10); }
        mouseTo (5, 5, false); pump (50);
        const Sz after = childSize (area);
        const int dw = after.w - before.w, dh = after.h - before.h;
        printf ("  %-40s %d resize requests, %dx%d -> %dx%d\n", (what + ": corner drag").c_str(), requests, before.w, before.h, after.w, after.h); fflush (stdout);
        // the panel keeps its shape: the bigger of the two moves wins (240 wide or 160 high), within 25%
        const bool followed = (dw > 180 && dw < 300) || (dh > 120 && dh < 200);
        if (requests == 0 || ! followed) { fail (H, what + ": corner drag of 240 x 160 resized the plugin by " + std::to_string (dw) + " x " + std::to_string (dh)); ok = false; }
        // back to the first size, as the host would after its own frame was dragged
        resizeHostWin (area, w0, h0); in.gui->set_size (in.p, w0, h0); pump (300);
    };

    clap_window cw = clapWin (area);
    in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pump (500);
    check ("opened in a DAW window at 100,60");
    cornerDrag ("opened");

    dawMoveTop (top, 400, 200); pump (300);
    check ("DAW window moved to 400,200");
    cornerDrag ("after the DAW window moved");

    dawMoveArea (area, 10, toolbar + 60); pump (300);
    check ("area moved down inside the DAW window");
    cornerDrag ("after the area moved");

    HostWin top2 = topLevel (250, 120);
    dawAreaInto (area, top2, 10, toolbar); pump (300);
    check ("area moved to another window (floated)");
    cornerDrag ("after the area was floated");

    // hidden and shown again, as a DAW does when its plugin window is closed and opened
    in.gui->hide (in.p); pump (100); in.gui->show (in.p); pump (300);
    check ("hidden and shown again");

    in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 20);
    destroyHostWin (area); destroyHostWin (top); destroyHostWin (top2);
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
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    for (int hideFirst = 0; hideFirst < 2; ++hideFirst)
    {
        printf ("  case: window destroyed, then %sgui.destroy\n", hideFirst ? "gui.hide and " : ""); fflush (stdout);
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); break; }
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        {
            Win win (w, h); auto cw = clapWin (win.w);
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

#ifdef __linux__   // about X11
static bool hostGuiGtkSocket()
{
    const char* H = "gui-gtk-socket";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    for (int opening = 0; opening < 2; ++opening)
    {
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); break; }
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        SocketWin win (w, h); win.redirect(); auto cw = clapWin (win.w);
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
// (The Mac has no such window manager: there the click goes straight on.)
static void grabClicks (HostWin w)
{
#ifdef __linux__
    XGrabButton (dpy(), 1, AnyModifier, w, False, ButtonPressMask, GrabModeSync, GrabModeAsync, None, None);
#else
    (void) w;
#endif
}
static void pumpClickToFocus (Inst& in, HostWin focusTo, double msTotal)
{
#ifndef __linux__
    (void) focusTo; pumpUi ({ &in }, msTotal);
#else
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
#endif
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
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    bool ok = true;
    {
        Win win (w, h); auto cw = clapWin (win.w);
        grabClicks (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, HostWin {}, msTotal); };
        pump (800);
        const auto [rx, ry] = screenPos (win.w);
        const int x = rx + (int) std::lround (w * 0.2335), y = ry + (int) std::lround (h * 0.19);   // Swell, Flute 8'
        mouseTo (x, y, false); pump (200);
        for (int held : { 100, 0, 0, 0, 0, 10, 10 })
        {
            const auto before = paramValues (in);
            mouseButton (x, y, true);
            if (held > 0) pump (held);
            mouseButton (x, y, false);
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

#ifdef __linux__
// A machine gun on the panel: clicks, right clicks, drags and menus anywhere on it, as fast as they go, while the DAW
// moves every parameter and the organ plays. Nothing may crash, hang or stick: afterwards the song's own state, loaded
// again, sounds as it did, the keys let go are silent, and a tab answers to one click.
static bool hostGuiStorm()
{
    const char* H = "gui-storm";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.state || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    activate (in);
    bool ok = true;
    Stream song; in.state->save (in.p, song.out());
    std::atomic<int> job { 0 }; std::atomic<bool> bad { false }; std::atomic<double> level { 0.0 }, slowest { 0.0 };
    std::thread audio ([&] {   // 1: the storm, 2: a chord measured, 3: silence measured, 9: the end
        tAudioThread = true; in.p->start_processing (in.p);
        Bufs b; Rng r (11); int block = 0;
        auto notes = [&] (bool on) { EvList e; for (int key : { 60, 64, 67, 72 }) e.note (on, 0, key); for (int key : { 48, 52 }) e.note (on, 1, key); process (in, b, 256, &e); };
        auto rms = [&] (int blocks) { double sum = 0; for (int i = 0; i < blocks; ++i) { process (in, b, 256); for (int k = 0; k < 256; ++k) sum += (double) b.c[0][(size_t) k] * b.c[0][(size_t) k]; if (! b.finite (256)) bad = true; } return std::sqrt (sum / (blocks * 256.0)); };
        while (job != 9)
        {
            if (job == 1)
            {
                EvList e;
                for (int k = (int) (r() % 12); k > 0; --k) { const auto id = in.ids[r() % in.ids.size()]; clap_param_info pi {}; for (uint32_t i = 0; i < in.params->count (in.p); ++i) { in.params->get_info (in.p, i, &pi); if (pi.id == id) break; }
                    if (pi.flags & CLAP_PARAM_IS_BYPASS) continue;
                    e.param (id, pi.min_value + (pi.max_value - pi.min_value) * (r() % 5) / 4.0); }
                const auto t0 = Clock::now(); process (in, b, 256, &e); slowest = std::max (slowest.load(), ms (t0, Clock::now()));
                if (! b.finite (256)) bad = true;
                if (++block % 40 == 0) notes (true); else if (block % 40 == 25) notes (false);
                std::this_thread::sleep_for (std::chrono::milliseconds (3));
            }
            else if (job == 2) { notes (true); rms (150); level = rms (400); notes (false); job = 0; }
            else if (job == 3) { notes (false); rms (1200); level = rms (20); job = 0; }
            else std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        in.p->stop_processing (in.p);
    });
    auto ask = [&] (int what) { job = what; while (job != 0) pumpUi ({ &in }, 5); return level.load(); };
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    {
        Win win (w, h); auto cw = clapWin (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pumpUi ({ &in }, 800);
        const double before = ask (2); ask (3);
        const auto [rx, ry] = screenPos (win.w);
        Rng r (5); int clicks = 0, drags = 0, turns = 0; double held = 0.0;
        auto pump = [&] (int msTotal) { const auto t0 = Clock::now(); followRequests (in, win.w); pumpUi ({ &in }, msTotal); held = std::max (held, ms (t0, Clock::now()) - msTotal); ++turns; };
        job = 1; const auto t0 = Clock::now(); const double length = std::max (8.0, gSecs * 6.0) * 1000.0;
        while (ms (t0, Clock::now()) < length)
        {
            uint32_t nw = w, nh = h; in.gui->get_size (in.p, &nw, &nh);
            const int x = rx + 2 + (int) (r() % (nw - 4)), y = ry + 2 + (int) (r() % (nh - 4)), kind = (int) (r() % 16);
            mouseTo (x, y, false);
            if (kind == 0) { mouseButton (x, y, true, 3); mouseButton (x, y, false, 3); pump (4); ++clicks; continue; }
            mouseButton (x, y, true);
            if (kind < 5) { for (int k = 0; k < 6; ++k) { mouseTo (x + (int) (r() % 41) - 20, y + (int) (r() % 161) - 80, true); pump (1); } ++drags; } else ++clicks;
            mouseButton (x, y, false);
            if (r() % 3 == 0) pump (2);
        }
        const double rate = (clicks + drags) * 1000.0 / ms (t0, Clock::now());
        job = 0; pumpUi ({ &in }, 1500);
        // what is open closes with the window; the song is loaded again
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 100);
        song.pos = 0; in.state->load (in.p, song.in()); pumpUi ({ &in }, 200);   // (the storm may leave a release of 45 s set)
        const double silent = ask (3);
        const double after = ask (2); ask (3);
        printf ("  %d clicks and %d drags, %.0f a second; the window's thread held for %.0f ms at most, the slowest block %.1f ms\n", clicks, drags, rate, held, slowest.load());
        printf ("  keys let go: %.2g; the same song and chord before %.4f, after %.4f\n", silent, before, after); fflush (stdout);
        if (bad) { fail (H, "non-finite or exploding output"); ok = false; }
        if (silent > 1.0e-3) { fail (H, "something still sounds with every key let go"); ok = false; }
        if (before < 1.0e-3 || std::fabs (after / before - 1.0) > 0.1) { fail (H, "the song does not sound as it did before the storm"); ok = false; }
    }
    if (! in.gui->create (in.p, api, false)) { fail (H, "the window does not open again"); ok = false; }
    else
    {
        in.gui->get_size (in.p, &w, &h); Win win (w, h); auto cw = clapWin (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pumpUi ({ &in }, 800);
        const auto [rx, ry] = screenPos (win.w);
        const int x = rx + (int) std::lround (w * 0.2335), y = ry + (int) std::lround (h * 0.19);   // Swell, Flute 8'
        const auto was = paramValues (in);
        mouseTo (x, y, false); pumpUi ({ &in }, 200); mouseButton (x, y, true); pumpUi ({ &in }, 60); mouseButton (x, y, false); pumpUi ({ &in }, 400);
        const auto now = paramValues (in); int moved = 0; for (size_t i = 0; i < was.size() && i < now.size(); ++i) moved += was[i] != now[i];
        printf ("  one click after it all: %d control(s) moved\n", moved);
        if (moved != 1) { fail (H, "a click no longer moves one tab"); ok = false; }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 30);
    }
    job = 9; audio.join();
    in.p->deactivate (in.p); in.close();
    return ok;
}

// The pointer does not wait for the plugin: a hand taps a tab and is on its way to the next one, or takes a lever and pulls,
// before the plugin hears of the press. The press counts where it was made: that tab moves and no other, and the lever comes along.
static bool hostGuiPressAndGo()
{
    const char* H = "gui-press-and-go";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    bool ok = true;
    {
        Win win (w, h); auto cw = clapWin (win.w);
        grabClicks (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, HostWin {}, msTotal); };
        pump (800);
        const auto [rx, ry] = screenPos (win.w);
        auto at = [&, rx = rx, ry = ry] (double x, double y) { return std::pair (rx + (int) std::lround (w * x), ry + (int) std::lround (h * y)); };
        const auto tab = at (0.2335, 0.19), away = at (0.5, 0.97), lever = at (0.3135, 0.829);   // Swell, Flute 8'; the keys' end; Master
        auto moved = [&] (auto&& act) {   // which controls the hand moved
            const auto before = paramValues (in); act(); pump (400); const auto after = paramValues (in);
            std::vector<size_t> which;
            for (size_t i = 0; i < before.size() && i < after.size(); ++i) if (before[i] != after[i]) which.push_back (i);
            return which;
        };
        auto tap = [&] (bool waits) { mouseTo (tab.first, tab.second, false); pump (200); mouseButton (tab.first, tab.second, true); if (waits) pump (100); mouseButton (tab.first, tab.second, false); if (! waits) mouseTo (away.first, away.second, false); };
        const auto calm = moved ([&] { tap (true); });
        if (calm.size() != 1) { fail (H, "no tab under the pointer (has the panel's layout changed?)"); ok = false; }
        for (int n = 0; n < 4 && ok; ++n)
        {
            const auto quick = moved ([&] { tap (false); });
            printf ("  tapped on the way to another place: %d control(s) moved%s\n", (int) quick.size(), quick == calm ? "" : ", not the one tapped"); fflush (stdout);
            if (quick != calm) { fail (H, "the tap did not count where it was made"); ok = false; }
        }
        for (int n = 0; n < 2 && ok; ++n)
        {
            mouseTo (lever.first, lever.second, false); pump (200);
            const int down = (n == 0 ? 1 : -1) * (int) std::lround (h * 0.12);
            const auto pulled = moved ([&] { mouseButton (lever.first, lever.second, true); mouseTo (lever.first - (int) (w * 0.08), lever.second + down, true); pump (150); mouseButton (0, 0, false); });
            printf ("  a lever taken and pulled at once: %d control(s) moved\n", (int) pulled.size()); fflush (stdout);
            if (pulled.size() != 1) { fail (H, "the lever stayed where it was"); ok = false; }
        }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 30);
    }
    in.close();
    return ok;
}
#endif

// The Symphonizer plate and the presets (program changes): with the plate closed only a preset that plays one of its voices
// opens it, and the next one closes it. Opened with the SYMPH button it stays open, whatever the preset, until the button closes it.
static bool hostGuiSymph()
{
    const char* H = "gui-symph";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    clap_id symph = CLAP_INVALID_ID;
    for (uint32_t i = 0; i < in.params->count (in.p); ++i)
    {
        clap_param_info info {}; if (in.params->get_info (in.p, i, &info) && std::string (info.name) == "Symphonizers") symph = info.id;
    }
    if (symph == CLAP_INVALID_ID) { fail (H, "no Symphonizers control"); in.close(); return false; }
    activate (in);
    bool ok = true;
    {
        Win win (w, h); auto cw = clapWin (win.w);
        grabClicks (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, HostWin {}, msTotal); };
        auto open = [&] { double v = 0; in.params->get_value (in.p, symph, &v); return v >= 0.5; };
        auto preset = [&] (int program)
        {
            std::thread ([&] { tAudioThread = true; in.p->start_processing (in.p); Bufs bf; EvList ev;
                               clap_event_midi m {}; m.header = { sizeof m, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; m.data[0] = 0xc0; m.data[1] = (uint8_t) program; ev.add (m);
                               process (in, bf, 256, &ev); in.p->stop_processing (in.p); }).join();
            pump (60);
            return open();
        };
        const auto [rx, ry] = screenPos (win.w);
        const double down = 0.0394 * h / w;   // the plate makes the window taller, or on a small screen the panel narrower
        auto button = [&, rx = rx, ry = ry] { uint32_t nw = w, nh = h; in.gui->get_size (in.p, &nw, &nh); const int x = rx + (int) std::lround (nw * 0.3455), y = ry + (int) std::lround (nw * down);
                            mouseTo (x, y, false); pump (200); mouseButton (x, y, true); pump (40); mouseButton (x, y, false); pump (500); return open(); };
        pump (800);
        std::vector<int> with, without;
        for (int n = 0; n < 108; ++n) (preset (n) ? with : without).push_back (n);
        printf ("  presets that open the plate: %d, that leave it closed: %d\n", (int) with.size(), (int) without.size());
        auto need = [&] (bool good, const char* what) { if (! good && ok) { fail (H, what); ok = false; } };
        need (! with.empty() && ! without.empty(), "every preset does the same with the plate");
        if (ok)
        {
            preset (without[0]); need (button(), "the SYMPH button did not open the plate (has the panel's layout changed?)");
            for (int n : { without[1], with[0], without[2], with[1], without[0] }) need (preset (n), "a preset closed the plate the player had opened");
            Stream project; if (in.state) in.state->save (in.p, project.out());
            need (! button(), "the SYMPH button did not close the plate");
            need (! preset (without[1]), "a preset that does not use the plate opened it");
            need (preset (with[0]), "a preset that uses the plate did not open it");
            need (! preset (without[2]), "the plate a preset had opened stayed open");
            if (in.state) { project.pos = 0; in.state->load (in.p, project.in()); pump (60); }
            need (! in.state || (open() && preset (without[1])), "a project saved with the plate open lost it at the next preset");
        }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 30);
    }
    in.p->deactivate (in.p); in.close();
    return ok;
}

// The presets left out of the list: the arrow goes past them, and a Program Change still loads each of them.
static bool hostGuiArrows()
{
    const char* H = "gui-arrows";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.state || ! in.gui->create (in.p, api, false)) { fail (H, "no state or gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    activate (in);
    bool ok = true;
    {
        Win win (w, h); auto cw = clapWin (win.w);
        grabClicks (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, HostWin {}, msTotal); };
        auto current = [&]
        {
            Stream project; in.state->save (in.p, project.out());
            const std::string xml (project.d.begin(), project.d.end());
            const auto at = xml.find ("factory=\"");
            return at == std::string::npos ? -2 : atoi (xml.c_str() + at + 9);
        };
        auto program = [&] (int number)
        {
            std::thread ([&] { tAudioThread = true; in.p->start_processing (in.p); Bufs bf; EvList ev;
                               clap_event_midi m {}; m.header = { sizeof m, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; m.data[0] = 0xc0; m.data[1] = (uint8_t) number; ev.add (m);
                               process (in, bf, 256, &ev); in.p->stop_processing (in.p); }).join();
            pump (100);
            return current();
        };
        const auto [rx, ry] = screenPos (win.w);
        auto arrow = [&, rx = rx, ry = ry] { const int x = rx + (int) std::lround (w * 0.8939), y = ry + (int) std::lround (h * 0.0394);
                                             mouseTo (x, y, false); pump (200); mouseButton (x, y, true); pump (40); mouseButton (x, y, false); pump (400); return current(); };
        auto need = [&] (int got, int want, const char* what) { if (got != want) { printf ("  preset %d, not %d\n", got, want); fail (H, what); ok = false; } };
        pump (800);
        for (int n : { 1, 6, 7, 38, 39, 40, 92, 94, 96, 99, 101, 105 }) need (program (n), n, "a Program Change did not load a preset that is out of the list");
        need (program (0), 0, "a Program Change did not load the first preset");
        need (arrow(), 2, "the arrow from the first preset (has the panel's layout changed?)");   // past 1, Full Solo
        need (program (91), 91, "a Program Change did not load a preset");
        need (arrow(), 93, "the arrow inside a folder");                                          // past 92, Chorus Flutes
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 30);
    }
    in.p->deactivate (in.p); in.close();
    return ok;
}

// A tab's menu opened by a right click and closed in each way there is, the last one being the plugin's window closed
// under it. Then the window is opened again, and a click on the tab must move it.
static bool hostGuiMenu()
{
    const char* H = "gui-menu";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params) { fail (H, "no gui or no parameters"); in.close(); return false; }
    bool ok = true;
    enum How { onPanel, onDaw, windowClosed };
    const char* names[] = { "a click on the panel", "a click on the DAW's window", "the plugin's window closed" };
    for (int how : { onPanel, onDaw, windowClosed })
        for (bool again : { false, true })   // the window as it was, and opened again
        {
            if (! ok || (how == windowClosed && ! again)) continue;
            const std::string when = std::string (names[how]) + (again ? ", the window opened again" : "");
            for (int visit = 0; visit < (again ? 2 : 1) && ok; ++visit)
            {
                if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); ok = false; break; }
                uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
                Win win ((int) w, (int) h + 60); auto cw = clapWin (win.w);
                in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
                pumpUi ({ &in }, 800);
                const auto [rx, ry] = screenPos (win.w);
                // Swell, Flute 8': clicks on it say how many controls they moved
                const int x = rx + (int) std::lround (w * 0.2335), y = ry + (int) std::lround (h * 0.19);
                auto click = [&, rx = rx, ry = ry] (int cx, int cy, int button) {
                    const auto before = paramValues (in);
                    mouseTo (cx, cy, false); pumpUi ({ &in }, 150);
                    mouseButton (cx, cy, true, button); pumpUi ({ &in }, 80);
                    mouseButton (cx, cy, false, button); pumpUi ({ &in }, 500);
                    const auto after = paramValues (in);
                    int moved = 0; for (size_t i = 0; i < before.size() && i < after.size(); ++i) moved += before[i] != after[i];
                    return moved;
                };
                auto expect = [&] (int moved, int wanted, const char* what) {
                    if (moved == wanted) return;
                    printf ("  %s: %d control(s) moved, expected %d\n", what, moved, wanted);
                    fail (H, when.c_str()); ok = false;
                };
                if (visit == 0)
                {
                    expect (click (x, y, 1), 1, "a click before any menu");
                    expect (click (x, y, 3), 0, "the right click");
                    if (how == onPanel) expect (click (x, y, 1), 0, "the click that closes the menu");
                    if (how == onDaw) click (rx + (int) w / 2, ry + (int) h + 30, 1);
                }
                if (visit == (again ? 1 : 0)) expect (click (x, y, 1), 1, "a click after the menu");
                in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 60);
            }
            if (ok) { printf ("  %s: the tab moves\n", when.c_str()); fflush (stdout); }
        }
    in.close();
    return ok;
}

// A MIDI control learned for a tab is no parameter, so a DAW cannot see it: unless it is told (clap.state mark_dirty) it
// closes the song without asking, or saves again the state it had read before. Told without a reason, it asks to save a
// song nobody touched: a state loaded, the window opened and closed and a chord played must say nothing.
static bool hostGuiLearn()
{
    const char* H = "gui-learn";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.state) { fail (H, "no gui or no state"); in.close(); return false; }
    activate (in);
    bool ok = true;
    auto midi = [&] (std::vector<std::array<uint8_t, 3>> messages)
    {
        std::thread ([&] { tAudioThread = true; in.p->start_processing (in.p); Bufs bf; EvList ev;
                           for (auto& d : messages) { clap_event_midi m {}; m.header = { sizeof m, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; for (int i = 0; i < 3; ++i) m.data[i] = d[(size_t) i]; ev.add (m); }
                           process (in, bf, 256, &ev); in.p->stop_processing (in.p); }).join();
        pumpUi ({ &in }, 60);
    };
    auto maps = [&] { Stream s; in.state->save (in.p, s.out()); const std::string xml (s.d.begin(), s.d.end()); return xml.find ("<Map ") != std::string::npos; };
    gMarkedDirty = 0;
    Stream before; in.state->save (in.p, before.out()); in.state->load (in.p, before.in());
    for (int visit = 0; visit < 2 && ok; ++visit)
    {
        if (! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); ok = false; break; }
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        Win win ((int) w, (int) h + 60); auto cw = clapWin (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        pumpUi ({ &in }, 800);
        midi ({ { 0x90, 60, 100 }, { 0x90, 64, 100 } }); midi ({ { 0x80, 60, 0 }, { 0x80, 64, 0 } });
        if (visit == 0) { if (gMarkedDirty != 0) { fail (H, "the DAW was told to save a song nobody changed"); ok = false; } }
        else
        {
            const auto [rx, ry] = screenPos (win.w);
            const int x = rx + (int) std::lround (w * 0.2335), y = ry + (int) std::lround (h * 0.19);   // Swell, Flute 8'
            auto click = [&] (int cx, int cy, int button) { mouseTo (cx, cy, false); pumpUi ({ &in }, 150); mouseButton (cx, cy, true, button); pumpUi ({ &in }, 80); mouseButton (cx, cy, false, button); pumpUi ({ &in }, 400); };
            for (double down : { 0.16, 0.17, 0.15, 0.175, 0.165, 0.18, 0.155, 0.185, 0.14, 0.19, 0.13, 0.2, 0.12, 0.22 })   // the menu opens under the tab; its first entry, under the title, is MIDI Learn
            {
                if (maps()) break;
                click (x, y, 3);
                click (x + 40, y + (int) std::lround (h * down), 1);
                midi ({ { 0xb0, 20, 100 } });
                if (! maps()) click (rx + (int) w / 2, ry + (int) h + 30, 1);   // closes what is open
            }
            pumpUi ({ &in }, 200);
            if (! maps()) { fail (H, "no control could be learned (has the tab's menu changed?)"); ok = false; }
            else if (gMarkedDirty == 0) { fail (H, "a control was learned, and the DAW does not know that there is something to save"); ok = false; }
        }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 60);
    }
    in.p->deactivate (in.p); in.close();
    return ok;
}

#ifdef __linux__
// The DAW's own keys: the space bar plays and stops, whatever the player did last on the panel. The DAW's window has the
// keyboard, as a window manager gives it; X then hands a key to the window under the pointer, if that one listens.
static bool hostGuiDawKeys()
{
    const char* H = "gui-daw-keys";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the keys cannot be pressed from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    bool ok = true;
    {
        Win win ((int) w, (int) h + 60); auto cw = clapWin (win.w);
        XWindowAttributes at {}; XGetWindowAttributes (dpy(), win.w, &at);
        XSelectInput (dpy(), win.w, at.your_event_mask | KeyPressMask);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        int spaces = 0;
        auto pump = [&] (double msTotal)
        {
            auto t0 = Clock::now();
            do
            {
                in.service(); pumpTimers();
                while (XPending (dpy())) { XEvent e; XNextEvent (dpy(), &e); if (e.type == KeyPress && XLookupKeysym (&e.xkey, 0) == XK_space) ++spaces; }
                std::this_thread::sleep_for (std::chrono::milliseconds (3));
            } while (ms (t0, Clock::now()) < msTotal);
        };
        pump (800);
        XSetInputFocus (dpy(), win.w, RevertToPointerRoot, CurrentTime); XSync (dpy(), False); pump (100);
        const auto [rx, ry] = screenPos (win.w);
        auto space = [&] (const char* when)
        {
            spaces = 0;
            const auto key = XKeysymToKeycode (dpy(), XK_space);
            XTestFakeKeyEvent (dpy(), key, True, 0); XSync (dpy(), False); pump (60);
            XTestFakeKeyEvent (dpy(), key, False, 0); XSync (dpy(), False); pump (200);
            ::Window f = 0; int back = 0; XGetInputFocus (dpy(), &f, &back);
            printf ("  %s: the DAW heard the space bar %d time(s), the keyboard is %s\n", when, spaces, f == win.w ? "the DAW's" : f == None ? "nobody's" : f == PointerRoot ? "the pointer's" : "another window's"); fflush (stdout);
            if (spaces != 1) { fail (H, std::string ("the space bar does not reach the DAW ") + when); ok = false; }
        };
        mouseTo (rx + (int) w / 2, ry + (int) h + 30, false); pump (150); space ("with the pointer on the DAW's window");
        mouseTo (rx + (int) std::lround (w * 0.2335), ry + (int) std::lround (h * 0.19), false); pump (150); space ("with the pointer on the panel");
        mouseButton (0, 0, true); pump (60); mouseButton (0, 0, false); pump (300); space ("after a click on a tab");
        mouseTo (rx + (int) w / 2, ry + (int) h + 30, false); pump (150); space ("after that, with the pointer on the DAW's window");
        focusPlugin (win.w); pump (300); space ("when it gave the panel the keyboard");   // some DAWs do
        // a DAW that hands its keys over itself has seen them already: getting them back, it could hand them over again
        spaces = 0;
        for (int type : { KeyPress, KeyRelease })
        {
            XEvent e {}; e.xkey.type = type; e.xkey.display = dpy(); e.xkey.window = pluginWindow (win.w); e.xkey.root = DefaultRootWindow (dpy()); e.xkey.same_screen = True;
            e.xkey.keycode = XKeysymToKeycode (dpy(), XK_space); XSendEvent (dpy(), e.xkey.window, False, type == KeyPress ? KeyPressMask : KeyReleaseMask, &e); XSync (dpy(), False); pump (150);
        }
        if (spaces != 0) { fail (H, "a key that the DAW handed to the panel comes back to it"); ok = false; }
        in.gui->hide (in.p); in.gui->destroy (in.p); pump (60);
    }
    in.close();
    return ok;
}

static std::vector<uint32_t> screenPicture (int x, int y, int w, int h)
{
    std::vector<uint32_t> dots;
    XImage* im = XGetImage (dpy(), DefaultRootWindow (dpy()), x, y, (unsigned) w, (unsigned) h, AllPlanes, ZPixmap);
    if (im == nullptr) return dots;
    for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) dots.push_back ((uint32_t) XGetPixel (im, i, j) & 0xffffffu);
    XDestroyImage (im); return dots;
}

// A screen at 125, 150 or 175 % (most laptops): thin dark lines stayed on the panel where the edges of a closed menu had
// been, because the part painted again ended in the middle of the screen's pixels. The panel before any menu and after
// four of them must be the same picture. Run with SDL_VIDEO_X11_SCALING_FACTOR and ZOO_GUI_SCALE at 1.5.
static bool hostGuiMenuTraces()
{
    const char* H = "gui-menu-traces";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    in.gui->set_scale (in.p, gGuiScale);
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    const Sz screen = screenSize();
    if ((int) w > screen.w || (int) h + 60 > screen.h) { printf ("  the panel is larger than this screen: skipped\n"); in.gui->destroy (in.p); in.close(); return true; }
    bool ok = true;
    {
        Win win ((int) w, (int) h + 60); auto cw = clapWin (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        pumpUi ({ &in }, 1500);
        const auto [rx, ry] = screenPos (win.w);
        const int awayX = rx + (int) w / 2, awayY = ry + (int) h + 40;   // on the DAW's window, below the panel
        auto picture = [&, rx = rx, ry = ry] { mouseTo (awayX, awayY, false); pumpUi ({ &in }, 900); return screenPicture (rx, ry, (int) w, (int) h); };
        auto differing = [&] (const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
            int n = 0;
            for (size_t i = 0; i < a.size() && i < b.size(); ++i)
            {
                // The panel's edge ends inside its outermost dots: drawn a second time over itself it is a little lighter there
                const int x = (int) (i % w), y = (int) (i / w);
                if (x < 3 || y < 3 || x >= (int) w - 3 || y >= (int) h - 3) continue;
                int most = 0; for (int s = 0; s < 24; s += 8) most = std::max (most, std::abs ((int) ((a[i] >> s) & 255) - (int) ((b[i] >> s) & 255)));
                n += most > 6;
            }
            return n;
        };
        // Drawn with its wood (many shades along the top rail), and at rest: a machine without a graphics card needs a while
        auto shades = [&] (const std::vector<uint32_t>& a) { const auto row = a.begin() + (std::ptrdiff_t) (w * (h / 60)); return a.size() < w * h ? (size_t) 0 : std::set<uint32_t> (row, row + (std::ptrdiff_t) w).size(); };
        auto before = picture(); int still = (int) before.size();
        for (int tries = 0; tries < 25 && (still > 200 || shades (before) < 60); ++tries) { auto next = picture(); still = differing (before, next); before = std::move (next); }
        printf ("  at rest, %d shades along the top rail\n", (int) shades (before));
        const double places[][2] = { { 0.2335, 0.19 }, { 0.61, 0.43 }, { 0.042, 0.66 }, { 0.814, 0.19 } };   // tabs of the Swell, Great and Pedal
        for (auto& at : places)
        {
            const int x = rx + (int) std::lround (w * at[0]), y = ry + (int) std::lround (h * at[1]);
            mouseTo (x, y, false); pumpUi ({ &in }, 250);
            mouseButton (x, y, true, 3); pumpUi ({ &in }, 80); mouseButton (x, y, false, 3);
            // Drawn late on a machine without a graphics card. A menu covers over a hundredth of the panel; the tab lighting up
            // under the mouse is less, and is not yet the menu: a click then would come before it, and leave it open
            const int menu = (int) (w * h / 100);
            int shown = 0;
            for (int tries = 0; tries < 20 && shown < menu; ++tries) { pumpUi ({ &in }, 250); shown = differing (before, screenPicture (rx, ry, (int) w, (int) h)); }
            if (shown < menu) { fail (H, "no menu came up"); ok = false; break; }
            mouseButton (x, y, true, 1); pumpUi ({ &in }, 80); mouseButton (x, y, false, 1); pumpUi ({ &in }, 500);   // closes it, moves nothing
            auto after = picture(); int left = differing (before, after);
            for (int tries = 0; tries < 12; ++tries) { auto next = picture(); const int moving = differing (after, next); after = std::move (next); left = differing (before, after); if (moving <= still) break; }
            printf ("  menu at %.3f, %.3f: %d dots changed while it was open, %d after (%d without a menu)\n", at[0], at[1], shown, left, still); fflush (stdout);
            if (left > still + 20) { fail (H, "the closed menu left something on the panel"); ok = false; }
        }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 60);
    }
    in.close();
    return ok;
}
#endif

// The window closed while the mouse holds GLIDE or HARP: the button's release never comes, and it must not stay on.
static bool hostGuiHeld()
{
    const char* H = "gui-held";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params) { fail (H, "no gui or no parameters"); in.close(); return false; }
    bool ok = true;
    struct Held { const char* name; double across; };
    for (auto held : { Held { "Glide Switch", 0.8710 }, Held { "Golden Harp Switch", 0.9470 } })
    {
        clap_id id = CLAP_INVALID_ID;
        for (uint32_t i = 0; i < in.params->count (in.p); ++i)
        {
            clap_param_info info {}; if (in.params->get_info (in.p, i, &info) && std::string (info.name) == held.name) id = info.id;
        }
        auto on = [&] { double v = 0; in.params->get_value (in.p, id, &v); return v >= 0.5; };
        if (id == CLAP_INVALID_ID || ! in.gui->create (in.p, api, false)) { fail (H, "no such control, or gui.create failed"); ok = false; break; }
        uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
        Win win (w, h); auto cw = clapWin (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        pumpUi ({ &in }, 800);
        const auto [rx, ry] = screenPos (win.w);
        const int x = rx + (int) std::lround (w * held.across), y = ry + (int) std::lround (w * 0.4200);
        mouseTo (x, y, false); pumpUi ({ &in }, 200);
        mouseButton (x, y, true); pumpUi ({ &in }, 200);
        if (! on())   // SDL missed the release that went to the closed window, and takes one press for a repeat of that one
        {
            mouseButton (x, y, false); pumpUi ({ &in }, 200);
            mouseButton (x, y, true); pumpUi ({ &in }, 200);
        }
        if (! on()) { printf ("  %s\n", held.name); fail (H, "a press does not hold it (has the panel's layout changed?)"); ok = false; }
        in.gui->hide (in.p); in.gui->destroy (in.p); pumpUi ({ &in }, 60);
        mouseButton (x, y, false);
        if (on()) { printf ("  %s\n", held.name); fail (H, "still on after the window closed"); ok = false; }
    }
    in.close();
    return ok;
}

// A lever dragged by a click that also gives the window the keyboard, on past the window's edge and
// around it: the lever must follow the pointer out there too, and be let go of there.
static bool hostGuiDragOutside()
{
    const char* H = "gui-drag-outside";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    Inst in; if (! in.open()) return false;
    if (! in.gui || ! in.params || ! in.gui->create (in.p, api, false)) { fail (H, "gui.create failed"); in.close(); return false; }
    uint32_t w = 0, h = 0; in.gui->get_size (in.p, &w, &h);
    bool ok = true;
    {
        Win win (w, h); auto cw = clapWin (win.w);
        grabClicks (win.w);
        in.gui->set_parent (in.p, &cw); in.gui->show (in.p);
        HostWin plugin {};   // hosts pass the keyboard on to the plugin's own window
        auto pump = [&] (double msTotal) { pumpClickToFocus (in, plugin, msTotal); };
        pump (800);
#ifdef __linux__
        plugin = pluginWindow (win.w);
#endif
        const auto [rx, ry] = screenPos (win.w);
        const int below = ry + (int) h + 25;
        if (below >= screenSize().h) printf ("  no room below the window on this screen: skipped\n");
        else for (int turn = 0; turn < 2; ++turn)
        {
            // the plugin has the keyboard, then the host takes it back
            focusPlugin (win.w); pump (150);
            focusHost (win.w); pump (300);
            int px = rx + (int) std::lround (w * 0.3135), py = ry + (int) std::lround (h * 0.829);   // Master
            bool held = false;
            auto moveTo = [&] (int tx, int ty) {
                for (int i = 1; i <= 12; ++i) { mouseTo (px + (tx - px) * i / 12, py + (ty - py) * i / 12, held); pump (15); }
                px = tx; py = ty;
            };
            mouseTo (px, py, false); pump (200);
            const auto before = paramValues (in);
            mouseButton (px, py, held = true); pump (100);
            moveTo (px, below);                                  // out of the window
            moveTo (px - (int) (w * 0.1), below);                // and on along it: the lever stays all the way down
            mouseButton (px, py, held = false); pump (150);
            const auto dragged = paramValues (in);
            moveTo (px + (int) (w * 0.1), ry + (int) std::lround (h * 0.829)); pump (150);   // back over the lever, button up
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
    const bool gui = haveScreen();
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
            auto cw = clapWin (win->w); in.gui->set_parent (in.p, &cw); in.gui->show (in.p); pumpUi ({ &in }, 100);
        }
#endif
        if (c == 0) in.p->deactivate (in.p);
        in.close();
        pumpUi ({}, 30);
    }
    (void) H; (void) gui;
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

#ifdef __linux__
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
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    std::string second = getenv ("ZOO_SECOND") ? getenv ("ZOO_SECOND") : "";
    std::error_code ec; std::filesystem::path made;
    if (second.empty())
    {
        made = std::filesystem::temp_directory_path (ec) / ("sso25-second-" + std::to_string (Clock::now().time_since_epoch().count()) + ".clap");
        std::filesystem::copy (gModulePath, made, std::filesystem::copy_options::recursive, ec);   // (a folder on the Mac)
        if (ec) { fail (H, "could not copy the plugin: " + ec.message()); return false; }
        second = made.string();
    }
    void* lib2 = dlopen (moduleFile (second).c_str(), RTLD_NOW);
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
            win = makeHostWin (w, h); auto cw = clapWin (win);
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
    if (! made.empty()) std::filesystem::remove_all (made, ec);   // (Windows keeps a loaded file: left in the temporary folder)
    return ok;
}

// In CLAP a key pressed with a velocity of 0 is a key pressed ("should not be interpreted as a NOTE_OFF", events.h).
static bool hostSoftKeys()
{
    const char* H = "soft-keys";
    for (double velocity : { 1.0 / 127.0, 1.0 / 16383.0, 0.0 })
    {
        Inst in; if (! in.open()) return false;
        activate (in);
        double top = 0;
        std::thread ([&] {
            tAudioThread = true; in.p->start_processing (in.p);
            Bufs b; EvList ev;
            clap_event_note e {}; e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_ON, 0 };
            e.note_id = -1; e.port_index = 0; e.channel = 0; e.key = 60; e.velocity = velocity; ev.add (e);
            process (in, b, 256, &ev);
            for (int i = 0; i < 40; ++i) { process (in, b, 256); for (int n = 0; n < 256; ++n) top = std::max (top, (double) std::fabs (b.c[0][(size_t) n])); }
            in.p->stop_processing (in.p);
        }).join();
        if (top < 0.001) fail (H, "a key pressed with a velocity of " + std::to_string (velocity) + " makes no sound");
        in.p->deactivate (in.p); in.close();
    }
    return true;
}

static std::vector<HostDef> gHosts = {
    { "threaded", "audio thread plays while the main thread saves/loads state, reads values, services timers", hostThreaded },
    { "worker-pool", "each block on a different worker thread, start/stop_processing there", hostWorkerPool },
    { "parallel-instances", "6 instances on 6 audio threads, states moved between them", hostParallel },
    { "instance-churn", "instances made, played and destroyed while another plays", hostChurn },
    { "reactivation", "deactivate/activate with new rates and block sizes, notes held", hostReactivation },
    { "bare-host", "a host with no extensions at all", hostBare },
    { "clap-events", "note ids, expressions, chokes, MIDI 1/2, sysex, param mod, odd transports", hostClapEvents },
    { "soft-keys", "keys pressed with the lowest velocities there are, 0 among them", hostSoftKeys },
    { "gui", "window created/shown/hidden/resized/scaled/destroyed while playing, two windows", hostGui },
    { "gui-resize", "window resized by the host's frame, the plugin's Size choice and its resize corner", hostGuiResize },
    { "gui-resize-sync", "gui-resize with a host that resizes and calls set_size inside request_resize (Bitwig-like)", [] { gSyncResize = true; return hostGuiResize(); } },
    { "gui-opening-scale", "opened four times by a host that follows every request at once (Bitwig, Windows at 150 %): the same size each time", hostGuiOpeningScale },
#ifdef _WIN32
    { "gui-scaling-of-the-daw", "a DAW that leaves the scaling of its windows to Windows: the plugin does not change it", hostGuiScalingOfTheDaw },
    { "gui-daw-messages", "messages of the DAW that wait while the plugin's window opens stay with the DAW", hostGuiDawMessages },
#endif
#ifdef __linux__   // the Mac and Windows run the plugin's message thread on the DAW's own loop
    { "first-instance-deleted", "two instances, the first deleted: the second must keep its host timer (Linux)", hostFirstInstanceDeleted },
#endif
#ifndef _WIN32
    { "gui-daw-window", "window in a DAW-like layout (toolbar, WM placement), the DAW window moved, area moved and floated", hostGuiDawWindow },
    { "gui-parent-gone", "the host destroys its window before gui.destroy", hostGuiParentGone },
#ifdef __linux__
    { "gui-daw-keys", "the space bar plays and stops the DAW, whatever was clicked on the panel (Linux)", hostGuiDawKeys },
    { "gui-gtk-socket", "a host window that shows the plugin's only from its own event loop (Ardour, GTK)", hostGuiGtkSocket },
#endif
    { "gui-quick-tap", "taps shorter than a window manager's click to focus: a tab moves once per tap", hostGuiQuickTap },
#ifdef __linux__
    { "gui-storm", "clicks, drags and menus all over the panel as fast as they go, while the DAW moves every parameter and the organ plays", hostGuiStorm },
    { "gui-press-and-go", "a tab tapped and a lever pulled with the pointer already elsewhere when the plugin hears of it", hostGuiPressAndGo },
#endif
    { "gui-symph", "the Symphonizer plate: opened by the player it stays open from preset to preset, opened by a preset it does not", hostGuiSymph },
    { "gui-arrows", "the presets left out of the list: the arrow goes past them, a Program Change still loads them", hostGuiArrows },
    { "gui-menu", "a tab's menu closed by the panel, by the DAW and with the window: clicks still work, also after reopening", hostGuiMenu },
    { "gui-learn", "a MIDI control learned from a tab's menu: the DAW is told there is something to save, and only then", hostGuiLearn },
#ifdef __linux__
    { "gui-menu-traces", "menus opened and closed: the panel looks as before them, to the last dot (screens at 150 %)", hostGuiMenuTraces },
#endif
    { "gui-held", "the window closed while the mouse holds GLIDE or HARP: they end with it", hostGuiHeld },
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
        return runAll (gHosts, argv[0], argv[1]);
    gModulePath = argv[1];
    void* lib = dlopen (moduleFile (argv[1]).c_str(), RTLD_NOW);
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
