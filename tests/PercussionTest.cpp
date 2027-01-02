// Percussion tests of the Lowrey engine (no framework needed):
//   g++ -O2 -std=c++17 -ISource tests/PercussionTest.cpp -o percussion_test && ./percussion_test
// The Percussion is the Lowrey GAK25H's (service manual Dwg. 5, see dsp/Percussion.h). Checks how long Short
// and Long last, a new key striking again, the bass that stays, Flute / Reed, the repeat and its tempo
// sync, that the tab off leaves the organ exactly as it was, block-size independence and NaN/Inf.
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
static constexpr int kFlute8 = kVoiceSwellBase + 5;

struct Key { double at; int key; bool down; int division; };
struct Run { std::vector<float> out, level; };

static Run play (const Settings& s, const std::vector<Key>& keys, double seconds, int block = 64)
{
    Engine e; e.prepare (SR); e.setSettings (s);
    Run r;
    const int total = (int) (seconds * SR);
    r.out.assign ((size_t) total, 0.0f);
    r.level.assign ((size_t) total, 0.0f);
    size_t next = 0;
    for (int n = 0; n < total;)
    {
        while (next < keys.size() && (int) (keys[next].at * SR) <= n)
        {
            const Key& k = keys[next++];
            if (k.down) e.noteOn (k.division, k.key); else e.noteOff (k.division, k.key);
        }
        int len = std::min (block, total - n);
        if (next < keys.size()) len = std::min (len, (int) (keys[next].at * SR) - n);
        e.render (r.out.data() + n, len);
        r.level[(size_t) n] = e.perc.level();   // (block 1 gives every sample)
        n += len;
    }
    return r;
}

static std::vector<Key> hold (int key) { return { { 0.0, key, true, Engine::kUpper } }; }

static double rms (const std::vector<float>& x, double from, double to)
{
    double e = 0.0;
    const size_t a = (size_t) (from * SR), b = std::min (x.size(), (size_t) (to * SR));
    for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i];
    return std::sqrt (e / (double) std::max<size_t> (1, b - a));
}
static double dB (double a, double b) { return 20.0 * std::log10 (std::max (a, 1.0e-12) / std::max (b, 1.0e-12)); }

static std::vector<double> strikes (const std::vector<float>& level)
{
    std::vector<double> at;
    for (size_t i = 1; i < level.size(); ++i)
        if (level[i] > 0.9f && level[i - 1] <= 0.9f) at.push_back ((double) i / SR);
    return at;
}

