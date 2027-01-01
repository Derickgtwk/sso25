// A minimal CLAP host for tests: what a musician does with MIDI while playing, through the CLAP
// interfaces a DAW uses (notes, note-on velocity 0, CC 11, CC 123, a MIDI-learned CC, bypass).
//   ClapHost <path of SSO-25.clap>      exits 2 when a check fails
//   ClapHost <path of SSO-25.clap> gui  the plugin window, opened as a DAW opens it
//   ClapHost <path of SSO-25.clap> hostfuzz  odd hosts and broken projects; a crash is a crash in the DAW
#include <clap/clap.h>
#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
 static void* dlopen (const char* p, int) { return (void*) LoadLibraryA (p); }
 static void* dlsym (void* h, const char* n) { return (void*) GetProcAddress ((HMODULE) h, n); }
 static const char* dlerror() { return "LoadLibrary failed"; }
 #define RTLD_NOW 0
#else
 #include <dlfcn.h>
#endif
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <thread>
#include "host_window.h"

static const double SR = 48000.0; static const int BS = 256;
static uint32_t rescanFlags = 0; // what the plugin asked the host to read again
static clap_host_params hostParams { [] (const clap_host*, clap_param_rescan_flags f) { rescanFlags |= f; },
                                     [] (const clap_host*, clap_id, clap_param_clear_flags) {},
                                     [] (const clap_host*) {} };
static const void* hostExt (const clap_host*, const char* id) { return std::strcmp (id, CLAP_EXT_PARAMS) == 0 ? &hostParams : nullptr; }
static void noop (const clap_host*) {}
static clap_host host { CLAP_VERSION, nullptr, "test", "t", "", "1", hostExt, noop, noop, noop };

struct EvList
{
    std::vector<std::vector<uint8_t>> ev;
    clap_input_events in { this, [] (const clap_input_events* l) { return (uint32_t) ((EvList*) l->ctx)->ev.size(); },
                                 [] (const clap_input_events* l, uint32_t i) { return (const clap_event_header*) ((EvList*) l->ctx)->ev[i].data(); } };
    template <class T> void add (const T& e) { std::vector<uint8_t> b (sizeof (T)); memcpy (b.data(), &e, sizeof (T)); ev.push_back (b); }
    void note (bool on, int ch, int key, double vel = 0.8)
    {
        clap_event_note e {}; e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, (uint16_t) (on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
        e.note_id = -1; e.port_index = 0; e.channel = (int16_t) ch; e.key = (int16_t) key; e.velocity = vel; add (e);
    }
    void midi (uint8_t a, uint8_t b, uint8_t c)
    { clap_event_midi e {}; e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 }; e.data[0] = a; e.data[1] = b; e.data[2] = c; add (e); }
    void param (clap_id id, double v)
    { clap_event_param_value e {}; e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 }; e.param_id = id; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = v; add (e); }
};
static std::vector<clap_id> paramsOut; // the parameter changes the plugin reported to the host
static bool tryPush (const clap_output_events*, const clap_event_header* h)
{ if (h->type == CLAP_EVENT_PARAM_VALUE) paramsOut.push_back (((const clap_event_param_value*) h)->param_id); return true; }
static clap_output_events outEv { nullptr, tryPush };

struct Plug
{
    const clap_plugin* p = nullptr; const clap_plugin_params* params = nullptr; const clap_plugin_state* state = nullptr;
    std::vector<float> L = std::vector<float> (BS), R = std::vector<float> (BS);
    std::vector<float> L2 = std::vector<float> (BS), R2 = std::vector<float> (BS);   // second output port (Great in Line mode)
    std::vector<float> L3 = std::vector<float> (BS), R3 = std::vector<float> (BS);   // third output port (pedal in Line mode)
    std::vector<float> L4 = std::vector<float> (BS), R4 = std::vector<float> (BS);   // fourth output port (the Symphonizers in Line mode)
    uint32_t ports = 1;                                                               // output ports given to process
    float block (EvList* e = nullptr)
    {
        EvList none; if (! e) e = &none;
        float* ch[2] = { L.data(), R.data() };
        float* ch2[2] = { L2.data(), R2.data() };
        float* ch3[2] = { L3.data(), R3.data() };
        float* ch4[2] = { L4.data(), R4.data() };
        clap_audio_buffer out[4] {}; out[0].data32 = ch; out[0].channel_count = 2; out[1].data32 = ch2; out[1].channel_count = 2;
        out[2].data32 = ch3; out[2].channel_count = 2; out[3].data32 = ch4; out[3].channel_count = 2;
        clap_process pr {}; pr.steady_time = -1; pr.frames_count = BS; pr.audio_outputs = out; pr.audio_outputs_count = ports;
        pr.in_events = &e->in; pr.out_events = &outEv;
        p->process (p, &pr);
        float pk = 0; for (float v : L) pk = std::max (pk, std::fabs (v)); return pk;
    }
    double rms (int blocks) { double e = 0; for (int b = 0; b < blocks; ++b) { block(); for (float v : L) e += (double) v * v; } return std::sqrt (e / (blocks * BS)); }
    clap_id idOf (const char* name)
    { for (uint32_t i = 0; i < params->count (p); ++i) { clap_param_info in {}; params->get_info (p, i, &in); if (std::string (in.name) == name) return in.id; } return CLAP_INVALID_ID; }
    double value (clap_id id) { double v = -1; params->get_value (p, id, &v); return v; }
};

