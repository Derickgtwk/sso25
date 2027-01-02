// Rest test (no framework needed): what the organ costs once the keys are up.
//   g++ -O2 -std=c++17 -ISource tests/RestTest.cpp -o rest_test && ./rest_test
// Filters left ringing shrink to denormals, which take the processor tens of times longer each. The plugin flushes them
// to zero in hardware; the web version cannot, and there each state has to end by itself (AtRest.h). So this is built
// as the web version is, with the hardware's flush-to-zero off, and asks the processor whether any operation still
// met a denormal some seconds after the last key went up. Only x86 can tell: elsewhere it checks the silence alone.

#define LOWREY_NO_FLUSH_TO_ZERO 1

#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "dsp/LowreyEngine.h"
#include "leslie/LeslieEngine.h"

#if defined (__SSE2__) || defined (_M_X64)
 #include <xmmintrin.h>
 #define SSO25_CAN_TELL 1
#else
 #define SSO25_CAN_TELL 0
#endif

using namespace lowrey;

static constexpr double SR = 48000.0;
static constexpr int kBlock = 128;

static void clearFlags()
{
   #if SSO25_CAN_TELL
    _mm_setcsr (0x1f80);   // the standard state: no flush-to-zero, every flag down
   #endif
}
static bool metDenormal()
{
   #if SSO25_CAN_TELL
    return (_mm_getcsr() & 0x2) != 0;
   #else
    return false;
   #endif
}

// A chord on both manuals and the pedal, let go; then ten seconds of silence. True if all is at rest after it.
static bool rests (const char* name, const Settings& s, int speaker = leslie::Speakers::JensenIdeal, int speed = leslie::LeslieEngine::Slow, bool offAfter = false)
{
    Engine e; e.prepare (SR); e.setSettings (s);
    leslie::LeslieEngine l; l.setInternal (true); l.setSpeed (speed); l.setSpeakerVoicing (speaker); l.prepare (SR);
    float x[kBlock], left[kBlock], right[kBlock], ensL[kBlock], ensR[kBlock];
    float peak = 0.0f;
    e.setEnsembleOutputs (ensL, ensR);
    auto run = [&] (double seconds)
    {
        peak = 0.0f;
        for (int n = (int) (seconds * SR / kBlock); n > 0; --n)
        {
            e.render (x, kBlock);
            const bool ens = e.ensembleWrote();
            l.process (x, nullptr, left, right, kBlock, ens ? ensL : nullptr, ens ? ensR : nullptr);
            for (int i = 0; i < kBlock; ++i) peak = std::fmax (peak, std::fmax (std::fabs (left[i]), std::fabs (right[i])));
        }
    };
    clearFlags();
    run (0.1);
    for (int k : { 24, 28, 31, 36, 55 }) e.noteOn (Engine::kUpper, k);
    for (int k : { 12, 19 }) e.noteOn (Engine::kLower, k);
    e.noteOn (Engine::kPedal, 2);
    run (0.5);
    const float played = peak;
    e.allNotesOff();
    if (offAfter) { Settings off = s; off.stringVoices = off.h25Strings = off.choirMask = 0; off.synth.volume = 0.0f; off.wowMode = 0; e.setSettings (off); }
    run (10.0);
    clearFlags();
    run (0.3);
    const bool still = metDenormal(), quiet = peak < 1.0e-6f, sounded = played > 1.0e-3f;
    const bool ok = ! still && quiet && sounded;
    std::printf ("%s %-34s played %.3f, then %.1e%s\n", ok ? "ok:  " : "FAIL:", name, played, peak, still ? ", denormals left" : "");
    return ok;
}

