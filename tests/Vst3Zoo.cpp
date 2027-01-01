// A zoo of generated VST3 hosts. Each "host" drives SSO-25 the way some DAW (or some broken DAW)
// does: from several threads at once, with many instances, with the editor coming and going,
// with dense automation, offline bounces, 64-bit audio, odd transports. tests/Vst3Host.cpp
// (hostfuzz) covers layouts, rates, block sizes, events and bad states one call at a time; this
// covers what happens when the calls overlap, as they do in a real DAW.
//
//   Vst3Zoo <module binary> list          names of the hosts
//   Vst3Zoo <module binary> all [secs]    every host, each in its own process where possible
//   Vst3Zoo <module binary> <host> [secs] one host
//
// A host prints "PASS <host>" or "FAIL <host>: why". Hosts marked "(invalid)" break the VST3
// rules on purpose: a failure there is the host's fault, but tells how forgiving the plugin is.
// Build it with -fsanitize=thread (or address) to see the races and memory errors behind a pass.
#define SSO25_HOST_NO_MAIN
#define SSO25_TEST_MOUSE
#include "Vst3Host.cpp"
#include "zoo_common.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstunits.h"
#include <atomic>
#include <functional>
#include <random>
#include <array>
#include <memory>

namespace Steinberg { DEF_CLASS_IID (IPlugViewContentScaleSupport) }
namespace Steinberg { namespace Vst { DEF_CLASS_IID (IProcessContextRequirements) DEF_CLASS_IID (IUnitInfo) DEF_CLASS_IID (IComponentHandler2) } }

static const char* gPath = nullptr;

// ---------------------------------------------------------------------------------- building blocks

// A process call with its own buffers (one per thread), for any number of samples up to 16384.
struct Bus
{
    std::vector<float> c[8];
    std::vector<double> d[8];
    Bus() { for (auto& v : c) v.assign (16384, 0.0f); for (auto& v : d) v.assign (16384, 0.0); }
    bool finite (int n) const
    {
        for (auto& v : c) for (int i = 0; i < n; ++i) if (! std::isfinite (v[(size_t) i]) || std::fabs (v[(size_t) i]) > 64.0f) return false;
        return true;
    }
    bool finite64 (int n) const
    {
        for (auto& v : d) for (int i = 0; i < n; ++i) if (! std::isfinite (v[(size_t) i]) || std::fabs (v[(size_t) i]) > 64.0) return false;
        return true;
    }
};

static tresult run (Plug& p, Bus& b, int n, Events* ev = nullptr, IParameterChanges* ch = nullptr, int buses = 4,
                    int32 mode = kRealtime, ProcessContext* ctx = nullptr, bool sixtyFour = false)
{
    float* p32[4][2]; double* p64[4][2];
    AudioBusBuffers out[4] {};
    for (int i = 0; i < 4; ++i)
    {
        p32[i][0] = b.c[i * 2].data(); p32[i][1] = b.c[i * 2 + 1].data();
        p64[i][0] = b.d[i * 2].data(); p64[i][1] = b.d[i * 2 + 1].data();
        out[i].numChannels = 2;
        if (sixtyFour) out[i].channelBuffers64 = p64[i]; else out[i].channelBuffers32 = p32[i];
    }
    ProcessData d {};
    d.processMode = mode; d.symbolicSampleSize = sixtyFour ? kSample64 : kSample32; d.numSamples = n;
    d.numOutputs = buses; d.outputs = out; d.processContext = ctx;
    Events none; Changes noch;
    d.inputEvents = ev ? ev : &none; d.inputParameterChanges = ch ? ch : &noch;
    return p.proc->process (d);
}

static void prepare (Plug& p, double sr = 48000.0, int32 maxBlock = 1024, int32 mode = kRealtime, int32 sampleSize = kSample32)
{
    SpeakerArrangement arr[4] = { SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo };
    p.proc->setBusArrangements (nullptr, 0, arr, 4);
    for (int i = 0; i < 4; ++i) p.comp->activateBus (kAudio, kOutput, i, true);
    p.comp->activateBus (kEvent, kInput, 0, true);
    ProcessSetup s { mode, sampleSize, maxBlock, sr };
    p.proc->setupProcessing (s);
    p.comp->setActive (true);
    p.proc->setProcessing (true);
}

// A sample-accurate automation lane: many points per block, as a DAW drawing a curve sends them.
struct Lane : IParamValueQueue
{
    ParamID id = 0; std::vector<std::pair<int32, ParamValue>> pts;
    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return (int32) pts.size(); }
    tresult PLUGIN_API getPoint (int32 i, int32& off, ParamValue& v) override
    { if (i < 0 || i >= (int32) pts.size()) return kResultFalse; off = pts[(size_t) i].first; v = pts[(size_t) i].second; return kResultOk; }
    tresult PLUGIN_API addPoint (int32, ParamValue, int32&) override { return kResultFalse; }
    tresult PLUGIN_API queryInterface (const TUID, void** o) override { *o = nullptr; return kNoInterface; }
    NOREF
};
struct Lanes : IParameterChanges
{
    std::vector<Lane> l;
    int32 PLUGIN_API getParameterCount() override { return (int32) l.size(); }
    IParamValueQueue* PLUGIN_API getParameterData (int32 i) override { return i >= 0 && i < (int32) l.size() ? &l[(size_t) i] : nullptr; }
    IParamValueQueue* PLUGIN_API addParameterData (const ParamID&, int32&) override { return nullptr; }
    tresult PLUGIN_API queryInterface (const TUID, void** o) override { *o = nullptr; return kNoInterface; }
    NOREF
};

using Rng = std::mt19937;
static std::vector<std::pair<ParamID, std::string>> gParams;   // the plugin's own parameters, read once
static std::vector<ParamID> gCcParams;                          // the hidden ones MIDI controllers arrive on

// what a player does on the audio thread: chords on all three channels, a registration that changes
static void playBlock (Plug& p, Bus& b, Rng& r, int n, int buses = 4, int32 mode = kRealtime)
{
    Events ev; Changes ch;
    if (r() % 8 == 0) { const bool on = r() % 2; for (int k = 0; k < 6; ++k) ev.note (on, (int) (r() % 3), 36 + (int) (r() % 61), (int) (r() % (uint32) std::max (1, n))); }
    if (r() % 4 == 0 && ! gParams.empty()) for (int k = 0; k < 4; ++k) ch.q.emplace_back (gParams[r() % gParams.size()].first, (r() % 3) * 0.5);
    run (p, b, n, &ev, &ch, buses, mode);
}

// ------------------------------------------------------------------------------- the hosts

static std::vector<HostDef> gHosts;

// Reaper / Cubase style: the audio thread plays without a break while the UI thread saves the
// project, loads presets (component and controller state), moves controls, asks for display
// strings and MIDI mappings and services the plugin's timers.
static bool hostThreadedDaw()
{
    const char* H = "threaded-daw";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    std::atomic<bool> stop { false }; std::atomic<int> blocks { 0 }; std::atomic<bool> bad { false };
    std::thread audio ([&] {
        Bus b; Rng r (1);
        while (! stop) { const int n = 64 + (int) (r() % 960); playBlock (p, b, r, n); if (! b.finite (n)) bad = true; ++blocks; }
    });
    Rng r (2);
    std::vector<Stream> states;
    IMidiMapping* mm = nullptr; p.ctrl->queryInterface (IMidiMapping::iid, (void**) &mm);
    timed ([&] {
        switch (r() % 7)
        {
            case 0: { Stream s; p.comp->getState (&s); Stream c; p.ctrl->getState (&c); if (states.size() < 8) states.push_back (s); break; }
            case 1: if (! states.empty()) { auto s = states[r() % states.size()]; s.pos = 0; p.comp->setState (&s); s.pos = 0; p.ctrl->setComponentState (&s); } break;
            case 2: for (int k = 0; k < 20; ++k) { auto& [id, t] = gParams[r() % gParams.size()]; p.ctrl->setParamNormalized (id, (r() % 1000) / 999.0); } break;
            case 3: for (auto& [id, t] : gParams) { String128 s {}; p.ctrl->getParamStringByValue (id, p.ctrl->getParamNormalized (id), s); } break;
            case 4: if (mm) for (int16 cc = 0; cc < 130; ++cc) { ParamID id; mm->getMidiControllerAssignment (0, (int16) (r() % 16), cc, id); } break;
            case 5: pumpMessages(); break;
            case 6: { ParameterInfo pi; for (int i = 0; i < p.ctrl->getParameterCount(); ++i) p.ctrl->getParameterInfo (i, pi); break; }
        }
    });
    stop = true; audio.join();
    if (mm) mm->release();
    p.close();
    if (bad) fail (H, "non-finite or exploding output");
    printf ("  %d blocks while the UI thread worked\n", blocks.load());
    return ! bad;
}

// Reaper's anticipative processing / Bitwig's worker pool: every block on whichever worker is
// free (never two at once), so consecutive blocks run on different threads.
static bool hostWorkerPool()
{
    const char* H = "worker-pool";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    Bus b; Rng r (3); bool bad = false; int blocks = 0;
    timed ([&] {
        std::thread t ([&] { for (int i = 0; i < 4; ++i) { const int n = 32 + (int) (r() % 2000); playBlock (p, b, r, std::min (n, 1024)); if (! b.finite (std::min (n, 1024))) bad = true; } });
        t.join(); ++blocks; pumpMessages();
    });
    p.close();
    if (bad) fail (H, "non-finite or exploding output");
    printf ("  %d worker threads used\n", blocks);
    return ! bad;
}

// A big project: several instances, each on its own audio thread, all at once, while the UI
// thread saves every instance's state (shared statics, settings file and preset lists get busy).
static bool hostParallelInstances()
{
    const char* H = "parallel-instances";
    const int N = 6;
    std::vector<Plug> ps (N);
    for (auto& p : ps) { if (! p.open (gPath)) return false; prepare (p, 44100.0 + 4800.0 * (&p - ps.data()), 512); }
    std::atomic<bool> stop { false }, bad { false };
    std::vector<std::thread> ts;
    for (int i = 0; i < N; ++i)
        ts.emplace_back ([&, i] { Bus b; Rng r ((unsigned) i + 10); while (! stop) { const int n = 16 + (int) (r() % 496); playBlock (ps[(size_t) i], b, r, n); if (! b.finite (n)) bad = true; } });
    Rng r (4);
    timed ([&] {
        auto& p = ps[r() % N];
        Stream s; p.comp->getState (&s); s.pos = 0; ps[r() % N].comp->setState (&s);
        pumpMessages();
    });
    stop = true; for (auto& t : ts) t.join();
    for (auto& p : ps) p.close();
    if (bad) fail (H, "non-finite or exploding output");
    return ! bad;
}

