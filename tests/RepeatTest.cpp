// Marimba Repeat tests of the Lowrey engine (no framework needed):
//   g++ -O2 -std=c++17 -ISource tests/RepeatTest.cpp -o repeat_test && ./repeat_test [wav_dir]
// Marimba Repeat is not on the Festival; it is the Marimba Repeat of the Lowrey GAK25H (see Engine::tickRepeat).
// Checks the strike rate at both speeds, the 47 ms keying pulse, how far the line closes between strikes,
// the tab going off without a click, that the tab off leaves the organ exactly as it was, that only
// the upper manual is cut, block-size independence and NaN/Inf.
// With a directory, also writes short demo WAVs.
// "info:" lines are measurements; "ok:"/"FAIL:" lines are checks.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define _ALLOW_KEYWORD_MACROS 1
#include <complex>   // before the define: the standard library does not stand it
#define private public
#include "dsp/LowreyEngine.h"
#undef private

using namespace lowrey;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); } else std::printf ("ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } while (0)

static constexpr double SR = 48000.0;
static constexpr double kSlowHz = 4.5, kFastHz = 7.5;   // two settings of the speed fader (GAK range 4.3 .. 10.6)

// The repeat's gain on the upper collectors, sample by sample, and the organ's output.
struct Run { std::vector<float> out, gain; };

static Run play (Settings s, int key, double holdSec, double totalSec, int block = 64)
{
    Engine e; e.prepare (SR); e.setSettings (s);
    Run r;
    const int total = (int) (totalSec * SR), stop = (int) (holdSec * SR);
    r.out.assign ((size_t) total, 0.0f);
    r.gain.assign ((size_t) total, 1.0f);
    e.noteOn (Engine::kUpper, key);
    for (int n = 0; n < total;)
    {
        if (n == stop) e.noteOff (Engine::kUpper, key);
        int len = std::min (block, total - n);
        if (n < stop) len = std::min (len, stop - n);
        e.render (r.out.data() + n, len);
        r.gain[(size_t) n] = e.repeatGain[Engine::repeatGroupOfKey (key)];   // (block 1 gives every sample)
        n += len;
    }
    return r;
}

static bool finite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}