// The plugin window as a DAW opens it (create, scale, size, parent, show): the plugin's window must
// fill the size it asked for. Released 0.8.1 put a window of 0 x 0 there: "the CLAP has no GUI".
static int guiTest (const clap_plugin* p)
{
    auto* gui = (const clap_plugin_gui*) p->get_extension (p, CLAP_EXT_GUI);
#if defined(_WIN32)
    const char* api = CLAP_WINDOW_API_WIN32;
#elif defined(__APPLE__)
    const char* api = CLAP_WINDOW_API_COCOA;
#else
    const char* api = CLAP_WINDOW_API_X11;
#endif
    if (! gui || ! gui->is_api_supported (p, api, false)) { printf ("FAIL: no %s GUI\n", api); return 2; }
    if (! gui->create (p, api, false)) { printf ("FAIL: gui create\n"); return 2; }
    gui->set_scale (p, 1.0);
    uint32_t w = 0, h = 0;
    gui->get_size (p, &w, &h);
    printf ("get_size %ux%u, can_resize %d\n", w, h, (int) gui->can_resize (p));
    if (! haveScreen()) { printf ("info: no display, GUI test skipped\n"); gui->destroy (p); return 0; }
    Win wnd ((int) w, (int) h);
    clap_window win { api, {} };
#if defined(_WIN32)
    win.win32 = wnd.w;
#elif defined(__APPLE__)
    win.cocoa = wnd.w;
#else
    win.x11 = wnd.w;
#endif
    if (! gui->set_parent (p, &win)) { printf ("FAIL: set_parent\n"); return 2; }
    gui->show (p);
    for (int i = 0; i < 50; ++i) { pumpWindows(); p->on_main_thread (p); std::this_thread::sleep_for (std::chrono::milliseconds (10)); }
    const Sz in = childSize (wnd.w);   // the plugin's window, if it is shown
    const int cw = in.w, ch = in.h;
    gui->hide (p);
    gui->destroy (p);
    const bool ok = w > 100 && h > 100 && std::abs (cw - (int) w) <= 2 && std::abs (ch - (int) h) <= 2;
    printf ("%s the plugin window fills the size it asked for (%u x %u, window %d x %d)\n", ok ? "ok:  " : "FAIL:", w, h, cw, ch);
    return ok ? 0 : 2;
}