// Loading and closing projects (FL Studio, Ableton): one instance keeps playing while others are
// created, set up, played a little, and thrown away, over and over (on the UI thread, as VST3 wants).
static bool hostChurn()
{
    const char* H = "instance-churn";
    Plug keeper; if (! keeper.open (gPath)) return false;
    prepare (keeper);
    std::atomic<bool> stop { false }, bad { false };
    std::thread audio ([&] { Bus b; Rng r (5); while (! stop) { playBlock (keeper, b, r, 256); if (! b.finite (256)) bad = true; } });
    int made = 0; Rng r (6);
    timed ([&] {
        auto life = [&] { Plug q; if (! q.open (gPath)) { bad = true; return; } prepare (q, 96000.0, 128); Bus b; Rng rr (7); for (int i = 0; i < 20; ++i) playBlock (q, b, rr, 128); q.close(); };
        life();
        ++made; pumpMessages();
    });
    stop = true; audio.join(); keeper.close();
    if (bad) fail (H, "an instance failed to open or played garbage");
    printf ("  %d instances made and destroyed\n", made);
    return ! bad;
}

// (invalid) A host that scans and loads plugins on background threads: created on one thread, set
// up on another, played on a third, destroyed on a fourth (never overlapping). VST3 wants every call
// but process() on the UI thread; the plugin then uses the host's run loop from the wrong thread.
static bool hostCrossThreadLifecycle()
{
    const char* H = "cross-thread-lifecycle (invalid)";
    bool bad = false;
    for (int i = 0; i < 5; ++i)
    {
        Plug p; bool ok = false;
        std::thread ([&] { ok = p.open (gPath); }).join();
        if (! ok) return false;
        std::thread ([&] { prepare (p); }).join();
        std::thread ([&] { Bus b; Rng r (8); for (int k = 0; k < 100; ++k) { playBlock (p, b, r, 256); if (! b.finite (256)) bad = true; } }).join();
        pumpMessages();
        std::thread ([&] { Stream s; p.comp->getState (&s); s.pos = 0; p.comp->setState (&s); }).join();
        std::thread ([&] { p.close(); }).join();
    }
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// 64-bit audio (Reaper's default, Cubase's 64-bit engine): only if the plugin says it can.
static bool hostDoublePrecision()
{
    const char* H = "double-precision";
    Plug p; if (! p.open (gPath)) return false;
    const bool can64 = p.proc->canProcessSampleSize (kSample64) == kResultTrue;
    printf ("  canProcessSampleSize(64) %s\n", can64 ? "yes" : "no");
    bool bad = false;
    if (can64)
    {
        prepare (p, 48000.0, 512, kRealtime, kSample64);
        Bus b; Rng r (9);
        Events on; chord (on, true); auto full = fullRegistration (p, 1.0);
        run (p, b, 512, &on, &full, 3, kRealtime, nullptr, true);
        for (int i = 0; i < 400; ++i) { run (p, b, 512, nullptr, nullptr, 3, kRealtime, nullptr, true); if (! b.finite64 (512)) bad = true; }
        double e = 0; for (int i = 0; i < 512; ++i) e += b.d[0][(size_t) i] * b.d[0][(size_t) i];
        if (e == 0.0) { fail (H, "silent in 64-bit"); bad = true; }
    }
    p.close();
    if (bad) fail (H, "64-bit output wrong");
    return ! bad;
}

// Freeze / bounce / render faster than real time (kOffline), and Cubase's prefetch mode, with the
// largest blocks a host may use, and a state recall in the middle of the render.
static bool hostOfflineBounce()
{
    const char* H = "offline-bounce";
    bool bad = false;
    for (int32 mode : { (int32) kOffline, (int32) kPrefetch })
    {
        Plug p; if (! p.open (gPath)) return false;
        prepare (p, 44100.0, 8192, mode);
        Bus b; Rng r (10);
        Events on; chord (on, true); auto full = fullRegistration (p, 1.0);
        run (p, b, 8192, &on, &full, 3, mode);
        Stream s; p.comp->getState (&s);
        for (int i = 0; i < 200; ++i)
        {
            const int n = i % 3 == 0 ? 8192 : (int) (r() % 8192);
            playBlock (p, b, r, n, 3, mode);
            if (! b.finite (n)) bad = true;
            if (i == 100) { s.pos = 0; p.comp->setState (&s); }
        }
        p.close();
    }
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// Dense, sample-accurate automation as drawn in a DAW: hundreds of points per block for many
// parameters at once, the same parameter in two lanes, offsets out of order and past the block.
static bool hostAutomationFlood()
{
    const char* H = "automation-flood";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p, 48000.0, 1024);
    Bus b; Rng r (11); bool bad = false;
    Events on; chord (on, true); run (p, b, 256, &on);
    for (int blk = 0; blk < 300; ++blk)
    {
        Lanes ls; const int n = 1024;
        for (size_t k = 0; k < gParams.size(); k += 1 + (size_t) (r() % 3))
        {
            Lane l; l.id = gParams[k].first;
            const int pts = (int) (r() % 400);
            for (int i = 0; i < pts; ++i) l.pts.emplace_back (blk % 5 == 0 ? (int32) (r() % 3000) - 500 : (int32) (i * n / std::max (1, pts)), (r() % 1001) / 1000.0);
            ls.l.push_back (l);
            if (r() % 10 == 0) ls.l.push_back (l);   // the same parameter twice
        }
        run (p, b, n, nullptr, &ls);
        if (! b.finite (n)) bad = true;
    }
    p.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// MIDI controllers recorded from a keyboard, as VST3 hosts send them (changes of the hidden
// parameters IMidiMapping names): pitch bend, mod wheel, expression and sustain on three channels,
// a point every 64, 16, 4 and 1 samples. Reports how much of real time it takes.
static bool hostCcFlood()
{
    const char* H = "cc-flood";
    Plug p; if (! p.open (gPath)) return false;
    IMidiMapping* mm = nullptr; p.ctrl->queryInterface (IMidiMapping::iid, (void**) &mm);
    if (! mm) { fail (H, "no IMidiMapping"); p.close(); return false; }
    std::vector<ParamID> ids;
    for (int16 ch = 0; ch < 3; ++ch)
        for (int16 cc : { (int16) kPitchBend, (int16) 1, (int16) 11, (int16) 64 })
        { ParamID id; if (mm->getMidiControllerAssignment (0, ch, cc, id) == kResultTrue) ids.push_back (id); }
    mm->release();
    prepare (p, 48000.0, 512);
    Bus b; bool bad = false;
    Events on; chord (on, true); run (p, b, 512, &on);
    for (int step : { 64, 16, 4, 1 })
    {
        const int blocks = 200;
        auto t0 = Clock::now();
        for (int blk = 0; blk < blocks; ++blk)
        {
            Lanes ls;
            for (size_t k = 0; k < ids.size(); ++k)
            {
                Lane l; l.id = ids[k];
                for (int i = 0; i < 512; i += step) l.pts.emplace_back (i, 0.5 + 0.5 * std::sin ((blk * 512 + i) * 0.001 + (double) k));
                ls.l.push_back (l);
            }
            run (p, b, 512, nullptr, &ls);
            if (! b.finite (512)) bad = true;
        }
        const double used = ms (t0, Clock::now()), real = blocks * 512 / 48.0;
        printf ("  a point every %2d samples on %d controllers: %.0f%% of real time\n", step, (int) ids.size(), 100.0 * used / real);
        if (step >= 4 && used > real && ! getenv ("ZOO_NO_TIMING"))   // sanitizer builds run slower
            fail (H, "cannot keep up in real time with a point every " + std::to_string (step) + " samples");
    }
    p.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// Transports: none, playing, looping, tempo 0, negative or NaN, sample position jumping back.
static bool hostTransports()
{
    const char* H = "transports";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    Bus b; Rng r (12); bool bad = false;
    for (int i = 0; i < 600; ++i)
    {
        ProcessContext c {};
        c.state = (uint32) r(); c.sampleRate = i % 7 == 0 ? 0.0 : 48000.0; c.tempo = i % 5 == 0 ? std::nan ("") : i % 5 == 1 ? -120.0 : i % 5 == 2 ? 0.0 : 1e9;
        c.projectTimeSamples = (int64) r() - (int64) 0x7fffffff; c.timeSigNumerator = (int32) (r() % 3); c.timeSigDenominator = 0;
        c.projectTimeMusic = std::nan (""); c.barPositionMusic = 1e300;
        Events ev; if (i % 20 == 0) chord (ev, i % 40 == 0);
        run (p, b, 512, &ev, nullptr, 3, kRealtime, i % 3 == 0 ? nullptr : &c);
        if (! b.finite (512)) bad = true;
    }
    p.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// Cubase / Ableton "suspend when idle": setProcessing off and on between blocks (from the audio
// thread, as the rules allow), with notes held across, and zero-sample flush calls in between.
static bool hostSuspendResume()
{
    const char* H = "suspend-resume";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    Bus b; Rng r (13); bool bad = false;
    Events on; chord (on, true); run (p, b, 256, &on);
    for (int i = 0; i < 2000; ++i)
    {
        if (r() % 4 == 0) p.proc->setProcessing ((r() % 2) != 0);
        if (r() % 10 == 0) { Changes c; c.q.emplace_back (gParams[r() % gParams.size()].first, 1.0); run (p, b, 0, nullptr, &c); }
        playBlock (p, b, r, 128);
        if (! b.finite (128)) bad = true;
    }
    p.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

#ifndef _WIN32
// The editor on Linux and the Mac, as Bitwig/Reaper/Ardour embed it: an X11 window (and the host's run loop
// handed over through IPlugFrame) or a Cocoa view, the window opened and closed again and again while playing,
// two instances' windows at once, scale factors and sizes from odd hosts.
#ifdef __APPLE__
static const FIDString kHostView = kPlatformTypeNSView;
#else
static const FIDString kHostView = kPlatformTypeX11EmbedWindowID;
#endif
struct Frame : IPlugFrame
{
    int resizes = 0;
    tresult PLUGIN_API resizeView (IPlugView* v, ViewRect* r) override { ++resizes; return v->onSize (r); }
    tresult PLUGIN_API queryInterface (const TUID iid, void** o) override
    {
        if (FUnknownPrivate::iidEqual (iid, IPlugFrame::iid) || FUnknownPrivate::iidEqual (iid, FUnknown::iid)) { *o = this; return kResultOk; }
#ifdef __linux__
        if (FUnknownPrivate::iidEqual (iid, Linux::IRunLoop::iid)) { *o = &runLoop; return kResultOk; }
#endif
        *o = nullptr; return kNoInterface;
    }
    NOREF
};

static void pumpUi (double msTotal)
{
    auto t0 = Clock::now();
    do { pumpMessages(); pumpWindows(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
    while (ms (t0, Clock::now()) < msTotal);
}

static bool hostEditorOpened()
{
    const char* H = "editor";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    std::atomic<bool> stop { false }, bad { false };
    std::thread audio ([&] { Bus b; Rng r (14); while (! stop) { playBlock (p, b, r, 256); if (! b.finite (256)) bad = true; std::this_thread::sleep_for (std::chrono::milliseconds (1)); } });
    Frame frame; int opened = 0;
    auto t0 = Clock::now();
    while (ms (t0, Clock::now()) < gSecs * 1000.0 || opened < 3)
    {
        IPlugView* v = p.ctrl->createView (ViewType::kEditor);
        if (! v) { fail (H, "no editor"); break; }
        if (v->isPlatformTypeSupported (kHostView) != kResultTrue) { fail (H, "this system's windows not supported"); v->release(); break; }
        ViewRect r {}; v->getSize (&r);
        Win w (r.getWidth(), r.getHeight());
        v->setFrame (&frame);
        IPlugViewContentScaleSupport* sc = nullptr; v->queryInterface (IPlugViewContentScaleSupport::iid, (void**) &sc);
        if (sc && opened % 3 == 1) sc->setContentScaleFactor (opened % 2 ? 2.0f : 1.25f);
        if (v->attached ((void*) w.w, kHostView) != kResultOk) { fail (H, "attached failed"); v->release(); break; }
        pumpUi (150);
#ifdef __APPLE__   // is it really drawn, in every quarter of its window?
        if (opened < 2)
        {
            double spread = 0; const auto d0 = Clock::now();
            do { pumpUi (200); spread = panelSpread (w.w); } while (spread >= 0 && spread < 3.0 && ms (d0, Clock::now()) < 8000.0);
            printf ("  panel drawn: brightness spread %.1f in its emptiest quarter, %.0f ms after opening\n", spread, ms (d0, Clock::now()) + 150.0); fflush (stdout);
            if (spread >= 0 && spread < 3.0) fail (H, "the panel is not drawn");
        }
#endif
        if (opened % 2 == 0) { ViewRect nr { 0, 0, r.getWidth() * 3 / 2, r.getHeight() * 3 / 2 }; v->checkSizeConstraint (&nr); v->onSize (&nr); pumpUi (50); }
        if (opened % 4 == 3) { ViewRect z { 0, 0, 0, 0 }; v->checkSizeConstraint (&z); ViewRect h { 0, 0, 30000, 30000 }; v->checkSizeConstraint (&h); }
        // a preset loaded and controls moved while the window is open
        { Stream s; p.comp->getState (&s); s.pos = 0; p.ctrl->setComponentState (&s); for (int k = 0; k < 30; ++k) p.ctrl->setParamNormalized (gParams[(size_t) k * 7 % gParams.size()].first, (k % 2) * 1.0); }
        pumpUi (100);
        v->removed();
        if (sc) sc->release();
        v->setFrame (nullptr);
        v->release();
        pumpUi (20);
        ++opened;
    }
    // two windows of two instances at once, closed in the opposite order
    {
        Plug q; if (! q.open (gPath)) return false;
        IPlugView* a = p.ctrl->createView (ViewType::kEditor); IPlugView* c = q.ctrl->createView (ViewType::kEditor);
        if (a && c)
        {
            ViewRect r {}; a->getSize (&r); Win wa (r.getWidth(), r.getHeight()), wc (r.getWidth(), r.getHeight());
            a->setFrame (&frame); c->setFrame (&frame);
            a->attached ((void*) wa.w, kHostView); c->attached ((void*) wc.w, kHostView);
            pumpUi (300);
            a->removed(); a->release(); pumpUi (50);
            c->removed(); c->release(); pumpUi (50);
        }
        q.close();
    }
    stop = true; audio.join();
    pumpUi (50);
    p.close();
    printf ("  editor opened %d times, resizeView %d\n", opened, frame.resizes);
#ifdef __linux__
    printf ("  run loop calls off the UI thread %d\n", runLoop.offThread);
    if (runLoop.offThread) fail (H, "the plugin used the host run loop off the UI thread");
#endif
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// The editor open while the organ plays loud (the VU meters move, the display blinks), as a DAW
// shows it for minutes: the plugin draws on its own thread but holds the DAW's UI thread (YUP's
// message manager lock) while it paints, so a slow frame is a frozen DAW. Times every UI-thread
// turn of the run loop (FAIL if 1 % of them take over 100 ms). The registration changes 20 times
// a second meanwhile (automation, MIDI-learned tabs), and the plugin's memory must not keep
// growing (FAIL > 64 MB over the last 4 s or more; the largest layout is shown first). ZOO_NO_CHANGES=1: no changes.
static bool hostEditorPlaying()
{
    const char* H = "editor-playing";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    std::atomic<bool> stop { false }, bad { false };
    const bool changes = std::getenv ("ZOO_NO_CHANGES") == nullptr;
    std::thread audio ([&] {
        Bus b; Events on; chord (on, true);
        // first every parameter at its top for a moment, so the panel's largest layout (every section on, the
        // tallest window) is drawn once: the renderer's buffers grow to the largest window it has shown and
        // stay, which is not a leak; then everything back to 0 and the full registration
        {
            Changes top, zero;
            for (auto& [id, t] : gParams) { top.q.emplace_back (id, 1.0); zero.q.emplace_back (id, 0.0); }
            run (p, b, 256, nullptr, &top);
            const auto w0 = Clock::now();
            while (! stop && ms (w0, Clock::now()) < 1500.0) { run (p, b, 256, nullptr, nullptr); std::this_thread::sleep_for (std::chrono::microseconds (5333)); }
            run (p, b, 256, nullptr, &zero);
        }
        auto full = fullRegistration (p, 1.0);
        run (p, b, 256, &on, &full);
        auto next = Clock::now();
        Rng r (31); int n = 0;
        while (! stop)
        {
            // a registration that keeps changing (automation, MIDI-learned tabs): 20 changes a second
            Changes ch;
            if (changes && ++n % 10 == 0 && ! gParams.empty()) ch.q.emplace_back (gParams[r() % gParams.size()].first, (r() % 3) * 0.5);
            run (p, b, 256, nullptr, &ch); if (! b.finite (256)) bad = true;
            next += std::chrono::microseconds (5333);   // in real time, as a sound card asks
            std::this_thread::sleep_until (next);
        }
    });
    IPlugView* v = p.ctrl->createView (ViewType::kEditor);
    if (! v) { stop = true; audio.join(); p.close(); fail (H, "no editor"); return false; }
    ViewRect r {}; v->getSize (&r);
    Win w (r.getWidth(), r.getHeight());
    Frame frame; v->setFrame (&frame);
    if (v->attached ((void*) w.w, kHostView) != kResultOk) { v->release(); stop = true; audio.join(); p.close(); fail (H, "attached failed"); return false; }
    std::vector<double> turns;
    pumpUi (3000);   // the first frames and the textures arriving (a whole redraw) are not what is measured
    double rss0 = -1.0;   // taken 2 s in, so the cache is past its first lines
    auto t0 = Clock::now();
    while (ms (t0, Clock::now()) < std::max (6.0, gSecs * 6.0) * 1000.0)
    {
        if (rss0 < 0.0 && ms (t0, Clock::now()) > 2000.0) rss0 = rssMB();
        const auto a = Clock::now();
        pumpMessages();
        turns.push_back (ms (a, Clock::now()));
        pumpWindows();
        std::this_thread::sleep_for (std::chrono::milliseconds (4));
    }
    const double rss1 = rssMB();
    const auto c0 = Clock::now();
    v->removed(); v->setFrame (nullptr); v->release();
    const double closeMs = ms (c0, Clock::now());
    stop = true; audio.join();
    pumpUi (50);
    p.close();
    std::vector<double> sorted = turns; std::sort (sorted.begin(), sorted.end());
    double total = 0.0; for (double t : turns) total += t;
    const double maxMs = sorted.empty() ? 0.0 : sorted.back();
    const double p99 = sorted.empty() ? 0.0 : sorted[sorted.size() * 99 / 100];
    printf ("  UI thread turns %zu, held %.1f%% of the time, median %.2f ms, p99 %.2f ms, max %.1f ms; window closed in %.1f ms; memory %+.1f MB\n", turns.size(),
            100.0 * total / ms (t0, Clock::now()), sorted.empty() ? 0.0 : sorted[sorted.size() / 2],
            p99, maxMs, closeMs, rss1 - rss0);
    // until 2026-12-21 every new line of the display stayed in a text cache: ~25 MB more each second
    // (the cache may still fill to its limit, about 40 MB, and the heap around it: up to 96 MB more was seen in
    // two minutes, and then flat for as long as the window stayed open)
    const double watched = std::max (6.0, gSecs * 6.0);
    const bool grew = rss1 - rss0 > std::min (160.0, 64.0 + 2.0 * watched);
    // one slow frame can be a whole redraw on a slow software renderer (CI); every frame slow is a frozen DAW
    if (p99 > 100.0) fail (H, "the plugin held the DAW's UI thread for more than 100 ms in 1 % of its turns");
    if (grew) fail (H, "the plugin's memory keeps growing while its window is open");
    if (bad) fail (H, "non-finite output");
    return ! bad && p99 <= 100.0 && ! grew;
}

// The editor resized as a musician does it (user report on 0.8.2, CLAP: "shows but can't be
// resized"; the window code is shared with VST3): the host's frame dragged (checkSizeConstraint +
// onSize), and the plugin's own Size choice (resizeView; the host's window follows, then onSize).
// The plugin's window must stay at the host window's top left corner and match its size.
struct ResizeFrame : Frame
{
    HostWin host {};
    tresult PLUGIN_API resizeView (IPlugView* v, ViewRect* r) override
    { ++resizes; resizeHostWin (host, (uint32_t) std::max (1, r->getWidth()), (uint32_t) std::max (1, r->getHeight())); return v->onSize (r); }
};

// Ardour (GTK) on SIZE: it tells the view the new size, but its window does not get smaller than what the view was last
// measured to need, so a moment later the view gets the old size back; only then is it measured anew.
struct ArdourFrame : ResizeFrame
{
    int least = 0, wanted = 0, refused = 0; IPlugView* giveBack = nullptr; ViewRect old {};
    tresult PLUGIN_API resizeView (IPlugView* v, ViewRect* r) override
    {
        wanted = r->getWidth();
        if (wanted >= least) { giveBack = nullptr; return ResizeFrame::resizeView (v, r); }
        ++resizes; ++refused; const Sz s = hostSize (host); old = { 0, 0, (int32) s.w, (int32) s.h }; giveBack = v; return v->onSize (r);
    }
    void later() { if (giveBack) { IPlugView* v = giveBack; giveBack = nullptr; least = wanted; v->onSize (&old); } }
};

static bool hostEditorResize()
{
    const char* H = "editor-resize";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    bool ok = true;
    auto check = [&] (const char* what, IPlugView* v, HostWin host, int beforeW, bool mustChange) {
        const Sz hw = hostSize (host), c = childSize (host); const int cw = c.w, chh = c.h, cx = c.x, cy = c.y;
        ViewRect r {}; v->getSize (&r);
        printf ("  %-26s host window %dx%d, plugin window %dx%d at %d,%d, getSize %dx%d\n", what, hw.w, hw.h, cw, chh, cx, cy, r.getWidth(), r.getHeight()); fflush (stdout);
        if (cx != 0 || cy != 0) { fail (H, std::string (what) + ": the plugin window is not at the host window's top left corner"); ok = false; }
        if (std::abs (cw - hw.w) > 2 || std::abs (chh - hw.h) > 2 || std::abs (r.getWidth() - cw) > 2 || std::abs (r.getHeight() - chh) > 2)
        { fail (H, std::string (what) + ": the host window, the plugin window and getSize disagree"); ok = false; }
        if (mustChange && std::abs (cw - beforeW) <= 2) { fail (H, std::string (what) + ": the plugin window did not change size"); ok = false; }
        return cw;
    };
    // as it does on a big screen: then the menu picks 150%. Asked at every opening: on a Mac with a small screen, this
    // host makes the screen larger once its first window is open (host_window_mac.mm), and the next one opens larger
    bool opensAt125 = false;
    for (int pass = 0; pass < 3; ++pass)
    {
        if (pass == 1) setenv ("SSO25_TEST_SCALE", "1.25", 1);   // the Size menu picks another size a moment after opening
        if (pass == 2) setenv ("SSO25_TEST_SCALE", "0.6", 1);                         // a smaller one (it opens at 75% or more), in a host that refuses it once
        Plug p; if (! p.open (gPath)) return false;
        prepare (p);
        IPlugView* v = p.ctrl->createView (ViewType::kEditor);
        if (! v) { fail (H, "no editor"); p.close(); return false; }
        ViewRect r {}; v->getSize (&r);
        opensAt125 = std::abs (r.getWidth() - 1520) < 10;   // the panel is 1216 wide at 100%
        if (pass == 1 && opensAt125) setenv ("SSO25_TEST_SCALE", "1.5", 1);   // read a moment after opening
        Win w (r.getWidth(), r.getHeight());
        ArdourFrame frame; frame.host = w.w; frame.least = pass == 2 ? r.getWidth() : 0; v->setFrame (&frame);
        v->attached ((void*) w.w, kHostView);
        if (pass == 2)
        {
            for (int k = 0; k < 300; ++k) { pumpUi (10); frame.later(); }
            printf ("  Size menu, refused %d of %d times\n", frame.refused, frame.resizes);
            check ("Size menu 60%, refused once", v, w.w, r.getWidth(), true);
            if (frame.refused < 1) { fail (H, "the host never refused a size"); ok = false; }
            unsetenv ("SSO25_TEST_SCALE");
        }
        else if (pass == 0)
        {
            pumpUi (300);
            int cw = check ("opened", v, w.w, 0, false);
            for (int k = 0; k < 2; ++k)
            {
                const double target = k == 0 ? 1.4 : 0.8;
                for (int step = 1; step <= 10; ++step)
                {
                    const double f = 1.0 + (target - 1.0) * step / 10.0;
                    ViewRect nr { 0, 0, (int32) (r.getWidth() * f), (int32) (r.getHeight() * f) + step * 3 };
                    v->checkSizeConstraint (&nr); resizeHostWin (w.w, (uint32_t) nr.getWidth(), (uint32_t) nr.getHeight()); v->onSize (&nr);
                    pumpUi (20);
                }
                pumpUi (600);
                cw = check (k == 0 ? "host frame dragged bigger" : "host frame dragged smaller", v, w.w, cw, true);
            }
        }
        else
        {
            pumpUi (3000);
            printf ("  Size menu: resizeView %d\n", frame.resizes);
            check (opensAt125 ? "Size menu 150%" : "Size menu 125%", v, w.w, r.getWidth(), true);
            unsetenv ("SSO25_TEST_SCALE");
        }
        v->removed(); v->setFrame (nullptr); v->release(); pumpUi (20);
        p.close();
    }
    return ok;
}

#ifdef __linux__
// A screen at 125% to 350%, as Studio One, Cubase and WaveLab run on Windows: the DAW gives the scale, asks for the size
// again and again before and after it opens the window, and hands the same size back. At odd scales every whole number is
// rounded, and a window that rounds twice grows, shrinks or loses its shape (Studio One 8 at 150%, 225%, 300% and 350%
// with the SDK's own examples). SDL takes the scale of a Linux screen from the environment.
static bool hostEditorScales()
{
    const char* H = "editor-scales";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    double shape = 0;
    bool ok = true;
    for (double scale : { 1.0, 1.25, 1.5, 1.75, 2.25, 3.0, 3.5 })
    {
        setenv ("SDL_VIDEO_X11_SCALING_FACTOR", std::to_string (scale).c_str(), 1);
        Plug p; if (! p.open (gPath)) return false;
        prepare (p);
        IPlugView* v = p.ctrl->createView (ViewType::kEditor);
        if (! v) { fail (H, "no editor"); p.close(); return false; }
        IPlugViewContentScaleSupport* sc = nullptr; v->queryInterface (IPlugViewContentScaleSupport::iid, (void**) &sc);
        if (! sc || sc->setContentScaleFactor ((float) scale) != kResultTrue) { fail (H, "the scale is refused (WaveLab 13 then does not scale the window)"); ok = false; }
        ViewRect first {}, r {}; v->getSize (&first);
        for (int i = 0; i < 5; ++i) { v->getSize (&r); if (r.getWidth() != first.getWidth() || r.getHeight() != first.getHeight()) { fail (H, "getSize gives another size when asked again"); ok = false; break; } }
        Win w (first.getWidth(), first.getHeight());
        ResizeFrame frame; frame.host = w.w; v->setFrame (&frame);
        v->attached ((void*) w.w, kHostView);
        if (sc) { sc->setContentScaleFactor ((float) scale); sc->release(); }
        pumpUi (400);
        ViewRect open {}; v->getSize (&open);
        for (int i = 0; i < 10; ++i)   // the DAW gives back what it was told
        {
            v->getSize (&r); v->checkSizeConstraint (&r); resizeHostWin (w.w, (uint32_t) r.getWidth(), (uint32_t) r.getHeight()); v->onSize (&r); pumpUi (30);
        }
        pumpUi (400);
        v->getSize (&r);
        const Sz c = childSize (w.w);
        const double now = (double) c.w / c.h;
        if (shape == 0) shape = now;
        printf ("  at %.0f%%: %dx%d before it opens, %dx%d open, %dx%d at the end, the plugin window %dx%d (%.3f wide to 1 high)\n",
                scale * 100, first.getWidth(), first.getHeight(), open.getWidth(), open.getHeight(), r.getWidth(), r.getHeight(), c.w, c.h, now); fflush (stdout);
        if (std::abs (open.getWidth() - first.getWidth()) > 2 || std::abs (open.getHeight() - first.getHeight()) > 2) { fail (H, "the window opens in another size than it told before"); ok = false; }
        if (std::abs (r.getWidth() - open.getWidth()) > 2 || std::abs (r.getHeight() - open.getHeight()) > 2) { fail (H, "the window changes size though the DAW gives back the size it was told"); ok = false; }
        if (std::abs (c.w - r.getWidth()) > 2 || std::abs (c.h - r.getHeight()) > 2) { fail (H, "the plugin window and getSize disagree"); ok = false; }
        if (std::abs (now - shape) > 0.02) { fail (H, "the panel lost its shape"); ok = false; }
        v->removed(); v->setFrame (nullptr); v->release(); pumpUi (20);
        p.close();
    }
    unsetenv ("SDL_VIDEO_X11_SCALING_FACTOR");
    return ok;
}
#endif

// The host's window goes away before the plugin is told (removed() after the parent X window was
// destroyed): a DAW closing a floating plugin window from the window manager. The VST3 rules want
// removed() first; X11 then has destroyed the plugin's own window with its parent.
static bool hostEditorParentGone()
{
    const char* H = "editor-parent-gone";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Plug p; if (! p.open (gPath)) return false;
    Frame frame;
    IPlugView* v = p.ctrl->createView (ViewType::kEditor);
    if (! v) { fail (H, "no editor"); return false; }
    ViewRect r {}; v->getSize (&r);
    auto w = std::make_unique<Win> (r.getWidth(), r.getHeight());
    v->setFrame (&frame);
    v->attached ((void*) w->w, kHostView);
    pumpUi (200);
    w.reset();          // the host's window is destroyed first
    pumpUi (100);
    v->removed();
    v->release();
    pumpUi (50);
    p.close();
    return true;
}

#ifdef __linux__   // what follows is about X11 and the Linux run loop
static bool hostEditorGtkSocket()
{
    const char* H = "editor-gtk-socket";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Plug p; if (! p.open (gPath)) return false;
    Frame frame;
    for (int opening = 0; opening < 2; ++opening)   // the second time as well: Ardour's user closes and opens it
    {
        IPlugView* v = p.ctrl->createView (ViewType::kEditor);
        if (! v) { fail (H, "no editor"); return false; }
        ViewRect r {}; v->getSize (&r);
        SocketWin w (r.getWidth(), r.getHeight()); w.redirect();
        v->setFrame (&frame);
        fflush (stdout);
        {
            HangGuard guard (30);
            v->attached ((void*) w.w, kHostView);
            auto t0 = Clock::now();
            while (ms (t0, Clock::now()) < 600.0) { pumpMessages(); w.answer(); std::this_thread::sleep_for (std::chrono::milliseconds (5)); }
        }
        if (! w.childIsRight ((unsigned) r.getWidth(), (unsigned) r.getHeight())) fail (H, "the plugin's window is not shown in the host's");
        v->removed(); v->setFrame (nullptr); v->release(); pumpUi (30);
    }
    p.close();
    return true;
}

// Two instances, the first one deleted (a user removing a track): on Linux the plugin's message
// thread runs from a timer on the host's run loop, which must stay registered for the instance left.
// (The CLAP wrapper lost it: ClapZoo first-instance-deleted.)
static bool hostFirstInstanceDeleted()
{
    const char* H = "first-instance-deleted";
    Plug* a = new Plug; Plug b;
    if (! a->open (gPath) || ! b.open (gPath)) return false;
    pumpMessages();
    const size_t both = runLoop.timers.size();
    a->close(); delete a;
    pumpMessages();
    const size_t alone = runLoop.timers.size();
    printf ("  run loop timers: both instances %zu, after deleting the first %zu\n", both, alone);
    b.close();
    printf ("  after deleting both %zu\n", runLoop.timers.size());
    if (both > 0 && alone == 0) { fail (H, "the instance left has no run loop timer: its window and message thread stop"); return false; }
    return true;
}

#endif

// (invalid) A careless host: the editor view outlives its controller (released after
// terminate), and removed() comes twice. VST3 forbids both; some old hosts do it.
static bool hostEditorCareless()
{
    const char* H = "editor-careless (invalid)";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    Plug p; if (! p.open (gPath)) return false;
    Frame frame;
    IPlugView* v = p.ctrl->createView (ViewType::kEditor);
    if (! v) { fail (H, "no editor"); return false; }
    ViewRect r {}; v->getSize (&r);
    Win w (r.getWidth(), r.getHeight());
    v->setFrame (&frame);
    v->attached ((void*) w.w, kHostView);
    pumpUi (200);
    v->removed();
    v->removed();
    p.close();          // controller terminated and released, view still held
    pumpUi (50);
    v->release();
    pumpUi (50);
    return true;
}
#endif

#ifndef _WIN32
// A player changes something that is no parameter: a control learned from a tab's menu. The song has something to save
// then, and a DAW knows it only from IComponentHandler2: without that call it closes the song and asks nothing, and the
// control is gone. A song that was only opened, looked at and played has nothing to save.
struct SaveNotice : IComponentHandler2
{
    std::atomic<int> dirty { 0 };
    tresult PLUGIN_API setDirty (TBool state) override { if (state) ++dirty; return kResultOk; }
    tresult PLUGIN_API requestOpenEditor (FIDString) override { return kNotImplemented; }
    tresult PLUGIN_API startGroupEdit() override { return kResultOk; }
    tresult PLUGIN_API finishGroupEdit() override { return kResultOk; }
    tresult PLUGIN_API queryInterface (const TUID, void** obj) override { *obj = nullptr; return kNoInterface; }
    NOREF
};
struct SavingHandler : Handler
{
    SaveNotice notice;
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (FUnknownPrivate::iidEqual (iid, IComponentHandler2::iid)) { *obj = (IComponentHandler2*) &notice; return kResultOk; }
        return Handler::queryInterface (iid, obj);
    }
};

static bool hostEditorLearn()
{
    const char* H = "editor-learn";
    if (! haveScreen()) { printf ("  no display: skipped\n"); return true; }
    if (! mouseCan()) { printf ("  the mouse cannot be moved from here: skipped\n"); return true; }
    SavingHandler daw;
    Plug p; if (! p.open (gPath)) return false;
    p.ctrl->setComponentHandler (&daw);
    ParamID cc20 = 0; IMidiMapping* mm = nullptr; p.ctrl->queryInterface (IMidiMapping::iid, (void**) &mm);
    if (! mm || mm->getMidiControllerAssignment (0, 0, 20, cc20) != kResultOk) { fail (H, "no parameter for CC 20"); if (mm) mm->release(); p.close(); return false; }
    mm->release();
    prepare (p);
    bool ok = true;
    Bus b;
    auto maps = [&] { Stream s; p.comp->getState (&s); return std::string (s.d.begin(), s.d.end()).find ("<Map ") != std::string::npos; };
    { Stream s; p.comp->getState (&s); s.pos = 0; p.comp->setState (&s); s.pos = 0; p.ctrl->setComponentState (&s); }   // the song is opened
    // The menu opens under the tab and its first entry, under the title, is MIDI Learn: how far down depends on the panel's
    // size, which depends on the screen. One try per window: a try that misses can leave its menu open (a click outside the
    // plugin does not close it on every system), and the next right click would only close that one.
    const double tries[] = { 0.0, 0.17, 0.16, 0.18, 0.15, 0.19, 0.14, 0.2, 0.13, 0.22, 0.12 };
    std::string seen;
    for (double down : tries)
    {
        const bool looking = down == 0.0;   // the first visit changes nothing
        if (! ok || maps()) break;
        IPlugView* v = p.ctrl->createView (ViewType::kEditor);
        if (! v) { fail (H, "no editor"); ok = false; break; }
        ViewRect r {}; v->getSize (&r);
        Win win (r.getWidth(), r.getHeight() + 60); ResizeFrame frame; frame.host = win.w; v->setFrame (&frame);
        v->attached ((void*) win.w, kHostView); pumpUi (800);
        for (bool on : { true, false }) { Events e; e.note (on, 0, 60); e.note (on, 0, 64); run (p, b, 256, &e); pumpUi (60); }
        if (looking) { if (daw.notice.dirty != 0) { fail (H, "the DAW was told to save a song nobody changed"); ok = false; } }
        else
        {
            const ViewRect asked = r; v->getSize (&r); const int w = r.getWidth(), h = r.getHeight();   // as it is now
            const auto [rx, ry] = screenPos (win.w);
            const int x = rx + (int) std::lround (w * 0.2335), y = ry + (int) std::lround (h * 0.19);   // Swell, Flute 8'
            auto click = [&] (int cx, int cy, int button) { mouseTo (cx, cy, false); pumpUi (150); mouseButton (cx, cy, true, button); pumpUi (80); mouseButton (cx, cy, false, button); pumpUi (400); };
            auto values = [&] { std::vector<double> all; for (auto& pr : p.params()) all.push_back (p.ctrl->getParamNormalized (pr.first)); return all; };
            const auto before = values();
            click (x, y, 3);
            click (x + 40, y + (int) std::lround (h * down), 1);
            Changes c; c.q.emplace_back (cc20, 0.8); run (p, b, 256, nullptr, &c); pumpUi (300);
            const auto after = values();
            int moved = 0; for (size_t k = 0; k < before.size() && k < after.size(); ++k) moved += std::abs (after[k] - before[k]) > 1e-6;
            char line[200]; snprintf (line, sizeof line, "  tried %.3f down a panel of %dx%d (%dx%d before it opened) at %d,%d: %d parameters moved\n", down, w, h, asked.getWidth(), asked.getHeight(), rx, ry, moved);
            seen += line;
        }
        v->removed(); v->setFrame (nullptr); v->release(); pumpUi (30);
    }
    if (ok)
    {
        printf ("  a control learned: %s; the DAW was told %d time(s) that there is something to save\n%s", maps() ? "yes" : "no", daw.notice.dirty.load(), seen.c_str()); fflush (stdout);
        if (! maps()) { fail (H, "no control could be learned (has the tab's menu changed?)"); ok = false; }
        else if (daw.notice.dirty == 0) { fail (H, "a control was learned, and the DAW does not know that there is something to save"); ok = false; }
    }
    p.close();
    return ok;
}

// The order a DAW takes a plugin apart in. VST3 only asks that the view goes before its controller
// is terminated, that the two halves are disconnected before either is terminated, and that each
// is terminated before it is released; the order between the component and the controller is
// free, and hosts differ. Every allowed order, with the editor open and notes held, then (invalid)
// orders where the editor view outlives the component or the controller.
static bool hostTeardownOrders()
{
    const char* H = "teardown-orders";
    const bool editor = haveScreen();
    // steps: 0 comp terminate, 1 comp release, 2 ctrl terminate, 3 ctrl release
    std::vector<std::array<int, 4>> orders;
    std::array<int, 4> o { 0, 1, 2, 3 };
    do {
        auto at = [&] (int s) { return (int) (std::find (o.begin(), o.end(), s) - o.begin()); };
        if (at (0) < at (1) && at (2) < at (3)) orders.push_back (o);
    } while (std::next_permutation (o.begin(), o.end()));
    const char* names[] = { "component terminate", "component release", "controller terminate", "controller release" };
    for (int pass = 0; pass < 3; ++pass)            // 0: view first (valid); 1: view after the component (invalid); 2: view last (invalid)
        for (auto& ord : orders)
        {
            if (pass > 0 && ! editor) break;
            std::string label = pass == 0 ? "view, disconnect" : "disconnect";
            for (int st : ord) { label += ", "; label += names[st]; if (pass == 1 && st == 1) label += ", view"; }
            if (pass == 2) label += ", view";
            printf ("  case: %s%s\n", pass ? "(invalid) " : "", label.c_str()); fflush (stdout);
            Plug p; if (! p.open (gPath)) return false;
            prepare (p);
            Bus b; Rng r (20); Events on; chord (on, true); run (p, b, 256, &on);
            IPlugView* v = nullptr; Frame frame; std::unique_ptr<Win> w;
            if (editor && (v = p.ctrl->createView (ViewType::kEditor)) != nullptr)
            {
                ViewRect vr {}; v->getSize (&vr); w = std::make_unique<Win> (vr.getWidth(), vr.getHeight());
                v->setFrame (&frame); v->attached ((void*) w->w, kHostView); pumpUi (60);
            }
            auto closeView = [&] { if (v) { v->removed(); v->release(); v = nullptr; pumpUi (20); } };
            for (int k = 0; k < 40; ++k) playBlock (p, b, r, 256);
            p.proc->setProcessing (false); p.comp->setActive (false);
            if (pass == 0) closeView();
            if (p.a && p.b) { p.a->disconnect (p.b); p.b->disconnect (p.a); p.a->release(); p.b->release(); p.a = p.b = nullptr; }
            p.ctrl->setComponentHandler (nullptr);
            p.proc->release(); p.proc = nullptr;
            for (int st : ord)
            {
                switch (st)
                {
                    case 0: p.comp->terminate(); break;
                    case 1: p.comp->release(); p.comp = nullptr; if (pass == 1) closeView(); break;
                    case 2: p.ctrl->terminate(); break;
                    case 3: p.ctrl->release(); p.ctrl = nullptr; break;
                }
                pumpUi (10);
            }
            closeView();
            p.separateCtrl = false;   // already done above
            p.f->release(); p.f = nullptr;
            {
                std::lock_guard<std::mutex> l (Plug::moduleLock());
                if (--Plug::moduleUsers() == 0) {
                    if (auto ex = (bool (*)()) dlsym (p.lib, "ModuleExit")) ex();
#ifdef __APPLE__
                    enterBundle ("", p.lib, false);
#endif
                }
            }
            dlclose (p.lib); p.lib = nullptr;
        }
    (void) H;
    return true;
}
#endif

// (invalid) Activation changed from the UI thread while the audio thread is inside process():
// VST3 says setActive never overlaps process, but hosts that stop the audio device late do it.
static bool hostActivationRace()
{
    const char* H = "activation-race (invalid)";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    std::atomic<bool> stop { false }, bad { false };
    std::thread audio ([&] { Bus b; Rng r (15); while (! stop) { playBlock (p, b, r, 512); if (! b.finite (512)) bad = true; } });
    Rng r (16); int flips = 0;
    timed ([&] {
        p.proc->setProcessing (false); p.comp->setActive (false);
        ProcessSetup s { kRealtime, kSample32, (int32) (64 << (r() % 5)), (r() % 2) ? 44100.0 : 96000.0 };
        p.proc->setupProcessing (s); p.comp->setActive (true); p.proc->setProcessing (true); ++flips;
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    });
    stop = true; audio.join(); p.close();
    printf ("  %d re-activations under the audio thread\n", flips);
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// Ableton's habits: the aux outputs only turned on once routed, while playing; re-setup with the
// same settings on every transport start; state saved on every edit (undo); bypass by the host.
static bool hostAbletonLike()
{
    const char* H = "ableton-like";
    Plug p; if (! p.open (gPath)) return false;
    SpeakerArrangement arr[4] = { SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo, SpeakerArr::kStereo };
    p.proc->setBusArrangements (nullptr, 0, arr, 4);
    p.comp->activateBus (kAudio, kOutput, 0, true); p.comp->activateBus (kEvent, kInput, 0, true);
    ProcessSetup s { kRealtime, kSample32, 512, 44100.0 };
    p.proc->setupProcessing (s); p.comp->setActive (true); p.proc->setProcessing (true);
    Bus b; Rng r (17); bool bad = false;
    int64 bypassId = -1, lineId = -1;
    for (auto& [id, t] : gParams) { if (t == "Bypass") bypassId = id; if (t.find ("Leslie (Internal") != std::string::npos) lineId = id; }
    for (int i = 0; i < 1500; ++i)
    {
        if (i % 300 == 150)
        {   // routing the extra outputs: deactivate, turn the buses on, activate again
            p.proc->setProcessing (false); p.comp->setActive (false);
            const bool on = (i / 300) % 2 == 0;
            p.comp->activateBus (kAudio, kOutput, 1, on); p.comp->activateBus (kAudio, kOutput, 2, on); p.comp->activateBus (kAudio, kOutput, 3, on);
            p.proc->setupProcessing (s); p.comp->setActive (true); p.proc->setProcessing (true);
        }
        if (i % 100 == 0) { p.proc->setProcessing (false); p.proc->setupProcessing (s); p.proc->setProcessing (true); }
        Changes c;
        if (i % 50 == 0 && lineId >= 0) c.q.emplace_back ((ParamID) lineId, (i / 50) % 3 * 0.5);
        if (i % 77 == 0 && bypassId >= 0) c.q.emplace_back ((ParamID) bypassId, (i / 77) % 2 * 1.0);
        Events ev; if (i % 30 == 0) chord (ev, (i / 30) % 2 == 0);
        run (p, b, 512, &ev, &c, (i / 300) % 2 == 0 && i % 300 >= 150 ? 4 : 1);
        if (! b.finite (512)) bad = true;
        if (i % 25 == 0) { Stream st; p.comp->getState (&st); }
    }
    p.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// FL Studio's habits: block sizes that change every call (its mixer splits blocks at every
// event), a max block it then exceeds by one, and the state read from the UI thread constantly.
static bool hostFlLike()
{
    const char* H = "fl-like";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p, 44100.0, 512);
    std::atomic<bool> stop { false }, bad { false };
    std::thread ui ([&] { while (! stop) { Stream s; p.comp->getState (&s); Stream c; p.ctrl->getState (&c); std::this_thread::sleep_for (std::chrono::milliseconds (1)); } });
    Bus b; Rng r (18);
    for (int i = 0; i < 6000; ++i)
    {
        const int n = i % 97 == 0 ? 513 : 1 + (int) (r() % 512);
        playBlock (p, b, r, n);
        if (! b.finite (n)) bad = true;
    }
    stop = true; ui.join(); p.close();
    if (bad) fail (H, "non-finite output");
    return ! bad;
}

// ---- DAWs that keep to the letter of the VST3 rules (Cubase, Nuendo, WaveLab, Studio One: not to be had without an
// account, so what the VST3 SDK and its documentation allow them to do is done here)

static std::string narrow (const String128 s) { std::string o; for (int i = 0; i < 128 && s[i]; ++i) o += s[i] < 128 ? (char) s[i] : '?'; return o; }

static ParamID paramCalled (const char* name)
{
    for (auto& p : gParams) if (p.second == name) return p.first;
    fail ("(setup)", std::string ("no parameter called ") + name);
    return 0;
}

// The time from one strike to the next in seconds: where the loudness, frame by frame, is most like itself.
static double strikeInterval (const std::vector<float>& x, double sr)
{
    const int frame = (int) (sr * 0.0025);
    std::vector<double> e;
    for (size_t i = 0; i + (size_t) frame <= x.size(); i += (size_t) frame)
    {
        double a = 0; for (int k = 0; k < frame; ++k) a += (double) x[i + (size_t) k] * x[i + (size_t) k];
        e.push_back (std::sqrt (a / frame));
    }
    double mean = 0; for (double v : e) mean += v / (double) e.size();
    for (auto& v : e) v -= mean;
    auto like = [&] (int lag) { double a = 0; for (size_t i = 0; i + (size_t) lag < e.size(); ++i) a += e[i] * e[i + (size_t) lag]; return a / (double) (e.size() - (size_t) lag); };
    int from = 40, best; double top = 0;
    for (int lag = 40; lag < 200; ++lag) top = std::max (top, like (lag));                        // 100 ms .. 500 ms
    while (from < 200 && like (from) < 0.8 * top) ++from;                                         // the first such time, not two of them
    best = from;
    for (int lag = from; lag < from * 5 / 4; ++lag) if (like (lag) > like (best)) best = lag;
    return best * frame / sr;
}

// Since VST 3.7 a plugin says which song information it wants (IProcessContextRequirements), and a DAW may leave out
// the rest: the tempo and the position must be on that list, or the repeats in time with the song are not.
static bool hostSongInfoAsAsked()
{
    const char* H = "song-info-as-asked";
    Plug p; if (! p.open (gPath)) return false;
    IProcessContextRequirements* req = nullptr;
    p.comp->queryInterface (IProcessContextRequirements::iid, (void**) &req);
    const uint32 asked = req ? req->getProcessContextRequirements() : 0;
    printf ("  asked for: 0x%x%s\n", asked, req ? "" : " (no IProcessContextRequirements)");
    if (req) req->release();
    prepare (p);
    using R = IProcessContextRequirements;
    double song = 0, seconds = 0;
    for (double bpm : { 75.0, 100.0 })
    {
        Bus b; std::vector<float> x;
        for (int i = 0; i < 1000; ++i, seconds += 256 / 48000.0, song += 256 / 48000.0 * bpm / 60.0)
        {
            ProcessContext c {}; c.sampleRate = 48000.0;
            c.projectTimeSamples = (int64) (seconds * 48000.0);      // (always there, whatever is asked for)
            if (asked & R::kNeedTransportState)       c.state |= ProcessContext::kPlaying;
            if (asked & R::kNeedTempo)                { c.state |= ProcessContext::kTempoValid; c.tempo = bpm; }
            if (asked & R::kNeedProjectTimeMusic)     { c.state |= ProcessContext::kProjectTimeMusicValid; c.projectTimeMusic = song; }
            if (asked & R::kNeedBarPositionMusic)     { c.state |= ProcessContext::kBarPositionValid; c.barPositionMusic = std::floor (song / 4.0) * 4.0; }
            if (asked & R::kNeedTimeSignature)        { c.state |= ProcessContext::kTimeSigValid; c.timeSigNumerator = c.timeSigDenominator = 4; }
            if (asked & R::kNeedContinousTimeSamples) { c.state |= ProcessContext::kContTimeValid; c.continousTimeSamples = c.projectTimeSamples; }
            Changes ch; Events ev;
            if (i == 0)
            {
                ch.q.emplace_back (paramCalled ("Effect Marimba Repeat"), 1.0);
                ch.q.emplace_back (paramCalled ("Marimba Repeat Tempo Sync"), 1.0);
                ev.note (true, 0, 60);
            }
            if (i == 999) ev.note (false, 0, 60);
            run (p, b, 256, &ev, &ch, 1, kRealtime, &c);
            if (i >= 100) x.insert (x.end(), b.c[0].begin(), b.c[0].begin() + 256);
        }
        const double want = 60.0 / bpm / 2.0, got = strikeInterval (x, 48000.0);   // 1/16, as the note value starts, on every other key: 1/8 on one key
        printf ("  at %.0f BPM the repeat strikes a key every %.1f ms (1/8 is %.1f ms)\n", bpm, got * 1000.0, want * 1000.0);
        if (std::fabs (got - want) > 0.004) fail (H, "the repeat does not follow the song's tempo");
    }
    p.close();
    return true;
}

// A MIDI program change: VST3 has no event for it. The DAW asks which unit the MIDI input's channel plays, looks up
// that unit's program list, and sets the parameter that chooses from it (Cubase, REAPER).
static bool hostProgramChange()
{
    const char* H = "program-change";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    IUnitInfo* units = nullptr;
    if (p.ctrl->queryInterface (IUnitInfo::iid, (void**) &units) != kResultOk || ! units) { fail (H, "no IUnitInfo"); p.close(); return false; }
    Bus b;
    for (int channel = 0; channel < 16; ++channel)
    {
        UnitID unit = -99; ProgramListID list = kNoProgramListId;
        if (units->getUnitByBus (kEvent, kInput, 0, channel, unit) != kResultOk) { fail (H, "no unit for MIDI channel " + std::to_string (channel + 1)); break; }
        for (int i = 0; i < units->getUnitCount(); ++i) { UnitInfo u {}; if (units->getUnitInfo (i, u) == kResultOk && u.id == unit) list = u.programListId; }
        int programs = 0;
        for (int i = 0; i < units->getProgramListCount(); ++i) { ProgramListInfo l {}; if (units->getProgramListInfo (i, l) == kResultOk && l.id == list) programs = l.programCount; }
        ParameterInfo chooser {}; bool found = false;
        for (int i = 0; i < p.ctrl->getParameterCount() && ! found; ++i)
            found = p.ctrl->getParameterInfo (i, chooser) == kResultOk && (chooser.flags & ParameterInfo::kIsProgramChange) && chooser.unitId == unit;
        if (! found || programs < 2 || chooser.stepCount != programs - 1) { fail (H, "no program list, or no parameter that chooses from it"); break; }
        const int program = (channel * 7 + 3) % programs;
        const double v = (double) program / chooser.stepCount;
        Changes ch; ch.q.emplace_back (chooser.id, v);
        run (p, b, 256, nullptr, &ch);
        p.ctrl->setParamNormalized (chooser.id, v);
        for (int k = 0; k < 5; ++k) { run (p, b, 256); pumpMessages(); }
        String128 name {}, shown {};
        units->getProgramName (list, program, name); p.ctrl->getParamStringByValue (chooser.id, v, shown);
        if (narrow (name).empty() || narrow (name) != narrow (shown)) fail (H, "the list says \"" + narrow (name) + "\", the parameter \"" + narrow (shown) + "\"");
        Stream st; p.comp->getState (&st);
        if (std::string (st.d.data(), st.d.size()).find ("factory=\"" + std::to_string (program) + "\"") == std::string::npos)
            fail (H, "program " + std::to_string (program) + " (" + narrow (name) + ") was not loaded");
    }
    for (int i = 0; i < 4; ++i) { UnitID unit = -99; if (units->getUnitByBus (kAudio, kOutput, i, 0, unit) != kResultOk) fail (H, "no unit for output " + std::to_string (i + 1)); }
    units->release();
    p.close();
    return true;
}

// Cubase and Nuendo leave out of the mix, and stop processing, what is flagged as silent. The flags are the plugin's to
// write: here they still hold what the block before left in them.
static bool hostSilenceFlags()
{
    const char* H = "silence-flags";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    for (int i = 1; i < 4; ++i) p.comp->setActive (false), p.comp->activateBus (kAudio, kOutput, i, i == 1);   // of the others, only the Great's is on
    p.comp->setActive (true); p.proc->setProcessing (true);
    Bus b; int wrong = 0, notClear = 0, unflagged = 0;
    for (int i = 0; i < 400; ++i)
    {
        float* c[4][2]; AudioBusBuffers out[4] {};
        for (int k = 0; k < 4; ++k)
        {
            for (int s = 0; s < 2; ++s) { c[k][s] = b.c[k * 2 + s].data(); std::fill (c[k][s], c[k][s] + 256, 0.5f); }
            out[k].numChannels = 2; out[k].channelBuffers32 = c[k]; out[k].silenceFlags = 3;
        }
        Events ev; Changes ch;
        if (i == 10) for (int k : { 60, 64, 67 }) { ev.note (true, 0, k); ev.note (true, 1, k - 12); }
        ProcessData d {}; d.processMode = kRealtime; d.symbolicSampleSize = kSample32; d.numSamples = 256;
        d.numOutputs = 4; d.outputs = out; d.inputEvents = &ev; d.inputParameterChanges = &ch;
        p.proc->process (d);
        for (int k = 0; k < 4; ++k)
            for (int s = 0; s < 2; ++s)
            {
                bool sound = false; for (int n = 0; n < 256; ++n) sound = sound || c[k][s][n] != 0.0f;
                const bool flagged = (out[k].silenceFlags >> s) & 1;
                if (flagged && sound) ++(k < 2 ? wrong : notClear);
                if (k >= 2 && ! flagged) ++unflagged;
            }
    }
    if (wrong) fail (H, "sound in " + std::to_string (wrong) + " channel blocks still flagged as silent");
    if (notClear) fail (H, "an output that is switched off is flagged as silent but not cleared");
    if (unflagged) fail (H, "an output that is switched off and cleared is not flagged as silent");
    p.close();
    return ! wrong && ! notClear && ! unflagged;
}

// A stream as hosts really hand them over: left at its end after writing, giving its bytes in pieces,
// or saying "failed" on the read that reaches the end (JUCE's wrapper has notes on WaveLab and others).
struct OddStream : Stream
{
    int32 piece = 1 << 30; bool badStatusAtEnd = false, badStatusAlways = false;
    tresult PLUGIN_API read (void* b, int32 n, int32* r) override
    {
        int32 got = 0;
        Stream::read (b, std::min (n, piece), &got);
        if (r) *r = got;
        return badStatusAlways || (badStatusAtEnd && got < n) ? kResultFalse : kResultOk;
    }
};

static bool hostStateStreams()
{
    const char* H = "state-streams";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    const ParamID tab = paramCalled ("Swell Flute 8'"), last = paramCalled ("Expression");
    auto set = [&] (double v) { Bus b; Changes c; c.q.emplace_back (tab, v); c.q.emplace_back (last, v); run (p, b, 64, nullptr, &c); p.ctrl->setParamNormalized (tab, v); p.ctrl->setParamNormalized (last, v); };
    set (1.0);
    Stream saved; p.comp->getState (&saved);
    printf ("  the state is %d bytes\n", (int) saved.d.size());
    struct Kind { const char* what; bool atEnd; int32 piece; bool endFails, alwaysFails; };
    for (auto& k : { Kind { "handed over at its start", false, 1 << 30, false, false }, Kind { "handed over at its end", true, 1 << 30, false, false },
                     Kind { "that gives 1000 bytes at a time", false, 1000, false, false }, Kind { "that fails on its last piece", false, 1 << 30, true, false },
                     Kind { "that gives its bytes but says it failed", false, 1 << 30, false, true } })
    {
        set (0.0);
        OddStream s; s.d = saved.d; s.pos = k.atEnd ? (int64) saved.d.size() : 0; s.piece = k.piece; s.badStatusAtEnd = k.endFails; s.badStatusAlways = k.alwaysFails;
        p.comp->setState (&s);
        s.pos = k.atEnd ? (int64) saved.d.size() : 0;
        p.ctrl->setComponentState (&s);
        pumpMessages();
        if (p.ctrl->getParamNormalized (tab) != 1.0 || p.ctrl->getParamNormalized (last) != 1.0) fail (H, std::string ("the state is lost from a stream ") + k.what);
    }
    p.close();
    return true;
}

// Changes sent while no audio runs: calls without samples, which VST3 has for parameters, and MIDI controllers are
// parameters there. Some DAWs send notes that way too. A key would hang and a pedal stay where it was if they were lost.
static bool hostCallsWithoutAudio()
{
    const char* H = "calls-without-audio";
    Plug p; if (! p.open (gPath)) return false;
    ParamID expression = 0; IMidiMapping* mm = nullptr;
    p.ctrl->queryInterface (IMidiMapping::iid, (void**) &mm);
    if (! mm || mm->getMidiControllerAssignment (0, 0, 11, expression) != kResultOk) { fail (H, "no parameter for CC 11"); if (mm) mm->release(); p.close(); return false; }
    mm->release();
    prepare (p);
    auto flush = [&] (Events* ev, IParameterChanges* ch)
    {
        Events none; Changes noch;
        ProcessData d {}; d.processMode = kRealtime; d.symbolicSampleSize = kSample32; d.inputEvents = ev ? ev : &none; d.inputParameterChanges = ch ? ch : &noch;
        p.proc->process (d);
    };
    auto level = [&] (int blocks = 100)   // over the last half
    {
        Bus b; double sum = 0;
        for (int i = 0; i < blocks; ++i) { run (p, b, 256); if (i >= blocks / 2) for (int n = 0; n < 256; ++n) sum += (double) b.c[0][(size_t) n] * b.c[0][(size_t) n]; }
        return std::sqrt (sum / (blocks / 2 * 256));
    };
    auto key = [&] (bool down) { Events e; e.note (down, 0, 60); flush (&e, nullptr); return level (down ? 100 : 800); };
    auto pedal = [&] (double v) { Changes c; c.q.emplace_back (expression, v); flush (nullptr, &c); return level(); };
    // sent to an organ that is ready but stopped, then started: hosts put a track's controllers right before play that way
    auto pedalBeforeStart = [&] (double v) { p.proc->setProcessing (false); Changes c; c.q.emplace_back (expression, v); flush (nullptr, &c); p.proc->setProcessing (true); return key (true); };
    const double rest = level(), held = key (true), closed = pedal (0.0), open = pedal (1.0), after = key (false);
    const double closedFirst = pedalBeforeStart (0.0), openFirst = pedalBeforeStart (1.0);
    printf ("  level at rest %.5f, a key pressed %.5f, the pedal closed %.5f and open %.5f, the key released %.5f; the pedal closed before the start %.5f and open %.5f\n", rest, held, closed, open, after, closedFirst, openFirst);
    if (held < rest + 0.001) fail (H, "a key pressed in a call without samples is lost");
    if (closed > 0.7 * held || open < 0.7 * held) fail (H, "a MIDI controller moved in a call without samples is lost");
    if (after > 0.1 * held) fail (H, "a key released in a call without samples goes on sounding");
    if (closedFirst > 0.7 * held || openFirst < 0.7 * held) fail (H, "a MIDI controller sent before the start is lost");
    p.close();
    return true;
}

// The softest key of a keyboard that sends more than 127 steps (MIDI 2.0) is a key all the same.
static bool hostSoftKeys()
{
    const char* H = "soft-keys";
    for (float velocity : { 1.0f / 127.0f, 1.0f / 128.0f, 1.0f / 16383.0f, 1.0f / 65535.0f })
    {
        Plug p; if (! p.open (gPath)) return false;
        prepare (p);
        Bus b; Events e; e.note (true, 0, 60); e.ev[0].noteOn.velocity = velocity;
        run (p, b, 256, &e);
        double top = 0;
        for (int i = 0; i < 40; ++i) { run (p, b, 256); for (int n = 0; n < 256; ++n) top = std::max (top, (double) std::fabs (b.c[0][(size_t) n])); }
        if (top < 0.001) fail (H, "a key pressed with a velocity of " + std::to_string (velocity) + " makes no sound");
        p.close();
    }
    return true;
}

// A DAW that stops the plugin when the tail it was told is over, counted from the last key up (Cubase and Nuendo with
// "Suspend VST3 plug-in processing", and every freeze or bounce with its tail): nothing that can be heard may be left.
// And the organ must not claim to ring for ever either: with a plain registration it ends in a few seconds.
static bool hostTail()
{
    const char* H = "tail";
    Plug p; if (! p.open (gPath)) return false;
    prepare (p);
    const ParamID program = paramCalled ("Program");
    auto set = [&] (const char* name, double v) { Changes c; c.q.emplace_back (paramCalled (name), v); Bus b; run (p, b, 64, nullptr, &c); p.ctrl->setParamNormalized (paramCalled (name), v); };
    struct Case { const char* what; int program; std::vector<std::pair<const char*, double>> also; double most; };   // most: seconds
    for (auto& k : { Case { "Full Solo, the first preset", 0, {}, 6.0 }, Case { "My Buddy, the organ's own longest sustain", 51, {}, 6.0 },
                     Case { "the Freeman's strings at their longest", 101, { { "Strings Sustain Length", 1.0 }, { "Strings Reverberation", 1.0 } }, 40.0 },
                     Case { "the H25-4's strings at their longest", 101, { { "Strings Model", 1.0 }, { "Symphonic Strings Cello 16' (H25-4)", 1.0 }, { "Symphonic Strings Viola 8' (Upper) (H25-4)", 1.0 }, { "Strings Sustain Length", 1.0 } }, 20.0 },
                     Case { "the synthesizer's longest release", 0, { { "Symphonizers", 1.0 }, { "Synth 16'", 1.0 }, { "Synth 8'", 1.0 }, { "Synth Volume", 1.0 }, { "Synth Sustain", 1.0 }, { "Synth Release", 1.0 }, { "Synth Filter Sustain", 1.0 }, { "Synth Filter Release", 1.0 }, { "Synth Cutoff", 1.0 } }, 50.0 } })
    {
        p.ctrl->setParamNormalized (program, k.program / 107.0); pumpMessages(); pumpMessages();
        for (auto& [name, v] : k.also) set (name, v);
        Bus b;
        auto loudest = [&] (int blocks) { double top = 0; for (int i = 0; i < blocks; ++i) { run (p, b, 256); for (int n = 0; n < 256; ++n) top = std::max ({ top, (double) std::fabs (b.c[0][(size_t) n]), (double) std::fabs (b.c[1][(size_t) n]) }); } return top; };
        auto keys = [&] (bool down) { Events e; for (int n : { 48, 60, 64, 67, 84 }) e.note (down, 0, n); for (int n : { 48, 55, 72 }) e.note (down, 1, n); e.note (down, 2, 36); run (p, b, 256, &e); };
        keys (true); const double held = loudest (375); keys (false);
        const double tail = p.proc->getTailSamples() / 48000.0;
        const double atTheEnd = loudest ((int) (tail * 48000.0 / 256.0) - 20) , left = loudest (200);
        printf ("  %s: played at %.1f dBFS, the tail told is %.1f s, after it %.1f dBFS\n", k.what, 20 * std::log10 (held + 1e-9), tail, 20 * std::log10 (left + 1e-9)); fflush (stdout);
        if (held < 0.001 || atTheEnd <= 0.0) fail (H, std::string (k.what) + " makes no sound");
        if (left > 0.001 && left > held * 0.001) fail (H, std::string (k.what) + ": cut while it can still be heard");
        if (tail > k.most) fail (H, std::string (k.what) + ": a tail far longer than what sounds");
    }
    p.close();
    return true;
}

static void addHosts()
{
    gHosts = {
        { "threaded-daw", "audio thread plays while the UI thread loads states, moves controls, reads strings", hostThreadedDaw },
        { "worker-pool", "each block on a different worker thread (anticipative processing)", hostWorkerPool },
        { "parallel-instances", "6 instances on 6 audio threads at different rates, states swapped between them", hostParallelInstances },
        { "instance-churn", "instances created, played and destroyed while another one plays", hostChurn },
        { "cross-thread-lifecycle", "(invalid) create, set up, play, save, destroy, each on a different thread", hostCrossThreadLifecycle },
        { "double-precision", "64-bit audio when the plugin accepts it", hostDoublePrecision },
        { "offline-bounce", "offline and prefetch rendering with 8192-sample blocks, state recall mid-render", hostOfflineBounce },
        { "automation-flood", "hundreds of automation points per parameter per block, duplicated and out of order", hostAutomationFlood },
        { "cc-flood", "MIDI controllers (pitch bend, CC 1/11/64) every 64..1 samples on 3 channels", hostCcFlood },
        { "transports", "no transport, NaN/negative/zero tempo, positions jumping", hostTransports },
        { "suspend-resume", "setProcessing toggled while notes are held, zero-sample flushes", hostSuspendResume },
        { "ableton-like", "aux outputs switched on while playing, re-setup per transport start, host bypass", hostAbletonLike },
        { "fl-like", "a different block size every call, one sample over the max, state read constantly", hostFlLike },
        { "song-info-as-asked", "only the song information the plugin asks for (VST 3.7): the repeats follow the tempo", hostSongInfoAsAsked },
        { "program-change", "MIDI program changes, found through the units and program lists (Cubase, REAPER)", hostProgramChange },
        { "silence-flags", "outputs flagged as silent before the call: sound is not left out of the mix (Cubase, Nuendo)", hostSilenceFlags },
        { "state-streams", "states in streams left at their end, in pieces, or that fail with their last bytes (WaveLab)", hostStateStreams },
        { "tail", "the plugin stopped when the tail it told is over (Cubase and Nuendo, freezing, bouncing)", hostTail },
        { "calls-without-audio", "notes and MIDI controllers in calls without samples, as sent while the audio is stopped", hostCallsWithoutAudio },
        { "soft-keys", "the softest keys of a MIDI 2.0 keyboard", hostSoftKeys },
#ifndef _WIN32
        { "editor", "editor opened/closed/resized/scaled while playing, two editors at once", hostEditorOpened },
        { "editor-playing", "editor open while the organ plays and its tabs change: the DAW's UI thread held, memory growth", hostEditorPlaying },
        { "editor-resize", "editor resized by the host's frame and by the plugin's Size choice", hostEditorResize },
        { "teardown-orders", "every order VST3 allows for closing the plugin with its editor open, then invalid ones", hostTeardownOrders },
        { "editor-learn", "a MIDI control learned from a tab's menu: the DAW is told there is something to save, and only then", hostEditorLearn },
#ifdef __linux__
        { "editor-scales", "screens at 100% to 350%, the size asked for and given back again and again (Studio One, Cubase, WaveLab)", hostEditorScales },
        { "first-instance-deleted", "two instances, the first deleted: the second keeps its run loop timer (Linux)", hostFirstInstanceDeleted },
        { "editor-gtk-socket", "a host window that shows the plugin's only from its own event loop (Ardour, GTK)", hostEditorGtkSocket },
#endif
        { "editor-parent-gone", "(invalid) the host destroys its window before removed()", hostEditorParentGone },
        { "editor-careless", "(invalid) view released after its controller, removed() twice", hostEditorCareless },
#endif
        { "activation-race", "(invalid) setActive/setupProcessing from the UI thread during process()", hostActivationRace },
    };
}

static int runOne (const HostDef& h)
{
    printf ("== %s: %s\n", h.name, h.what); fflush (stdout);
    const int before = gFailures.load();
    const bool ok = h.fn() && gFailures.load() == before;
    printf ("%s %s\n", ok ? "PASS" : "FAIL", h.name); fflush (stdout);
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    if (argc < 3) { printf ("usage: Vst3Zoo <module> list|all|<host> [seconds]\n"); return 1; }
    gPath = argv[1];
    const std::string mode = argv[2];
    if (argc > 3) gSecs = atof (argv[3]);
    addHosts();
    if (mode == "list") { for (auto& h : gHosts) printf ("%-24s %s\n", h.name, h.what); return 0; }
    if (mode != "all")
    {
        {
            Plug p; if (! p.open (gPath)) return 2;
            for (auto& pr : p.params()) { if (pr.second.rfind ("MIDI CC ", 0) == 0) gCcParams.push_back (pr.first); else gParams.push_back (pr); }
            p.close();
        }
        for (auto& h : gHosts) if (mode == h.name) return runOne (h);
        printf ("no host called %s\n", mode.c_str()); return 1;
    }
    return runAll (gHosts, argv[0], gPath);
}