static void writeWav (const std::string& path, const std::vector<float>& x)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr) return;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + (uint32_t) x.size() * 2); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (1); u32 ((uint32_t) SR); u32 ((uint32_t) SR * 2); u16 (2); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 ((uint32_t) x.size() * 2);
    for (float v : x) { const int16_t s = (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f); std::fwrite (&s, 2, 1, f); }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    Settings rep; rep.repeatOn = true; rep.repeatPeriod = 1.0 / kSlowHz; rep.voice[kVoiceSwellBase + 5] = 1.0f;   // Flute 8'

    // ---- the strikes: rate, the first one at once, how deep the keying falls between them
    for (int fast = 0; fast < 2; ++fast)
    {
        Settings s = rep; s.repeatPeriod = 1.0 / (fast ? kFastHz : kSlowHz);
        const Run r = play (s, 31, 2.0, 2.0, 1);   // G3: on the beat
        const double want = fast ? kFastHz : kSlowHz;
        std::vector<double> opens;
        for (size_t i = 1; i < r.gain.size(); ++i)
            if (r.gain[i - 1] < 0.5f && r.gain[i] >= 0.5f) opens.push_back ((double) i / SR);
        const double rate = opens.size() > 2 ? (double) (opens.size() - 1) / (opens.back() - opens.front()) : 0.0;
        std::printf ("info: %s: line opens %zu times in 2 s, %.3f per second\n", fast ? "Fast" : "Slow", opens.size(), rate);
        CHECK (std::fabs (rate - want) < 0.01, "%s repeat rate %.3f Hz (want %.1f)", fast ? "Fast" : "Slow", rate, want);
        float first = 0.0f;
        for (size_t i = 0; i < (size_t) (0.047 * SR); ++i) first = std::max (first, r.gain[i]);
        CHECK (first > 0.98f && std::fabs (opens.front() - 1.0 / want) < 0.006, "first strike as the tab goes on (%.3f in the first 47 ms), the next one period later", first);
        // within one period: peak, time open (above -6 dB), level just before the next pulse
        const size_t per = (size_t) (SR / want), a = (size_t) (opens[3] * SR) - 10;
        float peak = 0.0f, lowest = 1.0f; int open = 0;
        for (size_t i = a; i < a + per; ++i) { peak = std::max (peak, r.gain[i]); lowest = std::min (lowest, r.gain[i]); open += r.gain[i] >= 0.5f; }
        const double low = 20.0 * std::log10 (std::max (1.0e-9f, lowest));
        std::printf ("info: %s: peak %.3f, open (above -6 dB) %.1f ms, %.1f dB just before the next pulse\n",
                     fast ? "Fast" : "Slow", peak, open * 1000.0 / SR, low);
        CHECK (peak > 0.98f && peak <= 1.0001f, "%s: a strike reaches the level of the bypass (%.3f)", fast ? "Fast" : "Slow", peak);
        CHECK (low < (fast ? -12.0 : -25.0), "%s: the line closes between strikes (%.1f dB)", fast ? "Fast" : "Slow", low);
        CHECK (finite (r.out), "no NaN/Inf");
    }

    // ---- the keying pulse is 47 ms at both speeds (the pulse shaper, not the multivibrator)
    {
        Engine e; e.prepare (SR); e.setSettings (rep);
        std::vector<float> buf (1);
        // count the samples Pulse #1 is on in the first period
        int lit = 0;
        for (int n = 0; n < (int) (0.19 * SR); ++n) { lit += e.settings.repeatOn && e.repeatTime < Engine::kRepeatPulse; e.render (buf.data(), 1); }
        CHECK (std::abs (lit - (int) (0.047 * SR)) <= 2, "Pulse #1 on for %.2f ms per strike", lit * 1000.0 / SR);
    }

    // ---- the two groups of note names: on the beat and off it (half a period later)
    {
        const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int want[12] = { 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0 };   // F-G and B-C# on, G#-A# and D-E off
        bool ok = true;
        for (int k = 0; k < kNumKeys; ++k) ok = ok && Engine::repeatGroupOfKey (k) == want[k % 12];
        CHECK (ok, "groups: on the beat F F# G B C C#, off the beat G# A A# D D# E, in every octave");
        (void) names;
        Settings s = rep; s.repeatPeriod = 1.0 / kFastHz;
        const Run on = play (s, 5, 1.0, 1.0, 1);    // F2
        const Run off = play (s, 2, 1.0, 1.0, 1);   // D2
        auto firstOpen = [] (const Run& r, double from)
        {
            for (size_t i = (size_t) (from * SR) + 1; i < r.gain.size(); ++i)
                if (r.gain[i - 1] < 0.5f && r.gain[i] >= 0.5f) return (double) i / SR;
            return -1.0;
        };
        const double p = 1.0 / kFastHz, tOn = firstOpen (on, 0.3), tOff = firstOpen (off, 0.3);
        double lag = std::fmod (tOff - tOn + p, p);
        std::printf ("info: off-beat group opens %.1f ms after the on-beat one (period %.1f ms)\n", lag * 1000.0, p * 1000.0);
        CHECK (std::fabs (lag - 0.5 * p) < 0.001, "the off-beat group strikes half a period after the on-beat group");
    }

    // ---- tempo sync: the DAW's position sets where the clock is in its period
    {
        Engine e; e.prepare (SR); Settings s = rep; s.repeatPeriod = 0.25; e.setSettings (s);   // 120 BPM, 1/16
        std::vector<float> buf (64);
        e.render (buf.data(), 64);
        e.syncRepeat (0.5);   // half way: Pulse #2 starts now
        const bool ok1 = std::fabs (e.repeatTime - 0.125) < 1.0e-9;
        e.render (buf.data(), 64);
        e.syncRepeat (1.5);   // out of range: ignored
        Settings off = s; off.repeatOn = false; e.setSettings (off);
        const double before = e.repeatTime;
        e.syncRepeat (0.0);   // tab off: ignored
        CHECK (ok1 && e.repeatTime == before, "tempo sync places the clock (and ignores bad phases / tab off)");
        Settings tiny = rep; tiny.repeatPeriod = 1.0e-6; e.setSettings (tiny);
        bool fin = true;
        for (int i = 0; i < 100; ++i) { e.render (buf.data(), 64); for (float v : buf) fin = fin && std::isfinite (v); }
        CHECK (fin, "absurd period from a host (1 us) is clamped, output finite");
    }

    // ---- the plain repeat (2026-12-23): every note together, from the key on, once per strikePeriod
    {
        Settings s = rep; s.repeatTogether = true; s.strikePeriod = 1.0 / kFastHz;
        auto opensOf = [] (Engine& e, std::vector<float>& g, int group, int n, int syncEvery = 0, double beat = 0.125)
        {
            float x = 0.0f; std::vector<double> at;
            for (int i = 0; i < n; ++i)
            {
                if (syncEvery > 0 && i % syncEvery == 0) e.syncRepeat (std::fmod (i / SR / beat, 1.0));
                e.render (&x, 1);
                g.push_back (e.repeatGain[group]);
                if (g.size() > 1 && g[g.size() - 2] < 0.5f && g.back() >= 0.5f) at.push_back ((double) i / SR);
            }
            return at;
        };
        Engine e; e.prepare (SR); e.setSettings (s);
        std::vector<float> g;
        (void) opensOf (e, g, 0, (int) (0.1 * SR));   // 100 ms in, the line has fallen: a key starts the clock again
        e.noteOn (Engine::kUpper, 31);
        const auto at = opensOf (e, g, 0, (int) SR);
        bool even = at.size() >= 7 && at[0] < 0.005;
        for (size_t i = 1; i < at.size(); ++i) even = even && std::fabs (at[i] - at[i - 1] - 1.0 / kFastHz) < 0.002;
        CHECK (even, "plain: a key strikes at once and %zu strikes follow in 1 s, one period apart", at.size());
        CHECK (e.repeatGain[0] == e.repeatGain[1], "plain: both groups of notes strike together");

        // with the DAW's clock: on the beat, and a key off the beat is heard at once without moving it
        Settings d = s; d.strikePeriod = 0.125; d.strikeSynced = true;
        Engine y; y.prepare (SR); y.setSettings (d);
        std::vector<float> h;
        const auto beats = opensOf (y, h, 1, (int) SR, 480);
        bool on = beats.size() >= 7;
        for (double b : beats) on = on && std::fmod (b + 0.01, 0.125) < 0.02;
        CHECK (on, "plain, tempo sync: %zu strikes in 1 s of 1/16 at 120 BPM, all on the beat", beats.size());
        (void) opensOf (y, h, 1, (int) (0.1 * SR), 480);
        const double clock = y.repeatTime;
        y.noteOn (Engine::kUpper, 31);
        CHECK (y.repeatTime == clock && ! opensOf (y, h, 1, (int) (0.01 * SR)).empty(), "plain, tempo sync: a key off the beat sounds at once, the clock stays");
    }

    // ---- with the Percussion on
    {
        Settings s = rep; s.percussion = 1; s.repeatPeriod = 0.25; s.strikePeriod = 0.125;
        auto strikes = [] (Settings st, bool& gated)
        {
            Engine e; e.prepare (SR); e.setSettings (st); e.noteOn (Engine::kUpper, 31);
            float x = 0.0f, last = 0.0f; int n = 0; gated = false;
            for (int i = 0; i < (int) SR; ++i)
            {
                e.render (&x, 1);
                const float v = e.perc.volt;
                if (v > last + 1.0e-4f && e.perc.pulseLeft == e.perc.pulseLen - 1) ++n;
                last = v;
                gated = gated || e.repeatGain[0] < 0.5f;
            }
            return n;
        };
        bool gated = false;
        const int m = strikes (s, gated);
        CHECK (gated && m == 8, "Marimba with the Percussion: both groups' pulses strike it (%d in 1 s of 8)", m);
        s.repeatTogether = true;
        const int p = strikes (s, gated);
        CHECK (! gated && p == 8, "plain with the Percussion: its own strikes (%d in 1 s of 8), the keys on the steady supply", p);
    }

    // ---- block size does not matter
    {
        const Run a = play (rep, 28, 1.0, 1.2, 1);
        const Run b = play (rep, 28, 1.0, 1.2, 512);
        double diff = 0.0;
        for (size_t i = 0; i < a.out.size(); ++i) diff = std::max (diff, (double) std::fabs (a.out[i] - b.out[i]));
        CHECK (diff < 1.0e-5, "block size 1 vs 512: max difference %.2e", diff);
    }

    // ---- turning the tab off: back to the bypass without a click, then exactly the organ without repeat
    {
        Engine e; e.prepare (SR); e.setSettings (rep);
        std::vector<float> buf (1);
        e.noteOn (Engine::kUpper, 36);
        for (int n = 0; n < (int) (0.53 * SR); ++n) e.render (buf.data(), 1);
        Settings off = rep; off.repeatOn = false; e.setSettings (off);
        float maxStep = 0.0f, prev = e.repeatGain[0];
        for (int n = 0; n < (int) (0.2 * SR); ++n) { e.render (buf.data(), 1); maxStep = std::max (maxStep, std::fabs (e.repeatGain[0] - prev)); prev = e.repeatGain[0]; }
        CHECK (maxStep < 0.01f, "tab off: the gain glides back (largest step %.4f a sample)", maxStep);
        CHECK (e.repeatMix == 0.0f && e.repeatGain[0] == 1.0f && e.repeatGain[1] == 1.0f, "tab off: keyswitches back on the steady supply, gain exactly 1");
    }

    // ---- with the tab off nothing changes (any speed)
    {
        Settings s; s.voice[kVoiceSwellBase + 5] = 1.0f; s.voice[kVoiceSwellBase + 12] = 1.0f;
        Settings sFast = s; sFast.repeatPeriod = 1.0 / kFastHz;
        const Run a = play (s, 31, 0.5, 0.8, 256);
        const Run b = play (sFast, 31, 0.5, 0.8, 256);
        CHECK (a.out == b.out, "tab off (any speed): output identical");
    }

    // ---- the repeat cuts only the upper manual: the Great and the pedal go on untouched
    {
        Settings s; s.voice[kVoiceGreatBase + 1] = 1.0f; s.pedBourdon = true;   // Melodia 8', Bourdon
        Settings sr = s; sr.repeatOn = true;
        auto render = [] (const Settings& st)
        {
            Engine e; e.prepare (SR); e.setSettings (st);
            e.noteOn (Engine::kLower, 20); e.noteOn (Engine::kPedal, 5);
            std::vector<float> out ((size_t) SR / 2);
            e.render (out.data(), (int) out.size());
            return out;
        };
        const auto a = render (s), b = render (sr);
        double diff = 0.0;
        for (size_t i = 0; i < a.size(); ++i) diff = std::max (diff, (double) std::fabs (a[i] - b[i]));
        CHECK (diff < 1.0e-7, "Great and pedal untouched by the repeat (max difference %.2e)", diff);
    }

    if (argc > 1)
    {
        const std::string dir = argv[1];
        auto demo = [&] (const char* name, Settings s, std::vector<std::vector<int>> chords, double each)
        {
            Engine e; e.prepare (SR); e.setSettings (s);
            std::vector<float> out ((size_t) ((each * (double) chords.size() + 1.0) * SR));
            size_t pos = 0;
            for (auto& c : chords)
            {
                for (int k : c) e.noteOn (Engine::kUpper, k);
                const size_t n = (size_t) (each * SR);
                e.render (out.data() + pos, (int) n); pos += n;
                for (int k : c) e.noteOff (Engine::kUpper, k);
            }
            e.render (out.data() + pos, (int) (out.size() - pos));
            writeWav (dir + "/" + name, out);
        };
        const std::vector<std::vector<int>> melody { { 31 }, { 33 }, { 35 }, { 36 }, { 38 }, { 36 }, { 35 }, { 31, 35, 38 } };
        Settings slow = rep; slow.repeatPeriod = 1.0 / kSlowHz;
        Settings fast = rep; fast.repeatPeriod = 1.0 / kFastHz;
        Settings flutes = fast; flutes.voice[kVoiceSwellBase + 12] = 1.0f; flutes.vibOn = true;   // + Flute 4', vibrato
        Settings plain = rep; plain.repeatOn = false;
        demo ("1_flute8_sem_repeat.wav", plain, melody, 0.6);
        demo ("2_flute8_repeat_slow.wav", slow, melody, 0.6);
        demo ("3_flute8_repeat_fast.wav", fast, melody, 0.6);
        demo ("4_flute8_4_vibrato_repeat_fast.wav", flutes, melody, 0.6);
        // held chords, as in "Baba O'Riley": F and C on the beat, D and E off it
        Settings baba = rep; baba.voice[kVoiceSwellBase + 12] = 1.0f;   // Flute 8' + 4', Slow
        demo ("5_acordes_segurados_slow.wav", baba, { { 17, 24, 29 }, { 17, 24, 26, 29 }, { 17, 24, 28, 29 }, { 15, 22, 27, 31 } }, 2.0);
    }

    std::printf ("%s (%d failure%s)\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
