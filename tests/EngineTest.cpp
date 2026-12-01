// Offline test of the Lowrey engine (no JUCE needed):
//   g++ -O2 -std=c++17 -I../Source tests/EngineTest.cpp -o engine_test && ./engine_test out_dir
// Checks tuning, octave locking, foldback and the cost of full polyphony, then renders demo WAVs.

#include "dsp/LowreyEngine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace lowrey;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } else { std::printf ("ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static const double SR = 48000.0;

static double measureFreq (const std::vector<float>& x)
{
    // rising zero crossings with linear interpolation
    double first = -1, last = -1; int count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0 && x[i] >= 0)
        {
            const double t = (double) (i - 1) + (-x[i - 1]) / (x[i] - x[i - 1]);
            if (first < 0) first = t; else ++count;
            last = t;
        }
    return count > 0 ? count / ((last - first) / SR) : 0.0;
}

static void writeWav (const std::string& path, const std::vector<float>& x)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { std::printf ("cannot write %s\n", path.c_str()); return; }
    const uint32_t n = (uint32_t) x.size(), sr = (uint32_t) SR, dataBytes = n * 2;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (1); w32 (sr); w32 (sr * 2); w16 (2); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (float s : x) { int v = (int) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767.0f); w16 ((uint16_t) (int16_t) v); }
    std::fclose (f);
}

struct Ev { double t; int div; int key; bool on; };

static std::vector<float> renderScore (Engine& e, const std::vector<Ev>& evs, double seconds)
{
    std::vector<float> out ((size_t) (seconds * SR));
    size_t pos = 0, ei = 0;
    while (pos < out.size())
    {
        size_t next = out.size();
        if (ei < evs.size()) next = std::min (next, (size_t) (evs[ei].t * SR));
        if (next > pos) { e.render (out.data() + pos, (int) (next - pos)); pos = next; }
        while (ei < evs.size() && (size_t) (evs[ei].t * SR) <= pos)
        {
            if (evs[ei].on) e.noteOn (evs[ei].div, evs[ei].key); else e.noteOff (evs[ei].div, evs[ei].key);
            ++ei;
        }
    }
    return out;
}

