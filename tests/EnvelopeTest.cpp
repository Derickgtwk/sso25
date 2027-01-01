// Envelope tests of the Lowrey engine (no framework needed):
//   g++ -O2 -std=c++17 -ISource tests/EnvelopeTest.cpp -o envelope_test && ./envelope_test
// Measures every keying envelope against the time constants of the circuit (service manual
// Dwg. 3, 4, 6, 8) and checks the envelopes for steps, NaN/Inf, sample-rate dependence and the
// cost of denormals when the host does not flush them (the web build, a host without FTZ).
// "info:" lines are measurements; "ok:"/"FAIL:" lines are checks.

#include "leslie/LeslieEngine.h"
#include "dsp/LowreyEngine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <memory>
#include <vector>
#if defined(__SSE__) || defined(_M_X64)
 #include <xmmintrin.h>
 #define SSO_HAVE_MXCSR 1
#endif

using namespace lowrey;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); } else std::printf ("ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } while (0)

static double dB (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-9)); }

struct Ev { double t; int division; int key; bool on; };

// Render a score and record one firing point's tone level at every sample.
static std::vector<float> firingTrace (double sr, Settings s, const std::vector<Ev>& score, int key, double dur)
{
    const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (sr); e.setSettings (s);
    const int total = (int) (dur * sr);
    std::vector<float> trace ((size_t) total), out (1);
    size_t next = 0;
    for (int n = 0; n < total; ++n)
    {
        while (next < score.size() && score[next].t * sr <= n)
        {
            const Ev& ev = score[next++];
            if (ev.on) e.noteOn (ev.division, ev.key); else e.noteOff (ev.division, ev.key);
        }
        e.render (out.data(), 1);
        trace[(size_t) n] = e.firingLevel (key);
    }
    return trace;
}

// time (s, from t0) at which the trace first crosses 'level' going up (or down)
static double crossing (const std::vector<float>& x, double sr, double t0, double level, bool up)
{
    for (size_t n = (size_t) (t0 * sr); n < x.size(); ++n)
        if (up ? x[n] >= level : x[n] <= level) return (double) n / sr - t0;
    return -1.0;
}

static float minIn (const std::vector<float>& x, double sr, double t0, double t1)
{
    float m = 1.0e9f;
    for (size_t n = (size_t) (t0 * sr); n < (size_t) (t1 * sr) && n < x.size(); ++n) m = std::min (m, x[n]);
    return m;
}

// largest change of the level in one 48 kHz sample period (a step shows as a large value)
static float maxStep (const std::vector<float>& x, double sr)
{
    const int hop = std::max (1, (int) std::lround (sr / 48000.0));
    float m = 0.0f;
    for (size_t n = (size_t) hop; n < x.size(); ++n) m = std::max (m, std::fabs (x[n] - x[n - (size_t) hop]));
    return m;
}

static Settings flute8() { Settings s; s.voice[kVoiceSwellBase + 5] = 1.0f; return s; }

struct Metrics { double atk90, dipDb, dipMs, endMed, endLong, maxStep; };

static Metrics measure (double sr, int key, int other)
{
    Metrics m {};
    Settings s = flute8();
    // attack, sustain off: 10 ms to reach 90 %
    auto a = firingTrace (sr, s, { { 0.01, Engine::kUpper, key, true } }, key, 0.1);
    m.atk90 = crossing (a, sr, 0.01, 0.9f, true) * 1000.0;
    // a held note when another key on its bar goes down, Sustain on
    Settings sus = s; sus.sustOn = true;
    auto d = firingTrace (sr, sus, { { 0.0, Engine::kUpper, key, true }, { 0.2, Engine::kUpper, other, true } }, key, 0.3);
    const float held = d[(size_t) (0.199 * sr)], low = minIn (d, sr, 0.2, 0.3);
    m.dipDb = dB (low) - dB (held);
    m.dipMs = crossing (d, sr, 0.2, held - 0.1f * (held - low), false) >= 0
                  ? (crossing (d, sr, 0.2 + 0.0005, held - 0.1f * (held - low), true) + 0.0005) * 1000.0 : 0.0;
    m.maxStep = maxStep (d, sr);
    // sustain end: when the neons go out after the release
    auto med = firingTrace (sr, sus, { { 0.0, Engine::kUpper, key, true }, { 0.2, Engine::kUpper, key, false } }, key, 1.4);
    m.endMed = crossing (med, sr, 0.2, 0.0f, false);
    Settings lng = sus; lng.sustLong = true;
    auto lo = firingTrace (sr, lng, { { 0.0, Engine::kUpper, key, true }, { 0.2, Engine::kUpper, key, false } }, key, 3.2);
    m.endLong = crossing (lo, sr, 0.2, 0.0f, false);
    return m;
}