int main()
{
    int failures = 0;
    auto check = [&failures] (bool ok) { if (! ok) ++failures; };
    auto with = [] (const std::function<void (Settings&)>& f) { Settings s; f (s); return s; };

    const auto allTabs = with ([] (Settings& s) { for (int v = 0; v < kNumVoices; ++v) s.voice[v] = 0.5f; s.pedBourdon = s.pedStringBass = s.pedTrombone = s.pedBassGuitar = s.pedFlute = true; });
    check (rests ("every tab", allTabs));
    check (rests ("every tab, Rotosonic, fast", allTabs, leslie::Speakers::Unit14L, leslie::LeslieEngine::Fast));
    check (rests ("every tab, 17L-2S, fast", allTabs, leslie::Speakers::Unit17L, leslie::LeslieEngine::Fast));
    check (rests ("every tab, 102/103, fast", allTabs, leslie::Speakers::Unit102, leslie::LeslieEngine::Fast));
    check (rests ("every tab, 102/103, slow", allTabs, leslie::Speakers::Unit102, leslie::LeslieEngine::Slow));
    check (rests ("every tab, Festival speaker, stop", allTabs, leslie::Speakers::Festival, leslie::LeslieEngine::Stop));
    check (rests ("sustain, vibrato, Drive", with ([&] (Settings& s) { s = allTabs; s.sustOn = s.sustLong = s.accompSust = s.pedSustOn = s.vibOn = s.vibHeavy = true; s.driveDb = 12.0f; })));
    check (rests ("chorus, percussion, H25R keying", with ([&] (Settings& s) { s = allTabs; s.chorusOn = s.diodeKeying = s.chiff = s.pedalWow = true; s.percussion = 2; })));
    check (rests ("Chiff, H25R generator, Repeat", with ([&] (Settings& s) { s = allTabs; s.chiff = s.repeatOn = true; s.generator = GenH25R; })));
    check (rests ("MX-1: sustain, percussion, its tremolo", with ([&] (Settings& s) { s = allTabs; s.generator = GenMX1; s.diodeKeying = s.keyingMX1 = s.stereophaze = s.sustOn = s.accompSust = true; s.stereophazeSpeed = 2; s.percussion = 2; })));
    check (rests ("Swell Cancel, Swell to Great", with ([&] (Settings& s) { s = allTabs; s.swellCancel = s.s2gOn = s.aocOn = true; })));

    const auto freeman = with ([] (Settings& s) { s.stringVoices = 3; s.stringChorus = true; });
    const auto reverb = with ([&] (Settings& s) { s = freeman; s.stringReverb = 0.5f; s.stringBass = 0.8f; s.stringTreble = 0.2f; });
    check (rests ("Freeman strings", freeman));
    check (rests ("Freeman strings, reverberation", reverb));
    check (rests ("Freeman strings, then switched off", reverb, leslie::Speakers::JensenIdeal, leslie::LeslieEngine::Slow, true));
    for (int set = 0; set < 3; ++set)
        check (rests (set == 0 ? "H25-4 strings" : (set == 1 ? "TGS strings" : "Cotillion strings"), with ([set] (Settings& s) { s.stringsModel = 1; s.stringsSet = set; s.h25Strings = 31; })));
    check (rests ("Choir", with ([] (Settings& s) { s.choirMask = 7; })));
    check (rests ("Wow Wow", with ([] (Settings& s) { s.wowMode = 2; })));
    check (rests ("synthesizer", with ([] (Settings& s) { s.synth.volume = 0.7f; s.synth.ensemble = 0.5f; for (auto& m : s.synth.mixBrass) m = 0.5f; })));
    check (rests ("synthesizer, the MX-1's sounds", with ([] (Settings& s) { s.synth.volume = 0.7f; s.synth.oboe = s.synth.banjo = s.synth.strike = 0.7f; s.synth.tuneCents = 30.0f; })));

    // switched off, the strings stop working too, flush-to-zero or not
    {
        Engine e; e.prepare (SR); e.setSettings (reverb);
        float x[kBlock];
        e.noteOn (Engine::kUpper, 24);
        for (int i = 0; i < 200; ++i) e.render (x, kBlock);
        e.allNotesOff();
        e.setSettings (Settings {});
        for (int i = 0; i < (int) (8.0 * SR / kBlock); ++i) e.render (x, kBlock);
        const bool ok = ! e.stringsActive();
        std::printf ("%s the Freeman strings, switched off, stop working\n", ok ? "ok:  " : "FAIL:");
        check (ok);
    }
    std::printf (failures == 0 ? "PASS\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