int main (int argc, char** argv)
{
    if (argc < 2) return 1;
    void* lib = dlopen (moduleFile (argv[1]).c_str(), RTLD_NOW); if (! lib) { printf ("%s\n", dlerror()); return 1; }
    auto* entry = (const clap_plugin_entry*) dlsym (lib, "clap_entry");
    entry->init (argv[1]);
    auto* fac = (const clap_plugin_factory*) entry->get_factory (CLAP_PLUGIN_FACTORY_ID);
    Plug q; q.p = fac->create_plugin (fac, &host, fac->get_plugin_descriptor (fac, 0)->id);
    q.p->init (q.p);
    q.params = (const clap_plugin_params*) q.p->get_extension (q.p, CLAP_EXT_PARAMS);
    q.state = (const clap_plugin_state*) q.p->get_extension (q.p, CLAP_EXT_STATE);
    // the output ports (owner, 2026-12-09: Line mode puts each manual on its own output)
    if (auto* ap = (const clap_plugin_audio_ports*) q.p->get_extension (q.p, CLAP_EXT_AUDIO_PORTS))
    {
        q.ports = ap->count (q.p, false);
        for (uint32_t i = 0; i < q.ports; ++i)
        {
            clap_audio_port_info in {}; ap->get (q.p, i, false, &in);
            printf ("output port %u: %s, %u channels%s\n", i, in.name, in.channel_count, (in.flags & CLAP_AUDIO_PORT_IS_MAIN) ? ", main" : "");
        }
    }
    q.ports = std::min<uint32_t> (q.ports, 4);
    if (argc > 2 && std::string (argv[2]) == "gui")
    {
        const int r = guiTest (q.p);
        q.p->destroy (q.p); entry->deinit();
        return r;
    }
    if (argc > 2 && std::string (argv[2]) == "hostfuzz")
    {
        // What odd DAWs and broken projects can hand a CLAP plugin, each case announced before it
        // runs (a crash names its case): odd sample rates and frame counts, blocks longer than
        // announced, ports with fewer, more or no channels or buffers, events out of range,
        // garbage states. The output must stay finite. A crash here is a crash in the DAW.
        int bad = 0, cases = 0;
        auto say = [] (const std::string& s) { printf ("case: %s\n", s.c_str()); fflush (stdout); };
        static std::vector<float> big[8];
        for (auto& v : big) v.assign (1 << 16, 0.0f);
        auto proc = [&] (const clap_plugin* pl, const std::vector<int>& chans, uint32_t frames, EvList* e)
        {
            // chans[b] = channels of port b (-1: no buffers, -2: null channel pointers)
            static float* ptrs[8][8];
            clap_audio_buffer out[8] {};
            for (size_t b = 0; b < chans.size(); ++b)
            {
                const int c = chans[b];
                for (int k = 0; k < 8; ++k) ptrs[b][k] = c == -2 ? nullptr : big[(b * 2 + (size_t) k) % 8].data();
                out[b].channel_count = (uint32_t) (c < 0 ? 2 : c);
                out[b].data32 = c == -1 ? nullptr : ptrs[b];
            }
            EvList none; if (! e) e = &none;
            clap_process pr {}; pr.steady_time = -1; pr.frames_count = frames; pr.audio_outputs = chans.empty() ? nullptr : out;
            pr.audio_outputs_count = (uint32_t) chans.size(); pr.in_events = &e->in; pr.out_events = &outEv;
            pl->process (pl, &pr);
            ++cases;
            for (auto& v : big) for (uint32_t i = 0; i < std::min<uint32_t> (frames, 1 << 16); ++i) if (! std::isfinite (v[i])) { printf ("  FAIL: non-finite output\n"); ++bad; return; }
        };
        auto make = [&] { auto* pl = fac->create_plugin (fac, &host, fac->get_plugin_descriptor (fac, 0)->id); pl->init (pl); return pl; };
        auto lineEv = [&] (const clap_plugin* pl, double v, EvList& e)
        {
            auto* prm = (const clap_plugin_params*) pl->get_extension (pl, CLAP_EXT_PARAMS);
            for (uint32_t i = 0; i < prm->count (pl); ++i)
            { clap_param_info in {}; prm->get_info (pl, i, &in); std::string n = in.name;
              if (n.find ("Leslie (Internal") != std::string::npos) e.param (in.id, v * in.max_value); }
        };
        auto chordEv = [] (EvList& e, bool on) { for (int k : { 60, 64, 67, 72 }) e.note (on, 0, k); for (int k : { 48, 52 }) e.note (on, 1, k); e.note (on, 2, 36); };

        // 1. processing before activation (a broken host), then odd rates and frame counts
        {
            say ("process before activate");
            auto* pl = make(); EvList on; chordEv (on, true);
            proc (pl, { 2, 2, 2 }, 256, &on);
            pl->destroy (pl);
        }
        const double rates[] = { 0.0, -1.0, std::nan (""), 1.0, 8000.0, 22050.0, 44100.0, 96000.0, 192000.0, 384000.0, 768000.0, 1.0e7 };
        const uint32_t maxFrames[] = { 0, 1, 64, 8192, 1u << 20, 0xffffffffu };
        for (double sr : rates)
            for (uint32_t mf : maxFrames)
            {
                if (! (sr > 1000.0 && sr < 1.0e6) && mf != 64) continue;
                say ("activate at " + std::to_string (sr) + " Hz, max frames " + std::to_string (mf));
                auto* pl = make();
                const bool ok = pl->activate (pl, sr, 1, mf);
                printf ("  activate %d\n", (int) ok);
                if (ok)
                {
                    pl->start_processing (pl);
                    EvList on; chordEv (on, true);
                    for (uint32_t n : { 0u, 1u, 3u, 256u, 4096u, 65536u }) { proc (pl, { 2, 2, 2 }, n, &on); on.ev.clear(); }
                    EvList line; lineEv (pl, 1.0, line);
                    for (uint32_t n : { 1u, 333u, 65536u }) proc (pl, { 2, 2, 2 }, n, &line);
                    pl->stop_processing (pl); pl->deactivate (pl);
                }
                pl->destroy (pl);
            }
        // 2. ports as hosts may hand them over, normal and Line, playing and bypassed
        auto* pl = make();
        pl->activate (pl, 48000.0, 1, 512); pl->start_processing (pl);
        {
            EvList on; chordEv (on, true); proc (pl, { 2, 2, 2 }, 256, &on);
            struct B { const char* name; std::vector<int> ch; };
            const B bs[] = { { "stereo x3", { 2, 2, 2 } }, { "mono main", { 1, 2, 2 } }, { "mono everything", { 1, 1, 1 } },
                             { "main without buffers", { -1, 2, 2 } }, { "main null channels", { -2, 2, 2 } }, { "main zero channels", { 0, 2, 2 } },
                             { "aux 8 channels", { 2, 8, 8 } }, { "two ports", { 2, 2 } }, { "one port", { 2 } }, { "no ports", {} },
                             { "four ports", { 2, 2, 2, 2 } }, { "five ports", { 2, 2, 2, 2, 2 } }, { "fourth without buffers", { 2, 2, 2, -1 } }, { "aux without buffers", { 2, -1, -1 } }, { "aux null channels", { 2, -2, -2 } },
                             { "pedal only", { 2, -1, 2 } } };
            auto* prm = (const clap_plugin_params*) pl->get_extension (pl, CLAP_EXT_PARAMS);
            clap_id bypassId = CLAP_INVALID_ID;
            for (uint32_t i = 0; i < prm->count (pl); ++i) { clap_param_info in {}; prm->get_info (pl, i, &in); if (in.flags & CLAP_PARAM_IS_BYPASS) bypassId = in.id; }
            for (int line = 0; line < 2; ++line)
                for (int bypass = 0; bypass < 2; ++bypass)
                {
                    EvList c; lineEv (pl, line ? 1.0 : 0.5, c); if (bypassId != CLAP_INVALID_ID) c.param (bypassId, bypass);
                    proc (pl, { 2, 2, 2 }, 64, &c);
                    for (auto& b : bs)
                        for (uint32_t n : { 0u, 1u, 256u, 2048u })
                        {
                            say (std::string (line ? "Line" : "normal") + (bypass ? ", bypassed, " : ", ") + b.name + ", " + std::to_string (n) + " frames");
                            proc (pl, b.ch, n, nullptr);
                        }
                }
            EvList c; lineEv (pl, 0.5, c); if (bypassId != CLAP_INVALID_ID) c.param (bypassId, 0); proc (pl, { 2, 2, 2 }, 64, &c);
        }
        // 3. events out of range
        {
            say ("events out of range");
            EvList ev;
            for (int ch : { -1, 0, 2, 15, 16, 200 })
                for (int key : { -1, 0, 60, 127, 128, 999 })
                {
                    clap_event_note e {}; e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_ON, 0 };
                    e.note_id = -1; e.port_index = (int16_t) (ch == 200 ? 77 : 0); e.channel = (int16_t) ch; e.key = (int16_t) key; e.velocity = ch == 15 ? std::nan ("") : 9.0;
                    ev.add (e); e.header.type = CLAP_EVENT_NOTE_OFF; ev.add (e); e.header.type = CLAP_EVENT_NOTE_CHOKE; ev.add (e);
                }
            for (int s : { 0x80, 0x90, 0xB0, 0xC0, 0xE0, 0xF0, 0xF7, 0xFF, 0x00, 0x7F }) ev.midi ((uint8_t) s, 0xFF, 0xFF);
            clap_event_midi_sysex sx {}; sx.header = { sizeof sx, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI_SYSEX, 0 };
            static uint8_t big70k[70000]; big70k[0] = 0xF0;
            sx.buffer = nullptr; sx.size = 100; ev.add (sx); sx.buffer = big70k; sx.size = 0; ev.add (sx); sx.size = sizeof big70k; ev.add (sx);
            clap_event_midi2 m2 {}; m2.header = { sizeof m2, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI2, 0 }; m2.data[0] = 0xffffffffu; ev.add (m2);
            clap_event_note_expression ne {}; ne.header = { sizeof ne, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_EXPRESSION, 0 };
            ne.expression_id = 99; ne.note_id = 5; ne.key = -1; ne.channel = -1; ne.value = 1e300; ev.add (ne);
            auto* prm = (const clap_plugin_params*) pl->get_extension (pl, CLAP_EXT_PARAMS);
            for (uint32_t i = 0; i < prm->count (pl); ++i) { clap_param_info in {}; prm->get_info (pl, i, &in); ev.param (in.id, i % 3 == 0 ? std::nan ("") : i % 3 == 1 ? -1e9 : 1e9); }
            ev.param (0xfffffff0u, 0.5);
            clap_event_param_mod pm {}; pm.header = { sizeof pm, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_MOD, 0 }; pm.param_id = 0xfffffff0u; pm.amount = std::nan (""); ev.add (pm);
            for (auto& raw : ev.ev) ((clap_event_header*) raw.data())->time = (uint32_t) (raw.size() * 7919u) % 100000u;   // many past the block
            clap_event_header alien { sizeof (clap_event_header), 3, 0xbeef, 0x7fff, 0 }; ev.add (alien);
            proc (pl, { 2, 2, 2 }, 256, &ev);
            for (int i = 0; i < 20; ++i) proc (pl, { 2, 2, 2 }, 256, nullptr);
            // the same events, in time order (as the CLAP rules ask)
            std::stable_sort (ev.ev.begin(), ev.ev.end(), [] (auto& a, auto& b) { return ((clap_event_header*) a.data())->time < ((clap_event_header*) b.data())->time; });
            proc (pl, { 2, 2, 2 }, 256, &ev);
            EvList calm; for (uint32_t i = 0; i < prm->count (pl); ++i) { clap_param_info in {}; prm->get_info (pl, i, &in); calm.param (in.id, in.default_value); }
            proc (pl, { 2, 2, 2 }, 256, &calm);
        }
        // 4. states: empty, garbage, truncated and damaged real ones
        {
            say ("states");
            auto* st = (const clap_plugin_state*) pl->get_extension (pl, CLAP_EXT_STATE);
            std::string real;
            clap_ostream os { &real, [] (const clap_ostream* s, const void* b, uint64_t n) -> int64_t { ((std::string*) s->ctx)->append ((const char*) b, n); return (int64_t) n; } };
            st->save (pl, &os);
            auto load = [&] (const std::string& d, bool failing = false)
            {
                struct In { const std::string* s; size_t pos = 0; bool fail; } in { &d, 0, failing };
                clap_istream is { &in, [] (const clap_istream* s, void* buf, uint64_t n) -> int64_t
                    { auto* i = (In*) s->ctx; if (i->fail && i->pos > 0) return -1; n = std::min<uint64_t> (n, i->s->size() - i->pos); memcpy (buf, i->s->data() + i->pos, n); i->pos += n; return (int64_t) n; } };
                pl->stop_processing (pl); st->load (pl, &is); pl->on_main_thread (pl); pl->start_processing (pl);
                proc (pl, { 2, 2, 2 }, 128, nullptr);
            };
            load ("");
            unsigned seed = 3; auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
            for (int i = 0; i < 300; ++i) { std::string d (rnd() % 5000, '\0'); for (auto& b : d) b = (char) rnd(); load (d); }
            for (size_t n = 0; n < real.size(); n += std::max<size_t> (1, real.size() / 200)) load (real.substr (0, n));
            for (int i = 0; i < 300; ++i) { auto d = real; for (int k = 0; k < 8; ++k) d[rnd() % d.size()] = (char) rnd(); load (d); }
            load (real, true);
            std::string deep; for (int i = 0; i < 20000; ++i) deep += "<a>"; load (deep);
            load (real);
        }
        // 5. deactivate and activate again at other rates while notes are held (an audio device change)
        {
            say ("re-activation with new sample rates while playing");
            EvList on; chordEv (on, true); proc (pl, { 2, 2, 2 }, 256, &on);
            const double rs[] = { 44100.0, 96000.0, 22050.0, 192000.0, 48000.0 };
            for (int i = 0; i < 40; ++i)
            {
                pl->stop_processing (pl); pl->deactivate (pl);
                pl->activate (pl, rs[i % 5], 1, 32u << (i % 8)); pl->start_processing (pl);
                EvList c; lineEv (pl, (i % 3) * 0.5, c);
                proc (pl, { 2, 2, 2 }, 32u << (i % 8), &c);
            }
        }
        pl->stop_processing (pl); pl->deactivate (pl); pl->destroy (pl);
        q.p->destroy (q.p); entry->deinit();
        printf ("hostfuzz cases %d failures %d\n", cases, bad);
        return bad == 0 ? 0 : 2;
    }
    q.p->activate (q.p, SR, 1, BS); q.p->start_processing (q.p);
    int fails = 0;
    auto check = [&] (bool ok, const char* what, double a = 0, double b = 0, double c = 0) { printf ("%s %s (%.4g, %.4g, %.4g)\n", ok ? "ok:  " : "FAIL:", what, a, b, c); if (! ok) ++fails; };

    EvList on, off;
    for (int k : { 60, 64, 67, 72, 76 }) { on.note (true, 0, k); off.note (false, 0, k); }
    for (int k : { 48, 52, 55 }) { on.note (true, 1, k); off.note (false, 1, k); }
    q.block (&on); q.rms (40);
    q.block (&off); { q.rms (190); float pk = 0; for (int b = 0; b < 20; ++b) pk = std::max (pk, q.block()); check (pk < 1e-3f, "CLAP note on/off: released", pk); }

    // note on with velocity 0 = note off (MIDI dialect), and the CLAP choke event
    { EvList a, b; a.midi (0x90, 60, 100); b.midi (0x90, 60, 0); q.block (&a); q.rms (20); q.block (&b); q.rms (190);
      float pk = 0; for (int i = 0; i < 20; ++i) pk = std::max (pk, q.block()); check (pk < 1e-3f, "MIDI note-on velocity 0 releases", pk); }

    q.block (&on); const double loud = q.rms (100);
    { EvList c; c.midi (0xB0, 11, 0); q.block (&c); } const double soft = q.rms (100);
    check (soft < loud * 0.3, "CC 11 = 0 (expression)", loud, soft);
    { EvList c; c.midi (0xB0, 11, 127); q.block (&c); }
    {
        // the one pedal (CC 11) with WOW on: it plays the wah, the volume holds, and is taken up again where it was left
        clap_id wow = CLAP_INVALID_ID, foot = CLAP_INVALID_ID;
        for (uint32_t i = 0; i < q.params->count (q.p); ++i)
        {
            clap_param_info info {}; if (! q.params->get_info (q.p, i, &info)) continue;
            if (std::string (info.name) == "Pedal Wow Wow") wow = info.id;
            if (std::string (info.name) == "Pedal Wow Wow Position") foot = info.id;
        }
        auto set = [&] (double v) { EvList c; c.param (wow, v); q.block (&c); };
        auto cc = [&] (int n, int v) { EvList c; c.midi (0xB0, (uint8_t) n, (uint8_t) v); q.block (&c); };
        auto footAt = [&] { double v = -1; q.params->get_value (q.p, foot, &v); return v; };
        auto level = [&] { q.rms (40); return q.rms (100); };
        const double open = level();
        cc (11, 80); const double part = level();
        set (1); q.block(); check (std::fabs (footAt() - 80 / 127.0) < 1e-3, "WOW on: the wah starts where the pedal stands", footAt());
        cc (11, 0); check (footAt() < 1e-3, "WOW on: CC 11 plays the wah", footAt());
        set (0); const double held = level();
        check (std::fabs (held / part - 1.0) < 0.1 && part < 0.9 * open, "WOW off: the volume is where it was left", held, part, open);
        cc (11, 40); check (std::fabs (level() / part - 1.0) < 0.1, "... and waits for the pedal", part);
        cc (11, 100); cc (11, 0); const double down = level();
        check (down < loud * 0.3, "... which takes it up when it passes that place", down, loud);
        // a pedal whose far end sends 124, not 127: it takes up the full volume all the same
        cc (11, 127); set (1); cc (11, 60); set (0); cc (11, 124); cc (11, 0); const double shortOne = level();
        check (shortOne < loud * 0.3, "a pedal that ends at 124 takes up the full volume", shortOne, loud);
        cc (11, 127);
        std::string was;   // the project as it stands, and the same with CC 20 learned for the wah
        clap_ostream os { &was, [] (const clap_ostream* st, const void* b, uint64_t n) -> int64_t { ((std::string*) st->ctx)->append ((const char*) b, n); return (int64_t) n; } };
        q.state->save (q.p, &os);
        const auto from = was.find ("<LowreyState"), to = was.rfind ("</LowreyState>");   // the text, without what the CLAP wrapper puts round it
        std::string xml = from < to && to != std::string::npos ? was.substr (from, to + 14 - from) : std::string(); const std::string none = "<MidiMap/>"; const auto at0 = xml.find (none);
        check (at0 != std::string::npos, "the saved project, nothing learned");
        if (at0 != std::string::npos) xml.replace (at0, none.size(), "<MidiMap><Map key=\"20\" param=\"pedal_wow_foot\" toggle=\"0\"/></MidiMap>");
        auto load = [&] (std::string& s)
        {
            struct In { std::string* s; size_t pos = 0; } in { &s };
            clap_istream is { &in, [] (const clap_istream* st, void* b, uint64_t n) -> int64_t
                { auto* i = (In*) st->ctx; n = std::min<uint64_t> (n, i->s->size() - i->pos); memcpy (b, i->s->data() + i->pos, n); i->pos += n; return (int64_t) n; } };
            q.p->stop_processing (q.p); q.state->load (q.p, &is); q.p->start_processing (q.p);
        };
        load (xml); set (1); q.block (&on); cc (20, 64);
        const double at = footAt(), before = level(); cc (11, 0); const double after = level();
        check (std::fabs (at - 64 / 127.0) < 1e-3 && footAt() == at && before > 1e-3 && after < before * 0.3, "a second pedal learned for the wah: CC 11 stays with the volume", at, before, after);
        cc (11, 127); set (0); load (was); q.block (&off); q.rms (190); q.block (&on);
    }
    { EvList c; c.midi (0xB0, 123, 0); c.midi (0xB1, 123, 0); q.block (&c); q.rms (190); float pk = 0; for (int b = 0; b < 20; ++b) pk = std::max (pk, q.block()); check (pk < 1e-3f, "CC 123 all notes off", pk); }
    {
        // from one manual only, as keyboards send it when their last key goes up: the other manual goes on
        EvList great, one, two; for (int k : { 48, 52, 55 }) great.note (true, 1, k);
        one.midi (0xB0, 123, 0); two.midi (0xB1, 123, 0);
        q.block (&great); const double before = q.rms (100); q.block (&one); q.rms (100); const double after = q.rms (100);
        check (before > 1e-3 && after > before * 0.5, "CC 123 on the Swell's channel leaves the Great's notes", before, after);
        q.block (&two); q.rms (190); float pk = 0; for (int b = 0; b < 20; ++b) pk = std::max (pk, q.block()); check (pk < 1e-3f, "... and on the Great's ends them", pk);
        EvList again, panic; for (int k : { 48, 52, 55 }) again.note (true, 1, k);
        panic.midi (0xB0, 120, 0);
        q.block (&again); q.rms (40); q.block (&panic); q.rms (190); pk = 0; for (int b = 0; b < 20; ++b) pk = std::max (pk, q.block()); check (pk < 1e-3f, "CC 120 all sound off: the whole organ", pk);
    }

    // the tubes of an older project: a pre-amp tube no longer offered opens as the 300B, and the power
    // tubes, a choice until 2026-12-24, are left out of what is saved again
    for (auto [was, now] : { std::pair { "12AT7", "300B" }, { "6SN7", "300B" }, { "12AU7", "300B" }, { "300B", "300B" }, { "12AX7", "12AX7" }, { "?", "12AX7" } })
    {
        const std::string xml = std::string ("<LowreyState preampTube=\"") + was + "\" powerTube=\"KT88\"><CurrentPreset name=\"x\" factory=\"-1\">"
                                "<PARAM id=\"powerTube\" value=\"2\" name=\"KT88\"/><PARAM id=\"preampTube\" value=\"1\" name=\"" + was + "\"/></CurrentPreset></LowreyState>";
        struct In { const std::string* s; size_t pos = 0; } in { &xml };
        clap_istream is { &in, [] (const clap_istream* st, void* buf, uint64_t n) -> int64_t
            { auto* i = (In*) st->ctx; n = std::min<uint64_t> (n, i->s->size() - i->pos); memcpy (buf, i->s->data() + i->pos, n); i->pos += n; return (int64_t) n; } };
        std::string saved;
        clap_ostream os { &saved, [] (const clap_ostream* st, const void* b, uint64_t n) -> int64_t { ((std::string*) st->ctx)->append ((const char*) b, n); return (int64_t) n; } };
        q.p->stop_processing (q.p); const bool loaded = q.state->load (q.p, &is); q.state->save (q.p, &os); q.p->start_processing (q.p);
        size_t held = 0;   // the project's own tube and the one its preset holds, by name
        for (const auto& t : { std::string ("preampTube=\"") + now + "\"", std::string ("id=\"preampTube\" value=\"") + (now[0] == '3' ? "1.0" : "0.0") + "\" name=\"" + now + "\"" })
            held += saved.find (t) != std::string::npos;
        const std::string what = std::string ("a project saved with a ") + was + " and KT88s opens with the " + now + " and the organ's 7591s";
        check (loaded && held == 2 && saved.find ("powerTube") == std::string::npos && saved.find ("KT88") == std::string::npos, what.c_str(), (double) held);
    }

    // a project from before the synthesizer (2026-12-22): the Brass Symphonizer's lit buttons open as the faders of the
    // synthesizer's mixer, and the Wow Wow, a voice of its own again (2026-12-24), as it was saved
    {
        using Values = std::vector<std::pair<const char*, double>>;
        struct Old { const char* what; Values saved, opened; bool sounds = true; };
        const Old olds[] = {
            { "a brass Tuba with the Wow Wow on Full", { { "brass_flugel", 1 }, { "brass_cornet", 1 }, { "brass_cancel_upper", 1 }, { "brass_volume", 0.6 }, { "wow_on", 1 }, { "wow_full", 1 }, { "wow_attack", 0.4 } },
              { { "Synth Mixer Filter", 0 }, { "Synth Mixer Flugel", 1 }, { "Synth Mixer Cornet", 1 }, { "Synth Mixer Krumet", 0 }, { "Synth Mixer Post", 0 }, { "Synth Volume", 0.6 }, { "Synth Cancel Organ", 1 },
                { "Synth Wave", 0 }, { "Wow Wow", 1 }, { "Wow Wow Full", 1 }, { "Wow Wow Attack", 0.4 }, { "Wow Wow Volume", 0.6 }, { "Symphonizers", 1 }, { "Brass Flugel Horn", 0 } } },
            { "a brass Saxophone", { { "brass_flugel", 1 }, { "brass_krumet", 1 } },
              { { "Synth Mixer Filter", 0 }, { "Synth Mixer Flugel", 0.47 }, { "Synth Mixer Krumet", 1 }, { "Synth Volume", 0.7 }, { "Synth Cancel Organ", 0 }, { "Wow Wow", 0 } } },
            { "the Wow Wow alone", { { "wow_on", 1 }, { "wow_high", 1 } },
              { { "Wow Wow", 1 }, { "Wow Wow Range", 1 }, { "Synth Volume", 0 }, { "Synth Mixer Filter", 1 }, { "Synth Mixer Krumet", 0 }, { "Symphonizers", 0 } } },
            { "nothing lit", {}, { { "Synth Volume", 0 }, { "Wow Wow", 0 }, { "Synth Mixer Filter", 1 } }, false },
            { "the synthesizer, from before its mixer", { { "synth_mode", 0 }, { "synth_volume", 0.7 }, { "synth_cutoff", 0.4 }, { "symph_on", 1 } },
              { { "Synth Mixer Filter", 1 }, { "Synth Mixer Flugel", 0 }, { "Synth Mixer Cornet", 0 }, { "Synth Mixer Krumet", 0 }, { "Synth Mixer Post", 0 }, { "Synth Cutoff", 0.4 }, { "Wow Wow", 0 } } },
        };
        for (const auto& o : olds)
        {
            std::string xml = "<LowreyState>";
            // the organ's own tabs up: only what is checked here sounds
            for (auto* id : { "sw_flute16", "sw_flute8", "sw_piccolo2", "sw_quint513", "sw_tonecolor", "gr_melodia8", "gr_flute4" }) xml += std::string ("<PARAM id=\"") + id + "\" value=\"0\"/>";
            for (auto& [id, v] : o.saved) xml += std::string ("<PARAM id=\"") + id + "\" value=\"" + std::to_string (v) + "\"/>";
            xml += "</LowreyState>";
            struct In { const std::string* s; size_t pos = 0; } in { &xml };
            clap_istream is { &in, [] (const clap_istream* st, void* buf, uint64_t n) -> int64_t
                { auto* i = (In*) st->ctx; n = std::min<uint64_t> (n, i->s->size() - i->pos); memcpy (buf, i->s->data() + i->pos, n); i->pos += n; return (int64_t) n; } };
            q.p->stop_processing (q.p); const bool loaded = q.state->load (q.p, &is); q.p->start_processing (q.p);
            int wrong = 0;
            for (auto& [name, v] : o.opened)
                if (const clap_id id = q.idOf (name); id == CLAP_INVALID_ID || std::fabs (q.value (id) - v) > 1e-3)
                { ++wrong; printf ("      %s opened at %.4g, not %.4g\n", name, id == CLAP_INVALID_ID ? -1.0 : q.value (id), v); }
            q.block (&on); q.rms (60); const double level = q.rms (60);
            q.block (&off); q.rms (400);
            const std::string what = std::string ("an older project with ") + o.what + " opens as it was" + (o.sounds ? ", and sounds" : ", silent");
            check (loaded && wrong == 0 && (o.sounds ? level > 1e-3 : level < 1e-5), what.c_str(), (double) wrong, level);
        }
        const std::string none = "<LowreyState/>";   // back to the Init sound
        struct In { const std::string* s; size_t pos = 0; } in { &none };
        clap_istream is { &in, [] (const clap_istream* st, void* buf, uint64_t n) -> int64_t
            { auto* i = (In*) st->ctx; n = std::min<uint64_t> (n, i->s->size() - i->pos); memcpy (buf, i->s->data() + i->pos, n); i->pos += n; return (int64_t) n; } };
        q.p->stop_processing (q.p); q.state->load (q.p, &is); q.p->start_processing (q.p);
    }

    // a learned CC (state with a MidiMap)
    {
        const clap_id trom = q.idOf ("Swell Trombone 16'");
        EvList z; z.param (trom, 0.0); q.block (&z);
        const std::string xml = "<LowreyState><MidiMap><Map key=\"20\" param=\"sw_trombone16\" toggle=\"0\"/></MidiMap></LowreyState>";
        struct In { const std::string* s; size_t pos = 0; } in { &xml };
        clap_istream is { &in, [] (const clap_istream* st, void* buf, uint64_t n) -> int64_t
            { auto* i = (In*) st->ctx; n = std::min<uint64_t> (n, i->s->size() - i->pos); memcpy (buf, i->s->data() + i->pos, n); i->pos += n; return (int64_t) n; } };
        rescanFlags = 0;
        q.p->stop_processing (q.p); q.state->load (q.p, &is); q.p->on_main_thread (q.p); q.p->start_processing (q.p);
        // the host keeps its own copy of the values: after a state load it must be told to read them again
        check ((rescanFlags & CLAP_PARAM_RESCAN_VALUES) != 0, "a state load asks the host to rescan the values", (double) rescanFlags);
        const double before = q.value (trom);
        EvList c; c.midi (0xB0, 20, 127); q.block (&c);
        check (before < 0.5 && q.value (trom) > 0.5, "MIDI-learned CC switches its tab", before, q.value (trom));
        // the host must hear of it (its display, automation recording): the plugin reports it from
        // the main thread, and the change goes out with the next block
        // (Windows and the Mac: the plugin's message thread runs on the host's message loop. On Linux YUP services
        // it from the GUI's timer only, so with no window open there is nothing to check here.)
#ifndef __linux__
        paramsOut.clear();
        for (int i = 0; i < 40; ++i)
        {
            pumpWindows();
            q.p->on_main_thread (q.p); q.block(); std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        check (std::count (paramsOut.begin(), paramsOut.end(), trom) > 0, "the host is told about a MIDI-learned change", (double) paramsOut.size());
#endif
    }

    // bypass with notes held
    {
        clap_id byp = CLAP_INVALID_ID;
        for (uint32_t i = 0; i < q.params->count (q.p); ++i) { clap_param_info in {}; q.params->get_info (q.p, i, &in); if (in.flags & CLAP_PARAM_IS_BYPASS) byp = in.id; }
        check (byp == 107, "Bypass keeps the number projects hold (107)", (double) byp);
        q.block (&on); q.rms (40);
        EvList b1; b1.param (byp, 1.0);
        std::fill (q.L.begin(), q.L.end(), 0.25f); std::fill (q.R.begin(), q.R.end(), 0.25f);
        const float bp = q.block (&b1);
        q.block (&off); q.rms (10);
        EvList b0; b0.param (byp, 0.0); q.block (&b0);
        float pk = 0; for (int b = 0; b < 200; ++b) pk = std::max (pk, q.block());
        check (byp != CLAP_INVALID_ID && bp == 0.0f, "bypassed: silence", bp);
        check (pk < 1e-3f, "notes released while bypassed do not stick", pk);
    }
    // the DAW's reset lets go of every key, with no note off after it
    {
        q.block (&on); const double held = q.rms (100);
        q.p->reset (q.p); q.rms (1500); const double left = q.rms (20);
        q.block (&on); const double again = q.rms (40); q.block (&off); q.rms (400);
        check (held > 1e-3 && left < 1e-4 && again > 1e-3, "the host's reset lets go of the keys, and the next chord plays", held, left, again);
    }
    // a control the DAW moves while nothing plays comes through params.flush: active but not processing, then not
    // even active (REAPER with its sound device closed); the value reads back and stays
    {
        clap_output_events nowhere { nullptr, [] (const clap_output_events*, const clap_event_header*) { return true; } };
        const clap_id trom = q.idOf ("Swell Trombone 16'");
        for (bool active : { true, false })
        {
            q.p->stop_processing (q.p); if (! active) q.p->deactivate (q.p);
            EvList v; v.param (trom, 1.0); q.params->flush (q.p, &v.in, &nowhere); const double on1 = q.value (trom);
            EvList w; w.param (trom, 0.0); q.params->flush (q.p, &w.in, &nowhere); const double off1 = q.value (trom);
            q.params->flush (q.p, &v.in, &nowhere);
            if (! active) q.p->activate (q.p, SR, 1, BS); q.p->start_processing (q.p); q.rms (4);
            check (on1 == 1.0 && off1 == 0.0 && q.value (trom) == 1.0, active ? "a control moved while not processing" : "a control moved while not active", on1, off1, q.value (trom));
            q.block (&w);
        }
    }
    // The Leslie's MODE on Line: Swell on the main output, Great on the second, pedal on the third;
    // External: all on the main. Then a host that gives only two ports: the pedal on both manual lines.
    {
        printf ("output ports given to process: %u\n", q.ports);
        check (q.ports == 4, "four output ports (main / Swell, Great (Line), Pedal (Line), Symphonizer (Line))", (double) q.ports);
        const clap_id les = q.idOf ("Leslie (Internal/Stereo/Line)");
        auto rmsOf = [&] (std::vector<float>& v) { double e = 0; for (float x : v) e += (double) x * x; return std::sqrt (e / BS); };
        auto play = [&] (int ch, double& main, double& aux, double& ped)
        {
            const std::vector<int> keys = ch == 2 ? std::vector<int> { 36 } : std::vector<int> { 60, 64, 67 };
            EvList a, b; for (int k : keys) { a.note (true, ch, k); b.note (false, ch, k); }
            q.block (&a); main = aux = ped = 0;
            for (int i = 0; i < 60; ++i) { q.block(); main += rmsOf (q.L); aux += rmsOf (q.L2); ped += rmsOf (q.L3); }
            q.block (&b); q.rms (300);
        };
        double m = 0, x = 0, pd = 0;
        // one tab on each division (the state loaded above left the registration at its defaults)
        EvList l; l.param (les, 2.0); l.param (q.idOf ("Swell Flute 8'"), 1.0); l.param (q.idOf ("Great Diapason 8'"), 1.0);
        l.param (q.idOf ("Pedal Bourdon 16'"), 1.0); l.param (q.idOf ("Pedal Volume"), 1.0);
        q.block (&l); q.rms (20);
        check (std::lround (q.value (les)) == 2, "The Leslie's MODE takes the third value, Line", q.value (les));
        play (0, m, x, pd); check (m > 1e-3 && x < 1e-6 && pd < 1e-6, "Line: the Swell plays on the main output only", m, x, pd);
        play (1, m, x, pd); check (x > 1e-3 && m < 1e-6 && pd < 1e-6, "Line: the Great plays on the second output only", m, x, pd);
        play (2, m, x, pd); check (pd > 1e-3 && m < 1e-6 && x < 1e-6, "Line: the pedal plays on the third output only", m, x, pd);
        const double pedAlone = pd;
        // the MIDI channel of each division: an organ whose pedals send channel 4 and its upper manual channel 6
        {
            const clap_id swell = q.idOf ("Swell MIDI Channel"), great = q.idOf ("Great MIDI Channel"), pedal = q.idOf ("Pedal MIDI Channel");
            EvList c; c.param (swell, 5.0); c.param (pedal, 3.0); q.block (&c); q.rms (20);
            play (0, m, x, pd); check (m < 1e-6 && x < 1e-6 && pd < 1e-6, "Swell on channel 6, pedal on 4: channel 1 is silent", m, x, pd);
            play (5, m, x, pd); check (m > 1e-3 && x < 1e-6 && pd < 1e-6, "channel 6 plays the Swell only", m, x, pd);
            play (1, m, x, pd); check (x > 1e-3 && m < 1e-6 && pd < 1e-6, "channel 2 still plays the Great only", m, x, pd);
            play (2, m, x, pd); check (m < 1e-6 && x < 1e-6 && pd < 1e-6, "channel 3 is silent", m, x, pd);
            play (3, m, x, pd); check (pd > 1e-3 && m < 1e-6 && x < 1e-6, "channel 4 plays the pedal only", m, x, pd);
            EvList same; same.param (great, 5.0); q.block (&same); q.rms (20);
            play (5, m, x, pd); check (m > 1e-3 && x > 1e-3 && pd < 1e-6, "Swell and Great on one channel play together", m, x, pd);
            // a key held while its division changes channel: its note off comes on the old one
            EvList held; held.note (true, 5, 60); q.block (&held); q.rms (20);
            EvList back; back.param (swell, 0.0); back.param (great, 1.0); back.param (pedal, 2.0); q.block (&back); q.rms (300);
            q.block(); check (rmsOf (q.L) < 1e-5 && rmsOf (q.L2) < 1e-5, "no note is left sounding by a change of channel", rmsOf (q.L), rmsOf (q.L2));
        }
        EvList e; e.param (les, 1.0); q.block (&e); q.rms (20);
        play (1, m, x, pd); check (m > 1e-3 && x == 0.0 && pd == 0.0, "Stereo: the Great on the main output, the others silent", m, x, pd);
        play (2, m, x, pd); check (m > 1e-3 && x == 0.0 && pd == 0.0, "Stereo: the pedal on the main output, the others silent", m, x, pd);
        // a host that leaves the pedal port out: the pedal goes back on the two manual lines at -3 dB
        EvList l2; l2.param (les, 2.0); q.block (&l2); q.rms (20);
        q.ports = 2;
        play (2, m, x, pd);
        check (m > 1e-3 && x > 1e-3 && std::fabs (m / pedAlone - 0.7071) < 0.02 && std::fabs (x / pedAlone - 0.7071) < 0.02,
               "Line with two ports: the pedal on both manual lines at -3 dB", m / pedAlone, x / pedAlone);
        // the Symphonizers: on the fourth port, or, from a host that leaves it out (a project made with three
        // outputs), with the keyboard that plays them
        q.ports = 4;
        {
            EvList off; off.param (q.idOf ("Swell Flute 8'"), 0.0); off.param (q.idOf ("Symphonizers"), 1.0);
            off.param (q.idOf ("Synth Volume"), 0.7); off.param (q.idOf ("Synth Manual"), 1.0);
            q.block (&off); q.rms (20);
            auto synth = [&] { EvList a, b; a.note (true, 0, 60); b.note (false, 0, 60); q.block (&a); double on = 0, own = 0;
                               for (int i = 0; i < 60; ++i) { q.block(); on += rmsOf (q.L); own += rmsOf (q.L4); } q.block (&b); q.rms (300); return std::pair { on, own }; };
            const auto four = synth();
            check (four.second > 1e-3 && four.first < 1e-6, "Line: the synthesizer plays on the fourth output only", four.first, four.second);
            q.ports = 3;
            const auto three = synth();
            check (std::fabs (three.first / four.second - 1.0) < 0.01, "Line with three ports: the synthesizer with the Swell, at the same level", three.first, four.second);
            EvList back; back.param (q.idOf ("Swell Flute 8'"), 1.0); back.param (q.idOf ("Synth Volume"), 0.0); back.param (q.idOf ("Symphonizers"), 0.0);
            q.block (&back); q.rms (20);
        }
        q.ports = 4;
    }
    // a host that gives the extra ports without buffers (they are off in its routing)
    {
        EvList l; l.param (q.idOf ("Leslie (Internal/Stereo/Line)"), 2.0); q.block (&l);
        float* ch[2] = { q.L.data(), q.R.data() };
        for (int lineMode = 0; lineMode < 2; ++lineMode)
        {
            EvList m; m.param (q.idOf ("Leslie (Internal/Stereo/Line)"), lineMode ? 2.0 : 1.0);
            for (int k : { 60, 48, 36 }) m.note (true, k == 60 ? 0 : k == 48 ? 1 : 2, k);
            clap_audio_buffer out[3] {}; out[0].data32 = ch; out[0].channel_count = 2;
            out[1].channel_count = 2; out[2].channel_count = 2;   // data32 left null
            clap_process pr {}; pr.steady_time = -1; pr.frames_count = BS; pr.audio_outputs = out; pr.audio_outputs_count = 3;
            pr.in_events = &m.in; pr.out_events = &outEv;
            q.p->process (q.p, &pr);
            EvList none; pr.in_events = &none.in;
            for (int i = 0; i < 20; ++i) q.p->process (q.p, &pr);
            float pk = 0; for (float v : q.L) pk = std::max (pk, std::fabs (v));
            check (std::isfinite (pk), lineMode ? "Line, extra ports without buffers: no crash" : "Stereo, extra ports without buffers: no crash", pk);
            EvList offs; for (int k : { 60, 48, 36 }) offs.note (false, k == 60 ? 0 : k == 48 ? 1 : 2, k); q.block (&offs); q.rms (300);
        }
    }
    // program change
    {
        EvList c; c.midi (0xC0, 5, 0); q.block (&c);
        q.p->on_main_thread (q.p);
        printf ("info: program change sent (handled on the message thread)\n");
    }
    q.p->stop_processing (q.p); q.p->deactivate (q.p); q.p->destroy (q.p); entry->deinit(); 
    printf ("clap_failures %d\n", fails);
    return fails ? 2 : 0;
}