// The engines are on the heap: Windows gives the main thread 1 MB of stack, and MSVC adds up every block's locals
int main()
{
    std::printf ("== firing system envelopes (Swell Flute 8')\n");
    // --- per key position: the 53 lower keys have .33 MFD, the top 8 (keys 53..60) .22 MFD (Dwg. 3)
    for (int key : { 24, 40, 57 })
    {
        const Metrics m = measure (48000.0, key, key - 3);
        std::printf ("info: key %d: attack to 90%% %.2f ms; held note when key %d goes down (Sustain on): %.1f dB, back within 10%% after %.1f ms; "
                     "sustain ends Med %.3f s, Long %.3f s; largest one-sample change %.3f\n",
                     key, m.atk90, key - 3, m.dipDb, m.dipMs, m.endMed, m.endLong, m.maxStep);
    }

    // --- a chord: each held note when a fourth key joins (Sustain on)
    {
        Settings sus = flute8(); sus.sustOn = true;
        auto d = firingTrace (48000.0, sus, { { 0.0, 0, 36, true }, { 0.0, 0, 40, true }, { 0.0, 0, 43, true }, { 0.3, 0, 48, true } }, 36, 0.4);
        std::printf ("info: chord of 3 held, a 4th key goes down (Sustain on): held note %.1f dB\n", dB (minIn (d, 48000.0, 0.3, 0.4)) - dB (d[(size_t) (0.299 * 48000)]));
        for (int keys : { 1, 4, 8, 16 })
        {
            std::vector<Ev> ev;
            for (int k = 0; k < keys; ++k) ev.push_back ({ 0.0, 0, 17 + k, true });
            auto c = firingTrace (48000.0, sus, ev, 17, 0.6);
            std::printf ("info: %2d keys on one bar pressed at once (Sustain on): level %.3f after 0.6 s, 90%% of it after %.1f ms\n",
                         keys, c.back(), crossing (c, 48000.0, 0.0, 0.9f * c.back(), true) * 1000.0);
        }
        Settings off = flute8();
        auto d2 = firingTrace (48000.0, off, { { 0.0, 0, 36, true }, { 0.3, 0, 40, true } }, 36, 0.4);
        std::printf ("info: Sustain off, held note when a 2nd key goes down: %.1f dB\n", dB (minIn (d2, 48000.0, 0.3, 0.4)) - dB (d2[(size_t) (0.299 * 48000)]));
    }

    // --- Swell to Great, AOC, chimes: charging through their own feeds
    {
        for (bool sustain : { false, true })
        {
            Settings s = flute8(); s.s2gOn = true; s.s2gFull = true; s.sustOn = sustain;
            auto x = firingTrace (48000.0, s, { { 0.0, Engine::kLower, 40, true } }, 40, 0.2);
            const float top = x.back();
            std::printf ("info: Swell to Great Full, Sustain %s: level %.2f, 90%% after %.2f ms\n", sustain ? "on " : "off", top,
                         crossing (x, 48000.0, 0.0, 0.9f * top, true) * 1000.0);
        }
        Settings a = flute8(); a.aocOn = true; a.sustOn = true;
        auto x = firingTrace (48000.0, a, { { 0.0, Engine::kLower, 4, true }, { 0.1, Engine::kUpper, 36, true } }, 28, 0.3);
        std::printf ("info: AOC (Sustain on): harmony note level %.2f, 90%% after %.2f ms\n", x.back(), crossing (x, 48000.0, 0.1, 0.9f * x.back(), true) * 1000.0);
    }

    // --- Swell Cancel, Swell Trem: no step on the held notes when they are switched
    {
        Settings s = flute8();
        const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (48000.0); e.setSettings (s); e.noteOn (0, 40);
        std::vector<float> out (1), tr;
        for (int n = 0; n < 9600; ++n) { e.render (out.data(), 1); tr.push_back (e.firingLevel (40)); }
        s.swellCancel = true; e.setSettings (s);
        for (int n = 0; n < 9600; ++n) { e.render (out.data(), 1); tr.push_back (e.firingLevel (40)); }
        s.swellCancel = false; s.swellTrem = true; e.setSettings (s);
        for (int n = 0; n < 48000; ++n) { e.render (out.data(), 1); tr.push_back (e.firingLevel (40)); }
        CHECK (maxStep (tr, 48000.0) < 0.02f, "Swell Cancel / Trem switch without a step in the level (largest one-sample change %.4f)", maxStep (tr, 48000.0));
    }

    std::printf ("\n== sample-rate independence\n");
    {
        const Metrics r = measure (48000.0, 40, 37);
        for (double sr : { 44100.0, 96000.0, 192000.0 })
        {
            const Metrics m = measure (sr, 40, 37);
            const bool same = std::fabs (m.atk90 - r.atk90) < 0.05 * r.atk90 + 0.05
                           && std::fabs (m.endMed - r.endMed) < 0.02 * r.endMed + 0.002
                           && std::fabs (m.endLong - r.endLong) < 0.02 * r.endLong + 0.002
                           && std::fabs (m.dipDb - r.dipDb) < 0.5;
            CHECK (same, "%.1f kHz: attack %.2f ms, dip %.1f dB, Med %.3f s, Long %.3f s (48 kHz: %.2f, %.1f, %.3f, %.3f)",
                   sr / 1000.0, m.atk90, m.dipDb, m.endMed, m.endLong, r.atk90, r.dipDb, r.endMed, r.endLong);
        }
    }

    std::printf ("\n== slow attack (attack tube, Dwg. 6/6A)\n");
    {
        Settings s = flute8(); s.attackSlow = true;
        auto x = firingTrace (48000.0, s, { { 0.0, 0, 40, true } }, 40, 0.5);
        std::printf ("info: slow attack, one note: -20 dB at %.0f ms, -1 dB at %.0f ms (Heritage recording: 45-140 ms from -20 to -1 dB)\n",
                     crossing (x, 48000.0, 0.0, 0.1f, true) * 1000.0, crossing (x, 48000.0, 0.0, 0.891f, true) * 1000.0);
        CHECK (maxStep (x, 48000.0) < 0.01f, "slow attack has no step (largest one-sample change %.4f)", maxStep (x, 48000.0));
    }

    std::printf ("\n== robustness: random play and switching, no FTZ\n");
    {
#ifdef SSO_HAVE_MXCSR
        const unsigned mx = _mm_getcsr();
        _mm_setcsr (mx & ~0x8040u);   // FTZ and DAZ off, as in a host (or the web build) that does not set them
#endif
        std::mt19937 rng (25);
        bool finite = true;
        float peak = 0.0f;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (sr);
            std::vector<float> out (512);
            for (int blk = 0; blk < (int) (20.0 * sr / 512); ++blk)
            {
                Settings s;
                for (int v = 0; v < kNumVoices; ++v) s.voice[v] = (rng() % 4 == 0) ? 1.0f : 0.0f;
                s.sustOn = rng() & 1; s.sustLong = rng() & 1; s.attackSlow = rng() & 1;
                s.aocOn = rng() & 1; s.aocFull = rng() & 1; s.s2gOn = rng() & 1; s.s2gFull = rng() & 1;
                s.swellTrem = rng() & 1; s.swellCancel = (rng() % 4) == 0;
                s.pedSustOn = rng() & 1; s.pedSustLong = rng() & 1; s.pedBourdon = true;
                if (blk % 8 == 0) e.setSettings (s);
                for (int i = 0; i < 6; ++i)
                {
                    const int div = (int) (rng() % 3), key = (int) (rng() % (div == 2 ? kNumPedals : kNumKeys));
                    if (rng() & 1) e.noteOn (div, key); else e.noteOff (div, key);
                }
                if (blk % 97 == 0) e.allNotesOff();
                e.render (out.data(), 1 + (int) (rng() % 512));
                for (float v : out) { finite = finite && std::isfinite (v); peak = std::max (peak, std::fabs (v)); }
            }
        }
        CHECK (finite, "60 s of random notes and switching at 44.1/48/96 kHz: output always finite (peak %.2f)", peak);

        // cost of the release tails without FTZ: every key of both manuals released at once
        auto releaseCost = [] (bool ftz)
        {
#ifdef SSO_HAVE_MXCSR
            const unsigned old = _mm_getcsr();
            _mm_setcsr (ftz ? (old | 0x8040u) : (old & ~0x8040u));
#endif
            Settings s; s.voice[kVoiceSwellBase + 1] = 1.0f; s.voice[kVoiceGreatBase] = 1.0f; s.voice[kVoiceGreatBase + 1] = 1.0f;
            s.pedBourdon = true;
            const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (48000.0); e.setSettings (s);
            std::vector<float> out (256);
            for (int k = 0; k < kNumKeys; ++k) { e.noteOn (0, k); e.noteOn (1, k); }
            e.noteOn (2, 0);
            for (int b = 0; b < 40; ++b) e.render (out.data(), 256);
            for (int k = 0; k < kNumKeys; ++k) { e.noteOff (0, k); e.noteOff (1, k); }
            e.noteOff (2, 0);
            double worst = 0.0, sum = 0.0;
            for (int b = 0; b < 400; ++b)
            {
                const auto t0 = std::chrono::steady_clock::now();
                e.render (out.data(), 256);
                const double us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count();
                if (b > 0) worst = std::max (worst, us);
                sum += us;
            }
#ifdef SSO_HAVE_MXCSR
            _mm_setcsr (old);
#endif
            return std::pair<double, double> (sum, worst);
        };
        // every released key goes back to rest (level exactly 0), with and without FTZ
        for (bool ftz : { true, false })
        {
#ifdef SSO_HAVE_MXCSR
            _mm_setcsr (ftz ? (mx | 0x8040u) : (mx & ~0x8040u));
#endif
            Settings s; s.voice[kVoiceSwellBase + 1] = 1.0f; s.voice[kVoiceGreatBase] = 1.0f; s.pedBourdon = true;
            const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (48000.0); e.setSettings (s);
            std::vector<float> out (256);
            for (int k = 0; k < kNumKeys; ++k) { e.noteOn (0, k); e.noteOn (1, k); }
            e.noteOn (2, 0);
            for (int b = 0; b < 40; ++b) e.render (out.data(), 256);
            for (int k = 0; k < kNumKeys; ++k) { e.noteOff (0, k); e.noteOff (1, k); }
            e.noteOff (2, 0);
            for (int b = 0; b < 375; ++b) e.render (out.data(), 256);   // 2 s
            CHECK (e.envelopesAwake() == 0, "FTZ %s: 2 s after release no key envelope is left above zero (%d awake)", ftz ? "on " : "off", e.envelopesAwake());
        }
        releaseCost (true);
        const auto withFtz = releaseCost (true), noFtz = releaseCost (false);
        std::printf ("info: 2.1 s after releasing 122 keys: %.1f ms of CPU with FTZ, %.1f ms without (worst 256-sample block %.0f / %.0f us)\n",
                     withFtz.first / 1000.0, noFtz.first / 1000.0, withFtz.second, noFtz.second);
#ifdef SSO_HAVE_MXCSR
        _mm_setcsr (mx);
#endif
    }

    // H25R keying (owner, 2026-12-31): each key's capacitor and diode gates, on both manuals (Dwg. 2)
    {
        auto trace = [] (double sr, bool sus, bool lng, bool slow, int keys)
        {
            Settings s = flute8(); s.diodeKeying = true; s.sustOn = sus; s.sustLong = lng; s.attackSlow = slow;
            const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (sr); e.setSettings (s);
            const int total = (int) (3.5 * sr);
            std::vector<float> tr ((size_t) total), out (1);
            for (int n = 0; n < total; ++n)
            {
                if (n == (int) (0.1 * sr)) for (int k = 0; k < keys; ++k) e.noteOn (Engine::kUpper, 30 + 4 * k);
                if (n == (int) (0.6 * sr)) for (int k = 0; k < keys; ++k) e.noteOff (Engine::kUpper, 30 + 4 * k);
                e.render (out.data(), 1);
                tr[(size_t) n] = e.upperKeyLevel (30);
            }
            return tr;
        };
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto off = trace (sr, false, false, false, 1), med = trace (sr, true, false, false, 4), lng = trace (sr, true, true, false, 4);
            const auto slow1 = trace (sr, false, false, true, 1), slow4 = trace (sr, false, false, true, 4);
            const float held = off[(size_t) (0.55 * sr)];
            const double atk = crossing (off, sr, 0.1, 0.9 * held, true), atkS = crossing (slow1, sr, 0.1, 0.9 * held, true);
            const double atkS4 = crossing (slow4, sr, 0.1, 0.9 * slow4[(size_t) (0.55 * sr)], true);
            const double rel = crossing (off, sr, 0.6, 0.01 * held, false);
            const double tMed = crossing (med, sr, 0.6, 0.01 * held, false), tLong = crossing (lng, sr, 0.6, 0.01 * held, false);
            std::printf ("info: H25R keying at %.0f Hz: held %.3f, attack %.1f ms (Slow %.0f ms, chord %.0f ms), release to -40 dB %.0f ms, Medium %.2f s, Long %.2f s\n",
                         sr, held, atk * 1000, atkS * 1000, atkS4 * 1000, rel * 1000, tMed, tLong);
            CHECK (held > 0.95f && held < 1.05f, "H25R keying %.0f Hz: a held key passes the full tone (%.3f)", sr, held);
            CHECK (atk > 0.009 && atk < 0.018, "H25R keying %.0f Hz: attack 56 ohm x 99 MFD, about 13 ms", sr);
            CHECK (atkS > 0.035 && atkS < 0.09 && atkS4 > atkS, "H25R keying %.0f Hz: Attack Slow (180 ohm a feed) slower, two notes on one feed slower than one", sr);
            CHECK (rel > 0.045 && rel < 0.09, "H25R keying %.0f Hz: no sustain, released through 1.2K to -27 V in 65 ms", sr);
            CHECK (tMed > 0.9 && tMed < 1.3, "H25R keying %.0f Hz: Sustain Medium about 1.1 s to -40 dB (zener assumed 10 V)", sr);
            CHECK (tLong > 1.9 && tLong < 2.4, "H25R keying %.0f Hz: Sustain Long about 2.2 s", sr);
            CHECK (maxStep (lng, sr) < 0.05f && maxStep (slow4, sr) < 0.05f, "H25R keying %.0f Hz: no steps", sr);
        }
        // every key comes to rest after its tail
        Settings s = flute8(); s.diodeKeying = true; s.sustOn = true; s.sustLong = true;
        const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.prepare (48000.0); e.setSettings (s);
        std::vector<float> out (256);
        for (int k = 0; k < kNumKeys; ++k) e.noteOn (Engine::kUpper, k);
        for (int b = 0; b < 40; ++b) e.render (out.data(), 256);
        for (int k = 0; k < kNumKeys; ++k) e.noteOff (Engine::kUpper, k);
        for (int b = 0; b < 1500; ++b) e.render (out.data(), 256);   // 8 s
        int awake = 0;
        for (int k = 0; k < kNumKeys; ++k) awake += e.diodeKeyAwake (k);
        CHECK (awake == 0 && e.envelopesAwake() == 0, "H25R keying: 8 s after a Long release every key is at rest (%d awake)", awake);

        // the Great has its own, smaller keyers; and the organ can be changed while keys sound, without a jump
        Settings g = flute8(); g.diodeKeying = true;
        const auto lowerHeap = std::make_unique<Engine>(); Engine& lower = *lowerHeap; lower.prepare (48000.0); lower.setSettings (g);
        std::vector<float> tr, one (1);
        for (int n = 0; n < 48000; ++n)
        {
            if (n == 4800) lower.noteOn (Engine::kLower, 24);
            if (n == 28800) lower.noteOff (Engine::kLower, 24);
            lower.render (one.data(), 1);
            tr.push_back (lower.lowerKeyLevel (24));
        }
        const float full = tr[28000];
        const double up = crossing (tr, 48000.0, 0.1, 0.9 * full, true), down = crossing (tr, 48000.0, 0.6, 0.01 * full, false);
        std::printf ("info: H25R keying, Great: held %.3f, attack %.1f ms, release to -40 dB %.0f ms\n", full, up * 1000, down * 1000);
        CHECK (full > 0.98f && full < 1.02f && up > 0.006 && up < 0.013 && down > 0.1 && down < 0.2, "H25R keying: the Great's keys through 100 ohm and 40 MFD, released through 1K");
        CHECK (tr.back() == 0.0f, "H25R keying: the Great's keys come to rest");

        Settings neon = flute8(); neon.sustOn = true;
        Settings diodes = neon; diodes.diodeKeying = true;
        const auto swHeap = std::make_unique<Engine>(); Engine& sw = *swHeap; sw.prepare (48000.0); sw.setSettings (neon);
        std::vector<float> block (64);
        auto run = [&] (int blocks) { for (int b = 0; b < blocks; ++b) sw.render (block.data(), 64); };
        sw.noteOn (Engine::kUpper, 30); sw.noteOn (Engine::kLower, 20);
        run (300);
        bool steady = true;
        for (int turn = 0; turn < 6; ++turn)
        {
            sw.setSettings (turn % 2 == 0 ? diodes : neon);
            sw.render (one.data(), 1);
            if (sw.upperKeyLevel (30) < 0.9f || sw.lowerKeyLevel (20) < 0.9f) steady = false;
            run (100);
        }
        CHECK (steady, "The organ changed under held keys: both manuals sound on at their level");
        sw.noteOff (Engine::kUpper, 30); sw.noteOff (Engine::kLower, 20);
        sw.setSettings (diodes); run (3000); sw.setSettings (neon); run (3000);
        CHECK (sw.envelopesAwake() == 0 && ! sw.diodeKeyAwake (30) && ! sw.diodeKeyAwake (20), "The organ changed under dying keys: nothing stays awake");
    }

    std::printf ("\n== H25R keying: Swell Trem, Swell Cancel, Soft\n");
    {
        std::vector<float> block (64);
        auto run = [&] (Engine& e, int blocks) { for (int b = 0; b < blocks; ++b) e.render (block.data(), 64); };
        Settings s = flute8(); s.generator = GenH25R; s.diodeKeying = true; s.s2gOn = s.s2gFull = true;
        const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.setSettings (s); e.prepare (48000.0);
        e.noteOn (Engine::kUpper, 30); e.noteOn (Engine::kLower, 40);
        run (e, 300);
        const float full = e.upperKeyLevel (30), fed = e.upperKeyLevel (40);
        s.swellCancel = true; e.setSettings (s); run (e, 100);
        CHECK (full > 0.98f && e.upperKeyLevel (30) < 1.0e-4f && e.upperKeyLevel (40) == fed, "H25R: Swell Cancel silences the Swell's own keys (%.5f) and not the ones Swell to Great plays (%.3f)",
               e.upperKeyLevel (30), e.upperKeyLevel (40));
        s.swellCancel = false; s.swellTrem = true; e.setSettings (s); run (e, 100);
        float lo = 9.0f, hi = 0.0f, still = 0.0f;
        for (int b = 0; b < 400; ++b) { run (e, 1); lo = std::min (lo, e.upperKeyLevel (30)); hi = std::max (hi, e.upperKeyLevel (30)); still = std::max (still, std::fabs (e.upperKeyLevel (40) - fed)); }
        CHECK (lo < 0.75f && hi > 0.95f && still < 1.0e-3f, "H25R: Swell Trem pulses the Swell's own keys (%.2f to %.2f) and not the others", lo, hi);
        s.swellTrem = false; s.s2gFull = false; e.setSettings (s); run (e, 100);
        CHECK (std::fabs (e.upperKeyLevel (40) / fed - 0.55f / 0.8f) < 0.01f && e.upperKeyLevel (30) > 0.98f, "H25R: Swell to Great on Soft is softer than on Full (%.3f)", e.upperKeyLevel (40) / fed);
    }

    std::printf ("\n== the same sound in blocks of any size, with the Golden Harp\n");
    for (int organ = 0; organ < 2; ++organ)
    {
        Settings s = flute8(); s.generator = organ; s.diodeKeying = organ == 1; s.harpSpeed = 1.0f;
        std::vector<float> whole (24000), parts (24000);
        for (auto* out : { &whole, &parts })
        {
            const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.setSettings (s); e.prepare (48000.0);
            for (int k : { 12, 16, 19 }) e.noteOn (Engine::kLower, k);
            e.setHarpSwitch (true);
            const int size = out == &whole ? 2000 : 50;
            for (int at = 0; at < 24000; at += size) e.render (out->data() + at, size);
        }
        float worst = 0.0f, peak = 0.0f;
        for (size_t i = 0; i < whole.size(); ++i) { worst = std::max (worst, std::fabs (whole[i] - parts[i])); peak = std::max (peak, std::fabs (whole[i])); }
        CHECK (peak > 0.01f && worst == 0.0f, "%s: the harp in blocks of 2000 and of 50, largest difference %.2g", organ == 1 ? "H25R" : "Lincolnwood", worst);
    }

    std::printf ("\n== the Leslie is silent after the music, also when its speaker was changed meanwhile\n");
    for (int speaker : { 3, 4, 5, 6 })
    {
        leslie::LeslieEngine l; l.setInternal (true); l.setSpeed (leslie::LeslieEngine::Slow); l.setSpeakerVoicing (speaker); l.prepare (48000.0);
        std::vector<float> x (12000), none (12000), left (12000), right (12000);
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * (float) std::sin (0.03 * (double) i);
        for (int v : { speaker, speaker == 6 ? 3 : speaker + 1, speaker }) { l.setSpeakerVoicing (v); l.process (x.data(), nullptr, left.data(), right.data(), 12000); }
        for (int i = 0; i < 16; ++i) l.process (none.data(), nullptr, left.data(), right.data(), 12000);
        float p = 0.0f; for (float y : left) p = std::max (p, std::fabs (y));
        CHECK (p < 1.0e-6f, "%s: %.2g left", leslie::Speakers::driver (speaker)->name, p);
    }

    std::printf ("\n== the 14L-2S turns the whole sound, and its pedal stands still\n");
    {
        // how much a tone swings with the turn (dB, loudest against softest 20 ms), and its level
        auto swing = [] (int unit, double hz, bool pedal, int speed, double& level)
        {
            leslie::LeslieEngine l; l.setInternal (true); l.setSpeed (speed); l.setSpeakerVoicing (unit); l.prepare (48000.0);
            std::vector<float> x (96000), none (96000), left (96000), right (96000);
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.1f * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / 48000.0);
            for (int i = 0; i < 2; ++i)   // the first two seconds to settle
                l.process (pedal ? none.data() : x.data(), nullptr, left.data(), right.data(), 96000, nullptr, nullptr, pedal ? x.data() : nullptr);
            double lo = 1.0e9, hi = 0.0, all = 0.0;
            for (size_t at = 0; at + 960 <= left.size(); at += 960)
            {
                double e = 0.0; for (size_t i = at; i < at + 960; ++i) e += (double) left[i] * left[i];
                lo = std::min (lo, e); hi = std::max (hi, e); all += e;
            }
            level = 10.0 * std::log10 (all / 96000.0 / 0.005);
            return 10.0 * std::log10 (hi / lo);
        };
        using L = leslie::LeslieEngine; using Sp = leslie::Speakers;
        double level = 0.0, at100 = 0.0, unused = 0.0;
        swing (Sp::Unit14L, 300.0, false, L::Stop, level); swing (Sp::Unit14L, 100.0, false, L::Stop, at100);
        CHECK (std::fabs (level - at100) < 4.0, "stopped: 300 Hz %.1f dB, 100 Hz %.1f dB (no hole where a crossover would be)", level, at100);
        const double turns = swing (Sp::Unit14L, 500.0, false, L::Fast, unused);
        CHECK (turns > 12.0, "a 500 Hz tone swings %.1f dB", turns);
        const double still = swing (Sp::Unit14L, 100.0, true, L::Fast, level);
        CHECK (still < 0.5 && level > -12.0, "the pedal swings %.2f dB, at %.1f dB", still, level);

        // any other unit plays a pedal given apart with the rest
        for (int unit : { (int) Sp::Festival, (int) Sp::JensenIdeal, (int) Sp::Unit17L, (int) Sp::Unit102 })
        {
            std::vector<float> a (9600), b (9600), sum (9600), l1 (9600), r1 (9600), l2 (9600), r2 (9600);
            for (size_t i = 0; i < a.size(); ++i) { a[i] = 0.1f * (float) std::sin (0.05 * (double) i); b[i] = 0.1f * (float) std::sin (0.01 * (double) i); sum[i] = a[i] + b[i]; }
            leslie::LeslieEngine one, two;
            for (auto* l : { &one, &two }) { l->setInternal (true); l->setSpeed (L::Fast); l->setSpeakerVoicing (unit); l->prepare (48000.0); }
            one.process (sum.data(), nullptr, l1.data(), r1.data(), 9600);
            two.process (a.data(), nullptr, l2.data(), r2.data(), 9600, nullptr, nullptr, b.data());
            CHECK (l1 == l2 && r1 == r2, "unit %d: the same sound", unit);
        }

        // the engine: the pedal leaves the Leslie amplifier, and comes back without a step
        Settings s; s.pedBourdon = true;
        const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.setSettings (s); e.prepare (48000.0);
        std::vector<float> out (48000), ped (48000);
        auto peak = [] (const std::vector<float>& v) { float p = 0.0f; for (float x : v) p = std::max (p, std::fabs (x)); return p; };
        e.noteOn (Engine::kPedal, 12);
        e.render (out.data(), 48000); const float before = peak (out);
        e.setStillPedal (ped.data(), true); e.render (out.data(), 48000); e.render (out.data(), 48000);
        CHECK (e.stillPedalWrote() && peak (out) < 0.001f * before && std::fabs (peak (ped) / before - 1.0f) < 0.1f,
               "apart: %.4f left of %.4f, %.4f on its own amplifier", peak (out), before, peak (ped));
        e.setStillPedal (ped.data(), false); e.render (out.data(), 48000);
        float step = 0.0f; for (size_t i = 1; i < out.size(); ++i) step = std::max (step, std::fabs ((out[i] + ped[i]) - (out[i - 1] + ped[i - 1])));
        for (int i = 0; i < 3; ++i) e.render (out.data(), 48000);
        float normal = 0.0f; for (size_t i = 1; i < out.size(); ++i) normal = std::max (normal, std::fabs (out[i] - out[i - 1]));
        CHECK (! e.stillPedalWrote() && std::fabs (peak (out) / before - 1.0f) < 0.02f && step < 1.5f * normal, "back: largest step %.5f, in a steady note %.5f", step, normal);
    }

    std::printf ("\n== Bass Guitar: the same pedal again\n");
    for (int c = 0; c < 2; ++c)
    {
        Settings s; s.pedBassGuitar = true; s.pedSustOn = c == 1;
        const auto eHeap = std::make_unique<Engine>(); Engine& e = *eHeap; e.setSettings (s); e.prepare (48000.0);
        std::vector<float> out (4800);
        auto loud = [&] { e.render (out.data(), 4800); float p = 0.0f; for (float x : out) p = std::max (p, std::fabs (x)); return p; };
        e.noteOn (Engine::kPedal, 12); const float first = loud();
        for (int i = 0; i < 4; ++i) loud();
        e.noteOff (Engine::kPedal, 12); if (c == 1) loud();
        e.noteOn (Engine::kPedal, 12); const float second = loud();
        CHECK (first > 0.01f && second > 0.7f * first, "%s: struck again (%.3f, then %.3f)", c == 1 ? "over the pedal's sustain" : "with no gap between the notes", first, second);
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL ENVELOPE TESTS PASSED" : "ENVELOPE TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
