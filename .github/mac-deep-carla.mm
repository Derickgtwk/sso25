// The plugin in the real Carla (its engine library, driven from here): carla <Carla.app> <vst3|clap|au> <plugin> <pictures folder>
#import <Cocoa/Cocoa.h>
#include <dlfcn.h>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <vector>
#include <string>
#include "host_window.h"
typedef void* H;
static void* lib; static int bad = 0;
template <typename F> static F fn (const char* n) { auto f = (F) dlsym (lib, n); if (! f) { printf ("no %s in this Carla\n", n); exit (3); } return f; }
#define C(ret, name, ...) static const auto name = fn<ret (*) (__VA_ARGS__)> (#name)
static void need (bool ok, const std::string& what) { printf ("%s %s\n", ok ? "PASS" : "FAIL", what.c_str()); fflush (stdout); if (! ok) ++bad; }
int main (int argc, char** argv)
{
    @autoreleasepool
    {
        [NSApplication sharedApplication]; [NSApp setActivationPolicy: NSApplicationActivationPolicyRegular]; [NSApp finishLaunching];
        const std::string app = argv[1], kind = argv[2], file = argv[3], out = argv[4];
        for (auto* d : { "/Contents/MacOS/", "/Contents/Frameworks/", "/Contents/MacOS/lib/" }) if (! lib) lib = dlopen ((app + d + "libcarla_standalone2.dylib").c_str(), RTLD_NOW | RTLD_LOCAL);
        if (! lib) { printf ("no Carla library: %s\n", dlerror()); return 3; }
        C (H, carla_standalone_host_init, void); C (bool, carla_engine_init, H, const char*, const char*); C (void, carla_engine_idle, H); C (bool, carla_engine_close, H);
        C (void, carla_set_engine_option, H, int, int, const char*); C (const char*, carla_get_last_error, H); C (void, carla_set_active, H, unsigned, bool);
        C (bool, carla_add_plugin, H, int, int, const char*, const char*, const char*, int64_t, const void*, unsigned); C (bool, carla_remove_plugin, H, unsigned); C (bool, carla_clone_plugin, H, unsigned);
        C (uint32_t, carla_get_parameter_count, H, unsigned); C (float, carla_get_current_parameter_value, H, unsigned, uint32_t); C (void, carla_set_parameter_value, H, unsigned, uint32_t, float);
        C (void, carla_send_midi_note, H, unsigned, uint8_t, uint8_t, uint8_t); C (float, carla_get_output_peak_value, H, unsigned, bool); C (void, carla_show_custom_ui, H, unsigned, bool);
        C (bool, carla_save_project, H, const char*); C (bool, carla_load_project, H, const char*); C (uint32_t, carla_get_current_plugin_count, H);
        H h = carla_standalone_host_init();
        const auto idle = [&] (double s) { NSDate* end = [NSDate dateWithTimeIntervalSinceNow: s]; float pk = 0;
            while ([end timeIntervalSinceNow] > 0) @autoreleasepool {
                while (NSEvent* e = [NSApp nextEventMatchingMask: NSEventMaskAny untilDate: [NSDate dateWithTimeIntervalSinceNow: 0.01] inMode: NSDefaultRunLoopMode dequeue: YES]) [NSApp sendEvent: e];
                carla_engine_idle (h); pk = std::max (pk, carla_get_output_peak_value (h, 0, true)); }
            return pk; };
        carla_set_engine_option (h, 17, 0, (app + "/Contents/MacOS").c_str());   // where Carla's own helpers are
        if (! carla_engine_init (h, "Dummy", "test")) { printf ("Carla's engine: %s\n", carla_get_last_error (h)); return 3; }
        const int type = kind == "vst3" ? 6 : kind == "au" ? 7 : 14;
        const bool added = carla_add_plugin (h, 2, type, file.c_str(), "SSO-25", kind == "au" ? "Instruments/aumu,Lfst,Lwry" : "SSO-25", 0, nullptr, 0);
        need (added, kind + " loaded " + (added ? "" : carla_get_last_error (h))); if (! added) return 1;
        carla_set_active (h, 0, true); idle (1);
        const uint32_t n = carla_get_parameter_count (h, 0); need (n >= 107, std::to_string (n) + " parameters");
        for (int k : { 60, 64, 67 }) carla_send_midi_note (h, 0, 0, (uint8_t) k, 100);
        float pk = idle (2); need (pk > 0.001f, "plays, peak " + std::to_string (pk));
        const auto windows = [&] { int w = 0; for (NSWindow* x in [NSApp windows]) if ([x isVisible]) ++w; return w; };
        for (int i = 0; i < 4; ++i)
        {
            carla_show_custom_ui (h, 0, true); idle (i == 0 ? 6 : 2);
            if (i == 0) { need (windows() > 0, "its window opens"); for (NSWindow* x in [NSApp windows]) if ([x isVisible]) { const double s = panelSpread ((HostWin) (__bridge void*) [x contentView], (out + "/carla-" + kind + ".png").c_str()); need (s < 0 || s >= 3, "the panel is drawn, spread " + std::to_string (s) + ", " + std::to_string ((int) x.frame.size.width) + " x " + std::to_string ((int) x.frame.size.height)); } }
            carla_show_custom_ui (h, 0, false); idle (1);
        }
        need (idle (1) > 0.001f, "still plays after its window opened and closed 4 times");
        unsigned seed = 5; for (uint32_t i = 0; i < n; ++i) { seed = seed * 1103515245u + 12345u; if (seed >> 16 & 1) carla_set_parameter_value (h, 0, i, (float) (seed >> 20 & 1)); } idle (1);
        std::vector<float> set (n); for (uint32_t i = 0; i < n; ++i) set[i] = carla_get_current_parameter_value (h, 0, i);
        const auto differs = [&] (unsigned id) { int d = 0; for (uint32_t i = 0; i < n; ++i) if (std::abs (carla_get_current_parameter_value (h, id, i) - set[i]) > 0.001f) ++d; return d; };
        need (carla_clone_plugin (h, 0) && (idle (2), differs (1)) == 0, "a copy of the track has the same settings (" + std::to_string (differs (1)) + " differ)"); carla_remove_plugin (h, 1); idle (0.5);
        const std::string proj = out + "/carla-" + kind + ".carxp"; need (carla_save_project (h, proj.c_str()), "project saved");
        carla_remove_plugin (h, 0); idle (0.5); need (carla_load_project (h, proj.c_str()) && carla_get_current_plugin_count (h) == 1, "project opened again"); idle (2);
        need (differs (0) == 0, std::to_string (differs (0)) + " settings changed by saving and opening");
        carla_show_custom_ui (h, 0, true); idle (2); need (carla_remove_plugin (h, 0), "removed with its window open"); idle (1);
        need (carla_engine_close (h), "engine closed"); printf ("carla %s: %d failed\n", kind.c_str(), bad);
    }
    return bad != 0;
}
