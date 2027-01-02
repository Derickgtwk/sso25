// Glide and vibrato-line tests of the Lowrey engine (no framework needed):
//   g++ -O2 -std=c++17 -ISource tests/GlideTest.cpp -o glide_test && ./glide_test
// Measures the glide (Dwg. 6: the switch pulls the BLUE vibrato line towards B+) against the RC
// time constants worked out from the drawing, reads the pitch the masters really run at, and
// checks for pitch steps, NaN/Inf, sample-rate and block-size dependence, and states that never
// come back to rest when the host does not flush denormals (the web build).
// "info:" lines are measurements; "ok:"/"FAIL:" lines are checks.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#if defined(__SSE__) || defined(_M_X64)
 #include <xmmintrin.h>
 #define SSO_HAVE_MXCSR 1
#endif

// The tests read the engine's vibrato/glide state and the masters' phase increments. Every standard
// header the engine uses is included above, before the keyword is redefined (MSVC checks for it).
#define _ALLOW_KEYWORD_MACROS 1
#include <complex>   // before the define: the standard library does not stand it
#define private public
#include "dsp/LowreyEngine.h"
#undef private

using namespace lowrey;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); } else std::printf ("ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } while (0)

static void setFtz (bool on)
{
#if SSO_HAVE_MXCSR
    const unsigned bits = 0x8040; // FTZ | DAZ
    _mm_setcsr (on ? (_mm_getcsr() | bits) : (_mm_getcsr() & ~bits));
#else
    (void) on;
#endif
}

// The pitch the masters really run at, in cents from their tuning (read from the C master's
// phase increment unless told otherwise: the vibrato moves all twelve together, the glide each by its own depth).
static double pitchCents (const Engine& e, int fam = 0)
{
    const double nominal = e.gen.masterHz (fam) / e.sr;
    return e.gen.incNow[fam] > 0.0 ? 1200.0 * std::log2 (e.gen.incNow[fam] / nominal) : 0.0;
}

static Settings base() { Settings s; s.voice[kVoiceSwellBase + 5] = 1.0f; return s; }

struct Trace { std::vector<double> cents; std::vector<double> glide; std::vector<float> osc; };

// Run 'dur' seconds one sample at a time; the glide switch goes down at t = on and up at t = off.
static Trace glideTrace (double sr, const Settings& s, double on, double off, double dur)
{
    Engine e; e.prepare (sr); e.setSettings (s);
    std::vector<float> out (1);
    e.noteOn (Engine::kUpper, 30);
    Trace t;
    const int total = (int) (dur * sr);
    t.cents.resize ((size_t) total); t.glide.resize ((size_t) total); t.osc.resize ((size_t) total);
    for (int n = 0; n < total; ++n)
    {
        if (n == (int) std::lround (on * sr))  e.setGlideSwitch (true);
        if (n == (int) std::lround (off * sr)) e.setGlideSwitch (false);
        e.render (out.data(), 1);
        t.cents[(size_t) n] = pitchCents (e);
        t.osc[(size_t) n] = e.vibOscAmp();
        t.glide[(size_t) n] = -e.glideCents(); // the glide alone, without the vibrato riding on it
    }
    return t;
}

static double at (const std::vector<double>& x, double sr, double t) { return x[std::min (x.size() - 1, (size_t) std::lround (t * sr))]; }

// two one-pole lags in a row (taus a, b), the step response at time t
static double twoPoles (double a, double b, double t)
{
    return 1.0 - (a * std::exp (-t / a) - b * std::exp (-t / b)) / (a - b);
}

// largest pitch change in one 48 kHz sample period
static double maxStep (const std::vector<double>& x, double sr)
{
    const int hop = std::max (1, (int) std::lround (sr / 48000.0));
    double m = 0.0;
    for (size_t n = (size_t) hop; n < x.size(); ++n) m = std::max (m, std::fabs (x[n] - x[n - (size_t) hop]));
    return m;
}

// worst distance of the traced pitch from the model, in cents, over [t0, t1]
template <typename F>
static double worst (const std::vector<double>& x, double sr, double t0, double t1, F model)
{
    double m = 0.0;
    for (double t = t0; t < t1; t += 0.001) m = std::max (m, std::fabs (at (x, sr, t) - model (t)));
    return m;
}

int main()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0, 192000.0 };

    // ---------------------------------------------------------------- timing against Dwg. 6
    // line drop (10K || 23.5K) x C, return 23.5K x C, C = 0.5 uF (+ 10 MFD with the vibrato on);
    // the pitch follows the line through the 12 ms soft start (owner, 2026-12-04)
    std::printf ("== glide timing (CONT, Normal position)\n");
    for (double sr : rates)
    {
        Settings s = base();
        const Trace off = glideTrace (sr, s, 0.1, 0.4, 0.7);
        const double tl = 0.0035, tu = 0.012, ts = Engine::kGlideSoftTau;
        const double errDown = worst (off.cents, sr, 0.1, 0.4, [&] (double t) { return -Engine::glideDepth (false, 0) * twoPoles (tl, ts, t - 0.1); });
        const double errUp = worst (off.cents, sr, 0.42, 0.7, [&] (double t)
        {
            // the line left the switch fully down (to within a few 1e-9) after 0.3 s
            const double u = t - 0.4;
            return -Engine::glideDepth (false, 0) * (1.0 - twoPoles (tu, ts, u));
        });
        s.vibOn = true; s.vibHeavy = false;
        Settings sv = s; sv.vibOn = true;
        const Trace on = glideTrace (sr, sv, 0.6, 1.6, 3.0);
        // with the vibrato on, the vibrato rides on the glide (it fades out as the glide starts and back
        // in after it), so the glide is read apart
        const double errDownV = worst (on.glide, sr, 0.6, 1.6, [&] (double t) { return -Engine::glideDepth (false, 0) * twoPoles (0.074, ts, t - 0.6); });
        const double errUpV = worst (on.glide, sr, 1.6, 3.0, [&] (double t) { return -Engine::glideDepth (false, 0) * (1.0 - twoPoles (0.25, ts, t - 1.6)); });
        std::printf ("info: %6.0f Hz: vibrato off: down %.1f cents after 10 ms, %.2f after 50 ms; back to %.2f 30 ms after release; "
                     "vibrato on: %.1f cents after 74 ms, %.1f 0.25 s after release\n",
                     sr, at (off.cents, sr, 0.11), at (off.cents, sr, 0.15), at (off.cents, sr, 0.43),
                     at (on.glide, sr, 0.674), at (on.glide, sr, 1.85));
        CHECK (errDown < 0.5 && errUp < 0.5, "%.0f Hz, vibrato off: the pitch follows the line (3.5 ms down, 12 ms back) and the 12 ms soft start (worst %.3f / %.3f cents)", sr, errDown, errUp);
        CHECK (errDownV < 0.5 && errUpV < 0.5, "%.0f Hz, vibrato on: 74 ms down, 0.25 s back (worst %.3f / %.3f cents)", sr, errDownV, errUpV);
        {
            // the vibrato rides on the line: it fades as the line goes to B+ (74 ms), not at once
            double early = 0.0, late = 0.0;
            for (double u = 0.62; u < 0.66; u += 1.0 / sr) early = std::max (early, std::fabs (at (on.cents, sr, u) - at (on.glide, sr, u)));
            for (double u = 1.2; u < 1.6; u += 1.0 / sr) late = std::max (late, std::fabs (at (on.cents, sr, u) - at (on.glide, sr, u)));
            CHECK (early > 2.0 && late < 0.05, "%.0f Hz: the vibrato fades with the line (up to %.2f cents 20-60 ms in, %.4f after 0.6 s)", sr, early, late);
        }
        CHECK (std::fabs (at (off.cents, sr, 0.39) + Engine::glideDepth (false, 0)) < 0.01, "%.0f Hz: Glide Depth Half holds the C master 86 cents down (%.4f cents)", sr, at (off.cents, sr, 0.39));
        // Glide Depth Whole (Garth Hudson's mod): the same timing, further down
        Settings w = base(); w.glideWhole = true;
        const Trace whole = glideTrace (sr, w, 0.1, 0.4, 1.0);
        double shape = 0.0;
        for (double u = 0.1; u < 1.0; u += 0.001) shape = std::max (shape, std::fabs (at (whole.cents, sr, u) - Engine::glideDepth (true, 0) / Engine::glideDepth (false, 0) * at (off.cents, sr, u)));
        CHECK (std::fabs (at (whole.cents, sr, 0.39) + Engine::glideDepth (true, 0)) < 0.02 && shape < 0.05,
               "%.0f Hz: Glide Depth Whole holds the C master 186 cents down, same timing (%.4f cents, shape %.4f)", sr, at (whole.cents, sr, 0.39), shape);
    }

    // ---------------------------------------------------------------- a semitone / a whole tone, each master a little off it
    std::printf ("== glide depth per master\n");
    {
        const double c1[12] = { 15, 10, 10, 8.2, 8.2, 22, 22, 18, 18, 15, 15, 15 };            // nF, C to B
        const double c2[12] = { 2.2, 2.2, 1.8, 1.8, 1.8, 3.3, 3.3, 3.3, 2.7, 2.7, 2.7, 2.2 };
        const double added[12] = { 5.6, 2.7, 3.3, 2.2, 2.2, 8.2, 8.2, 5.6, 6.8, 4.7, 4.7, 5.6 };  // in parallel with C2 for the whole tone
        for (int depth = 0; depth < 2; ++depth)
        {
            Settings s = base(); s.glideWhole = depth == 1;
            Engine e; e.prepare (48000.0); e.setSettings (s);
            std::vector<float> out (24000);
            e.setGlideSwitch (true); e.render (out.data(), 24000);
            const double literal = depth == 1 ? 200.0 : 100.0;
            double drop[12], mean = 0.0;
            for (int fam = 0; fam < 12; ++fam) mean += (drop[fam] = -pitchCents (e, fam)) / 12.0;
            CHECK (std::fabs (mean - literal) < 0.01, "%s: the masters drop by %.0f cents on average (%.3f)", depth == 1 ? "Whole" : "Half", literal, mean);
            // the capacitors' own depth, moved to the literal one. Half: a spread that 10 % parts can give. Whole: the
            // one that the added capacitors give at their printed values
            const double part = depth == 1 ? 0.0 : 0.1, room = depth == 1 ? 0.2 : 3.0;
            auto cents = [&] (int fam, double e1, double e2) { return 600.0 * std::log2 (1.0 + 0.506 * (c2[fam] + depth * added[fam]) * e2 / (c1[fam] * e1)); };
            double own = 0.0, outside = 0.0, fifth = 0.0;
            for (int fam = 0; fam < 12; ++fam) own += cents (fam, 1.0, 1.0) / 12.0;
            for (int fam = 0; fam < 12; ++fam)
            {
                const double moved = drop[fam] - literal + own;
                outside = std::max ({ outside, cents (fam, 1.0 + part, 1.0 - part) - moved, moved - cents (fam, 1.0 - part, 1.0 + part) });
                fifth = std::max (fifth, std::fabs (drop[(fam + 7) % 12] - drop[fam]));
            }
            CHECK (outside < room, "%s: every master is where the capacitors can put it (%.2f cents outside)", depth == 1 ? "Whole" : "Half", outside);
            CHECK (fifth < 15.0, "%s: the Quint's fifth stays near its note while the glide is held (worst %.1f cents)", depth == 1 ? "Whole" : "Half", fifth);
            e.setGlideSwitch (false);
            for (int i = 0; i < 10; ++i) e.render (out.data(), 24000);
            bool tuned = true;
            for (int fam = 0; fam < 12; ++fam) tuned = tuned && pitchCents (e, fam) == 0.0;
            CHECK (tuned, "%s: after the glide all twelve masters are exactly back in tune", depth == 1 ? "Whole" : "Half");
        }
    }

    // ---------------------------------------------------------------- AUTO: through the 10 MFD glide capacitor
    std::printf ("== glide AUTO\n");
    for (double sr : rates)
    {
        Settings s = base(); s.glideAuto = true;
        const Trace t = glideTrace (sr, s, 0.1, 5.0, 3.0);
        // the drive fades with 0.345 s while the switch is held; the pitch follows it through the line
        // (12 ms back up) and the soft start (12 ms), which once settled only scale an exponential
        const double T = 0.345, lag = T / (T - 0.012) * T / (T - Engine::kGlideSoftTau);
        const double err = worst (t.cents, sr, 0.4, 2.9, [&] (double u) { return -Engine::glideDepth (false, 0) * lag * std::exp (-(u - 0.1) / T); });
        std::printf ("info: %6.0f Hz: AUTO held: %.1f cents after 0.1 s, %.1f after 0.5 s, %.2f after 1.5 s\n", sr,
                     at (t.cents, sr, 0.2), at (t.cents, sr, 0.6), at (t.cents, sr, 1.6));
        CHECK (err < 0.2, "%.0f Hz: AUTO fades with the 0.345 s of 10 MFD x 34.5K while held (worst %.3f cents from 0.4 s on)", sr, err);
    }

    // ---------------------------------------------------------------- Vibrato position: V67B stops, no pitch drop
    std::printf ("== glide in the Vibrato position\n");
    for (double sr : rates)
    {
        Settings s = base(); s.glideVibrato = true; s.vibOn = true; s.swellTrem = true;
        const Trace t = glideTrace (sr, s, 0.5, 1.0, 2.5);
        double minCents = 0.0;
        for (size_t n = (size_t) (0.5 * sr); n < t.cents.size(); ++n) minCents = std::min (minCents, t.cents[n]);
        const double osc26 = t.osc[(size_t) std::lround (0.526 * sr)];
        const double back = t.osc[(size_t) std::lround (1.35 * sr)];
        std::printf ("info: %6.0f Hz: oscillator %.3f 26 ms after the switch, %.3f 0.35 s after release; lowest pitch with the switch down %.1f cents\n",
                     sr, osc26, back, minCents);
        CHECK (std::fabs (osc26 - std::exp (-1.0)) < 0.01, "%.0f Hz: V67B stops with (3.9M || 820K) x .039 = 26 ms", sr);
        CHECK (std::fabs (back - (1.0 - std::exp (-1.0))) < 0.02, "%.0f Hz: V67B comes back gradually (0.35 s)", sr);
        CHECK (minCents > -21.0, "%.0f Hz: the Vibrato position does not pull the pitch down (only the vibrato swing)", sr);
        double early = 0.0, late = 0.0;
        for (size_t n = (size_t) (0.5 * sr); n < (size_t) (0.52 * sr); ++n) early = std::max (early, std::fabs (t.cents[n]));
        for (size_t n = (size_t) (0.75 * sr); n < (size_t) (1.0 * sr); ++n) late = std::max (late, std::fabs (t.cents[n]));
        CHECK (early > 1.0 && late < 0.01, "%.0f Hz: the vibrato dies with V67B (up to %.2f cents in the first 20 ms, %.4f after 0.25 s)", sr, early, late);
    }

    // ---------------------------------------------------------------- no steps, nothing out of range
    std::printf ("== steps, range, NaN/Inf (random switching of every vibrato/glide tab)\n");
    for (double sr : rates)
    {
        std::mt19937 rng (7 + (unsigned) sr);
        Engine e; e.prepare (sr);
        Settings s = base();
        e.setSettings (s);
        std::vector<float> out (1);
        double lo = 0.0, hi = 0.0;
        bool finite = true;
        std::vector<double> cents ((size_t) (20.0 * sr));
        for (size_t n = 0; n < cents.size(); ++n)
        {
            if (rng() % (unsigned) (0.05 * sr) == 0)
            {
                // the speed and depth tabs keep their values here: switching them is a real step of the
                // vibrato on the organ too (they switch resistors), measured apart below
                s.vibOn = rng() & 1; s.glideVibrato = rng() & 1; s.glideAuto = rng() & 1; s.swellTrem = rng() & 1;
                e.setSettings (s);
            }
            if (rng() % (unsigned) (0.08 * sr) == 0) e.setGlideSwitch ((rng() & 1) != 0);
            e.render (out.data(), 1);
            const double c = pitchCents (e);
            finite = finite && std::isfinite (c) && std::isfinite (out[0]);
            lo = std::min (lo, c); hi = std::max (hi, c);
            cents[n] = c;
        }
        const double step = maxStep (cents, sr);
        std::printf ("info: %6.0f Hz: 20 s of random switching: pitch %.1f .. %.1f cents, largest change in 1/48000 s %.3f cents\n", sr, lo, hi, step);
        CHECK (finite, "%.0f Hz: no NaN/Inf in the pitch or the output", sr);
        CHECK (lo >= -100.0 - 9.0 - 1e-6 && hi <= 9.0 + 1e-6, "%.0f Hz: the pitch stays within a semitone down and the vibrato swing", sr);
        CHECK (step < 0.25, "%.0f Hz: no pitch step (largest change per 1/48000 s %.3f cents; the steepest glide moves 0.17)", sr, step);
    }
    {
        // Light -> Heavy at the top of the swing: the depth steps (resistors switch on the organ too)
        Settings s = base(); s.vibOn = true;
        Engine e; e.prepare (48000.0); e.setSettings (s);
        std::vector<float> out (1);
        for (int n = 0; n < 48000; ++n) e.render (out.data(), 1);
        double before = pitchCents (e);
        s.vibHeavy = true; e.setSettings (s); e.render (out.data(), 1);
        std::printf ("info: Light -> Heavy while the vibrato runs: the pitch moves %.2f cents in one sample (the tabs switch R2 at once on the organ too)\n",
                     std::fabs (pitchCents (e) - before));
    }

    // ---------------------------------------------------------------- the same at any block size
    std::printf ("== block size\n");
    {
        auto run = [] (int block)
        {
            Settings s = base(); s.vibOn = true; s.swellTrem = true;
            Engine e; e.prepare (48000.0); e.setSettings (s);
            e.noteOn (Engine::kUpper, 30);
            std::vector<float> all, buf ((size_t) block);
            const int total = 48000 * 3;
            for (int pos = 0; pos < total; pos += block)
            {
                if (pos == 48000) e.setGlideSwitch (true);
                if (pos == 96000) e.setGlideSwitch (false);
                e.render (buf.data(), block);
                all.insert (all.end(), buf.begin(), buf.end());
            }
            return all;
        };
        const auto a = run (1), b = run (64), c = run (480);
        CHECK (a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0
               && std::memcmp (a.data(), c.data(), a.size() * sizeof (float)) == 0,
               "glide and vibrato render bit for bit the same in blocks of 1, 64 and 480 samples");
    }

    // ---------------------------------------------------------------- back to rest, with and without flush-to-zero
    // A state that dies away with x += (0 - x) * c stops for good: near 1e-35 with FTZ (the plugin),
    // at a denormal without it (the web build). A stuck vibAmt kept the pitch a hair off on every
    // sample, so std::pow ran on every sample once the vibrato had been used and turned off.
    std::printf ("== back to rest, with and without flush-to-zero\n");
    for (bool ftz : { false, true })
    {
        setFtz (ftz);
        struct Case { const char* name; bool vib, vibGlide, autoGlide; } cases[] = {
            { "vibrato on, then off", true, false, false },
            { "glide CONT, vibrato off", false, false, false },
            { "glide AUTO held", false, false, true },
            { "glide in the Vibrato position held", true, true, false },
        };
        for (const Case& c : cases)
        {
            Settings s = base(); s.vibOn = c.vib; s.glideVibrato = c.vibGlide; s.glideAuto = c.autoGlide; s.swellTrem = true;
            Engine e; e.prepare (48000.0); e.setSettings (s);
            std::vector<float> out (256);
            e.noteOn (Engine::kUpper, 30);
            for (int i = 0; i < 400; ++i) e.render (out.data(), 256);
            e.setGlideSwitch (true);
            for (int i = 0; i < 400; ++i) e.render (out.data(), 256);
            if (! c.autoGlide && ! c.vibGlide) e.setGlideSwitch (false);
            s.vibOn = false; e.setSettings (s);
            for (int i = 0; i < 6000; ++i) e.render (out.data(), 256); // 32 s
            const float vib = e.vibAmt, gl = e.glideAmt, so = e.glideSoft, dr = e.glideDrive, osc = e.oscAmp;
            const bool atRest = vib == 0.0f && gl == 0.0f && so == 0.0f && (c.autoGlide ? dr == 0.0f : true)
                             && (c.vibGlide ? osc == 0.0f : osc == 1.0f) && e.lastPitchMul == 1.0;
            int changes = 0; double last = e.lastCents;
            for (int n = 0; n < 48000; ++n) { e.render (out.data(), 1); if (e.lastCents != last) { ++changes; last = e.lastCents; } }
            CHECK (atRest && changes == 0, "FTZ %s, %s: every vibrato/glide state back to exactly its rest value, pitch exactly in tune, "
                   "no new std::pow in 1 s (vibAmt %g glideAmt %g glideSoft %g drive %g osc %g; %d pitch changes)",
                   ftz ? "on " : "off", c.name, vib, gl, so, dr, osc, changes);
        }
    }
    setFtz (false);

    std::printf (failures == 0 ? "== all glide tests passed\n" : "== %d glide test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