int main()
{
    Settings organ; organ.voice[kFlute8] = 1.0f;
    Settings shortP = organ; shortP.percussion = 1;
    Settings longP = organ;  longP.percussion = 2;

    // ---- the strike: at once, and as long as the capacitors make it
    for (int l = 0; l < 2; ++l)
    {
        const Run r = play (l ? longP : shortP, hold (36), 4.0, 1);
        size_t up = 0, last = 0;
        while (up < r.level.size() && r.level[up] < 0.9f) ++up;
        for (size_t i = 0; i < r.level.size(); ++i) if (r.level[i] > 0.0f) last = i;
        const double len = (double) last / SR, want = l ? 2.75 : 0.70;
        std::printf ("info: %s: open after %.2f ms, silent after %.2f s\n", l ? "Long" : "Short", up * 1000.0 / SR, len);
        CHECK (up < (size_t) (0.005 * SR), "%s: the strike opens at once", l ? "Long" : "Short");
        CHECK (std::fabs (len - want) < 0.03 * want, "%s lasts %.2f s (want %.2f)", l ? "Long" : "Short", len, want);
        CHECK (strikes (r.level).size() == 1, "%s: one strike for one key, repeat off", l ? "Long" : "Short");
    }

    // ---- high notes die away, low ones keep their bass
    {
        const Run hi = play (shortP, hold (48), 2.0), hi0 = play (organ, hold (48), 2.0);
        const Run lo = play (shortP, hold (0), 2.0), lo0 = play (organ, hold (0), 2.0);
        const double h = dB (rms (hi.out, 1.5, 2.0), rms (hi0.out, 1.5, 2.0)), l = dB (rms (lo.out, 1.5, 2.0), rms (lo0.out, 1.5, 2.0));
        const double p = dB (rms (hi.out, 0.02, 0.04), rms (hi0.out, 0.02, 0.04));
        std::printf ("info: against the plain organ: C6 %+.1f dB at the strike, %+.1f dB after it; C2 %+.1f dB after it\n", p, h, l);
        CHECK (h < -20.0, "a high note dies away (%.1f dB)", h);
        CHECK (std::fabs (l) < 6.0, "a low note keeps its bass (%.1f dB)", l);
        CHECK (p > 0.0 && p < 8.0, "the strike is a little louder than the plain organ (%.1f dB)", p);
    }

    // ---- a new key strikes again, with the first still held; a lower one only when coupled
    {
        auto keys = hold (36);
        keys.push_back ({ 1.0, 40, true, Engine::kUpper });
        CHECK (strikes (play (shortP, keys, 1.5, 1).level).size() == 2, "a second key strikes again while the first is held");
        keys[1].division = Engine::kLower;
        CHECK (strikes (play (shortP, keys, 1.5, 1).level).size() == 1, "a lower key does not strike by itself");
        Settings c = shortP; c.s2gOn = true;
        CHECK (strikes (play (c, keys, 1.5, 1).level).size() == 2, "a lower key strikes when it is coupled to the Swell");
    }

    // ---- the reeds and strings are struck as the flutes are
    {
        Settings str = organ; str.voice[kFlute8] = 0.0f; str.voice[kVoiceSwellBase + 6] = 1.0f;
        Settings strP = str; strP.percussion = 1;
        const double d = dB (rms (play (strP, hold (48), 2.0).out, 1.5, 2.0), rms (play (str, hold (48), 2.0).out, 1.5, 2.0));
        CHECK (d < -15.0, "a string dies away too (%.1f dB)", d);
    }

    // ---- the repeat: its rate, from the key on, and with the DAW's clock
    {
        Settings s = shortP; s.repeatOn = s.repeatTogether = true; s.strikePeriod = 1.0 / 7.0;
        const std::vector<Key> keys { { 0.05, 36, true, Engine::kUpper } };
        const auto at = strikes (play (s, keys, 2.05, 1).level);
        bool even = at.size() > 10;
        for (size_t i = 2; i < at.size(); ++i) even = even && std::fabs (at[i] - at[i - 1] - 1.0 / 7.0) < 0.001;
        CHECK (even && std::fabs (at[1] - 0.05) < 0.005, "repeat: %zu strikes in 2 s, one period apart, the first with the key", at.size());

        // 120 BPM, 1/16; the DAW's position each block, a little early or late as hosts give it
        s.strikePeriod = 0.125; s.strikeSynced = true;
        Engine e; e.prepare (SR); e.setSettings (s);
        std::vector<float> level;
        float x = 0.0f;
        e.noteOn (Engine::kUpper, 36);
        for (int n = 0; n < (int) (2.0 * SR); ++n)
        {
            if (n % 480 == 0) e.syncPercussion (std::fmod (n / SR / 0.125 + ((n / 480) % 3 - 1) * 0.01 + 1.0, 1.0));
            e.render (&x, 1);
            level.push_back (e.perc.level());
        }
        const auto beats = strikes (level);
        bool onBeat = true;
        for (size_t i = 1; i < beats.size(); ++i) onBeat = onBeat && std::fabs (beats[i] / 0.125 - std::round (beats[i] / 0.125)) < 0.05;
        CHECK (onBeat && beats.size() >= 15 && beats.size() <= 17, "tempo sync: %zu strikes in 2 s of 1/16 at 120 BPM, all on the beat", beats.size());
    }

    // ---- off: exactly the organ as it was, also after it has been on; no click going off
    {
        Settings other = organ; other.repeatTogether = true; other.strikePeriod = 0.1;
        CHECK (play (other, hold (31), 0.5).out == play (organ, hold (31), 0.5).out, "tab off: output identical, whatever the repeat's settings say");
        Engine e; e.prepare (SR); e.setSettings (longP);
        std::vector<float> buf ((size_t) (0.5 * SR));
        e.noteOn (Engine::kUpper, 36);
        e.render (buf.data(), (int) buf.size());
        e.setSettings (organ);
        e.render (buf.data(), (int) buf.size());
        CHECK (! e.perc.active(), "tab off: the channel is back on its straight way");
        float step = 0.0f, plain = 0.0f;
        const Run o = play (organ, hold (36), 1.0);
        for (size_t i = 1; i < buf.size(); ++i) step = std::max (step, std::fabs (buf[i] - buf[i - 1]));
        for (size_t i = (size_t) (0.5 * SR); i < o.out.size(); ++i) plain = std::max (plain, std::fabs (o.out[i] - o.out[i - 1]));
        CHECK (step < 1.5f * plain, "tab off: no click (largest step %.4f, the note's own %.4f)", step, plain);
    }

    // ---- block size, odd periods, other sample rates
    {
        Settings s = longP; s.repeatOn = s.repeatTogether = true; s.strikePeriod = 0.17;
        const Run a = play (s, hold (28), 1.0, 1), b = play (s, hold (28), 1.0, 512);
        double diff = 0.0;
        for (size_t i = 0; i < a.out.size(); ++i) diff = std::max (diff, (double) std::fabs (a.out[i] - b.out[i]));
        CHECK (diff < 1.0e-5, "block size 1 vs 512: max difference %.2e", diff);
        bool fin = true;
        for (double sr : { 8000.0, 44100.0, 192000.0 })
        {
            Engine e; e.prepare (sr);
            Settings t = s; t.strikePeriod = 1.0e-9; e.setSettings (t);
            e.noteOn (Engine::kUpper, 60);
            std::vector<float> buf (4096);
            for (int i = 0; i < 8; ++i) { e.render (buf.data(), (int) buf.size()); for (float v : buf) fin = fin && std::isfinite (v) && std::fabs (v) < 4.0f; }
        }
        CHECK (fin, "absurd period, 8 / 44.1 / 192 kHz: output finite");
    }

    // ---- the Chiff (Lowrey H25R, see dsp/Chiff.h; 2026-12-30)
    for (int g = 0; g < kNumGenerators; ++g)
    {
        Settings alone; alone.chiff = true; alone.generator = g;
        double lo = 1.0e9, hi = 0.0, longest = 0.0;
        for (int k = Chiff::kFirstKey; k < kNumKeys; k += 3)
        {
            const auto y = play (alone, { { 0.05, k, true, Engine::kUpper } }, 0.4).out;
            const double puff = rms (y, 0.05, 0.10);
            lo = std::min (lo, puff); hi = std::max (hi, puff);
            longest = std::max (longest, rms (y, 0.15, 0.20) / puff);
        }
        std::printf ("info: Chiff, generator %d: the keys' puffs are within %.1f dB, 0.1 s later %.1f dB\n", g, dB (hi, lo), dB (longest, 1.0));
        CHECK (lo > 1.0e-4 && longest < 0.03, "Chiff, generator %d: every key from the second F puffs, and it is over in a tenth of a second", g);
        CHECK (rms (play (alone, { { 0.05, Chiff::kFirstKey - 1, true, Engine::kUpper }, { 0.05, 40, true, Engine::kLower } }, 0.4).out, 0.0, 0.4) == 0.0,
               "Chiff, generator %d: none below the second F nor on the lower manual", g);
        Settings rep = alone; rep.repeatOn = true; rep.repeatPeriod = 0.25;
        const auto r = play (rep, { { 0.05, 41, true, Engine::kUpper } }, 1.3).out;   // F: Pulse #1
        CHECK (rms (r, 1.0, 1.05) > 0.3 * rms (r, 0.5, 0.55) && rms (r, 0.5, 0.55) > 1.0e-4 && rms (r, 0.70, 0.74) < 0.2 * rms (r, 0.5, 0.55),
               "Chiff, generator %d: it comes back at every strike of the Repeat (%.5f, %.5f, between them %.5f)", g, rms (r, 0.5, 0.55), rms (r, 1.0, 1.05), rms (r, 0.70, 0.74));
    }
    {
        Settings with = organ; with.chiff = true;
        const auto keys = std::vector<Key> { { 0.0, 36, true, Engine::kUpper }, { 0.3, 43, true, Engine::kUpper }, { 0.6, 36, false, Engine::kUpper } };
        const auto a = play (with, keys, 1.0, 64).out, b = play (with, keys, 1.0, 1).out, none = play (organ, keys, 1.0).out;
        float d = 0.0f; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::fabs (a[i] - b[i]));
        CHECK (d < 1.0e-5f, "Chiff: the same whatever the block size (max diff %.1e)", (double) d);
        CHECK (rms (a, 0.0, 0.05) > 1.02 * rms (none, 0.0, 0.05), "Chiff: heard over the flute at the start of the note");
        // switched on under a held key: nothing until the next key
        Engine e; e.prepare (SR); e.setSettings (organ); Engine f; f.prepare (SR); f.setSettings (organ);
        std::vector<float> x (4800), y (4800);
        e.noteOn (Engine::kUpper, 36); f.noteOn (Engine::kUpper, 36);
        e.render (x.data(), 4800); f.render (y.data(), 4800); e.setSettings (with);
        float moved = 0.0f;
        for (int n = 0; n < 4; ++n) { e.render (x.data(), 4800); f.render (y.data(), 4800); for (int i = 0; i < 4800; ++i) moved = std::max (moved, std::fabs (x[(size_t) i] - y[(size_t) i])); }
        CHECK (moved == 0.0f, "Chiff: switched on under a held key it is silent until the next one");
    }

    std::printf (failures == 0 ? "\nAll percussion checks passed.\n" : "\n%d percussion check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}