int main (int argc, char** argv)
{
    const std::string outDir = argc > 1 ? argv[1] : ".";

    // ------------------------------------------------ generator: tuning and locking
    {
        ToneGenerator g; g.prepare (SR);
        std::vector<float> t0, t12, t60;
        for (int i = 0; i < (int) SR; ++i) { g.tick (1.0); t0.push_back (g.sq[0]); t12.push_back (g.sq[12]); t60.push_back (g.sq[60]); }
        const double f0 = measureFreq (t0), f60 = measureFreq (t60), f12 = measureFreq (t12);
        CHECK (std::fabs (f0 - 65.406) < 0.05, "tone 0 (C2) = %.3f Hz (65.406 expected)", f0);
        CHECK (std::fabs (f12 - 130.81) < 0.1, "tone 12 (C3) = %.3f Hz (130.81 expected)", f12);
        CHECK (std::fabs (f60 - 2093.0) < 0.5, "tone 60 (C7) = %.2f Hz (2093.0 expected)", f60);

        // locking: every edge of C2 must coincide (within one sample) with an edge of C3,
        // because C2 is the next flip-flop down from C3
        int mismatched = 0;
        auto flip = [] (const std::vector<float>& v, size_t i) { return i > 0 && i < v.size() && ((v[i - 1] > 0) != (v[i] > 0)); };
        for (size_t i = 2; i + 2 < t0.size(); ++i)
            if (flip (t0, i) && ! (flip (t12, i - 1) || flip (t12, i) || flip (t12, i + 1))) ++mismatched;
        CHECK (mismatched == 0, "C2 edges coincide with C3 edges (octave-locked dividers), %d mismatches", mismatched);
    }

    // ------------------------------------------------ foldback
    {
        CHECK (foldTone (0 - 12) == 0, "16' on the lowest key folds back to tone 0");
        CHECK (foldTone (5 - 12) == 5, "16' on key F folds back to F2");
        CHECK (foldTone (12 - 12) == 0, "16' on key C3 uses C2 (no fold needed)");
        CHECK (foldTone (60 + 12) == 60, "4' on the top key folds back to C7");
        CHECK (foldTone (55 + 24) == 55 + 24 - 24, "2' on key G6 folds back two octaves");
        CHECK (foldTone (60 + 7) == 55, "5 1/3' on the top key folds back to G6");
        bool eightOk = true;
        for (int k = 0; k < kNumKeys; ++k) if (foldTone (k + kFootageOffset[F8]) != k) eightOk = false;
        CHECK (eightOk, "8' never folds: key k always sounds tone k");
    }

    // ------------------------------------------------ full polyphony cost
    {
        Engine e; e.prepare (SR);
        Settings s; for (auto& v : s.voice) v = 1.0f;
        s.pedBourdon = s.pedStringBass = true; s.s2gOn = true; s.aocOn = true; s.sustOn = true;
        e.setSettings (s);
        std::vector<float> buf (256);
        // warm up with one note
        e.noteOn (Engine::kUpper, 30);
        auto t0 = std::chrono::high_resolution_clock::now();
        for (int i = 0; i < 375; ++i) e.render (buf.data(), 256); // 2 s
        auto t1 = std::chrono::high_resolution_clock::now();
        for (int k = 0; k < kNumKeys; ++k) { e.noteOn (Engine::kUpper, k); e.noteOn (Engine::kLower, k); }
        e.noteOn (Engine::kPedal, 0);
        auto t2 = std::chrono::high_resolution_clock::now();
        float peak = 0;
        for (int i = 0; i < 375; ++i) { e.render (buf.data(), 256); for (float x : buf) peak = std::max (peak, std::fabs (x)); }
        auto t3 = std::chrono::high_resolution_clock::now();
        const double one = std::chrono::duration<double> (t1 - t0).count();
        const double all = std::chrono::duration<double> (t3 - t2).count();
        std::printf ("info: 2 s of audio, all 41 voice tabs on: 1 key %.1f ms, all 122 keys + pedal %.1f ms (%.1f%% of real time)\n",
                     one * 1000, all * 1000, all / 2.0 * 100);
        CHECK (all < 1.0, "full polyphony renders faster than real time");
        CHECK (peak <= 1.0f && peak > 0.05f, "output stays bounded with everything on (peak %.3f)", peak);
    }

    // ------------------------------------------------ demos
    auto chord = [] (std::vector<Ev>& ev, double t0, double t1, int div, std::initializer_list<int> keys)
    {
        for (int k : keys) { ev.push_back ({ t0, div, k, true }); ev.push_back ({ t1, div, k, false }); }
    };
    auto sortEv = [] (std::vector<Ev>& ev) { std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; }); };

    {   // 1: Flute 8' + 4' scale, then Flute 16' over the lowest octave (foldback audible), sustain on
        Engine e; e.prepare (SR); Settings s; s.voice[5] = 1; s.voice[12] = 1; s.sustOn = true; s.vibOn = true; e.setSettings (s);
        std::vector<Ev> ev; double t = 0.2;
        for (int k : { 24, 26, 28, 29, 31, 33, 35, 36 }) { ev.push_back ({ t, 0, k, true }); ev.push_back ({ t + 0.35, 0, k, false }); t += 0.4; }
        sortEv (ev);
        auto x = renderScore (e, ev, t + 1.5);
        writeWav (outDir + "/demo1_flutes_sustain.wav", x);
    }
    {   // 2: strings and trumpet on the Swell, Diapason + Accomp on the Great, Bourdon pedal
        Engine e; e.prepare (SR); Settings s;
        s.voice[6] = 1; s.voice[8] = 1; s.voice[13] = 1; s.voice[kVoiceGreatBase + 2] = 1; s.voice[kVoiceAccomp] = 0.6f;
        s.pedBourdon = s.pedStringBass = true; s.vibOn = true; s.swellVolFull = true; s.brillianceFull = true;
        e.setSettings (s);
        std::vector<Ev> ev;
        chord (ev, 0.2, 1.6, 1, { 16, 19, 24 }); chord (ev, 0.2, 1.6, 2, { 0 }); chord (ev, 0.2, 0.9, 0, { 40 }); chord (ev, 0.9, 1.6, 0, { 43 });
        chord (ev, 1.6, 3.0, 1, { 17, 21, 24 }); chord (ev, 1.6, 3.0, 2, { 5 }); chord (ev, 1.6, 2.3, 0, { 45 }); chord (ev, 2.3, 3.0, 0, { 41 });
        chord (ev, 3.0, 4.6, 1, { 19, 23, 26 }); chord (ev, 3.0, 4.6, 2, { 7 }); chord (ev, 3.0, 4.6, 0, { 43, 47 });
        sortEv (ev);
        auto x = renderScore (e, ev, 5.5);
        writeWav (outDir + "/demo2_full_registration.wav", x);
    }
    {   // 3: Chimes with long sustain
        Engine e; e.prepare (SR); Settings s; s.voice[kVoiceChimes] = 1; s.sustOn = true; s.sustLong = true; e.setSettings (s);
        std::vector<Ev> ev; double t = 0.2;
        for (int k : { 48, 43, 45, 36 }) { ev.push_back ({ t, 0, k, true }); ev.push_back ({ t + 0.25, 0, k, false }); t += 1.0; }
        sortEv (ev);
        writeWav (outDir + "/demo3_chimes.wav", renderScore (e, ev, t + 2.5));
    }
    {   // 4: glide (Hawaiian guitar style) on Vibra-Harp
        Engine e; e.prepare (SR); Settings s; s.voice[kVoiceEffectBase + 2] = 1; s.sustOn = true; s.vibOn = true; e.setSettings (s);
        std::vector<float> out ((size_t) (4.0 * SR));
        e.noteOn (0, 40); e.noteOn (0, 44);
        size_t p = 0; auto run = [&] (double sec) { size_t n = (size_t) (sec * SR); e.render (out.data() + p, (int) n); p += n; };
        run (0.8); e.setGlideSwitch (true); run (0.6); e.setGlideSwitch (false); run (1.2); e.noteOff (0, 40); e.noteOff (0, 44); run (1.4);
        writeWav (outDir + "/demo4_glide.wav", out);
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
